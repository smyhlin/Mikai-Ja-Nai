#include "ClipExport.hpp"
#include "ExportSource.hpp"

#include "MpvApi.hpp"
#include "MpvHandle.hpp"
#include "MediaTracks.hpp"
#include "ClipSizeEstimate.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QRunnable>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>


namespace mplayer::shell {
namespace {

QString errorText(const char* where, int code, mplayer::MpvApi& api) {
    const char* detail = api.functions().errorString(code);
    return QStringLiteral("%1: %2").arg(QString::fromLatin1(where),
        detail ? QString::fromUtf8(detail) : QString::number(code));
}

bool outputSize(const ClipExportRequest& request, QSize& size, QString& error) {
    if (request.maximumHeight != 0 && request.maximumHeight != 480 &&
        request.maximumHeight != 720 && request.maximumHeight != 1080 &&
        request.maximumHeight != 1440 && request.maximumHeight != 2160) {
        error = QObject::tr("The selected output quality is not supported.");
        return false;
    }
    if (request.maximumHeight == 0) {
        if (request.sourceSize.width() < 2 || request.sourceSize.height() < 2) {
            error = QObject::tr("The source video dimensions are unavailable.");
            return false;
        }
        size = QSize(request.sourceSize.width() & ~1, request.sourceSize.height() & ~1);
        return true;
    }
    if (request.sourceSize.width() < 2 || request.sourceSize.height() < 2) {
        error = QObject::tr("The source video dimensions are unavailable.");
        return false;
    }
    const std::optional<QSize> output = clipOutputSize(request.sourceSize, request.maximumHeight);
    if (!output) {
        error = QObject::tr("The source video is too small to encode as MP4.");
        return false;
    }
    size = *output;
    return true;
}

QString sanitizedError(QString message, const ClipExportRequest& request) {
    if (!request.source.isEmpty()) message.replace(request.source, QObject::tr("the media source"));
    if (!request.externalAudioPath.isEmpty())
        message.replace(request.externalAudioPath, QObject::tr("[redacted]"));
    for (const auto& [key, value] : request.sourceOptions) {
        Q_UNUSED(key);
        if (!value.empty()) message.replace(QString::fromStdString(value), QObject::tr("[redacted]"));
    }
    return message;
}

struct PublishTarget {
    std::atomic<ClipExport*> target{nullptr};
};

void publish(const std::shared_ptr<PublishTarget>& slot, double progress, bool final,
             bool succeeded, const QString& path, const QString& error) {
    QCoreApplication* dispatcher = QCoreApplication::instance();
    if (dispatcher == nullptr) return;
    QMetaObject::invokeMethod(dispatcher, [slot, progress, final, succeeded, path, error] {
        if (slot == nullptr) return;
        ClipExport* target = slot->target.load(std::memory_order_acquire);
        if (target == nullptr) return;
        if (final) emit target->finished(succeeded, path, error);
        else emit target->progressChanged(progress);
    }, Qt::QueuedConnection);
}

bool readU32(QFile& file, qint64 offset, quint32& value) {
    if (!file.seek(offset)) return false;
    char bytes[4];
    if (file.read(bytes, 4) != 4) return false;
    value = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes));
    return true;
}

struct Mp4Inspection {
    bool video = false;
    bool audio = false;
    bool mediaData = false;
    bool movieHasPositiveDuration = false;
    bool videoHasPositiveDuration = false;
};

bool readBoxDurationPositive(QFile& file, qint64 payload, qint64 boxEnd) {
    if (boxEnd - payload < 20) return false;
    quint8 version = 0;
    if (!file.seek(payload) || file.read(reinterpret_cast<char*>(&version), 1) != 1) return false;
    if (version == 0 && boxEnd - payload >= 20) {
        quint32 duration = 0;
        return readU32(file, payload + 16, duration) && duration > 0;
    }
    if (version == 1 && boxEnd - payload >= 32) {
        char bytes[8];
        if (file.seek(payload + 24) && file.read(bytes, 8) == 8) {
            return qFromBigEndian<quint64>(reinterpret_cast<const uchar*>(bytes)) > 0;
        }
    }
    return false;
}

