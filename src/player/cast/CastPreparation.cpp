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

QJsonObject inspectStreams(const QString& input, const QProcessEnvironment& environment) {
    const auto probe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (probe.isEmpty()) return {};
    QStringList args{QStringLiteral("-v"), QStringLiteral("error"),
                     QStringLiteral("-analyzeduration"), QStringLiteral("1500000"),
                     QStringLiteral("-probesize"), QStringLiteral("1048576")};
    if (webSource(input)) args += httpInputOptions();
    args << QStringLiteral("-show_entries") << QStringLiteral(
        "stream=codec_type,codec_name,pix_fmt,width,height,avg_frame_rate,r_frame_rate,profile,channels,sample_rate,color_transfer,color_space,color_primaries:stream_disposition=attached_pic:stream_side_data=rotation:format=duration")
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
    return QJsonDocument::fromJson(process.readAllStandardOutput()).object();
}

QJsonObject firstVideoStream(const QJsonObject& metadata) {
    for (const auto& entry : metadata.value(QStringLiteral("streams")).toArray()) {
        const auto stream = entry.toObject();
        if (stream.value(QStringLiteral("codec_type")).toString() == QLatin1String("video") &&
            !stream.value(QStringLiteral("disposition")).toObject()
                .value(QStringLiteral("attached_pic")).toInt()) return stream;
    }
    return {};
}

QJsonObject observedVideoOutput(const QJsonObject& metadata) {
    const auto video = firstVideoStream(metadata);
    if (video.isEmpty()) return {};
    auto rate = video.value(QStringLiteral("avg_frame_rate")).toString().split(QLatin1Char('/'));
    if (rate.value(0).toInt() <= 0 || rate.value(1).toInt() <= 0)
        rate = video.value(QStringLiteral("r_frame_rate")).toString().split(QLatin1Char('/'));
    const int numerator = rate.value(0).toInt();
    const int denominator = rate.value(1).toInt();
    return {{QStringLiteral("width"), video.value(QStringLiteral("width"))},
        {QStringLiteral("height"), video.value(QStringLiteral("height"))},
        {QStringLiteral("fpsNumerator"), numerator > 0 && denominator > 0 ? QJsonValue(numerator) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("fpsDenominator"), numerator > 0 && denominator > 0 ? QJsonValue(denominator) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("measuredFps"), numerator > 0 && denominator > 0 ? QJsonValue(double(numerator) / denominator) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("videoCodec"), video.value(QStringLiteral("codec_name"))},
        {QStringLiteral("pixelFormat"), video.value(QStringLiteral("pix_fmt"))}};
}

bool hdrTransfer(const QJsonObject& stream) {
    const auto transfer = stream.value(QStringLiteral("color_transfer")).toString();
    return transfer == QLatin1String("smpte2084") || transfer == QLatin1String("arib-std-b67");
}

bool hasDisplayRotation(const QJsonObject& stream) {
    for (const auto& entry : stream.value(QStringLiteral("side_data_list")).toArray()) {
        const auto obj = entry.toObject();
        if (obj.contains(QStringLiteral("rotation"))) {
            const int deg = std::abs(obj.value(QStringLiteral("rotation")).toInt());
            if (deg % 360 != 0) return true;
        }
    }
    return false;
}

