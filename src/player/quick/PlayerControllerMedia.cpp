#include "PlayerController.hpp"
#include "../cast/CastDialog.hpp"

#include "PlayerMenuModel.hpp"
#include "DownloadedSubtitleStore.hpp"
#include "PlayerWindow.hpp"

#include "../compare/CompareWindow.hpp"
#include "../core/VideoSession.hpp"
#include "ClipWindow.hpp"
#include "../shell/FramePreviewService.hpp"
#include "../shell/MediaInformationDialog.hpp"
#include "../shell/OpenSubtitlesClient.hpp"
#include "../shell/ShellTheme.hpp"
#include "../shaders/Anime4K.hpp"
#include "backend/Cancellation.hpp"
#include "gui/Clipboard.hpp"
#include "gui/Win32Support.hpp"
#include "native/bundle/NativeRuntimeSelection.hpp"
#include "native/components/AnimeJanaiRuntime.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QMetaObject>
#include <QMimeDatabase>
#include <QRunnable>
#include <QSettings>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <span>
#include <utility>

namespace mplayer {
namespace quick {

namespace {

bool isLocalPath(const QString& url) {
    if (url.isEmpty()) return false;
    if (QDir::isAbsolutePath(url)) return true;
    return QUrl::fromUserInput(url).isLocalFile();
}

using namespace Qt::Literals::StringLiterals;

constexpr QLatin1StringView kSubtitleSuffixes[] = {
    "srt"_L1, "ass"_L1, "ssa"_L1, "vtt"_L1, "sub"_L1,
    "sup"_L1, "idx"_L1, "smi"_L1, "mks"_L1};
constexpr QLatin1StringView kAudioSuffixes[] = {
    "mka"_L1, "m4a"_L1, "aac"_L1, "mp3"_L1, "opus"_L1, "flac"_L1, "wav"_L1,
    "ac3"_L1, "eac3"_L1, "dts"_L1, "ogg"_L1, "aiff"_L1, "aif"_L1, "wma"_L1};
constexpr QLatin1StringView kVideoSuffixes[] = {
    "mp4"_L1, "mkv"_L1, "webm"_L1, "avi"_L1, "mov"_L1, "m4v"_L1, "ts"_L1,
    "m2ts"_L1, "mts"_L1, "flv"_L1, "wmv"_L1, "mpg"_L1, "mpeg"_L1, "ogv"_L1,
    "3gp"_L1, "3g2"_L1, "mxf"_L1, "vob"_L1, "asf"_L1, "rmvb"_L1, "rm"_L1,
    "divx"_L1, "f4v"_L1, "m3u8"_L1, "m3u"_L1};

bool isPlayableVideoDrop(const QString& localPath, const QString& suffix) {
    const auto matches = [&suffix](QLatin1StringView supported) {
        return suffix.compare(supported, Qt::CaseInsensitive) == 0;
    };
    if (!suffix.isEmpty() && std::ranges::any_of(kVideoSuffixes, matches)) return true;
    const QMimeDatabase mimeDb;
    const QMimeType contentMime = mimeDb.mimeTypeForFile(localPath, QMimeDatabase::MatchContent);
    const QString name = contentMime.name();
    if (name.startsWith(QLatin1String("video/"))) return true;
    if (name == QLatin1String("application/ogg") ||
        name == QLatin1String("application/x-matroska") ||
        name == QLatin1String("application/vnd.rn-realmedia") ||
        name == QLatin1String("application/mxf") ||
        name == QLatin1String("application/vnd.apple.mpegurl") ||
        name == QLatin1String("application/x-mpegurl")) {
        return true;
    }
    return false;
}

QString sidecarPatterns(std::span<const QLatin1StringView> suffixes) {
    QString patterns;
    for (const auto suffix : suffixes) {
        if (!patterns.isEmpty()) patterns += u' ';
        patterns += "*."_L1;
        patterns += suffix;
    }
    return patterns;
}

template <typename Slot, typename Work, typename Publish>
void runSubtitleRequest(QThreadPool& pool, std::shared_ptr<Slot> slot, quint64 token,
                        Work work, Publish publish) {
    pool.start(QRunnable::create(
        [slot = std::move(slot), token, work = std::move(work), publish = std::move(publish)]() mutable {
            const std::function<bool()> cancelled = [&slot, token] {
                return slot->subtitleToken.load(std::memory_order_relaxed) != token;
            };
            if (cancelled()) return;
            const mikai::backend::WorkCancellationScope cancellation(cancelled);
            auto result = work();
            if (auto* app = QCoreApplication::instance()) {
                QMetaObject::invokeMethod(
                    app, [slot, publish = std::move(publish), result = std::move(result)]() mutable {
                        if (auto* controller = slot->controller.load(std::memory_order_acquire)) {
                            publish(*controller, std::move(result));
                        }
                    }, Qt::QueuedConnection);
            }
        }));
}

}  // namespace

// ── variants / qualities ─────────────────────────────────────────────────

QList<shell::QualityEntry> PlayerController::usableQualities(
    const QList<shell::QualityEntry>& qualities) {
    QList<shell::QualityEntry> usable;
    for (const shell::QualityEntry& entry : qualities) {
        if (!entry.url.trimmed().isEmpty()) usable.append(entry);
    }
    return usable;
}

PlayerController::VariantInfo PlayerController::variantFromMap(const QVariantMap& map) {
    VariantInfo info;
    info.embed = map.value(QStringLiteral("embed")).toString();
    info.label = map.value(QStringLiteral("label")).toString();
    info.display = map.value(QStringLiteral("display")).toString();
    info.track = map.value(QStringLiteral("track")).toString();
    info.kind = map.value(QStringLiteral("kind")).toString();
    info.kindLabel = map.value(QStringLiteral("kind_label")).toString();
    info.quality = map.value(QStringLiteral("quality")).toInt();
    return info;
}

void PlayerController::startPlayer() {
    if (closed_ || url_.isEmpty()) return;
    episodeStartPending_ = episodeStartSeconds_;
    episodeSeekPending_ = episodeStartPending_.has_value() ? 0.0 : episodeResumeSeconds_;
    if (openStream(url_, currentHeight_, /*resume=*/false)) {
        episodeStartSeconds_.reset();
        episodeResumeSeconds_ = 0.0;
    } else {
        episodeSeekPending_ = 0.0;
        episodeStartPending_.reset();
        ensureOpenFailureVisible();
    }
}

void PlayerController::setQualities(const QList<shell::QualityEntry>& qualities) {
    if (directMedia_) return;
    qualities_ = usableQualities(qualities);
    if (!qualityLabel_.isEmpty() && currentHeight_ > 0) {
        bool offered = false;
        for (const shell::QualityEntry& entry : qualities_) {
            if (entry.height == currentHeight_) {
                offered = true;
                break;
            }
        }
        if (!offered) {
            currentHeight_ = pickTargetHeight(0);
            const QString label =
                currentHeight_ > 0 ? QStringLiteral("%1p").arg(currentHeight_) : QString();
            if (qualityLabel_ != label) {
                qualityLabel_ = label;
                emit qualityChanged();
            }
        }
    }
    rebuildQualityMenu();
    emit variantsChanged();
}

int PlayerController::pickTargetHeight(int requested) const {
    int best = 0;
    for (const shell::QualityEntry& entry : qualities_) best = std::max(best, entry.height);
    if (requested <= 0) return best;
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.height == requested) return requested;
    }
    return best;
}

// ── episode / source ─────────────────────────────────────────────────────

quint64 PlayerController::episodeMediaToken() const {
    if (directMedia_ || episodeIndex_ < 0 || episodeIndex_ >= playlistMediaTokens_.size()) {
        return 0;
    }
    return playlistMediaTokens_.at(episodeIndex_);
}

int PlayerController::episodeIndexFromToken(quint64 mediaToken) const {
    if (mediaToken == 0) return -1;
    return playlistMediaTokens_.indexOf(mediaToken);
}

void PlayerController::setEpisodeResumePoint(double seconds) {
    episodeResumeSeconds_ = (std::isfinite(seconds) && seconds > 0.0) ? seconds : 0.0;
}

void PlayerController::setEpisodeStartPoint(double seconds) {
    episodeStartSeconds_ = (std::isfinite(seconds) && seconds >= 0.0)
        ? std::optional<double>(seconds) : std::nullopt;
}