bool inspectMp4Boxes(QFile& file, qint64 begin, qint64 end, int depth,
                     const std::string& codec, Mp4Inspection& out,
                     bool* trakHasVideo = nullptr, bool* trakHasPositiveMdhd = nullptr) {
    if (depth > 8) return false;
    qint64 offset = begin;
    while (offset + 8 <= end) {
        quint32 size32 = 0;
        if (!readU32(file, offset, size32)) return false;
        if (!file.seek(offset + 4)) return false;
        char typeBytes[4];
        if (file.read(typeBytes, 4) != 4) return false;
        const QByteArray type(typeBytes, 4);
        qint64 header = 8;
        quint64 boxSize = size32;
        if (size32 == 1) {
            char bytes[8];
            if (!file.seek(offset + 8) || file.read(bytes, 8) != 8) return false;
            boxSize = qFromBigEndian<quint64>(reinterpret_cast<const uchar*>(bytes));
            header = 16;
        } else if (size32 == 0) {
            boxSize = quint64(end - offset);
        }
        if (boxSize < quint64(header) || boxSize > quint64(end - offset)) return false;
        const qint64 boxEnd = offset + qint64(boxSize);
        const qint64 payload = offset + header;
        if (type == "mdat") {
            out.mediaData = true;
        } else if (type == "mvhd") {
            if (readBoxDurationPositive(file, payload, boxEnd)) out.movieHasPositiveDuration = true;
        } else if (type == "mdhd") {
            if (trakHasPositiveMdhd != nullptr && readBoxDurationPositive(file, payload, boxEnd)) {
                *trakHasPositiveMdhd = true;
            }
        } else if (type == "stsd") {
            if (boxEnd - payload < 8) return false;
            quint32 entries = 0;
            if (!readU32(file, payload + 4, entries)) return false;
            qint64 entry = payload + 8;
            if (quint64(entries) > quint64(boxEnd - entry) / 8) return false;
            for (quint32 i = 0; i < entries; ++i) {
                if (boxEnd - entry < 8) return false;
                quint32 entrySize = 0;
                if (!readU32(file, entry, entrySize) || entrySize < 8 ||
                    quint64(entrySize) > quint64(boxEnd - entry)) return false;
                if (!file.seek(entry + 4)) return false;
                char entryTypeBytes[4];
                if (file.read(entryTypeBytes, 4) != 4) return false;
                const QByteArray entryType(entryTypeBytes, 4);
                if ((entryType == "avc1" && codec == "libx264") ||
                    (entryType == "mp4v" && codec == "mpeg4")) {
                    out.video = true;
                    if (trakHasVideo != nullptr) *trakHasVideo = true;
                }
                if (entryType == "mp4a") out.audio = true;
                entry += entrySize;
            }
        } else if (type == "trak") {
            bool thisTrakVideo = false;
            bool thisTrakPositiveMdhd = false;
            if (!inspectMp4Boxes(file, payload, boxEnd, depth + 1, codec, out,
                                 &thisTrakVideo, &thisTrakPositiveMdhd)) return false;
            if (thisTrakVideo && thisTrakPositiveMdhd) out.videoHasPositiveDuration = true;
        } else if (type == "moov" || type == "mdia" ||
                   type == "minf" || type == "stbl" || type == "edts" ||
                   type == "dinf" || type == "udta") {
            if (!inspectMp4Boxes(file, payload, boxEnd, depth + 1, codec, out,
                                 trakHasVideo, trakHasPositiveMdhd)) return false;
        }
        offset = boxEnd;
    }
    return offset == end;
}

bool mp4ContainsStreams(const QString& path, const std::string& codec, bool requireAudio,
                        bool* zeroDurationOut = nullptr) {
    if (zeroDurationOut != nullptr) *zeroDurationOut = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 16) return false;
    quint32 ftypSize = 0;
    if (!readU32(file, 0, ftypSize) || ftypSize < 8 ||
        !file.seek(4) || file.read(4) != QByteArrayLiteral("ftyp")) return false;
    Mp4Inspection info;
    if (!inspectMp4Boxes(file, 0, file.size(), 0, codec, info)) return false;
    if (info.video && info.mediaData && (!info.movieHasPositiveDuration || !info.videoHasPositiveDuration)) {
        if (zeroDurationOut != nullptr) *zeroDurationOut = true;
        return false;
    }
    return info.video && info.mediaData && info.movieHasPositiveDuration &&
           info.videoHasPositiveDuration && (!requireAudio || info.audio);
}

