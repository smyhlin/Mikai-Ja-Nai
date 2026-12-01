#include "CastPreparation.hpp"

#include "../../backend/Downloads.hpp"
#include "../../backend/Cancellation.hpp"
#include "../native/bundle/NativePaths.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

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

struct Archive {
    const char* url;
    const char* name;
    qint64 bytes;
    const char* digest;
};

#ifdef Q_OS_WIN
constexpr Archive kEncoder{
    "https://github.com/the-database/animejanai-inference/releases/download/v0.33.0/aji-windows-x64.zip",
    "aji-windows-x64.zip", 33455320,
    "535f7722e6fcfebc122de8cf98c3cf7467bcfd1e8844d997d60bb1c69c6f4cac"};
constexpr Archive kWindowsFfmpeg{
    "https://github.com/GyanD/codexffmpeg/releases/download/9.0.2/ffmpeg-9.0.2-full_build-shared.7z",
    "ffmpeg-9.0.2-full_build-shared.7z", 59758994,
    "4d2060a8b34a940aa47d785142055bb92a63053781e55f2ace4546edd519a8f5"};
#else
constexpr Archive kEncoder{
    "https://github.com/the-database/animejanai-inference/releases/download/v0.33.0/aji-encode-linux-x64.tar.zst",
    "aji-encode-linux-x64.tar.zst", 79383605,
    "72d6c6b2b8c0c8ffb84126239750ae235858c1557041c2e6fa9aee5bd451a8df"};
#endif

bool obtain(const Archive& pin, const QDir& dir, const QString& folder, const QString& sevenZip,
            const std::atomic_bool& cancelled) {
    const auto archive = dir.filePath(QString::fromLatin1(pin.name));
    QString error;
    if (!mikai::backend::downloadToFile(QUrl(QString::fromLatin1(pin.url)), archive, pin.bytes,
            QString::fromLatin1(pin.digest), {}, [&] { return cancelled.load(); }, &error))
        return false;
    const auto destination = dir.filePath(folder);
    return QDir().mkpath(destination) &&
           mikai::backend::extractArchive(sevenZip, archive, destination, &error);
}

bool run(const QString& tool, const QStringList& args, const QProcessEnvironment& environment,
         const QString& directory, const std::atomic_bool& cancelled) {
    if (cancelled.load()) return false;
    // FFmpeg error output can include a signed input URL. Keep it out of
    // application logs. The casting dialog reports the stage and tool.
    QProcess child;
    child.setWorkingDirectory(directory);
    child.setProcessEnvironment(environment);
    child.setStandardOutputFile(QProcess::nullDevice());
    child.setStandardErrorFile(QProcess::nullDevice());
    child.setStandardInputFile(QProcess::nullDevice());
    child.start(tool, args);
    using namespace mikai::backend;
    return waitForProcessStarted(child, 8000) == ProcessWaitResult::Finished &&
           waitForProcessFinished(child, 2 * 60 * 60 * 1000) == ProcessWaitResult::Finished &&
           child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0;
}

} // namespace

QString localMp4(const QString& source) {
    const auto path = sourceArgument(source);
    if (path.isEmpty() || webSource(path) ||
        QFileInfo(path).suffix().compare(QLatin1String("mp4"), Qt::CaseInsensitive) != 0)
        return {};
    return path;
}

bool supportsOfflineAnimeJanai(const native::AnimeJanaiPlan& plan) {
    if (!plan.enabled || !plan.available || !plan.requiresAji || plan.libraryPath.isEmpty() ||
        plan.configPath.isEmpty() || plan.slot <= 0 || plan.stages.size() > 1) return false;
    if (plan.stages.size() == 1 && plan.stages.first().kind != native::AnimeJanaiPlanStage::Kind::Aji)
        return false;
#ifdef Q_OS_WIN
    return plan.backend == native::Backend::TensorRT || plan.backend == native::Backend::TensorRTRTX;
#else
    return plan.backend == native::Backend::TensorRT;
#endif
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
    if (mode == VideoMode::AnimeJanai) {
        if (source.hdr || !supportsOfflineAnimeJanai(source.animeJanai))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "This AnimeJaNai plan cannot be encoded for a receiver."))};
        if (webSource(input))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "AnimeJaNai encoding requires a local video."))};

        progress(1);
        QString sevenZip;
        try {
            sevenZip = mikai::backend::ensureSevenZip(native::nativeToolsDirectory());
        } catch (const std::exception&) {
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "7-Zip could not be prepared for the encoder."))};
        }
        if (sevenZip.isEmpty() || !obtain(kEncoder, dir, QStringLiteral("encoder"), sevenZip, cancelled))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "The verified AnimeJaNai encoder could not be downloaded or unpacked."))};
        const QDir encoder(dir.filePath(QStringLiteral("encoder")));
        auto encoderEnvironment = environment;
        const auto& plan = source.animeJanai;
        const auto libraryDirectory = QFileInfo(plan.libraryPath).absolutePath();