void PlayerController::setPlaylist(const QVector<QVariantMap>& playlist, int index) {
    if (directMedia_ && !playlist.isEmpty()) return;
    const bool playlistReplaced = playlist_ != playlist;
    playlist_ = playlist;
    if (playlistReplaced) {
        playlistMediaTokens_.clear();
        playlistMediaTokens_.reserve(playlist_.size());
        for (qsizetype i = 0; i < playlist_.size(); ++i) {
            quint64 token = nextEpisodeMediaToken_++;
            if (token == 0) token = nextEpisodeMediaToken_++;
            playlistMediaTokens_.append(token);
        }
    }
    if (playlist_.isEmpty()) seriesExpanded_ = false;
    const int previousIndex = episodeIndex_;
    episodeIndex_ = (index >= 0 && index < playlist_.size()) ? index : 0;
    hasPreviousEpisode_ = episodeIndex_ > 0;
    hasNextEpisode_ = episodeIndex_ + 1 < playlist_.size();
    if (episodeIndex_ >= 0 && episodeIndex_ < playlist_.size()) {
        const QString label = playlist_.at(episodeIndex_).value(QStringLiteral("label")).toString();
        if (!label.isEmpty() && episodeLabel_ != label) {
            episodeLabel_ = label;
            emit episodeLabelChanged();
        }
    }
    if (previousIndex != episodeIndex_) emit episodeChanged();
    emit playlistChanged();
    emit episodeSteppingChanged();
    if (!playlist_.isEmpty()) noteUserActivity();
    rebuildSeriesMenu();
}

void PlayerController::stepEpisode(int delta) {
    goToEpisode(episodeIndex_ + delta);
}

void PlayerController::goToEpisode(int position, bool closeList) {
    if (closed_ || directMedia_ || position < 0 || position >= playlist_.size()) return;
    if (closeList) setSeriesExpanded(false);
    if (host_ != nullptr) host_->requestEpisode(position);
}

void PlayerController::selectEpisode(int playlistIndex) {
    goToEpisode(playlistIndex, true);
}

void PlayerController::goToNextEpisode() {
    stepEpisode(1);
}

void PlayerController::goToPreviousEpisode() {
    stepEpisode(-1);
}

void PlayerController::applyEpisodeInternal(const QString& label, const QString& embed, int index,
                                            const QList<shell::QualityEntry>& qualities,
                                            const QVector<QVariantMap>& variants,
                                            bool preservePosition) {
    episodeIndex_ = index;
    QVector<VariantInfo> parsed;
    parsed.reserve(variants.size());
    for (const QVariantMap& map : variants) parsed.append(variantFromMap(map));
    variants_ = parsed;
    setVariantsVisibility();
    currentEmbed_ = embed;
    setQualities(qualities);
    rebuildAudioMenu();
    rebuildSubtitlesMenu();
    const int target = autoQuality_ ? pickTargetHeight(0) : pickTargetHeight(currentHeight_);
    const QString nextCaption = target > 0
        ? QStringLiteral("%1 · %2p").arg(label).arg(target)
        : label;
    if (caption_ != nextCaption) {
        caption_ = nextCaption;
        emit mediaChanged();
    }
    if (episodeLabel_ != label) {
        episodeLabel_ = label;
        emit episodeLabelChanged();
    }
    rebuildSeriesMenu();
    rebuildPictureMenu();
    setPlaylist(playlist_, index);
    lastProgressEpisode_ = -1;
    lastProgressSeconds_ = -1.0;
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.height != target) continue;
        currentHeight_ = target;
        qualityLabel_ = target > 0 ? QStringLiteral("%1p").arg(target) : QString();
        openStream(entry.url, target, preservePosition);
        emit qualityChanged();
        return;
    }
}

void PlayerController::applyEpisode(const QString& label, const QString& embed, int index,
                                    const QList<shell::QualityEntry>& qualities,
                                    const QVector<QVariantMap>& variants) {
    if (index != episodeIndex_) publishFinalEpisodeProgress();
    episodeStartPending_ = episodeStartSeconds_;
    episodeStartSeconds_.reset();
    episodeSeekPending_ = episodeStartPending_.has_value() ? 0.0 : episodeResumeSeconds_;
    episodeResumeSeconds_ = 0.0;
    if (closed_ || directMedia_ || qualities.isEmpty()) {
        episodeSeekPending_ = 0.0;
        episodeStartPending_.reset();
        return;
    }
    setSkipSegments({});
    applyEpisodeInternal(label, embed, index, qualities, variants, /*preservePosition=*/false);
    if (errorActive_) return;
    flashStatus(tr("Episode: %1").arg(label));
}

void PlayerController::applyVariant(const QList<shell::QualityEntry>& qualities,
                                    const QString& label, const QString& embed) {
    if (closed_ || directMedia_ || qualities.isEmpty()) return;
    if (!embed.isEmpty() && embed != currentEmbed_) {
        currentEmbed_ = embed;
        emit variantsChanged();
        rebuildAudioMenu();
        rebuildSubtitlesMenu();
    }
    setQualities(qualities);
    const int target = autoQuality_ ? pickTargetHeight(0) : pickTargetHeight(currentHeight_);
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.height != target) continue;
        currentHeight_ = target;
        qualityLabel_ = target > 0 ? QStringLiteral("%1p").arg(target) : QString();
        const QString nextCaption = target > 0
            ? QStringLiteral("%1 · %2p").arg(label).arg(target)
            : label;
        if (caption_ != nextCaption) {
            caption_ = nextCaption;
            emit mediaChanged();
        }
        if (episodeLabel_ != label) {
            episodeLabel_ = label;
            emit episodeLabelChanged();
        }
        emit qualityChanged();
        if (!openStream(entry.url, target, /*resume=*/true)) {
            ensureOpenFailureVisible();
            return;
        }
        flashStatus(tr("Track: %1").arg(label));
        return;
    }
}

void PlayerController::applyRefreshedStreams(const QList<shell::QualityEntry>& qualities,
                                             int height) {
    if (closed_ || directMedia_ || qualities.isEmpty()) return;
    setQualities(qualities);
    const int target = pickTargetHeight(height);
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.height != target) continue;
        currentHeight_ = target;
        qualityLabel_ = target > 0 ? QStringLiteral("%1p").arg(target) : QString();
        emit qualityChanged();
        if (entry.url == url_ && session_ != nullptr && session_->hasVideo() && !errorActive_) {
            return;
        }
        if (!openStream(entry.url, target, /*resume=*/true, /*automaticRecovery=*/true)) {
            ensureOpenFailureVisible();
            return;
        }
        flashStatus(tr("Stream link has expired — refreshing"));
        return;
    }
}

void PlayerController::selectQuality(int height) {
    if (closed_ || directMedia_) return;
    if (height == 0) {
        autoQuality_ = true;
        const int target = pickTargetHeight(0);
        if (target > 0 && target != currentHeight_) {
            for (const shell::QualityEntry& entry : qualities_) {
                if (entry.height != target) continue;
                currentHeight_ = target;
                qualityLabel_ = QStringLiteral("%1p").arg(target);
                emit qualityChanged();
                if (!openStream(entry.url, target, /*resume=*/true)) {
                    ensureOpenFailureVisible();
                    return;
                }
                flashStatus(tr("Switched to Auto (%1p)").arg(target));
                rebuildQualityMenu();
                return;
            }
        }
        rebuildQualityMenu();
        flashStatus(tr("Quality set to Auto"));
        return;
    }
    autoQuality_ = false;
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.height != height) continue;
        currentHeight_ = height;
        qualityLabel_ = QStringLiteral("%1p").arg(height);
        emit qualityChanged();
        if (!openStream(entry.url, height, /*resume=*/true)) {
            ensureOpenFailureVisible();
            return;
        }
        flashStatus(tr("Switching to %1p…").arg(height));
        return;
    }
    flashStatus(tr("%1p is not available for this release").arg(height), true);
}

QString PlayerController::previewSourceUrl(const QString& fallbackUrl) const {
    if (directMedia_ || qualities_.isEmpty()) return fallbackUrl;
    const shell::QualityEntry* lowest = nullptr;
    for (const shell::QualityEntry& entry : qualities_) {
        if (entry.url.isEmpty()) continue;
        if (lowest == nullptr ||
            (entry.height > 0 && (lowest->height <= 0 || entry.height < lowest->height))) {
            lowest = &entry;
        }
    }
    return (lowest != nullptr && !lowest->url.isEmpty()) ? lowest->url : fallbackUrl;
}