void publishCodec(const std::shared_ptr<PublishTarget>& slot, const QString& codec) {
    QCoreApplication* dispatcher = QCoreApplication::instance();
    if (dispatcher == nullptr) return;
    QMetaObject::invokeMethod(dispatcher, [slot, codec] {
        if (slot == nullptr) return;
        if (ClipExport* target = slot->target.load(std::memory_order_acquire)) {
            emit target->encodingStarted(codec);
        }
    }, Qt::QueuedConnection);
}

void probeSourceGeometryAndHdr(const QString& source, int& rotation, bool& isHdr) {
    rotation = 0;
    isHdr = false;
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffprobe.isEmpty() || source.isEmpty()) return;
    QProcess proc;
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(ffprobe, {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-select_streams"), QStringLiteral("v:0"),
        QStringLiteral("-show_entries"), QStringLiteral("stream=color_transfer:stream_side_data=rotation"),
        QStringLiteral("-of"), QStringLiteral("json"), source});
    if (!proc.waitForFinished(5000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return;
    const QJsonArray streams = QJsonDocument::fromJson(proc.readAllStandardOutput())
        .object().value(QStringLiteral("streams")).toArray();
    if (streams.isEmpty()) return;
    const QJsonObject video = streams.first().toObject();
    const QString transfer = video.value(QStringLiteral("color_transfer")).toString();
    isHdr = (transfer == QLatin1String("smpte2084") || transfer == QLatin1String("arib-std-b67"));
    for (const QJsonValue& entry : video.value(QStringLiteral("side_data_list")).toArray()) {
        const QJsonObject obj = entry.toObject();
        if (obj.contains(QStringLiteral("rotation"))) {
            rotation = obj.value(QStringLiteral("rotation")).toInt();
            break;
        }
    }
}

std::optional<qint64> probeExternalAudioAid(const QString& source,
                                            const QString& externalAudioPath,
                                            int externalAudioFfIndex) {
    if (externalAudioPath.isEmpty() || externalAudioFfIndex < 0) return std::nullopt;
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffprobe.isEmpty()) return std::nullopt;
    const auto probeAudioStreams = [&ffprobe](const QString& file) -> std::optional<QVector<int>> {
        QProcess proc;
        proc.setStandardInputFile(QProcess::nullDevice());
        proc.setStandardErrorFile(QProcess::nullDevice());
        proc.start(ffprobe, {
            QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-select_streams"), QStringLiteral("a"),
            QStringLiteral("-show_entries"), QStringLiteral("stream=index"),
            QStringLiteral("-of"), QStringLiteral("json"), file});
        if (!proc.waitForFinished(5000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
            return std::nullopt;
        QVector<int> indices;
        const QJsonArray streams = QJsonDocument::fromJson(proc.readAllStandardOutput())
            .object().value(QStringLiteral("streams")).toArray();
        for (const QJsonValue& entry : streams) {
            const auto obj = entry.toObject();
            if (obj.contains(QStringLiteral("index")))
                indices.append(obj.value(QStringLiteral("index")).toInt(-1));
        }
        return indices;
    };
    const auto mainStreams = probeAudioStreams(source);
    const auto sidecarStreams = probeAudioStreams(externalAudioPath);
    if (!mainStreams.has_value() || !sidecarStreams.has_value()) return std::nullopt;
    const int ordinal = sidecarStreams->indexOf(externalAudioFfIndex);
    if (ordinal < 0) return std::nullopt;
    return static_cast<qint64>(mainStreams->size() + ordinal + 1);
}

bool hasSelectedAudioTrack(mpv_handle* handle, mplayer::MpvApi& api,
                          qint64 requestedTrack, const QString& expectedExternalPath,
                          int expectedExternalFfIndex = -1) {
    mpv_node node{};
    if (api.functions().getProperty(handle, "track-list", MPV_FORMAT_NODE, &node) < 0) return false;
    // Copy into owned storage first, then read the validated parse: the raw
    // tree is mpv-owned and reclaimed on the next wait_event.
    mplayer::NodeValue value;
    mplayer::copyNode(&node, value);
    api.functions().freeNodeContents(&node);
    const std::optional<QVector<mplayer::MediaTrack>> tracks =
        mplayer::parseMediaTracks(value, nullptr);
    if (!tracks.has_value()) return false;
    for (const mplayer::MediaTrack& track : *tracks) {
        if (track.type != mplayer::MediaTrackType::Audio) continue;
        if (!track.selectionKnown || !track.selected) continue;
        if (requestedTrack != 0 && track.id != requestedTrack) continue;
        if (expectedExternalPath.isEmpty()) return true;
        if (!track.externalKnown || !track.external) continue;
        const QString selectedPath = QFileInfo(track.externalFilename).canonicalFilePath();
        const QString requestedPath = QFileInfo(expectedExternalPath).canonicalFilePath();
        if (selectedPath.isEmpty() || selectedPath != requestedPath) continue;
        if (expectedExternalFfIndex >= 0 && track.ffIndex != expectedExternalFfIndex) continue;
        return true;
    }
    return false;
}

bool selectExternalAudioTrackByFfIndex(mpv_handle* handle, mplayer::MpvApi& api,
                                       const QString& expectedExternalPath,
                                       int expectedFfIndex, qint64& selectedId) {
    mpv_node node{};
    if (api.functions().getProperty(handle, "track-list", MPV_FORMAT_NODE, &node) < 0) return false;
    mplayer::NodeValue value;
    mplayer::copyNode(&node, value);
    api.functions().freeNodeContents(&node);
    const std::optional<QVector<mplayer::MediaTrack>> tracks =
        mplayer::parseMediaTracks(value, nullptr);
    if (!tracks.has_value()) return false;
    const QString requestedPath = QFileInfo(expectedExternalPath).canonicalFilePath();
    for (const mplayer::MediaTrack& track : *tracks) {
        if (track.type != mplayer::MediaTrackType::Audio || !track.externalKnown || !track.external)
            continue;
        if (QFileInfo(track.externalFilename).canonicalFilePath() != requestedPath) continue;
        if (track.ffIndex != expectedFfIndex) continue;
        selectedId = track.id;
        return api.functions().setProperty(handle, "aid", MPV_FORMAT_INT64, &selectedId) >= 0;
    }
    return false;
}

}  // namespace

struct ClipExport::State {
    std::atomic_bool cancelled{false};
    std::atomic_bool running{false};
    std::shared_ptr<PublishTarget> target = std::make_shared<PublishTarget>();
};

ClipExport::ClipExport(QObject* parent) : QObject(parent), state_(std::make_shared<State>()) {
    state_->target->target.store(this, std::memory_order_release);
}

ClipExport::~ClipExport() {
    state_->target->target.store(nullptr, std::memory_order_release);
    cancel();
}

void ClipExport::cancel() {
    state_->cancelled.store(true, std::memory_order_relaxed);
}

void ClipExport::start(const ClipExportRequest& request) {
    if (state_->running.exchange(true, std::memory_order_acq_rel)) {
        emit finished(false, request.outputPath, tr("An export is already in progress."));
        return;
    }
    state_->cancelled.store(false, std::memory_order_relaxed);
    const auto state = state_;
    const auto slot = state_->target;
    QThreadPool::globalInstance()->start(QRunnable::create([state, slot, request] {
        QString failure;
        QString outputPath = request.outputPath;
        QString tempPath;
        bool succeeded = false;
        auto done = [&] {
            state->running.store(false, std::memory_order_release);
            if (succeeded) publish(slot, 1.0, false, false, outputPath, {});
            publish(slot, 0.0, true, succeeded, outputPath, sanitizedError(failure, request));
        };
        const double length = request.endSeconds - request.startSeconds;
        if (request.source.trimmed().isEmpty() || request.outputPath.trimmed().isEmpty() ||
            !std::isfinite(request.startSeconds) || !std::isfinite(request.endSeconds) ||
            request.startSeconds < 0.0 || request.endSeconds <= request.startSeconds ||
            request.endSeconds > request.startSeconds + kMaximumClipDuration) {
            failure = QObject::tr("The selected clip range is invalid (clips may be up to 60 seconds).");
            done();
            return;
        }
        if (state->cancelled.load(std::memory_order_relaxed)) {
            failure = QObject::tr("Export cancelled."); done(); return;
        }
        const QFileInfo destination(request.outputPath);
        const bool destinationEntryExists = destination.exists() || destination.isSymLink();
        if (destinationEntryExists && destination.isSymLink()) {
            failure = QObject::tr("The destination is a symbolic link and cannot be replaced.");
            done(); return;
        }
        if (destinationEntryExists && !request.replaceExisting) {
            failure = QObject::tr("The destination already exists."); done(); return;
        }
        if (destinationEntryExists && !destination.isFile()) {
            failure = QObject::tr("Only an existing regular file may be replaced.");
            done(); return;
        }
        if (!destination.dir().exists()) {
            failure = QObject::tr("The destination folder does not exist."); done(); return;
        }
        if (exportDestinationIsSource(request.source, request.outputPath)) {
            failure = QObject::tr("Choose an output file other than the source video.");
            done(); return;
        }
        int probedRotation = 0;
        bool sourceIsHdr = false;
        probeSourceGeometryAndHdr(request.source, probedRotation, sourceIsHdr);
        const int sourceRotation = request.sourceRotation.value_or(probedRotation);
        ClipExportRequest sizedRequest = request;
        const bool quarterTurn = (std::abs(sourceRotation) % 180) == 90;
        if (quarterTurn && request.sourceSize.isValid()) {
            sizedRequest.sourceSize = QSize(request.sourceSize.height(), request.sourceSize.width());
        }
        QSize size;
        if (!outputSize(sizedRequest, size, failure)) { done(); return; }
        // mpv applies display rotation after vf, so scale in coded frame orientation.
        const QSize codedSize = quarterTurn ? QSize(size.height(), size.width()) : size;
        const std::optional<qint64> upfrontExternalAid =
            probeExternalAudioAid(request.source, request.externalAudioPath, request.externalAudioStreamIndex);

        QTemporaryFile temporary(destination.dir().filePath(QStringLiteral(".clip-export-XXXXXX.mp4")));
        if (!temporary.open()) {
            failure = QObject::tr("Could not create a temporary MP4 beside the destination: %1").arg(temporary.errorString());
            if (!temporary.remove() && QFileInfo::exists(temporary.fileName()))
                qWarning() << "Could not remove clip export temporary file after"
                           << failure << ":" << temporary.errorString();
            done(); return;
        }
        tempPath = temporary.fileName();
        temporary.close();
        try {
            ClipEncodingProfile profile{};
            if (!probeClipEncodingProfile(profile, failure)) {
                throw std::runtime_error(failure.toStdString());
            }
            const std::string codec(profile.codec);

            const bool audioOff = request.externalAudioPath.isEmpty() &&
                                  request.audioTrackId && *request.audioTrackId == 0;
            std::vector<std::pair<std::string, std::string>> options = request.sourceOptions;
            options.emplace_back("config", "no");
            options.emplace_back("terminal", "no");
            options.emplace_back("input-default-bindings", "no");
            options.emplace_back("hr-seek", "yes");
            options.emplace_back("o", tempPath.toStdString());
            options.emplace_back("of", "mp4");
            options.emplace_back("ovc", codec);
            // libavcodec global_quality uses FF_QP2LAMBDA units: quantizer 4 × 118.
            std::string videoOpts = profile.videoOptions;
            if (!videoOpts.empty()) videoOpts += ",";
            videoOpts += "color_primaries=bt709,color_trc=bt709,colorspace=bt709";
            options.emplace_back("ovcopts", videoOpts);
            options.emplace_back("oac", audioOff ? "no" : "aac");
            options.emplace_back("ofopts", "movflags=+faststart+write_colr");
            std::string vfChain = "scale=" + std::to_string(codedSize.width()) + ":" +
                std::to_string(codedSize.height()) +
                ",format=fmt=yuv420p:colormatrix=bt.709:primaries=bt.709:gamma=bt.1886:colorlevels=limited";
            if (sourceIsHdr) {
                vfChain = "lavfi=[zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,"
                          "tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv]," + vfChain;
            }
            options.emplace_back("vf", vfChain);
            if (audioOff) options.emplace_back("audio", "no");
            if (!request.externalAudioPath.isEmpty()) {
                if (upfrontExternalAid.has_value())
                    options.emplace_back("aid", std::to_string(*upfrontExternalAid));
                else
                    options.emplace_back("aid", "auto");
            } else if (request.audioTrackId && *request.audioTrackId > 0) {
                options.emplace_back("aid", std::to_string(*request.audioTrackId));
            }
            auto handle = std::make_unique<mplayer::MpvHandle>(options);
            mplayer::MpvApi& api = mplayer::MpvApi::instance();
            const int logResult = api.functions().requestLogMessages(handle->raw(), "error");
            if (logResult < 0)
                throw std::runtime_error(errorText("mpv_request_log_messages", logResult, api).toStdString());
            if (!request.externalAudioPath.isEmpty()) {
                // The path list goes through the OutgoingNode arena: mpv
                // copies what it needs during setProperty, and the arena owns
                // the string for the duration of the call. No hand-built
                // mpv_node, no const_cast.
                mplayer::NodeValue audioFiles;
                audioFiles.format = MPV_FORMAT_NODE_ARRAY;
                mplayer::NodeValue path;
                path.format = MPV_FORMAT_STRING;
                path.text = request.externalAudioPath.toStdString();
                audioFiles.list.push_back(std::move(path));
                mplayer::MpvHandle::OutgoingNode arena;
                const int audioFilesResult = api.functions().setProperty(
                    handle->raw(), "audio-files", MPV_FORMAT_NODE, arena.buildRoot(audioFiles));
                if (audioFilesResult < 0)
                    throw std::runtime_error(errorText(
                        "mpv_set_property audio-files", audioFilesResult, api).toStdString());
            }
            const QString startValue = QString::fromStdString(mpvNumber(request.startSeconds));
            const QString lengthValue = QString::fromStdString(mpvNumber(length));
            const std::string source = request.source.toStdString();
            std::string clipOptions = ("start=" + startValue + ",length=" + lengthValue).toStdString();
            if (!request.externalAudioPath.isEmpty() && upfrontExternalAid.has_value())
                clipOptions += ",aid=" + std::to_string(*upfrontExternalAid);
            else if (request.externalAudioPath.isEmpty() && request.audioTrackId &&
                *request.audioTrackId > 0)
                clipOptions += ",aid=" + std::to_string(*request.audioTrackId);
            publishCodec(slot, codec == "libx264" ? QObject::tr("H.264") : QObject::tr("MPEG-4 Part 2"));
            const unsigned long apiVersion =
                api.functions().clientApiVersion != nullptr ? api.functions().clientApiVersion() : 0;
            const bool hasInsertIndex =
                (apiVersion >> 16) > 2 || ((apiVersion >> 16) == 2 && (apiVersion & 0xffffu) >= 3);
            std::vector<const char*> command{"loadfile", source.c_str(), "replace"};
            if (hasInsertIndex) command.push_back("-1");
            command.push_back(clipOptions.c_str());
            command.push_back(nullptr);
            int rc = api.functions().command(handle->raw(), command.data());
            if (rc < 0) throw std::runtime_error(errorText("mpv loadfile", rc, api).toStdString());
            publish(slot, 0.0, false, false, outputPath, {});
            bool ended = false;
            bool requireAudio = false;
            while (!ended) {
                if (state->cancelled.load(std::memory_order_relaxed)) {
                    failure = QObject::tr("Export cancelled.");
                    const char* stop[] = {"stop", nullptr};
                    api.functions().command(handle->raw(), stop);
                    break;
                }
                mpv_event* event = api.functions().waitEvent(handle->raw(), 0.1);
                if (event == nullptr || event->event_id == MPV_EVENT_NONE) {
                    double currentTime = 0.0;
                    if (api.functions().getProperty(handle->raw(), "time-pos", MPV_FORMAT_DOUBLE, &currentTime) >= 0 &&
                        std::isfinite(currentTime)) {
                        const double fraction = std::clamp((currentTime - request.startSeconds) / length, 0.0, 0.99);
                        publish(slot, fraction, false, false, outputPath, {});
                    }
                    continue;
                }
                if (event->event_id == MPV_EVENT_LOG_MESSAGE) {
                    const auto* message = static_cast<const mpv_event_log_message*>(event->data);
                    if (message != nullptr && message->level != nullptr &&
                        (std::strcmp(message->level, "error") == 0 ||
                         std::strcmp(message->level, "fatal") == 0) && message->text != nullptr) {
                        failure = QString::fromUtf8(message->text).trimmed();
                    }
                } else if (event->event_id == MPV_EVENT_END_FILE) {
                    const auto* end = static_cast<const mpv_event_end_file*>(event->data);
                    ended = true;
                    if (end == nullptr || end->reason != MPV_END_FILE_REASON_EOF || end->error < 0) {
                        if (end != nullptr && end->error < 0)
                            failure = errorText("mpv encoding failed", end->error, api);
                        else if (failure.isEmpty())
                            failure = QObject::tr("mpv ended the encode before normal end-of-file (reason %1).")
                                .arg(end ? int(end->reason) : -1);
                    }
                } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
                    const bool externalAudioRequested = !request.externalAudioPath.isEmpty();
                    qint64 requestedAudio = externalAudioRequested
                        ? 0 : request.audioTrackId.value_or(0);
                    if (externalAudioRequested && request.externalAudioStreamIndex >= 0) {
                        qint64 matchedId = 0;
                        if (!selectExternalAudioTrackByFfIndex(
                                handle->raw(), api, request.externalAudioPath,
                                request.externalAudioStreamIndex, matchedId)) {
                            failure = QObject::tr("The selected audio stream in the sidecar could not be loaded.");
                            const char* stop[] = {"stop", nullptr};
                            api.functions().command(handle->raw(), stop);
                            break;
                        }
                        requestedAudio = matchedId;
                    }
                    requireAudio = !audioOff && hasSelectedAudioTrack(
                        handle->raw(), api, requestedAudio,
                        externalAudioRequested ? request.externalAudioPath : QString(),
                        externalAudioRequested ? request.externalAudioStreamIndex : -1);
                    const bool audioExplicit = !request.externalAudioPath.isEmpty() ||
                        (request.audioTrackId && *request.audioTrackId > 0);
                    if (audioExplicit && !requireAudio) {
                        failure = QObject::tr("The selected audio track could not be loaded.");
                        const char* stop[] = {"stop", nullptr};
                        api.functions().command(handle->raw(), stop);
                        break;
                    }
                    publish(slot, 0.1, false, false, outputPath, {});
                }
            }
            handle.reset();
            if (state->cancelled.load(std::memory_order_relaxed)) {
                if (failure.isEmpty()) failure = QObject::tr("Export cancelled.");
            } else if (failure.isEmpty()) {
                QFile encoded(tempPath);
                bool zeroDurationVideo = false;
                if (!encoded.open(QIODevice::ReadOnly) || encoded.size() <= 0 ||
                    !mp4ContainsStreams(tempPath, codec, requireAudio, &zeroDurationVideo)) {
                    failure = zeroDurationVideo
                        ? QObject::tr("The selected clip range is too short for this video's frame rate to produce a playable MP4.")
                        : QObject::tr("The encoder completed without producing the requested MP4 video and audio streams.");
                } else {
                    encoded.close();
                    if (state->cancelled.load(std::memory_order_relaxed)) {
                        failure = QObject::tr("Export cancelled.");
                    } else if (exportDestinationIsSource(request.source, request.outputPath)) {
                        failure = QObject::tr("Choose an output file other than the source video.");
                    } else if (request.replaceExisting) {
                        if (temporary.renameOverwrite(request.outputPath)) {
                            temporary.setAutoRemove(false);
                            succeeded = true;
                        } else {
                            failure = QObject::tr("Could not atomically publish the exported clip: %1")
                                .arg(temporary.errorString());
                        }
                    } else if (temporary.rename(request.outputPath)) {
                        temporary.setAutoRemove(false);
                        succeeded = true;
                    } else {
                        failure = QObject::tr("Could not atomically publish the exported clip: %1")
                            .arg(temporary.errorString());
                    }
                }
            }
        } catch (const std::exception& error) {
            failure = QString::fromUtf8(error.what());
        }
        if (!succeeded && temporary.isOpen()) temporary.close();
        if (!succeeded && !temporary.remove())
            qWarning() << "Could not remove clip export temporary file after"
                       << failure << ":" << temporary.errorString();
        done();
    }));
}

}  // namespace mplayer::shell