StreamCopy copyCompatibleTracks(const QJsonArray& streams, bool hdr, int audioTrackIndex = -1) {
    QJsonObject video, audio;
    int seenAudio = 0;
    for (const auto& entry : streams) {
        const auto stream = entry.toObject();
        const auto type = stream.value(QStringLiteral("codec_type")).toString();
        if (video.isEmpty() && type == QLatin1String("video") &&
            !stream.value(QStringLiteral("disposition")).toObject()
                 .value(QStringLiteral("attached_pic")).toInt())
            video = stream;
        if (type == QLatin1String("audio")) {
            if (audioTrackIndex >= 0) {
                if (seenAudio == audioTrackIndex) audio = stream;
            } else if (audioTrackIndex == -1 && audio.isEmpty()) {
                audio = stream;
            }
            ++seenAudio;
        }
    }
    const auto fps = video.value(QStringLiteral("r_frame_rate")).toString().split(QLatin1Char('/'));
    const double denominator = fps.value(1).toDouble();
    const double hz = denominator > 0 ? fps.value(0).toDouble() / denominator : 0;
    const int width = video.value(QStringLiteral("width")).toInt();
    const int height = video.value(QStringLiteral("height")).toInt();
    hdr = hdr || hdrTransfer(video);
    const bool rotated = hasDisplayRotation(video);
    const bool audioOk = audioTrackIndex == -2 || (
        audio.value(QStringLiteral("codec_name")) == QLatin1String("aac") &&
        audio.value(QStringLiteral("profile")) == QLatin1String("LC") &&
        audio.value(QStringLiteral("channels")).toInt() > 0 && audio.value(QStringLiteral("channels")).toInt() <= 2 &&
        audio.value(QStringLiteral("sample_rate")).toString().toInt() <= 48000);
    return {
        !hdr && !rotated &&
        video.value(QStringLiteral("codec_name")) == QLatin1String("h264") &&
        video.value(QStringLiteral("pix_fmt")) == QLatin1String("yuv420p") &&
        width > 0 && width <= 1920 && height > 0 && height <= 1080 && hz > 0 && hz <= 30,
        audioOk,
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

QString videoEncoderName(VideoEncoder encoder) {
    switch (encoder) {
    case VideoEncoder::Cpu: return QStringLiteral("cpu");
    case VideoEncoder::Nvenc: return QStringLiteral("nvenc");
    case VideoEncoder::Auto: return QStringLiteral("auto");
    }
    return {};
}

std::optional<VideoEncoder> parseVideoEncoder(const QString& name) {
    if (name == QLatin1String("auto")) return VideoEncoder::Auto;
    if (name == QLatin1String("cpu")) return VideoEncoder::Cpu;
    if (name == QLatin1String("nvenc")) return VideoEncoder::Nvenc;
    return std::nullopt;
}

QJsonObject streamEncodingToJson(const StreamEncoding& s) {
    return {{QStringLiteral("preset"), s.preset}, {QStringLiteral("quality"), s.quality},
        {QStringLiteral("maxBitrateKbps"), s.maxBitrateKbps}, {QStringLiteral("segmentSeconds"), s.segmentSeconds},
        {QStringLiteral("cpuThreads"), s.cpuThreads}, {QStringLiteral("delivery"), s.delivery}};
}

bool parseStreamEncoding(const QJsonObject& o, StreamEncoding* result) {
    if (!result) return false;
    const auto defaults = streamEncodingToJson({});
    for (auto it = o.begin(); it != o.end(); ++it)
        if (!defaults.contains(it.key())) return false;
    StreamEncoding s;
    const auto string = [&](const char* key, QString& target, const QStringList& allowed) {
        const auto v = o.value(QLatin1String(key));
        if (v.isUndefined()) return true;
        if (!v.isString() || !allowed.contains(v.toString())) return false;
        target = v.toString(); return true;
    };
    const auto integer = [&](const char* key, int& target, int low, int high, int special = -999) {
        const auto v = o.value(QLatin1String(key));
        if (v.isUndefined()) return true;
        if (!v.isDouble() || !std::isfinite(v.toDouble()) ||
            std::floor(v.toDouble()) != v.toDouble() ||
            (v.toDouble() != special && (v.toDouble() < low || v.toDouble() > high))) return false;
        target = v.toInt(); return true;
    };
    if (!string("preset", s.preset, {QStringLiteral("speed"), QStringLiteral("balanced"), QStringLiteral("quality")}) ||
        !string("delivery", s.delivery, {QStringLiteral("native"), QStringLiteral("720p30"),
            QStringLiteral("1080p30"), QStringLiteral("1080p60"), QStringLiteral("4k60")}) ||
        !integer("quality", s.quality, 14, 35, -1) ||
        !integer("maxBitrateKbps", s.maxBitrateKbps, 1000, 60000, 0) ||
        !integer("segmentSeconds", s.segmentSeconds, 1, 4) || s.segmentSeconds == 3 ||
        !integer("cpuThreads", s.cpuThreads, 0, 64)) return false;
    *result = s; return true;
}
int streamQuality(const StreamEncoding& s) {
    return s.quality >= 0 ? s.quality : s.preset == QLatin1String("speed") ? 23 :
        s.preset == QLatin1String("quality") ? 18 : 20;
}
int streamGop(double fps, int seconds) {
    return qBound(1, qRound((std::isfinite(fps) && fps > 0 && fps <= 240 ? fps : 24.0) * seconds), 960);
}
int streamBitrate(const StreamEncoding& s, int width, int height, double fps) {
    if (s.maxBitrateKbps > 0) return s.maxBitrateKbps;
    if (s.delivery == QLatin1String("720p30")) return 6000;
    if (s.delivery == QLatin1String("1080p30")) return 12000;
    if (s.delivery == QLatin1String("1080p60")) return 18000;
    if (s.delivery == QLatin1String("4k60")) return 25000;
    // Do not mistake this ceiling for a guaranteed average bitrate.
    const double load = double(qMax(1, width)) * qMax(1, height) * qBound(1.0, fps, 240.0);
    return load <= 1280.0*720*30 ? 6000 : load <= 1920.0*1080*30 ? 12000 :
        load <= 1920.0*1080*60 ? 18000 : 25000;
}
QString streamPreset(const StreamEncoding& s, bool nvenc) {
    if (s.preset == QLatin1String("speed")) return nvenc ? QStringLiteral("p1") : QStringLiteral("ultrafast");
    if (s.preset == QLatin1String("quality")) return nvenc ? QStringLiteral("p6") : QStringLiteral("fast");
    return nvenc ? QStringLiteral("p4") : QStringLiteral("veryfast");
}
int streamBFrames(const StreamEncoding& s) {
    return s.preset == QLatin1String("speed") ? 0 : 2;
}
QSize streamDeliverySize(const StreamEncoding& s, QSize input) {
    QSize bound;
    if (s.delivery == QLatin1String("720p30")) bound = QSize(1280, 720);
    else if (s.delivery.startsWith(QLatin1String("1080"))) bound = QSize(1920, 1080);
    else if (s.delivery == QLatin1String("4k60")) bound = QSize(3840, 2160);
    if (!bound.isValid() || !input.isValid() ||
        (input.width() <= bound.width() && input.height() <= bound.height())) return input;
    auto scaled = input.scaled(bound, Qt::KeepAspectRatio);
    return QSize(qMax(2, scaled.width() & ~1), qMax(2, scaled.height() & ~1));
}
int streamDeliveryFps(const StreamEncoding& s) {
    if (s.delivery.endsWith(QLatin1String("30"))) return 30;
    if (s.delivery.endsWith(QLatin1String("60"))) return 60;
    return 0;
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
        if (selected.position > 0 && (!std::isfinite(observed.duration) ||
            observed.duration <= selected.position))
            return {{}, QStringLiteral("The requested position is outside the seekable episode."),
                QStringLiteral("seekOutOfRange")};
        if (observed.duration > 0) selected.duration = observed.duration;
        selected.sourceFps = observed.fps;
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
    const auto metadata = streaming ? inspectStreams(input, environment) : QJsonObject{};
    auto copy = streaming ? copyCompatibleTracks(metadata.value(QStringLiteral("streams")).toArray(),
                                               source.hdr, source.audioTrackIndex)
                          : StreamCopy{};
    // Explicit selection is a contract, not an encoder preference or fallback.
    const auto& encoding = source.streamEncoding;
    // Stream copying at a non-keyframe can start before the requested time.
    // Accurate seek is mandatory for a new web timeline origin.
    if (source.position > 0) { copy.video = false; copy.audio = false; }
    if (source.videoEncoder != VideoEncoder::Auto || encoding.delivery != QLatin1String("native") ||
        encoding.preset != QLatin1String("balanced") || encoding.quality != -1 ||
        encoding.maxBitrateKbps > 0 || encoding.segmentSeconds != 2 || encoding.cpuThreads > 0)
        copy.video = false;
    const bool nvenc = source.videoEncoder == VideoEncoder::Nvenc;
    const auto encoder = copy.video ? QStringLiteral("copy")
        : nvenc ? QStringLiteral("h264_nvenc") : QStringLiteral("libx264");
    if (cancelled.load()) return {};
    const double position = streaming && std::isfinite(source.position) && source.position > 0
        ? source.position : 0;
    const auto output = dir.filePath(streaming ? QString::fromLatin1(kStreamPlaylist)
                                               : QStringLiteral("receiver.mp4"));
    // The legacy compatible route defaults to 1080p30. Explicit delivery
    // profiles share the same bounds as processed HLS and must not be silently
    // constrained by that compatibility default.
    auto effectiveEncoding = encoding;
    if (effectiveEncoding.delivery == QLatin1String("native"))
        effectiveEncoding.delivery = streaming ? QStringLiteral("1080p30") : QStringLiteral("1080p60");
    const auto deliveryBound = streamDeliverySize(effectiveEncoding, QSize(3840, 2160));
    const int deliveryFps = streamDeliveryFps(effectiveEncoding);
    const auto inputOutput = observedVideoOutput(metadata);
    const auto deliverySize = streamDeliverySize(effectiveEncoding,
        QSize(inputOutput.value(QStringLiteral("width")).toInt(), inputOutput.value(QStringLiteral("height")).toInt()));
    const double inputFps = inputOutput.value(QStringLiteral("measuredFps")).toDouble(deliveryFps);
    QString filters = QStringLiteral("scale=w=min(%1\\,iw):h=min(%2\\,ih):force_original_aspect_ratio=decrease:force_divisible_by=2")
        .arg(deliveryBound.width()).arg(deliveryBound.height());
    if (copy.hdr) {
        filters.prepend(QStringLiteral("zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,"
                                       "tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,"));
    }
    QStringList args{QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-v"),
                     QStringLiteral("error"), QStringLiteral("-nostats"), QStringLiteral("-progress"),
                     QStringLiteral("pipe:1")};
    if (webSource(input)) args += httpInputOptions();
    if (streaming) {
        if (webSource(input) || !copy.video) args << QStringLiteral("-readrate") << QStringLiteral("2");
        if (position > 0)
            args << QStringLiteral("-ss") << QString::number(position, 'f', 3);
    }
    args << QStringLiteral("-i") << input << QStringLiteral("-map") << QStringLiteral("0:V:0");
    if (source.audioTrackIndex == -2) {
        args << QStringLiteral("-an");
    } else if (source.audioTrackIndex >= 0) {
        args << QStringLiteral("-map") << QStringLiteral("0:a:%1?").arg(source.audioTrackIndex);
    } else {
        args << QStringLiteral("-map") << QStringLiteral("0:a:0?");
    }
    args << QStringLiteral("-sn")
         << QStringLiteral("-map_metadata") << QStringLiteral("-1")
         << QStringLiteral("-map_chapters") << QStringLiteral("-1")
         << QStringLiteral("-c:v") << encoder;
    if (!copy.video) {
        const auto rate = streamBitrate(effectiveEncoding, deliverySize.width(), deliverySize.height(),
            std::min(inputFps, double(deliveryFps)));
        args << QStringLiteral("-maxrate") << QString::number(rate * 1000)
             << QStringLiteral("-bufsize") << QString::number(rate * 1000 * 2)
             << QStringLiteral("-bf") << QString::number(streamBFrames(encoding));
        if (nvenc)
            args << QStringLiteral("-preset") << streamPreset(encoding, true)
                 << QStringLiteral("-rc") << QStringLiteral("vbr")
                 << QStringLiteral("-cq") << QString::number(streamQuality(encoding))
                 << QStringLiteral("-b:v") << QStringLiteral("0")
                 << QStringLiteral("-rc-lookahead") << QStringLiteral("0")
                 << QStringLiteral("-multipass") << QStringLiteral("disabled")
                 << QStringLiteral("-forced-idr") << QStringLiteral("1");
        else {
            args << QStringLiteral("-preset") << streamPreset(encoding, false)
                 << QStringLiteral("-crf") << QString::number(streamQuality(encoding))
                 << QStringLiteral("-sc_threshold") << QStringLiteral("0");
            if (encoding.cpuThreads > 0)
                args << QStringLiteral("-threads:v") << QString::number(encoding.cpuThreads);
            if (encoding.preset == QLatin1String("speed"))
                args << QStringLiteral("-tune") << QStringLiteral("zerolatency");
        }
        args << QStringLiteral("-vf") << filters
             << QStringLiteral("-fpsmax") << QString::number(deliveryFps)
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        if (streaming)
            args << QStringLiteral("-force_key_frames") << QStringLiteral("expr:gte(t,n_forced*%1)").arg(encoding.segmentSeconds);
    }
    args << QStringLiteral("-c:a") << (copy.audio ? QStringLiteral("copy") : QStringLiteral("aac"));
    if (!copy.audio)
        args << QStringLiteral("-ac") << QStringLiteral("2") << QStringLiteral("-b:a") << QStringLiteral("192k");
    if (copy.hdr) {
        args << QStringLiteral("-colorspace") << QStringLiteral("bt709")
             << QStringLiteral("-color_primaries") << QStringLiteral("bt709")
             << QStringLiteral("-color_trc") << QStringLiteral("bt709");
    }
    if (streaming) {
        args << QStringLiteral("-avoid_negative_ts") << QStringLiteral("make_zero")
             << QStringLiteral("-f") << QStringLiteral("hls")
             << QStringLiteral("-hls_time") << QString::number(encoding.segmentSeconds)
             << QStringLiteral("-hls_playlist_type") << QStringLiteral("event")
             << QStringLiteral("-hls_flags") << QStringLiteral("temp_file+independent_segments")
             << QStringLiteral("-hls_segment_filename") << dir.filePath(QString::fromLatin1(kStreamSegmentPattern));
    } else {
        args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    }
    args << output;
    const double probedDuration = metadata.value(QStringLiteral("format")).toObject()
        .value(QStringLiteral("duration")).toString().toDouble();
    const double expected = (source.duration > 0 ? source.duration : probedDuration) - position;
    if (position > 0 && expected <= 0)
        return {{}, QStringLiteral("The requested position is outside the seekable episode."),
            QStringLiteral("seekOutOfRange")};
    const bool durationKnown = std::isfinite(expected) && expected > 0;
    if (!streaming) progress(PreparationPhase::Converting, durationKnown ? 0 : -1);
    ProcessingProgress detail;
    detail.stage = QStringLiteral("encoding");
    detail.processingConfirmed = true; // The requested path has no native processing.
    detail.sourceDurationSeconds = durationKnown ? expected : -1;
    detail.effectiveProcessing = {{QStringLiteral("family"), QStringLiteral("none")},
        {QStringLiteral("videoEncoder"), encoder},
        {QStringLiteral("streamEncoding"), streamEncodingToJson(effectiveEncoding)},
        {QStringLiteral("output"), QJsonValue(QJsonValue::Null)},
        {QStringLiteral("nativeProcessingConfirmed"), false},
        {QStringLiteral("colorPolicy"), copy.hdr ? QStringLiteral("hdr-to-sdr") : QStringLiteral("sdr")}};
    bool outputInspected = false;
    const auto reportDetail = [&](bool complete) {
        QFile manifest(output);
        if (streaming && manifest.open(QIODevice::ReadOnly) && manifest.size() <= 1024 * 1024) {
            const auto contents = manifest.readAll();
            if (!outputInspected) {
                // Probe one atomically closed local segment, never the growing
                // manifest or the remote source. These are observed encoded
                // dimensions/cadence, not the requested profile's promises.
                for (const auto& raw : contents.split('\n')) {
                    const auto name = QString::fromLatin1(raw.trimmed());
                    if (!name.startsWith(QLatin1String("segment-")) || !name.endsWith(QLatin1String(".ts")) ||
                        name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) continue;
                    const auto path = dir.filePath(name);
                    if (!QFileInfo(path).isFile() || QFileInfo(path).isSymLink()) continue;
                    const auto actual = observedVideoOutput(inspectStreams(path, environment));
                    if (!actual.isEmpty()) detail.effectiveProcessing.insert(QStringLiteral("output"), actual);
                    outputInspected = true;
                    break;
                }
            }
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
        (streaming ? !streamHasInitialBuffer(output) : QFileInfo(output).size() <= 0)) {
        const auto diagnostic = converted.error.toLower();
        if (source.videoEncoder != VideoEncoder::Auto &&
            (diagnostic.contains("encoder") || diagnostic.contains("nvenc") ||
             diagnostic.contains("cuda") || diagnostic.contains("libx264")))
            return {{}, converterError(converted.error), QStringLiteral("processing.encoder")};
        return {{}, converterError(converted.error)};
    }
    const double tolerance = std::max(2.0, 0.02 * expected);
    if (webSource(input) && durationKnown && lastTimestamp > 0 &&
        double(lastTimestamp) / 1000000.0 + tolerance < expected)
        return {{}, converterError("connection ended early")};
    reportDetail(true);
    return {output, {}};
}

} // namespace mplayer::cast