bool PlayerController::openStream(const QString& url, int height, bool resume,
                                  bool automaticRecovery) {
    if (closed_ || url.isEmpty()) return false;
    // A deliberate open gets one extraction. Reopening with the extracted URL
    // consumes that same attempt, so a bad replacement cannot start a loop.
    if (!automaticRecovery) {
        ++streamAttemptId_;
        refreshAttempted_ = false;
    }
    // Retire sidecars at the logical source boundary, including reopening the
    // same URL. The later deferred core admission may safely rebind new drops.
    pendingDroppedSubtitles_.clear();
    pendingDroppedAudio_.clear();
    pendingDroppedTracksSource_.clear();
    pendingDroppedTracksEpoch_ = 0;
    loadedMediaEpoch_ = 0;
    showOpeningOverlay();
    ++animeJanaiSequence_;
    if (animeJanaiCancellation_) animeJanaiCancellation_->store(true);
    if (errorActive_) {
        errorActive_ = false;
        retryOffered_ = false;
        if (statusTimer_ != nullptr) statusTimer_->stop();
        publishStatus();
    }
    retireProcessingRow();

    const bool rearmPreparationAfterOpen = enginePreparationActive_;
    const bool carriedPausedIntent = session_->playbackPauseIntent();
    // A playback error can clear the core's has-video/clock before recovery.
    // The last published playhead (or the viewer's pending seek) is still ours.
    const double carriedPosition = seekGateTarget_.value_or(
        session_->hasVideo() ? session_->position() : position_);
    resumePending_ = resume && std::isfinite(carriedPosition) && carriedPosition > 0.0;
    resumeFallbackScheduled_ = false;
    pauseAfterLoad_ = false;
    if (resumePending_) {
        resumePosition_ = carriedPosition;
        resumePaused_ = carriedPausedIntent;
    } else {
        pauseAfterLoad_ = (resume || session_->hasVideo()) && carriedPausedIntent;
    }
    if (height > 0) {
        currentHeight_ = height;
        const QString label = QStringLiteral("%1p").arg(height);
        if (qualityLabel_ != label) {
            qualityLabel_ = label;
            emit qualityChanged();
        }
    }
    if (resume) {
        rememberExternalSubtitles();
        MediaTrackSelection selection = session_->mediaTrackSelection();
        carriedAudioIdentity_ = {};
        carriedSubtitleIdentity_ = {};
        carriedTrackIdentityEpoch_ = 0;
        if (session_->mediaTracks().ready) {
            for (const MediaTrack& track : session_->mediaTracks().tracks) {
                if (track.external) {
                    if (track.type == MediaTrackType::Audio && selection.audio == track.id)
                        selection.audio.reset();
                    if (track.type == MediaTrackType::Subtitle && selection.subtitle == track.id)
                        selection.subtitle.reset();
                    continue;
                }
                if (track.type == MediaTrackType::Audio && selection.audio == track.id) {
                    carriedAudioIdentity_ = {true, track.language, track.title};
                }
                if (track.type == MediaTrackType::Subtitle && selection.subtitle == track.id) {
                    carriedSubtitleIdentity_ = {true, track.language, track.title};
                }
            }
        }
        if (carriedSubtitleOff_) selection.subtitle = 0;
        if (selection.audio.has_value() || selection.subtitle.has_value()) {
            session_->setNextMediaTrackSelection(selection);
        }
    } else {
        carriedExternalSubtitles_.clear();
        carriedSelectedSubtitle_.clear();
        carriedSubtitleOff_ = false;
        carriedAudioIdentity_ = {};
        carriedSubtitleIdentity_ = {};
        carriedTrackIdentityEpoch_ = 0;
    }
    episodeStartFallbackScheduled_ = false;
    episodeSeekFallbackScheduled_ = false;
    url_ = url;
    mediaOrigin_ = directMedia_ ? caption_ : mediaOrigin_;
    engineReady_ = session_->open(url, episodeMediaToken());
    if (rearmPreparationAfterOpen && engineReady_) {
        session_->setEnginePreparationPaused(true, true);
    }
    if (engineReady_) {
        runtimePendingVisible_ = false;
        resumePauseGeneration_ = session_->pauseRequestGeneration();
        if (carriedAudioIdentity_.valid || carriedSubtitleIdentity_.valid) {
            carriedTrackIdentityEpoch_ = session_->sourceEpoch();
        }
        if (previewService_ != nullptr) {
            previewService_->setSource(previewSourceUrl(url), session_->sourceEpoch());
        }
    }
    rebuildQualityMenu();
    emit mediaChanged();
    if (!engineReady_) return false;
    refreshNativeInputs();
    if (!animeJanaiPresetId_.isEmpty()) applyAnimeJanaiRequest(animeJanaiPresetId_);
    return true;
}

void PlayerController::restoreResumePoint(bool seek) {
    resumePending_ = false;
    if (seek) seekToInternal(resumePosition_, /*exact=*/true);
    else {
        position_ = session_->position();
        emit positionChanged();
    }
    if (resumePauseGeneration_ != session_->pauseRequestGeneration()) return;
    if (resumePaused_) session_->setPaused(true);
}

void PlayerController::settleCarriedResume() {
    if (!resumePending_ || session_ == nullptr || loadedMediaEpoch_ != session_->sourceEpoch()) return;
    const double duration = session_->duration();
    if (std::isfinite(duration) && duration > 0.0 && duration + 0.25 >= resumePosition_) {
        restoreResumePoint();
        return;
    }
    if (resumeFallbackScheduled_) return;
    resumeFallbackScheduled_ = true;
    const auto epoch = session_->sourceEpoch();
    QTimer::singleShot(1500, this, [this, epoch] {
        if (closed_ || session_ == nullptr || session_->sourceEpoch() != epoch || !resumePending_) return;
        resumeFallbackScheduled_ = false;
        const double measured = session_->duration();
        restoreResumePoint(std::isfinite(measured) && measured > 0.0 &&
                           measured + 0.25 >= resumePosition_);
    });
}

void PlayerController::applyPendingPause() {
    if (!pauseAfterLoad_) return;
    pauseAfterLoad_ = false;
    if (resumePauseGeneration_ != session_->pauseRequestGeneration()) return;
    session_->setPaused(true);
}

// ── engine → controller ──────────────────────────────────────────────────

void PlayerController::onMediaLoaded(quint64 mediaToken) {
    if (closed_ || session_ == nullptr) return;
    if (mediaToken != episodeMediaToken()) return;
    loadedMediaEpoch_ = session_->sourceEpoch();
    settleCarriedResume();
    restoreExternalSubtitles();
    attachPendingDroppedTracks();
    if (errorActive_) {
        errorActive_ = false;
        retryOffered_ = false;
        publishStatus();
    }
    const int index = episodeIndexFromToken(mediaToken);
    if (index < 0) return;
    lastFinishedEpisodeIndex_ = -1;
    emit episodePlaybackStarted(index);
}

void PlayerController::onMediaEnded(quint64 mediaToken) {
    if (closed_ || session_ == nullptr) return;
    const int index = episodeIndexFromToken(mediaToken);
    if (index < 0 || index == lastFinishedEpisodeIndex_) return;
    lastFinishedEpisodeIndex_ = index;
    emit episodePlaybackFinished(index);
}

void PlayerController::onEngineError(const QString& message) {
    if (closed_) return;
    if (!engineReady_ && native::runtimeResolutionPending()) {
        showRuntimePendingStatus();
        emit runtimeRequested();
        return;
    }
    showErrorStatus(message.isEmpty() ? tr("Could not play the stream") : message);
    if (!directMedia_ && !refreshAttempted_) {
        refreshAttempted_ = true;
        if (host_ != nullptr) host_->playbackFailed();
    }
}

void PlayerController::showError(const QString& message) {
    onEngineError(message);
}

