#include "CastPreparation.hpp"
#include "LanMediaSession.hpp"
#include "ProgressiveEncoder.hpp"
#include "../shaders/Anime4K.hpp"

#include "../../backend/Downloads.hpp"
#include "../../backend/Cancellation.hpp"
#include "../native/bundle/NativePaths.hpp"
#include "../core/PlaybackHttp.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QLockFile>
#include <QThread>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <utility>

namespace mplayer::cast {
namespace {

QString message(const char* text) {
    return QCoreApplication::translate("CastPreparation", text);
}

QString sourceArgument(const QString& value) {
    const QUrl url(value);
    if (url.isLocalFile() && url.host().isEmpty()) {
        const QString path = url.toLocalFile();
        return QFileInfo(path).isFile() ? QFileInfo(path).absoluteFilePath() : QString();
    }
    if (QDir::isAbsolutePath(value) && QFileInfo(value).isFile())
        return QFileInfo(value).absoluteFilePath();
    if ((url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http")) &&
        !url.host().isEmpty() && url.userInfo().isEmpty() && url.isValid())
        return url.toString(QUrl::FullyEncoded);
    return {};
}

bool webSource(const QString& input) {
    return input.startsWith(QLatin1String("https://")) || input.startsWith(QLatin1String("http://"));
}

QStringList httpInputOptions() {
    return {QStringLiteral("-rw_timeout"), QStringLiteral("15000000"),
            QStringLiteral("-protocol_whitelist"), QStringLiteral("http,https,tcp,tls,crypto"),
            QStringLiteral("-user_agent"), QString::fromLatin1(playbackHttp::kUserAgent),
            QStringLiteral("-headers"), QString::fromLatin1(playbackHttp::kAcceptLanguage) + QStringLiteral("\r\n"),
            QStringLiteral("-reconnect"), QStringLiteral("1"),
            QStringLiteral("-reconnect_streamed"), QStringLiteral("1"),
            QStringLiteral("-reconnect_on_network_error"), QStringLiteral("1"),
            QStringLiteral("-reconnect_on_http_error"), QStringLiteral("408,429,5xx"),
            QStringLiteral("-reconnect_delay_max"), QStringLiteral("4")};
}

struct StreamCopy {
    bool video = false;
    bool audio = false;
    bool hdr = false;
};

QJsonArray inspectStreams(const QString& input, const QProcessEnvironment& environment) {
    const auto probe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (probe.isEmpty()) return {};
    QStringList args{QStringLiteral("-v"), QStringLiteral("error"),
                     QStringLiteral("-analyzeduration"), QStringLiteral("1500000"),
                     QStringLiteral("-probesize"), QStringLiteral("1048576")};
    if (webSource(input)) args += httpInputOptions();
    args << QStringLiteral("-show_entries") << QStringLiteral(
        "stream=codec_type,codec_name,pix_fmt,width,height,avg_frame_rate,r_frame_rate,profile,channels,sample_rate,color_transfer:stream_disposition=attached_pic")
         << QStringLiteral("-of") << QStringLiteral("json") << input;
    QProcess process;
    process.setProcessEnvironment(environment);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(probe, args);
    using namespace mikai::backend;
    if (waitForProcessStarted(process, 4000) != ProcessWaitResult::Finished ||
        waitForProcessFinished(process, 8000) != ProcessWaitResult::Finished ||
        process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return {};
    return QJsonDocument::fromJson(process.readAllStandardOutput()).object()
        .value(QStringLiteral("streams")).toArray();
}

bool hdrTransfer(const QJsonObject& stream) {
    const auto transfer = stream.value(QStringLiteral("color_transfer")).toString();
    return transfer == QLatin1String("smpte2084") || transfer == QLatin1String("arib-std-b67");
}

StreamCopy copyCompatibleTracks(const QJsonArray& streams, bool hdr) {
    QJsonObject video, audio;
    for (const auto& entry : streams) {
        const auto stream = entry.toObject();
        const auto type = stream.value(QStringLiteral("codec_type")).toString();
        if (video.isEmpty() && type == QLatin1String("video") &&
            !stream.value(QStringLiteral("disposition")).toObject()
                 .value(QStringLiteral("attached_pic")).toInt())
            video = stream;
        if (audio.isEmpty() && type == QLatin1String("audio")) audio = stream;
    }
    const auto fps = video.value(QStringLiteral("r_frame_rate")).toString().split(QLatin1Char('/'));
    const double denominator = fps.value(1).toDouble();
    const double hz = denominator > 0 ? fps.value(0).toDouble() / denominator : 0;
    const int width = video.value(QStringLiteral("width")).toInt();
    const int height = video.value(QStringLiteral("height")).toInt();
    hdr = hdr || hdrTransfer(video);
    return {
        !hdr &&
        video.value(QStringLiteral("codec_name")) == QLatin1String("h264") &&
        video.value(QStringLiteral("pix_fmt")) == QLatin1String("yuv420p") &&
        width > 0 && width <= 1920 && height > 0 && height <= 1080 && hz > 0 && hz <= 30,
        audio.value(QStringLiteral("codec_name")) == QLatin1String("aac") &&
        audio.value(QStringLiteral("profile")) == QLatin1String("LC") &&
        audio.value(QStringLiteral("channels")).toInt() > 0 && audio.value(QStringLiteral("channels")).toInt() <= 2 &&
        audio.value(QStringLiteral("sample_rate")).toString().toInt() <= 48000,
        hdr
    };
}

struct ProcessResult {
    bool ok = false;
    QByteArray error;
};

ProcessResult run(const QString& tool, const QStringList& args, const QProcessEnvironment& environment,
                  const QString& directory, const std::atomic_bool& cancelled,
                  const std::function<void(qint64)>& timestamp = {}) {
    if (cancelled.load()) return {};
    constexpr qsizetype kOutputLimit = 8192;
    // A diagnostic can contain a signed URL. Classify the bounded output in
    // memory and return a fixed, translated message to the dialog.
    QByteArray error;
    QByteArray progressBuffer;
    QProcess child;
    child.setWorkingDirectory(directory);
    child.setProcessEnvironment(environment);
    child.setStandardInputFile(QProcess::nullDevice());
    if (!timestamp) child.setStandardOutputFile(QProcess::nullDevice());
    QObject::connect(&child, &QProcess::readyReadStandardError, &child, [&] {
        error = (error + child.readAllStandardError()).right(kOutputLimit);
    });
    if (timestamp) {
        QObject::connect(&child, &QProcess::readyReadStandardOutput, &child, [&] {
            progressBuffer += child.readAllStandardOutput();
            for (auto end = progressBuffer.indexOf('\n'); end >= 0; end = progressBuffer.indexOf('\n')) {
                const auto line = progressBuffer.first(end).trimmed();
                progressBuffer.remove(0, end + 1);
                if (!line.startsWith("out_time_us=")) continue;
                bool ok = false;
                const auto value = line.mid(12).toLongLong(&ok);
                if (ok && value >= 0) timestamp(value);
            }
            if (progressBuffer.size() > kOutputLimit) progressBuffer.clear();
        });
    }
    child.start(tool, args);
    using namespace mikai::backend;
    const auto started = waitForProcessStarted(child, 8000);
    if (started != ProcessWaitResult::Finished)
        return {false, started == ProcessWaitResult::StartFailed ? QByteArray("tool start failed") : QByteArray()};
    const auto finished = waitForProcessFinished(child, 2 * 60 * 60 * 1000);
    if (finished == ProcessWaitResult::TimedOut) return {false, QByteArray("conversion timed out")};
    return {finished == ProcessWaitResult::Finished && child.exitStatus() == QProcess::NormalExit &&
            child.exitCode() == 0, std::move(error)};
}

QString converterError(const QByteArray& diagnostic) {
    const auto error = diagnostic.toLower();
    if (error.contains("tool start failed"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "FFmpeg could not start. Check the FFmpeg installation."));
    if (error.contains("unknown encoder") || error.contains("encoder not found"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "This FFmpeg build needs the H.264 (libx264) and AAC encoders."));
    if (error.contains("no such filter") && error.contains("zscale"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "HDR conversion needs an FFmpeg build with the zscale filter."));
    if (error.contains("no space left"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "The disk is full. Free up space and try again."));
    if (error.contains("http error 4") || error.contains("server returned 4"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "The video server refused the request. Reopen the episode and try again."));
    if (error.contains("conversion timed out") || error.contains("connection ended early") ||
        error.contains("timed out") ||
        error.contains("connection reset") || error.contains("tls:") ||
        error.contains("failed to open segment") || error.contains("server returned 5"))
        return message(QT_TRANSLATE_NOOP("CastPreparation", "The video connection broke during preparation. Try again."));
    return message(QT_TRANSLATE_NOOP("CastPreparation", "FFmpeg could not prepare a video for the receiver."));
}

} // namespace

bool detail::withCachedArchive(const QUrl& url, const QString& name, qint64 expectedBytes,
                               const QString& sha256, const std::atomic_bool& cancelled,
                               const std::function<bool(const QString&)>& consume,
                               QString* error) {
    mikai::backend::WorkCancellationScope work(&cancelled);
    if (error) error->clear();
    const auto fail = [&](const QString& reason) {
        if (error) *error = reason;
        return false;
    };
    const auto stopped = [&] {
        return cancelled.load(std::memory_order_relaxed) ||
            mikai::backend::WorkCancellationScope::cancellationRequested();
    };
    if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
    const QString digest = sha256.toLower();
    if (expectedBytes <= 0 || !native::isSha256Hex(digest) || !consume ||
        name.isEmpty() || native::safeRelativePath(name) != name || name.contains(QLatin1Char('/')))
        return fail(QStringLiteral("The archive pin or name is invalid."));

    const QString root = native::nativeRoot();
    const QString cache = QDir(native::nativeSubdirectory(QStringLiteral("tools")))
        .filePath(QStringLiteral("cast-archives"));
    QString reason;
    if (!native::ensureOwnedNativeDirectory(cache, &reason)) return fail(reason);
    const QString anchor = QFileInfo(root).absolutePath();
    const auto owned = [&](const QString& path) {
        const auto trust = native::nativePathTrust(path, true);
        return !root.isEmpty() && trust.trusted && trust.form == native::NativePathForm::Local &&
            native::pathWithinRoot(root, path) && native::pathHasNoReparsePoints(anchor, path);
    };
    const QString directory = QDir(cache).filePath(digest);
    const QString target = QDir(directory).filePath(name);
    const QString lockPath = directory + QStringLiteral(".lock");
    const auto safeLock = [&] {
        const QFileInfo info(lockPath);
        return owned(cache) && owned(lockPath) &&
            (!info.exists() || info.isFile()) && !info.isSymLink();
    };
    if (!safeLock()) return fail(QStringLiteral("The archive cache lock is unavailable or redirected."));
    QLockFile lock(lockPath);
    // Do not steal another process's legitimate slow download by file age.
    // QLockFile still recognizes dead owners; live contention is bounded below.
    lock.setStaleLockTime(0);
    QElapsedTimer waiting;
    waiting.start();
    for (;;) {
        if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
        if (!safeLock()) return fail(QStringLiteral("The archive cache lock was redirected."));
        if (lock.tryLock(0)) break;
        if (lock.error() != QLockFile::LockFailedError)
            return fail(QStringLiteral("The archive cache cannot be locked."));
        if (waiting.elapsed() >= 30000)
            return fail(QStringLiteral("Timed out waiting for another archive cache operation."));
        QThread::msleep(50);
    }
    if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
    if (!safeLock() || !owned(directory) || !native::ensureOwnedNativeDirectory(directory, &reason))
        return fail(reason.isEmpty() ? QStringLiteral("The archive cache directory is unavailable or redirected.") : reason);

    // A killed download cannot run its QTemporaryFile cleanup. Under this
    // digest lock no cooperating writer can still own these exact siblings.
    // Leave links, directories and any other names entirely untouched.
    const QString partialPrefix = name + QStringLiteral(".part-");
    const auto entries = QDir(directory).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const auto& entry : entries) {
        if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
        if (!entry.fileName().startsWith(partialPrefix)) continue;
        const auto suffix = entry.fileName().mid(partialPrefix.size());
        const auto generated = [](QChar c) {
            const auto value = c.unicode();
            return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
                (value >= '0' && value <= '9');
        };
        if (suffix.size() != 6 || !std::all_of(suffix.cbegin(), suffix.cend(), generated)) continue;
        const auto path = entry.absoluteFilePath();
        if (!entry.isFile() || entry.isSymLink() || !owned(path)) continue;
        if (!safeLock() || !owned(directory))
            return fail(QStringLiteral("The archive cache changed during partial recovery."));
        const QFileInfo current(path);
        if (!current.isFile() || current.isSymLink() || !owned(path)) continue;
        if (!QFile::remove(path)) return fail(QStringLiteral("An abandoned archive partial could not be removed."));
    }

    const auto regularTarget = [&] {
        const QFileInfo info(target);
        return owned(target) && info.isFile() && !info.isSymLink();
    };
    const QFileInfo existing(target);
    if (existing.exists() || existing.isSymLink()) {
        if (!regularTarget()) return fail(QStringLiteral("The cached archive is not an app-owned regular file."));
        qint64 bytes = 0;
        const auto actual = existing.size() == expectedBytes
            ? native::hashFile(target, &bytes, stopped) : QString();
        if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
        if (bytes == expectedBytes && actual == digest) {
            if (!safeLock() || !regularTarget()) return fail(QStringLiteral("The cached archive was redirected."));
            return consume(target);
        }
        // Only this digest's corrupt regular file is removed. Never follow a
        // link, remove a directory, or clean a different caller's partial.
        if (!safeLock() || !regularTarget() || !QFile::remove(target))
            return fail(QStringLiteral("The corrupt owned archive could not be replaced."));
    }
    if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
    if (!safeLock() || !owned(directory) || !owned(target) ||
        QFileInfo::exists(target) || QFileInfo(target).isSymLink())
        return fail(QStringLiteral("The archive cache changed before download."));
    // Downloads already owns unique sibling partials and validates size/digest
    // before atomic no-clobber publication; reuse that single implementation.
    if (!mikai::backend::downloadToFile(url, target, expectedBytes, digest, {}, stopped, &reason))
        return fail(reason);
    if (stopped()) return fail(QStringLiteral("Archive cache operation cancelled."));
    if (!safeLock() || !regularTarget()) return fail(QStringLiteral("The downloaded archive was redirected."));
    return consume(target);
}

QString localMp4(const QString& source) {
    const auto path = sourceArgument(source);
    if (path.isEmpty() || webSource(path) ||
        QFileInfo(path).suffix().compare(QLatin1String("mp4"), Qt::CaseInsensitive) != 0)
        return {};
    return path;
}

bool supportsProgressiveProcessing(const native::AnimeJanaiPlan& plan) {
    if (!plan.enabled || !plan.available || plan.filterSpec.isEmpty()) return false;
    if (!plan.requiresAji) return !plan.stages.isEmpty();
    return !plan.libraryPath.isEmpty() && !plan.configPath.isEmpty() && plan.slot > 0;
}

PreparedMedia prepareMedia(const Source& source, VideoMode mode, const QString& directory,
                           const std::atomic_bool& cancelled, const Progress& progress) {
    const std::function<bool()> stopped = [&] { return cancelled.load(); };
    mikai::backend::WorkCancellationScope work(stopped);
    QString input = sourceArgument(source.url);
    if (input.isEmpty())
        return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "This source cannot be shared."))};
    if (mode == VideoMode::OriginalMp4) {
        const auto file = localMp4(source.url);
        if (!file.isEmpty()) return {file, {}};
        return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "Original playback requires a local MP4 file."))};
    }

    QDir dir(directory);
    auto environment = mikai::backend::hostToolEnvironment();
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    QString converter = ffmpeg;
    if (mode == VideoMode::AnimeJanai || source.processing.family != ProcessingFamily::None ||
        !source.processing.anime4kId.isEmpty()) {
        Source selected = source;
        selected.url = input;
        if (selected.processing.family == ProcessingFamily::PreparedNative)
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation",
                "Prepared Native streaming is not available because this runtime cannot withhold frames before admission.")),
                QStringLiteral("processing.preparedNative")};
        if (selected.hdr)
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation",
                "Processed sharing requires an SDR video. HDR processing is not yet available.")),
                QStringLiteral("processing.hdr")};
        const bool revisionBound = !selected.processing.selectionRevision.isEmpty();
        QString reasonKey, reason;
        if (revisionBound && !validateProcessingSelection(selected.processing, selected.processingRuntime,
                                                          &reasonKey, &reason))
            return {{}, reason, reasonKey};
        if (selected.processing.family == ProcessingFamily::None && !selected.cataloguePreset.isEmpty()) {
            selected.processing.family = ProcessingFamily::Standard;
            selected.processing.selectionId = selected.cataloguePreset;
            selected.processing.backend = native::Backend::TensorRT;
#ifdef Q_OS_WIN
            if (!native::describeAnimeJanaiInstallation(*selected.processing.backend).installed)
                selected.processing.backend = native::Backend::TensorRTRTX;
#endif
        }
        progress(PreparationPhase::Starting, -1);
        const auto observed = detail::inspectProgressiveSource(selected, directory, cancelled);
        if (cancelled.load()) return {};
        if (!observed.size.isValid()) return {{}, observed.error, observed.errorKey};
        selected.hdr |= observed.hdr;
        if (selected.hdr)
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation",
                "Processed sharing requires an SDR video. HDR processing is not yet available.")),
                QStringLiteral("processing.hdr")};
        if (observed.duration > 0) selected.duration = observed.duration;
        auto plan = selected.animeJanai;
        if (selected.processing.family == ProcessingFamily::Standard) {
            const auto backend = selected.processing.backend.value_or(native::Backend::TensorRT);
            const native::AnimeJanaiSourceContext context{
                observed.size.width(), observed.size.height(), observed.fps};
            const auto shaderResolver = [](const QString& id, QString* error) {
                return anime4k::filterShaderProgramForCandidate(id, {}, error);
            };
            progress(PreparationPhase::ApplyingAnimeJanai, -1);
            plan = selected.processingConfig
                ? native::prepareAnimeJanaiPlan(*selected.processingConfig, selected.processing.selectionId,
                    backend, stopped, context, shaderResolver)
                : native::prepareAnimeJanaiPlan(selected.processing.selectionId, backend, stopped,
                    context, shaderResolver);
            if (!plan.enabled || !plan.available)
                return {{}, plan.reason, plan.reasonKey};
        }
        if (cancelled.load()) return {};
        if (revisionBound && !validateProcessingSelection(selected.processing, selected.processingRuntime,
                                                          &reasonKey, &reason))
            return {{}, reason, reasonKey};
        return prepareProgressiveMedia(selected, std::move(plan), observed.size, directory,
                                       cancelled, progress);
    }
    if (converter.isEmpty())
        return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "Install FFmpeg and make it available on PATH to prepare this video."))};

    const bool streaming = mode == VideoMode::Compatible;
    if (streaming) progress(PreparationPhase::Buffering, -1);
    const StreamCopy copy = streaming ? copyCompatibleTracks(inspectStreams(input, environment), source.hdr)
                                      : StreamCopy{};
    if (cancelled.load()) return {};
    const double position = streaming && std::isfinite(source.position) && source.position > 0
        ? source.position : 0;
    const auto output = dir.filePath(streaming ? QString::fromLatin1(kStreamPlaylist)
                                               : QStringLiteral("receiver.mp4"));
    QString filters = QStringLiteral("scale=w=min(1920\\,iw):h=min(1080\\,ih):force_original_aspect_ratio=decrease:force_divisible_by=2");
    if (copy.hdr) {
        filters.prepend(QStringLiteral("zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,"
                                       "tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,"));
    }
    QStringList args{QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-v"),
                     QStringLiteral("error"), QStringLiteral("-nostats"), QStringLiteral("-progress"),
                     QStringLiteral("pipe:1")};
    if (webSource(input)) args += httpInputOptions();
    if (streaming) {
        args << QStringLiteral("-readrate") << QStringLiteral("2");
        if (position > 0)
            args << QStringLiteral("-ss") << QString::number(position, 'f', 3);
    }
    args << QStringLiteral("-i") << input << QStringLiteral("-map") << QStringLiteral("0:V:0")
         << QStringLiteral("-map") << QStringLiteral("0:a:0?") << QStringLiteral("-sn")
         << QStringLiteral("-map_metadata") << QStringLiteral("-1")
         << QStringLiteral("-map_chapters") << QStringLiteral("-1")
         << QStringLiteral("-c:v") << (copy.video ? QStringLiteral("copy") : QStringLiteral("libx264"));
    if (!copy.video) {
        args << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-crf") << QStringLiteral("19")
             << QStringLiteral("-vf") << filters
             << QStringLiteral("-fpsmax") << (streaming ? QStringLiteral("30") : QStringLiteral("60"))
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        if (streaming)
            args << QStringLiteral("-force_key_frames") << QStringLiteral("expr:gte(t,n_forced*2)");
    }
    args << QStringLiteral("-c:a") << (copy.audio ? QStringLiteral("copy") : QStringLiteral("aac"));
    if (!copy.audio)
        args << QStringLiteral("-ac") << QStringLiteral("2") << QStringLiteral("-b:a") << QStringLiteral("192k");
    if (source.hdr) {
        args << QStringLiteral("-colorspace") << QStringLiteral("bt709")
             << QStringLiteral("-color_primaries") << QStringLiteral("bt709")
             << QStringLiteral("-color_trc") << QStringLiteral("bt709");
    }
    if (streaming) {
        args << QStringLiteral("-avoid_negative_ts") << QStringLiteral("make_zero")
             << QStringLiteral("-f") << QStringLiteral("hls")
             << QStringLiteral("-hls_time") << QStringLiteral("2")
             << QStringLiteral("-hls_playlist_type") << QStringLiteral("event")
             << QStringLiteral("-hls_flags") << QStringLiteral("temp_file+independent_segments")
             << QStringLiteral("-hls_segment_filename") << dir.filePath(QString::fromLatin1(kStreamSegmentPattern));
    } else {
        args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    }
    args << output;
    const double expected = source.duration - position;
    const bool durationKnown = std::isfinite(expected) && expected > 0;
    if (!streaming) progress(PreparationPhase::Converting, durationKnown ? 0 : -1);
    ProcessingProgress detail;
    detail.stage = QStringLiteral("encoding");
    detail.processingConfirmed = true; // The requested path has no native processing.
    detail.sourceDurationSeconds = durationKnown ? expected : -1;
    detail.effectiveProcessing = {{QStringLiteral("family"), QStringLiteral("none")},
        {QStringLiteral("videoEncoder"), copy.video ? QStringLiteral("copy") : QStringLiteral("libx264")},
        {QStringLiteral("colorPolicy"), copy.hdr ? QStringLiteral("hdr-to-sdr") : QStringLiteral("sdr")}};
    const auto reportDetail = [&](bool complete) {
        QFile manifest(output);
        if (streaming && manifest.open(QIODevice::ReadOnly) && manifest.size() <= 1024 * 1024) {
            const auto contents = manifest.readAll();
            double produced = 0;
            for (const auto& line : contents.split('\n')) {
                if (!line.startsWith("#EXTINF:")) continue;
                bool ok = false;
                const double seconds = line.mid(8).split(',').value(0).toDouble(&ok);
                if (ok && std::isfinite(seconds) && seconds > 0) produced += seconds;
            }
            if (produced > 0) detail.producedUntilSeconds = produced;
            detail.endListCommitted = complete && contents.contains("#EXT-X-ENDLIST");
        }
        if (detail.producedUntilSeconds >= 0 && detail.sourceDurationSeconds > 0)
            detail.progress = int(std::clamp(100.0 * detail.producedUntilSeconds /
                detail.sourceDurationSeconds, 0.0, complete ? 100.0 : 99.0));
        if (complete) {
            detail.stage = QStringLiteral("complete");
            detail.sourceFetchComplete = true;
        }
        if (source.progressDetail) source.progressDetail(detail);
    };
    reportDetail(false);
    qint64 lastTimestamp = 0;
    const auto converted = run(converter, args, environment, directory, cancelled, [&](qint64 timestamp) {
        lastTimestamp = std::max(lastTimestamp, timestamp);
        reportDetail(false);
        if (!streaming && durationKnown) {
            const double percent = 100.0 * (double(timestamp) / 1000000.0) / expected;
            progress(PreparationPhase::Converting, int(std::clamp(percent, 0.0, 99.0)));
        }
    });
    if (!converted.ok || converted.error.toLower().contains("failed to open segment") ||
        (streaming ? !streamHasInitialBuffer(output) : QFileInfo(output).size() <= 0))
        return {{}, converterError(converted.error)};
    const double tolerance = std::max(2.0, 0.02 * expected);
    if (webSource(input) && durationKnown && lastTimestamp > 0 &&
        double(lastTimestamp) / 1000000.0 + tolerance < expected)
        return {{}, converterError("connection ended early")};
    reportDetail(true);
    return {output, {}};
}

} // namespace mplayer::cast