#ifdef Q_OS_WIN
        if (!obtain(kWindowsFfmpeg, dir, QStringLiteral("ffmpeg"), sevenZip, cancelled))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "The verified Windows FFmpeg dependencies could not be prepared."))};
        const QString ffmpegBin = dir.filePath(QStringLiteral("ffmpeg/ffmpeg-9.0.2-full_build-shared/bin"));
        const QString program = encoder.filePath(QStringLiteral("aji_encode.exe"));
        // Windows searches the executable's directory before PATH. Replace
        // the archive's dispatcher with the exact dispatcher used by the
        // prepared plan, and launch from its verified shim directory so the
        // runtime mapping keeps using the shared dependency inventory.
        const auto stagedProgram = dir.filePath(QStringLiteral("aji_encode.exe"));
        if (!QFile::copy(program, stagedProgram) ||
            !QFile::copy(plan.libraryPath, dir.filePath(QStringLiteral("aji.dll"))))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "The AnimeJaNai encoder could not be staged."))};
        for (const QString& name : {QStringLiteral("aji_trt.dll"), QStringLiteral("aji_trtrtx.dll"),
                                    QStringLiteral("aji-runtime.json")}) {
            const auto from = QDir(libraryDirectory).filePath(name);
            if (QFileInfo::exists(from) && !QFile::copy(from, dir.filePath(name)))
                return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "The AnimeJaNai encoder could not be staged."))};
        }
        encoderEnvironment.insert(QStringLiteral("PATH"), ffmpegBin + ';' + encoderEnvironment.value(QStringLiteral("PATH")));
        if (converter.isEmpty()) converter = QDir(ffmpegBin).filePath(QStringLiteral("ffmpeg.exe"));
#else
        const QString stagedProgram = encoder.filePath(QStringLiteral("aji_encode"));
        const auto permissions = QFile::permissions(stagedProgram);
        if (!QFile::setPermissions(stagedProgram, permissions | QFileDevice::ExeOwner))
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "The downloaded encoder cannot be executed."))};
        QStringList libraryDirs{libraryDirectory, encoder.absolutePath()};
        libraryDirs += plan.backendLibDirs;
        encoderEnvironment.insert(QStringLiteral("LD_LIBRARY_PATH"), libraryDirs.join(QLatin1Char(':')));
#endif
        const auto stage = dir.filePath(QStringLiteral("animejanai.mkv"));
        QStringList args{QStringLiteral("--input"), input, QStringLiteral("--output"), stage,
                         QStringLiteral("--conf"), plan.configPath,
                         QStringLiteral("--model-dir"), plan.modelDir,
                         QStringLiteral("--slot"), QString::number(plan.slot),
                         QStringLiteral("--backend"), plan.backend == native::Backend::TensorRTRTX
                             ? QStringLiteral("tensorrt-rtx") : QStringLiteral("tensorrt"),
                         QStringLiteral("--vcodec"), QStringLiteral("h264_nvenc"),
                         QStringLiteral("--pix-fmt"), QStringLiteral("yuv420p"),
                         QStringLiteral("--vquality"), QStringLiteral("-preset p4 -cq 19 -bf 0"),
                         QStringLiteral("--final-resize-height"), QStringLiteral("1080"),
                         QStringLiteral("--no-subs")};
        if (!plan.rifeModelDir.isEmpty()) args << QStringLiteral("--rife-model-dir") << plan.rifeModelDir;
        if (!plan.trtexecPath.isEmpty()) args << QStringLiteral("--trtexec") << plan.trtexecPath;
        progress(2);
        if (!run(stagedProgram, args, encoderEnvironment, directory, cancelled) ||
            QFileInfo(stage).size() <= 0)
            return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "AnimeJaNai could not encode the selected video."))};
        input = stage;
    }
    if (converter.isEmpty())
        return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "Install FFmpeg and make it available on PATH to prepare this video."))};

    const auto output = dir.filePath(QStringLiteral("receiver.mp4"));
    QString filters = QStringLiteral("scale=w=min(1920\\,iw):h=min(1080\\,ih):force_original_aspect_ratio=decrease:force_divisible_by=2");
    if (source.hdr) {
        filters.prepend(QStringLiteral("zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,"
                                       "tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,"));
    }
    QStringList args{QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-v"),
                     QStringLiteral("error")};
    if (webSource(input)) {
        args << QStringLiteral("-rw_timeout") << QStringLiteral("15000000")
             << QStringLiteral("-protocol_whitelist") << QStringLiteral("http,https,tcp,tls,crypto");
    }
    args << QStringLiteral("-i") << input << QStringLiteral("-map") << QStringLiteral("0:v:0")
         << QStringLiteral("-map") << QStringLiteral("0:a:0?") << QStringLiteral("-sn")
         << QStringLiteral("-map_metadata") << QStringLiteral("-1")
         << QStringLiteral("-map_chapters") << QStringLiteral("-1")
         << QStringLiteral("-c:v") << QStringLiteral("libx264")
         << QStringLiteral("-preset") << QStringLiteral("veryfast")
         << QStringLiteral("-crf") << QStringLiteral("19")
         << QStringLiteral("-vf") << filters
         << QStringLiteral("-fpsmax") << (mode == VideoMode::AnimeJanai ? QStringLiteral("60") : QStringLiteral("30"))
         << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p")
         << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-ac")
         << QStringLiteral("2") << QStringLiteral("-b:a") << QStringLiteral("192k")
         << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    if (source.hdr) {
        args << QStringLiteral("-colorspace") << QStringLiteral("bt709")
             << QStringLiteral("-color_primaries") << QStringLiteral("bt709")
             << QStringLiteral("-color_trc") << QStringLiteral("bt709");
    }
    args << output;
    progress(3);
    if (!run(converter, args, environment, directory, cancelled) || QFileInfo(output).size() <= 0)
        return {{}, message(QT_TRANSLATE_NOOP("CastPreparation", "FFmpeg could not prepare a video for the receiver."))};
    return {output, {}};
}

} // namespace mplayer::cast