void PlayerController::onEngineDuration(double seconds) {
    if (closed_ || !std::isfinite(seconds) || seconds < 0.0) return;
    const bool changed = !qFuzzyCompare(duration_ + 1.0, seconds + 1.0);
    duration_ = seconds;
    if (changed) emit durationChanged();
    constexpr double kEndMargin = 0.25;
    settleCarriedResume();
    if (episodeStartPending_.has_value() && seconds > 0.0) {
        if (seconds + kEndMargin >= *episodeStartPending_) {
            const double target = std::min(*episodeStartPending_, std::max(0.0, seconds - kEndMargin));
            episodeStartPending_.reset();
            episodeStartFallbackScheduled_ = false;
            seekToInternal(target, /*exact=*/true);
        } else if (!episodeStartFallbackScheduled_) {
            episodeStartFallbackScheduled_ = true;
            const quint64 token = episodeMediaToken();
            const uint64_t epoch = session_->sourceEpoch();
            const double pendingTarget = *episodeStartPending_;
            QTimer::singleShot(1500, this, [this, token, epoch, pendingTarget] {
                episodeStartFallbackScheduled_ = false;
                if (closed_ || session_ == nullptr || token != episodeMediaToken() ||
                    epoch != session_->sourceEpoch() || !episodeStartPending_.has_value() ||
                    *episodeStartPending_ != pendingTarget) return;
                const double measured = session_->duration();
                if (!std::isfinite(measured) || measured <= 0.0) return;
                if (measured + kEndMargin >= *episodeStartPending_) {
                    const double target = std::min(*episodeStartPending_, std::max(0.0, measured - kEndMargin));
                    episodeStartPending_.reset();
                    seekToInternal(target, /*exact=*/true);
                } else {
                    episodeStartPending_.reset();
                    flashStatus(tr("Start time is past the end of this episode."), false);
                    onEnginePosition(session_->position());
                }
            });
        }
    }
    if (episodeSeekPending_ > 0.0 && seconds > 0.0) {
        if (seconds + kEndMargin >= episodeSeekPending_) {
            episodeSeekFallbackScheduled_ = false;
            const double target = std::min(episodeSeekPending_, std::max(0.0, seconds - kEndMargin));
            if (target > 0.0) {
                const quint64 token = episodeMediaToken();
                const uint64_t epoch = session_->sourceEpoch();
                QMetaObject::invokeMethod(
                    this,
                    [this, target, token, epoch] {
                        if (closed_ || token != episodeMediaToken() ||
                            epoch != session_->sourceEpoch() || episodeSeekPending_ <= 0.0) return;
                        if (resumeOfferedToken_ == token) {
                            episodeSeekPending_ = 0.0;
                            return;
                        }
                        // A partial HLS duration must not consume the saved point.
                        // Consume only when this source can actually show the offer.
                        episodeSeekPending_ = 0.0;
                        resumeOfferedToken_ = token;
                        offerResume(target);
                    },
                    Qt::QueuedConnection);
            }
        } else if (!episodeSeekFallbackScheduled_) {
            episodeSeekFallbackScheduled_ = true;
            const quint64 token = episodeMediaToken();
            const uint64_t epoch = session_->sourceEpoch();
            const double pendingSeek = episodeSeekPending_;
            QTimer::singleShot(1500, this, [this, token, epoch, pendingSeek] {
                episodeSeekFallbackScheduled_ = false;
                if (closed_ || session_ == nullptr || token != episodeMediaToken() ||
                    epoch != session_->sourceEpoch() || episodeSeekPending_ != pendingSeek) return;
                const double measured = session_->duration();
                if (!std::isfinite(measured) || measured <= 0.0) return;
                if (measured + kEndMargin < episodeSeekPending_) {
                    episodeSeekPending_ = 0.0;
                    onEnginePosition(session_->position());
                }
            });
        }
    }
    if (changed && !seekGateTarget_.has_value() && position_ > duration_ && duration_ > 0.0) {
        position_ = duration_;
        emit positionChanged();
    }
}

void PlayerController::onEnginePosition(double seconds) {
    if (closed_ || !std::isfinite(seconds) || seconds < 0.0) return;
    if (resumePending_ || episodeStartPending_.has_value()) return;
    if (seekGateTarget_.has_value()) {
        constexpr double kSeekGateToleranceSec = 0.5;
        constexpr qint64 kSeekGateTimeoutMs = 1500;
        if (!seekGateTimer_.isValid() ||
            std::abs(seconds - *seekGateTarget_) <= kSeekGateToleranceSec ||
            seekGateTimer_.elapsed() >= kSeekGateTimeoutMs) {
            seekGateTarget_.reset();
        } else {
            return;
        }
    }
    const bool changed = !qFuzzyCompare(position_ + 1.0, seconds + 1.0);
    position_ = seconds;
    if (changed) emit positionChanged();
    if (!timelineMarks_.isEmpty()) rebuildSkipOffers();
    const double total = session_->duration();
    // Startup samples and the paused Continue sheet are not a decision to
    // restart. Publishing them would erase the saved offset in WatchHistory.
    if (total <= 0.0 || episodeIndex_ < 0 || episodeSeekPending_ > 0.0 ||
        resumeSheetVisible_) return;
    if (episodeIndex_ != lastProgressEpisode_) {
        lastProgressEpisode_ = episodeIndex_;
        lastProgressSeconds_ = -1.0;
    }
    if (lastProgressSeconds_ < 0.0 || std::abs(seconds - lastProgressSeconds_) >= 5.0) {
        lastProgressSeconds_ = seconds;
        emit episodeProgress(episodeIndex_, seconds, total);
    }
}

void PlayerController::onEnginePlaying(bool playing) {
    if (closed_) return;
    settleCarriedResume();
    if (playing_ != playing) {
        playing_ = playing;
        emit playingChanged();
    }
    applyPendingPause();
}

// ── resume sheet ─────────────────────────────────────────────────────────

void PlayerController::offerResume(double seconds) {
    raiseResumeSheet(seconds);
}

bool PlayerController::alwaysResume() const {
    return QSettings().value(QStringLiteral("playback/alwaysResume"), false).toBool();
}

void PlayerController::setAlwaysResume(bool enabled) {
    if (alwaysResume() == enabled) return;
    QSettings().setValue(QStringLiteral("playback/alwaysResume"), enabled);
    emit resumeSheetChanged();
}

void PlayerController::raiseResumeSheet(double seconds) {
    if (closed_ || resumeSheetVisible_) return;
    if (!std::isfinite(seconds) || seconds <= 0.0) return;
    if (alwaysResume() && session_ != nullptr) {
        seekToInternal(seconds, /*exact=*/true);
        flashStatus(tr("Continued from %1").arg(formatTime(seconds)));
        return;
    }
    resumeSheetToken_ = episodeMediaToken();
    resumeSheetSeconds_ = seconds;
    resumeSheetLabel_ = formatTime(seconds);
    resumeSheetWasPlaying_ = session_ != nullptr && !session_->playbackPauseIntent();
    if (resumeSheetWasPlaying_) session_->setPaused(true);
    resumeSheetVisible_ = true;
    ++resumeSheetGeneration_;
    emit resumeSheetChanged();
    emit resumeSheetAttentionRequested(true);
    suspendIdleTimer();
}

void PlayerController::closeResumeSheet() {
    if (!resumeSheetVisible_) return;
    const bool resume = resumeSheetWasPlaying_;
    const quint64 token = resumeSheetToken_;
    resumeSheetVisible_ = false;
    resumeSheetWasPlaying_ = false;
    resumeSheetToken_ = 0;
    emit resumeSheetChanged();
    emit resumeSheetAttentionRequested(false);
    if (resume && session_ != nullptr && !closed_ && token == episodeMediaToken()) {
        session_->setPaused(false);
    }
    armIdleTimer();
}

void PlayerController::answerResume(quint64 generation, ResumeChoice choice) {
    if (!resumeSheetVisible_ || generation != resumeSheetGeneration_) return;
    const quint64 token = resumeSheetToken_;
    const bool wasPlaying = resumeSheetWasPlaying_;
    const double seconds = resumeSheetSeconds_;
    const QString label = resumeSheetLabel_;
    resumeSheetVisible_ = false;
    resumeSheetWasPlaying_ = false;
    resumeSheetToken_ = 0;
    emit resumeSheetChanged();
    emit resumeSheetAttentionRequested(false);
    if (!closed_ && token == episodeMediaToken()) {
        if (choice == ResumeChoice::Continue) {
            seekToInternal(seconds, /*exact=*/true);
            flashStatus(tr("Continued from %1").arg(label));
        } else if (choice == ResumeChoice::StartOver) {
            emit episodeResumeDeclined(episodeIndex_);
            flashStatus(tr("Starting from the beginning"));
        }
        if (wasPlaying) session_->setPaused(false);
    }
    armIdleTimer();
}

// ── playback owner ───────────────────────────────────────────────────────

bool PlayerController::hasActiveSource() const {
    return session_ != nullptr && session_->hasVideo();
}

bool PlayerController::pauseIfPlaying() {
    if (session_ == nullptr || !session_->isPlaying()) return false;
    session_->setPaused(true);
    return true;
}

void PlayerController::resumePlayback() {
    if (session_ == nullptr || session_->isPlaying()) return;
    session_->setPaused(false);
}

bool PlayerController::hasMedia() const {
    return !url_.isEmpty();
}

bool PlayerController::localMedia() const {
    return isLocalPath(url_);
}

bool PlayerController::hasVideo() const {
    return session_ != nullptr && session_->hasVideo();
}

// ── media commands ───────────────────────────────────────────────────────

void PlayerController::onMediaDropped(const QString& path) {
    if (closed_ || path.isEmpty()) return;
    directMedia_ = true;
    episodeSeekPending_ = 0.0;
    episodeResumeSeconds_ = 0.0;
    episodeStartPending_.reset();
    episodeStartSeconds_.reset();
    closeResumeSheet();
    leavePip();
    qualities_.clear();
    currentHeight_ = 0;
    qualityLabel_.clear();
    currentEmbed_.clear();
    variants_.clear();
    setSeriesExpanded(false);
    setPlaylist({});
    setVariants({}, {});
    setSkipSegments({});
    rebuildAudioMenu();
    rebuildSubtitlesMenu();
    rebuildQualityMenu();
    emit qualityChanged();
    emit variantsChanged();
    emit trackAvailabilityChanged();
    caption_ = QFileInfo(path).fileName();
    mediaOrigin_ = caption_;
    episodeLabel_ = caption_;
    emit episodeLabelChanged();
    emit mediaChanged();
    if (!openStream(path, 0, /*resume=*/false)) {
        ensureOpenFailureVisible();
        return;
    }
    flashStatus(tr("Playing local file"));
}

void PlayerController::handleDroppedUrls(const QList<QUrl>& urls) {
    if (closed_) return;
    // The application owns custom-link validation and catalogue routing.
    // A protocol URI must never reach libmpv's generic source loader.
    for (const QUrl& url : urls) {
        if (url.scheme().compare(QStringLiteral("mikai-janai"), Qt::CaseInsensitive) == 0) {
            emit playbackLinkRequested(url.toString(QUrl::FullyEncoded));
            return;
        }
    }
    QString mediaPath;
    QStringList subtitles;
    QStringList audio;
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const QString local = url.toLocalFile();
        if (local.isEmpty()) continue;
        const QFileInfo file(local);
        if (!file.isFile()) continue;
        const QString suffix = file.suffix();
        const auto matches = [&suffix](QLatin1StringView supported) {
            return suffix.compare(supported, Qt::CaseInsensitive) == 0;
        };
        if (std::ranges::any_of(kSubtitleSuffixes, matches)) subtitles.append(local);
        else if (std::ranges::any_of(kAudioSuffixes, matches)) audio.append(local);
        else if (mediaPath.isEmpty() && isPlayableVideoDrop(local, suffix)) mediaPath = local;
    }
    // Audio dropped into an existing player is a sidecar. Without a source it
    // remains valid standalone media; a real video in the drop takes priority.
    const bool hasSource = session_ != nullptr && !session_->sourceUrl().isEmpty();
    if (mediaPath.isEmpty() && !hasSource && !audio.isEmpty()) mediaPath = audio.takeFirst();
    if (mediaPath.isEmpty() && subtitles.isEmpty() && audio.isEmpty()) {
        flashStatus(tr("Drop a local video, subtitle or audio file, or a Mikai playback link."), true);
        return;
    }
    if (!mediaPath.isEmpty()) {
        onMediaDropped(mediaPath);
        if (!engineReady_) return;
    }
    // Repeated drops while a source is opening belong to the same load. Keep
    // every pending sidecar until FILE_LOADED instead of replacing the queue.
    for (const QString& path : subtitles)
        if (!pendingDroppedSubtitles_.contains(path)) pendingDroppedSubtitles_.append(path);
    for (const QString& path : audio)
        if (!pendingDroppedAudio_.contains(path)) pendingDroppedAudio_.append(path);
    pendingDroppedTracksSource_ = session_ != nullptr ? session_->sourceUrl() : QString();
    pendingDroppedTracksEpoch_ = session_ != nullptr ? session_->sourceEpoch() : 0;
    // loadfile is asynchronous. Sidecars in a multi-file drop belong to the new
    // file and are attached only once its FILE_LOADED notification arrives.
    if (loadedMediaEpoch_ == pendingDroppedTracksEpoch_) attachPendingDroppedTracks();
}

void PlayerController::rememberExternalSubtitles() {
    const auto& snapshot = session_->mediaTracks();
    if (!snapshot.ready) return;
    carriedExternalSubtitles_.clear();
    carriedSelectedSubtitle_.clear();
    const auto selection = session_->mediaTrackSelection().subtitle;
    carriedSubtitleOff_ = selection == 0;
    for (const auto& track : snapshot.tracks) {
        if (track.type != MediaTrackType::Subtitle || !track.external ||
            !QFileInfo(track.externalFilename).isFile()) continue;
        if (!carriedExternalSubtitles_.contains(track.externalFilename))
            carriedExternalSubtitles_.append(track.externalFilename);
        if (selection == track.id) carriedSelectedSubtitle_ = track.externalFilename;
    }
}

void PlayerController::restoreExternalSubtitles() {
    const auto paths = std::exchange(carriedExternalSubtitles_, {});
    const auto selected = std::exchange(carriedSelectedSubtitle_, {});
    carriedSubtitleOff_ = false;
    for (const auto& path : paths) {
        if (path != selected) session_->addExternalTrack(path, true, nullptr, {}, false);
    }
    if (!selected.isEmpty()) session_->addExternalTrack(selected, true);
}

void PlayerController::attachPendingDroppedTracks() {
    if (pendingDroppedSubtitles_.isEmpty() && pendingDroppedAudio_.isEmpty()) return;
    if (session_ == nullptr || pendingDroppedTracksEpoch_ != session_->sourceEpoch() ||
        pendingDroppedTracksSource_ != session_->sourceUrl()) {
        pendingDroppedSubtitles_.clear();
        pendingDroppedAudio_.clear();
        pendingDroppedTracksSource_.clear();
        pendingDroppedTracksEpoch_ = 0;
        return;
    }
    const auto attach = [this](const QStringList& paths, bool subtitle) {
        for (const QString& path : paths) {
            const auto report = [this, subtitle](const QString& error) {
                if (!closed_) flashStatus(error.isEmpty()
                    ? (subtitle ? tr("Subtitle attached") : tr("Audio track attached")) : error,
                    !error.isEmpty());
            };
            QString reason;
            if (session_->sourceUrl().isEmpty() || !session_->addExternalTrack(path, subtitle, &reason, report))
                report(reason.isEmpty() ? tr("The track could not be loaded.") : reason);
        }
    };
    const QStringList subtitles = std::exchange(pendingDroppedSubtitles_, {});
    const QStringList audio = std::exchange(pendingDroppedAudio_, {});
    pendingDroppedTracksSource_.clear();
    pendingDroppedTracksEpoch_ = 0;
    attach(subtitles, true);
    attach(audio, false);
    refreshTrackMenus();
}

void PlayerController::copyStreamUrl() {
    if (closed_) return;
    if (!directMedia_) {
        if (host_ != nullptr) host_->requestCopyStreamUrl();
        return;
    }
    if (!mikai::gui::copyText(url_)) {
        flashStatus(tr("Failed to copy link"), true);
        return;
    }
    flashStatus(tr("Video link copied"));
}

void PlayerController::copyMediaLink() {
    copyStreamUrl();
}

void PlayerController::copyCurrentFrame() {
    if (closed_ || session_ == nullptr || !session_->hasVideo() || window_ == nullptr) {
        flashStatus(tr("No frame to copy"), true);
        return;
    }
    QString reason;
    const QImage frame = window_->grabVideoFrame(&reason);
    if (frame.isNull()) {
        flashStatus(reason.isEmpty() ? tr("Could not read the current frame") : reason, true);
        return;
    }
    if (!mikai::gui::copyImage(frame)) {
        flashStatus(tr("Failed to copy frame"), true);
        return;
    }
    flashStatus(tr("Frame copied (%1×%2)").arg(frame.width()).arg(frame.height()));
}

void PlayerController::openMediaFolder() {
    if (closed_) return;
    QString local = url_;
    if (!QDir::isAbsolutePath(local)) {
        const QUrl source = QUrl::fromUserInput(local);
        if (!source.isLocalFile()) {
            flashStatus(tr("This source is a stream — it has no folder"), true);
            return;
        }
        local = source.toLocalFile();
    }
    const QFileInfo media(local);
    if (!media.isFile()) {
        flashStatus(tr("The video file is no longer there"), true);
        return;
    }
    const QString folder = media.absolutePath();
    if (!QFileInfo(folder).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
        flashStatus(tr("Could not open the containing folder"), true);
        return;
    }
    flashStatus(tr("Containing folder opened"));
}

void PlayerController::openContainingFolder() {
    openMediaFolder();
}

void PlayerController::openMediaInformation() {
    openMediaInformationWindow();
}

void PlayerController::openMediaInformationWindow() {
    if (closed_ || !directMedia_ || session_ == nullptr) return;
    const QString local = session_->sourceUrl();
    if (local.isEmpty() ||
        (!QDir::isAbsolutePath(local) && !QUrl::fromUserInput(local).isLocalFile())) {
        return;
    }
    if (mediaInformationWindow_ == nullptr) {
        auto* dialog = new shell::MediaInformationDialog(session_);
        dialog->setAttribute(Qt::WA_DeleteOnClose, true);
        connect(dialog, &QDialog::finished, this, [this, dialog] {
            if (mediaInformationWindow_ == dialog) mediaInformationWindow_.clear();
        });
        attachAuxiliaryTransient(dialog);
        mediaInformationWindow_ = dialog;
    }
    mediaInformationWindow_->show();
    mediaInformationWindow_->raise();
    mediaInformationWindow_->activateWindow();
}

void PlayerController::closeMediaInformation() {
    if (mediaInformationWindow_ != nullptr) mediaInformationWindow_->close();
}

// ── Compare ──────────────────────────────────────────────────────────────

void PlayerController::openCompare() {
    openCompareWindow();
}

void PlayerController::openCompareWindow() {
    if (closed_ || session_ == nullptr || !session_->hasVideo()) {
        finishCompareLoading();
        if (!closed_) flashStatus(tr("No video to compare"), true);
        return;
    }
    if (window_ != nullptr && window_->compactPip()) {
        finishCompareLoading();
        flashStatus(tr("No video to compare"), true);
        return;
    }
    if (anime4k::findShadersDir().isEmpty()) {
        finishCompareLoading();
        flashStatus(tr("Shaders folder not found — comparison is unavailable"), true);
        return;
    }
    if (anime4k::availableModes().size() < 2) {
        finishCompareLoading();
        flashStatus(tr("Not enough variants to compare"), true);
        return;
    }
    if (compareLoadingActive_) return;

    auto* compare = qobject_cast<shell::CompareWindow*>(compareWindow_.data());
    if (compare != nullptr && compare->isVisible()) {
        if (compare->comparisonPending()) {
            compare->raise();
            compare->activateWindow();
            return;
        }
    }
    compareLoadingActive_ = true;
    compareLoadingSourceEpoch_ = session_->sourceEpoch();
    compareLoadingStartScheduled_ = false;
    const quint64 generation = ++compareLoadingGeneration_;
    emit compareLoadingChanged();
    armIdleTimer();
    scheduleCompareStart(generation, 80);
    QTimer::singleShot(250, this, [this, generation] { scheduleCompareStart(generation, 0); });
    if (window_ != nullptr) window_->requestRepaint();
}

void PlayerController::scheduleCompareStart(quint64 generation, int delayMs) {
    if (!compareLoadingActive_ || generation != compareLoadingGeneration_ ||
        compareLoadingStartScheduled_) {
        return;
    }
    compareLoadingStartScheduled_ = true;
    QTimer::singleShot(delayMs, this, [this, generation] { startCompareWindow(generation); });
}

void PlayerController::startCompareWindow(quint64 generation) {
    if (!compareLoadingActive_ || generation != compareLoadingGeneration_) return;
    if (closed_ || session_ == nullptr || !session_->hasVideo() ||
        session_->sourceEpoch() != compareLoadingSourceEpoch_) {
        finishCompareLoading();
        return;
    }
    auto* compare = qobject_cast<shell::CompareWindow*>(compareWindow_.data());
    if (compare == nullptr) {
        compare = new shell::CompareWindow(session_, anime4kChainId_, nullptr, animeJanaiBackend_);
        compare->setAttribute(Qt::WA_DeleteOnClose, true);
        connect(compare, &QDialog::finished, this, [this, compare] {
            if (compareWindow_ == compare) compareWindow_.clear();
        });
        attachAuxiliaryTransient(compare);
        compareWindow_ = compare;
    } else {
        compare->setCurrentCandidateId(anime4kChainId_);
    }
    compare->setAjiBackend(animeJanaiBackend_);
    if (!compare->isVisible()) {
        compare->show();
    } else {
        compare->captureNow();
    }
    if (!compareLoadingActive_ || generation != compareLoadingGeneration_ || closed_) return;
    if (!compare->isVisible() || session_ == nullptr || !session_->hasVideo() ||
        session_->sourceEpoch() != compareLoadingSourceEpoch_) {
        finishCompareLoading();
        return;
    }
    compare->raise();
    compare->activateWindow();
    checkCompareLoading(generation);
}

void PlayerController::checkCompareLoading(quint64 generation) {
    if (!compareLoadingActive_ || generation != compareLoadingGeneration_) return;
    auto* compare = qobject_cast<shell::CompareWindow*>(compareWindow_.data());
    if (closed_ || session_ == nullptr || !session_->hasVideo() ||
        session_->sourceEpoch() != compareLoadingSourceEpoch_ || compare == nullptr ||
        !compare->isVisible() || !compare->comparisonPending()) {
        finishCompareLoading();
        return;
    }
    QTimer::singleShot(50, this, [this, generation] { checkCompareLoading(generation); });
}

void PlayerController::finishCompareLoading() {
    if (!compareLoadingActive_) return;
    compareLoadingActive_ = false;
    compareLoadingStartScheduled_ = false;
    ++compareLoadingGeneration_;
    emit compareLoadingChanged();
    armIdleTimer();
}

// ── Clip ─────────────────────────────────────────────────────────────────

void PlayerController::openClipWindow() {
    if (closed_ || session_ == nullptr || !session_->hasVideo() ||
        !std::isfinite(session_->duration()) || session_->duration() <= 0.0) {
        flashStatus(tr("A seekable video timeline is not available"), true);
        return;
    }
    if (clipWindow_ != nullptr) {
        clipWindow_->present();
        return;
    }
    auto* clip = new ClipWindow(this, window_.get());
    clipWindow_ = clip;
    connect(clip, &ClipWindow::dismissed, this, [this, clip] {
        if (clipWindow_ == clip) clipWindow_.clear();
        clip->deleteLater();
    });
    if (!clip->present()) {
        clipWindow_.clear();
        clip->deleteLater();
        flashStatus(tr("The clip editor could not be opened."), true);
    }
}

void PlayerController::openCastDialog() {
    if (closed_ || !session_ || !session_->hasVideo() || session_->sourceUrl().isEmpty() ||
        !std::isfinite(session_->duration()) || session_->duration() <= 0.0) {
        flashStatus(tr("A video with a seekable timeline is required to share."), true);
        return;
    }
    closeMenus();
    if (!castDialog_) {
        const auto sourceEpoch = session_->sourceEpoch();
        const QPointer<PlayerController> owner(this);
        const auto resolveEmbeddedAudio = [owner, sourceEpoch]() -> std::optional<int> {
            if (!owner || owner->closed_ || !owner->session_ ||
                owner->session_->sourceEpoch() != sourceEpoch || !owner->session_->hasVideo())
                return std::nullopt;
            const auto sel = owner->session_->mediaTrackSelection();
            if (!sel.audio.has_value()) return -1;
            if (*sel.audio == 0) return -2;
            int embeddedIdx = 0;
            for (const MediaTrack& track : owner->session_->mediaTracks().tracks) {
                if (track.type != MediaTrackType::Audio) continue;
                if (track.id == *sel.audio) {
                    return track.external ? -3 : embeddedIdx;
                }
                if (!track.external) ++embeddedIdx;
            }
            return -1;
        };
        cast::Source castSource{session_->sourceUrl(), windowTitle(), session_->duration(),
                                session_->position(), session_->animeJanaiPlan(),
                                session_->sourceColorProfile().isHdr()};
        castSource.audioTrackIndex = resolveEmbeddedAudio().value_or(-1);
        auto* dialog = new cast::CastDialog(castSource, window_.get(),
            [owner, sourceEpoch]() -> std::optional<double> {
                if (!owner || owner->closed_ || !owner->session_ ||
                    owner->session_->sourceEpoch() != sourceEpoch || !owner->session_->hasVideo())
                    return std::nullopt;
                return owner->session_->position();
            }, resolveEmbeddedAudio);
        castDialog_ = dialog;
        connect(dialog, &QDialog::finished, this, [this, dialog] {
            if (castDialog_ == dialog) castDialog_.clear();
        });
        connect(dialog, &cast::CastDialog::receiverStarted, this, [this, sourceEpoch] {
            if (!closed_ && session_ && session_->sourceEpoch() == sourceEpoch)
                session_->setPaused(true);
        });
    }
    castDialog_->show();
    castDialog_->raise();
    castDialog_->activateWindow();
}

// ── tracks ───────────────────────────────────────────────────────────────

void PlayerController::setVariantsVisibility() {
    int audio = 0;
    int subtitles = 0;
    if (directMedia_) {
        if (session_ != nullptr && session_->mediaTracks().ready) {
            for (const MediaTrack& track : session_->mediaTracks().tracks) {
                if (track.type == MediaTrackType::Audio) {
                    ++audio;
                } else {
                    ++subtitles;
                }
            }
        }
    } else {
        for (const VariantInfo& variant : variants_) {
            if (variant.embed.isEmpty()) continue;
            if (variant.kind == QStringLiteral("sub")) {
                ++subtitles;
            } else {
                ++audio;
            }
        }
    }
    if (!directMedia_ && session_ != nullptr && session_->mediaTracks().ready) {
        for (const auto& track : session_->mediaTracks().tracks) {
            if (track.external && track.type == MediaTrackType::Subtitle) ++subtitles;
        }
    }
    audioTrackCount_ = audio;
    subtitleTrackCount_ = subtitles;
    publishTrackAvailability();
}

void PlayerController::watchMediaTracks() {
    setVariantsVisibility();
    if (directMedia_) refreshTrackMenus();
}

void PlayerController::setVariants(const QVector<QVariantMap>& variants,
                                   const QString& currentEmbed) {
    if (directMedia_ && !variants.isEmpty()) return;
    QVector<VariantInfo> parsed;
    parsed.reserve(variants.size());
    for (const QVariantMap& map : variants) parsed.append(variantFromMap(map));
    variants_ = parsed;
    currentEmbed_ = currentEmbed;
    setVariantsVisibility();
    rebuildAudioMenu();
    rebuildSubtitlesMenu();
    rebuildPictureMenu();
    emit variantsChanged();
}

void PlayerController::setTrackQuality(const QString& embed, int quality) {
    if (closed_ || embed.isEmpty() || quality <= 0) return;
    bool changed = false;
    for (VariantInfo& variant : variants_) {
        if (variant.embed == embed && variant.quality != quality) {
            variant.quality = quality;
            changed = true;
        }
    }
    if (!changed) return;
    rebuildAudioMenu();
    rebuildSubtitlesMenu();
}

void PlayerController::probeUnknownTracks() {
    if (directMedia_ || host_ == nullptr) return;
    for (const VariantInfo& variant : variants_) {
        if (variant.embed.isEmpty() || variant.embed == currentEmbed_) continue;
        if (variant.quality <= 0) host_->requestTrackProbe(variant.embed);
    }
}

void PlayerController::openAudioMenu() {
    if (closed_) return;
    emit menuOpenRequested(QStringLiteral("audio"));
    noteUserActivity();
    if (audioTrackCount_ <= 0) flashStatus(tr("No other audio tracks available"));
    probeUnknownTracks();
}

void PlayerController::openSubtitlesMenu() {
    if (closed_) return;
    emit menuOpenRequested(QStringLiteral("subtitles"));
    noteUserActivity();
    probeUnknownTracks();
}

void PlayerController::requestExternalTrack(bool subtitle) {
    if (closed_ || session_ == nullptr) return;
    if (!subtitle && !localMedia()) {
        flashStatus(tr("External audio needs a local video"), true);
        return;
    }
    const QString supported = subtitle
        ? tr("Subtitles (%1)").arg(sidecarPatterns(kSubtitleSuffixes))
        : tr("Audio (%1)").arg(sidecarPatterns(kAudioSuffixes));
    const QString filter = supported + QStringLiteral(";;") + tr("All files (*)");
    const uint64_t sourceEpoch = session_->sourceEpoch();
    const QString path = QFileDialog::getOpenFileName(
        nullptr, subtitle ? tr("Select subtitles from disk…") : tr("Select audio from disk…"),
        QString(), filter);
    if (path.isEmpty()) return;
    if (closed_ || session_ == nullptr || session_->sourceEpoch() != sourceEpoch ||
        !session_->hasVideo()) {
        return;
    }
    const auto report = [this, subtitle](const QString& error) {
        if (!closed_) flashStatus(error.isEmpty()
            ? (subtitle ? tr("Subtitle attached") : tr("Audio track attached")) : error,
            !error.isEmpty());
    };
    QString reason;
    if (!session_->addExternalTrack(path, subtitle, &reason, report))
        report(reason.isEmpty() ? tr("The track could not be loaded.") : reason);
}

void PlayerController::adjustSubtitleDelay(double delta) {
    if (!std::isfinite(delta)) return;
    const double next = std::clamp(subtitleDelay_ + delta, -30.0, 30.0);
    if (qFuzzyCompare(next + 1.0, subtitleDelay_ + 1.0)) return;
    subtitleDelay_ = next;
    if (session_ != nullptr) session_->setSubtitleDelay(subtitleDelay_);
    emit subtitleDelayChanged();
    rebuildSubtitlesMenu();
    flashStatus(tr("Subtitle delay %1 s").arg(subtitleDelay_, 0, 'f', 1));
}

void PlayerController::resetSubtitleDelay() {
    if (qFuzzyIsNull(subtitleDelay_)) return;
    subtitleDelay_ = 0.0;
    if (session_ != nullptr) session_->setSubtitleDelay(0.0);
    emit subtitleDelayChanged();
    rebuildSubtitlesMenu();
    flashStatus(tr("Subtitle delay 0.0 s"));
}

// ── skip segments ────────────────────────────────────────────────────────

void PlayerController::setSkipSegments(const QVector<QVariantMap>& segments) {
    if (closed_) return;
    QVariantList marks;
    marks.reserve(segments.size());
    for (const QVariantMap& map : segments) {
        const double start = map.value(QStringLiteral("start")).toDouble();
        const double end = map.value(QStringLiteral("end")).toDouble();
        if (!std::isfinite(start) || !std::isfinite(end) || end <= start) continue;
        QVariantMap mark;
        mark.insert(QStringLiteral("start"), start);
        mark.insert(QStringLiteral("end"), end);
        mark.insert(QStringLiteral("label"), map.value(QStringLiteral("label")).toString());
        mark.insert(QStringLiteral("type"), map.value(QStringLiteral("type")).toString());
        marks.append(mark);
    }
    timelineMarks_ = marks;
    rebuildTimelineMarks();
    rebuildSkipOffers();
    emit skipSegmentsChanged();
}

void PlayerController::activateSkipOffer(int row) {
    if (closed_ || skipOffers_ == nullptr) return;
    const PlayerMenuModel::Row entry = skipOffers_->row(row);
    if (!entry.enabled || entry.heading) return;
    bool ok = false;
    const int index = entry.value.toInt(&ok);
    if (!ok || index < 0 || index >= timelineMarks_.size()) return;
    const QVariantMap mark = timelineMarks_.at(index).toMap();
    const double end = mark.value(QStringLiteral("end")).toDouble();
    if (!std::isfinite(end) || end <= 0.0) return;
    const double limit = duration_ > 0.0 ? duration_ : session_ != nullptr ? session_->duration() : 0.0;
    const double target = limit > 0.0 ? std::min(end, limit) : end;
    seekToInternal(target, /*exact=*/false);
    noteUserActivity();
}

// ── series ───────────────────────────────────────────────────────────────

void PlayerController::toggleSeries() {
    setSeriesExpanded(!seriesExpanded_);
}

void PlayerController::setSeriesExpanded(bool expanded) {
    const bool next = expanded && !directMedia_ && !playlist_.isEmpty();
    if (seriesExpanded_ == next) return;
    if (next) {
        emit menusCloseRequested();
        noteUserActivity();
    }
    seriesExpanded_ = next;
    emit seriesExpandedChanged();
    rebuildSeriesMenu();
    armIdleTimer();
}

// ── subtitle search ──────────────────────────────────────────────────────

QString PlayerController::subtitleSearchSeed() const {
    QString seed = caption_;
    const int tail = seed.lastIndexOf(QStringLiteral(" · "));
    if (tail > 0 && seed.endsWith(QLatin1Char('p'), Qt::CaseInsensitive)) seed.truncate(tail);
    seed = seed.trimmed();
    if (!seed.isEmpty()) return seed;
    const QString local = isLocalPath(url_) ? (QDir::isAbsolutePath(url_)
                                                   ? url_
                                                   : QUrl::fromUserInput(url_).toLocalFile())
                                            : QString();
    return QFileInfo(local).completeBaseName();
}

void PlayerController::openSubtitlesSearchDialog() {
    openSubtitleSearch();
}

void PlayerController::openEnhancementSettings() {
    if (closed_) return;
    emit processingSettingsRequested(shell::ProcessingSettingsIntent::Providers);
}

void PlayerController::openSubtitleSearch() {
    if (closed_) return;
    subtitleSearchVisible_ = true;
    subtitleSearchQuery_ = subtitleSearchSeed();
    const QString system = QLocale::system().name().left(2).toLower();
    subtitleSearchLanguage_ =
        subtitleSearchLanguages().contains(system) ? system : QStringLiteral("en");
    resetSubtitleSearch();
    suspendIdleTimer();
}

void PlayerController::setSubtitleSearchQuery(const QString& query) {
    if (subtitleSearchQuery_ == query) return;
    subtitleSearchQuery_ = query;
    resetSubtitleSearch(tr("Search again with the new title or language."));
}

QStringList PlayerController::subtitleSearchLanguages() const {
    const QString system = QLocale::system().name().left(2).toLower();
    QStringList codes = {QStringLiteral("uk"), QStringLiteral("en"), QStringLiteral("ja"),
                         QStringLiteral("fr"), QStringLiteral("de"), QStringLiteral("es"),
                         QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("pl"),
                         QStringLiteral("ko"), QStringLiteral("zh"), QStringLiteral("ru")};
    if (system.size() == 2) {
        codes.removeAll(system);
        codes.prepend(system);
    }
    return codes;
}

void PlayerController::setSubtitleSearchLanguage(const QString& code) {
    const QString normalized = code.trimmed().toLower();
    if (!normalized.isEmpty() && !subtitleSearchLanguages().contains(normalized)) return;
    if (subtitleSearchLanguage_ == normalized) return;
    subtitleSearchLanguage_ = normalized;
    resetSubtitleSearch(tr("Search again with the new title or language."));
}

PlayerController::SubtitleService PlayerController::defaultSubtitleService() {
    return {
        QThreadPool::globalInstance(),
        mikai::gui::loadOpenSubtitlesApiKey,
        [](const QString& apiKey, const QString& query, const QString& language) {
            return shell::searchOpenSubtitles(apiKey, query, language);
        },
        [](const QString& apiKey, int fileId, QString* error) {
            return shell::downloadOpenSubtitles(apiKey, fileId, error);
        },
    };
}

void PlayerController::searchSubtitles() {
    if (closed_ || !subtitleSearchVisible_ || subtitleSearchBusy_ || subtitleDownloadBusy_) return;
    const QString query = subtitleSearchQuery_.trimmed();
    if (query.isEmpty()) {
        subtitleSearchStatus_ = tr("Enter a title or release name.");
        publishSubtitleSearch();
        return;
    }
    const QString apiKey = subtitleService_.loadApiKey();
    if (apiKey.isEmpty()) {
        subtitleSearchStatus_ = tr("Add your OpenSubtitles API key in Settings › Access.");
        publishSubtitleSearch();
        return;
    }
    const quint64 token = ++workerSlot_->subtitleToken;
    const uint64_t sourceEpoch = session_->sourceEpoch();
    const QString language = subtitleSearchLanguage_;
    subtitleHits_.clear();
    subtitleSearchBusy_ = true;
    subtitleSearchStatus_ = tr("Searching…");
    publishSubtitleSearch();

    runSubtitleRequest(
        *subtitleService_.pool, workerSlot_, token,
        [search = subtitleService_.search, apiKey, query, language] {
            return search(apiKey, query, language);
        },
        [token, sourceEpoch](PlayerController& controller, shell::OpenSubtitlesSearch reply) {
            controller.applySubtitleSearchReply(token, sourceEpoch, std::move(reply));
        });
}

void PlayerController::applySubtitleSearchReply(quint64 token, uint64_t sourceEpoch,
                                                shell::OpenSubtitlesSearch reply) {
    if (!isCurrentSubtitleRequest(token, sourceEpoch)) return;
    subtitleSearchBusy_ = false;
    if (!reply.error.isEmpty()) {
        subtitleSearchStatus_ = std::move(reply.error);
    } else {
        subtitleHits_ = std::move(reply.hits);
        subtitleSearchStatus_ = subtitleHits_.isEmpty()
            ? tr("Nothing found for that title.")
            : tr("%n subtitle(s) found", nullptr, int(subtitleHits_.size()));
    }
    publishSubtitleSearch();
}

void PlayerController::downloadSubtitle(int row) {
    if (closed_ || !subtitleSearchVisible_ || subtitleSearchBusy_ || subtitleDownloadBusy_ ||
        row < 0 || row >= subtitleHits_.size()) return;
    const QString apiKey = subtitleService_.loadApiKey();
    if (apiKey.isEmpty()) {
        subtitleSearchStatus_ = tr("Add your OpenSubtitles API key in Settings › Access.");
        publishSubtitleSearch();
        return;
    }
    const int fileId = subtitleHits_.at(row).fileId;
    const quint64 token = ++workerSlot_->subtitleToken;
    const uint64_t sourceEpoch = session_->sourceEpoch();
    subtitleDownloadBusy_ = true;
    subtitleSearchStatus_ = tr("Downloading…");
    publishSubtitleSearch();

    runSubtitleRequest(
        *subtitleService_.pool, workerSlot_, token,
        [download = subtitleService_.download, apiKey, fileId] {
            QString error;
            QByteArray bytes = download(apiKey, fileId, &error);
            return std::pair(std::move(bytes), std::move(error));
        },
        [token, sourceEpoch](PlayerController& controller,
                             const std::pair<QByteArray, QString>& reply) {
            controller.applySubtitleDownloadReply(token, sourceEpoch, reply.first, reply.second);
        });
}

void PlayerController::applySubtitleDownloadReply(quint64 token, uint64_t sourceEpoch,
                                                  const QByteArray& bytes, const QString& error) {
    if (!isCurrentSubtitleRequest(token, sourceEpoch)) return;
    const auto report = [this, token, sourceEpoch](const QString& reason) {
        if (!isCurrentSubtitleRequest(token, sourceEpoch)) return;
        subtitleDownloadBusy_ = false;
        subtitleSearchStatus_ = reason.isEmpty() ? tr("Attached.") : reason;
        publishSubtitleSearch();
        if (reason.isEmpty()) flashStatus(tr("Subtitle attached"));
    };
    if (!error.isEmpty()) {
        report(error);
        return;
    }
    if (!subtitleStore_) subtitleStore_ = std::make_unique<DownloadedSubtitleStore>();
    if (!subtitleStore_->isValid()) {
        report(tr("No temporary folder for the subtitle."));
        return;
    }
    const QString path = subtitleStore_->save(bytes);
    if (path.isEmpty()) {
        report(tr("The subtitle could not be written."));
        return;
    }
    QString reason;
    if (!session_->addExternalTrack(path, true, &reason, report))
        report(reason.isEmpty() ? tr("The subtitle could not be loaded.") : reason);
}

bool PlayerController::isCurrentSubtitleRequest(quint64 token, uint64_t sourceEpoch) const {
    return !closed_ && subtitleSearchVisible_ &&
           token == workerSlot_->subtitleToken.load(std::memory_order_relaxed) &&
           session_->sourceEpoch() == sourceEpoch;
}

void PlayerController::closeSubtitleSearch() {
    if (!subtitleSearchVisible_) return;
    subtitleSearchVisible_ = false;
    resetSubtitleSearch();
    if (!closed_) armIdleTimer();
}

void PlayerController::resetSubtitleSearch(const QString& status) {
    ++workerSlot_->subtitleToken;
    subtitleSearchBusy_ = false;
    subtitleDownloadBusy_ = false;
    subtitleSearchStatus_ = status;
    subtitleHits_.clear();
    publishSubtitleSearch();
}

void PlayerController::publishSubtitleSearch() {
    if (subtitleResults_ != nullptr) {
        QVector<PlayerMenuModel::Row> rows;
        rows.reserve(subtitleHits_.size());
        for (int i = 0; i < subtitleHits_.size(); ++i) {
            const shell::OpenSubtitlesHit& hit = subtitleHits_.at(i);
            PlayerMenuModel::Row row;
            row.id = QStringLiteral("hit/%1").arg(hit.fileId);
            row.label = tr("%1 · %2 · %3 downloads")
                            .arg(hit.releaseName, hit.language)
                            .arg(hit.downloads);
            row.tooltip = row.label;
            row.action = PlayerMenuModel::Action::DownloadSubtitle;
            row.value = QString::number(i);
            row.enabled = !subtitleDownloadBusy_;
            rows.append(row);
        }
        subtitleResults_->setRows(rows);
    }
    emit subtitleSearchChanged();
}

}  // namespace quick
}  // namespace mplayer
