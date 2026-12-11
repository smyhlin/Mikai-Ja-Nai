#include "ProgressiveEncoder.hpp"
#include "EncoderProcess.hpp"
#include "LanMediaSession.hpp"

#include "../core/MpvApi.hpp"
#include "../core/MpvHandle.hpp"
#include "../core/PlaybackHttp.hpp"
#include "../native/components/NativePipelineSpec.hpp"
#include "../shaders/Anime4K.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <numeric>
#include <set>

namespace mplayer::cast {
namespace {

constexpr qint64 kManifestLimit = 1024 * 1024;
constexpr qint64 kOutputLimit = 20LL * 1024 * 1024 * 1024;
constexpr qint64 kFreeReserve = 256LL * 1024 * 1024;
constexpr qint64 kPreparationTimeout = 30LL * 60 * 1000;
constexpr qint64 kProducerStallTimeout = 5LL * 60 * 1000;
constexpr char kPrivatePlaylist[] = "encoder.m3u8";
constexpr char kApprovedPlaylist[] = "approved.m3u8";
std::mutex resolverMutex;
PreparedProcessingResolver preparedResolver;

QString text(const char* value) {
    return QCoreApplication::translate("CastPreparation", value);
}

QString failureText(const QString& code) {
    if (code == QLatin1String("hdr"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "Processed sharing requires an SDR video. HDR processing is not yet available."));
    if (code == QLatin1String("runtime"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "The selected playback runtime could not be verified for streaming."));
    if (code == QLatin1String("decoder"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "The selected processing backend could not use its required hardware decoder."));
    if (code == QLatin1String("encoder"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "No working H.264 encoder is available in the selected playback runtime."));
    if (code == QLatin1String("preparation"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "The selected processing stages could not be prepared. Check the installed models and native runtime."));
    if (code == QLatin1String("space"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "The shared video reached its 20 GiB temporary-output limit or the drive has less than 256 MiB free."));
    if (code == QLatin1String("timeout"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "Video processing stopped making progress or engine preparation exceeded its time limit."));
    if (code == QLatin1String("source"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "The video source could not be opened or ended before all of its content was received."));
    if (code == QLatin1String("preparedNative"))
        return text(QT_TRANSLATE_NOOP("CastPreparation", "Prepared Native streaming is not available because this runtime cannot withhold frames before admission."));
    return text(QT_TRANSLATE_NOOP("CastPreparation", "The selected processing could not produce a verified H.264 stream."));
}

QByteArray sha256(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) return {};
    return hash.result().toHex();
}

QJsonArray strings(const QStringList& values) {
    QJsonArray array;
    for (const auto& value : values) array.append(value);
    return array;
}

QJsonObject runtimeRequest() {
    const auto& api = MpvApi::instance();
    if (!api.loaded()) return {};
    const auto bundle = api.bundle();
    const auto digest = sha256(bundle.modulePath);
    if (digest.size() != 64) return {};
    return {{QStringLiteral("root"), bundle.root},
            {QStringLiteral("module"), bundle.modulePath},
            {QStringLiteral("descriptor"), bundle.descriptorId},
            {QStringLiteral("protocol"), bundle.protocolVersion},
            {QStringLiteral("deps"), strings(bundle.deps)},
            {QStringLiteral("sha256"), QString::fromLatin1(digest)}};
}

bool loadRequestedRuntime(const QJsonObject& request) {
    MpvBundle bundle;
    bundle.root = request.value(QStringLiteral("root")).toString();
    bundle.modulePath = request.value(QStringLiteral("module")).toString();
    bundle.descriptorId = request.value(QStringLiteral("descriptor")).toString();
    bundle.protocolVersion = request.value(QStringLiteral("protocol")).toInt();
    for (const auto& entry : request.value(QStringLiteral("deps")).toArray()) {
        if (!entry.isString()) return false;
        bundle.deps.append(entry.toString());
    }
    const auto expected = request.value(QStringLiteral("sha256")).toString().toLatin1();
    return expected.size() == 64 && sha256(bundle.modulePath) == expected &&
           MpvApi::instance().load(bundle);
}

detail::EncoderProcessRequest processRequest(const QJsonObject& message,
                                             const QString& directory) {
    detail::EncoderProcessRequest request;
    request.program = QCoreApplication::applicationFilePath();
    request.arguments = {QString::fromLatin1(kProgressiveEncoderFlag)};
    request.directory = directory;
    request.environment = QProcessEnvironment::systemEnvironment();
    // This is the same application, so its bundled Qt loader paths must survive.
    // An inherited test/user interposer is never part of the chosen core identity.
    request.environment.remove(QStringLiteral("LD_PRELOAD"));
    request.message = QJsonDocument(message).toJson(QJsonDocument::Compact);
    request.deadlineMs = 24LL * 60 * 60 * 1000;
    return request;
}

bool emitMessage(const QJsonObject& object) {
    const QByteArray line = QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
    return line.size() <= 8192 &&
           std::fwrite(line.constData(), 1, size_t(line.size()), stdout) == size_t(line.size()) &&
           std::fflush(stdout) == 0;
}

int helperFailure(const char* code) {
    emitMessage({{QStringLiteral("kind"), QStringLiteral("error")},
                 {QStringLiteral("code"), QString::fromLatin1(code)}});
    return 1;
}

QString inputArgument(const QString& value) {
    const QUrl url(value);
    if (url.isLocalFile() && url.host().isEmpty()) {
        const QFileInfo file(url.toLocalFile());
        return file.isFile() ? file.absoluteFilePath() : QString();
    }
    const QFileInfo file(value);
    if (file.isAbsolute() && file.isFile()) return file.absoluteFilePath();
    if (url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
        (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")))
        return url.toString(QUrl::FullyEncoded);
    return {};
}

using Options = std::vector<std::pair<std::string, std::string>>;

std::string option(const QString& value) { return value.toUtf8().toStdString(); }
QString escapedOption(const QString& value) {
    return QLatin1Char('%') + QString::number(value.toUtf8().size()) + QLatin1Char('%') + value;
}

Options baseOptions(const QString& input) {
    Options options{
        {"config", "no"}, {"load-scripts", "no"}, {"load-auto-profiles", "no"},
        {"ytdl", "no"}, {"osc", "no"}, {"input-terminal", "no"},
        {"input-default-bindings", "no"}, {"terminal", "no"},
        // Helper handles load a single source; idle=once avoids mpv_terminate_destroy()
        // deadlocking against idle_loop() when a load or encoder attempt fails early.
        {"idle", "once"},
        {"audio-display", "no"}, {"autoload-files", "no"}, {"sub", "no"},
        {"demuxer-max-bytes", "33554432"}, {"demuxer-max-back-bytes", "0"},
        {"demuxer-readahead-secs", "15"}, {"network-timeout", "15"},
        {"user-agent", playbackHttp::kUserAgent},
        {"http-header-fields", playbackHttp::kAcceptLanguage}};
    if (input.startsWith(QLatin1String("http://")) || input.startsWith(QLatin1String("https://")))
        options.emplace_back("demuxer-lavf-o", option(QStringLiteral("protocol_whitelist=") +
            escapedOption(QStringLiteral("http,https,tcp,tls,crypto"))));
    return options;
}

double number(MpvHandle& handle, const char* property, double fallback = -1) {
    double value = 0;
    const auto api = MpvApi::instance().functions();
    if (api.getProperty(handle.get(), property, MPV_FORMAT_DOUBLE, &value) < 0 ||
        !std::isfinite(value)) return fallback;
    return value;
}

QString string(MpvHandle& handle, const char* property) {
    const auto api = MpvApi::instance().functions();
    char* value = api.getPropertyString(handle.get(), property);
    if (!value) return {};
    const auto result = QString::fromUtf8(value);
    api.free(value);
    return result;
}

std::optional<QString> decoderObservation(MpvHandle& handle) {
    const auto api = MpvApi::instance().functions();
    char* value = nullptr;
    const int result = api.getProperty(handle.get(), "hwdec-current", MPV_FORMAT_STRING, &value);
    const QString decoder = result >= 0 && value ? QString::fromUtf8(value) : QString();
    if (value) api.free(value);
    if (result == MPV_ERROR_PROPERTY_UNAVAILABLE) return std::nullopt;
    // Only PROPERTY_UNAVAILABLE represents normal decoder retirement. An
    // unexpected API failure or a successful empty/live "no" value fails closed.
    return decoder;
}

bool load(MpvHandle& handle, const QString& input) {
    const auto bytes = input.toUtf8();
    const char* args[] = {"loadfile", bytes.constData(), "replace", nullptr};
    return MpvApi::instance().functions().command(handle.get(), args) >= 0;
}

bool encoderAvailable(const QString& name) {
    MpvHandle handle({{"config", "no"}, {"load-scripts", "no"}, {"load-auto-profiles", "no"},
                      {"ytdl", "no"}, {"osc", "no"}, {"input-terminal", "no"},
                      {"vo", "null"}, {"audio", "no"}, {"terminal", "no"}});
    mpv_node node{};
    const auto api = MpvApi::instance().functions();
    if (api.getProperty(handle.get(), "encoder-list", MPV_FORMAT_NODE, &node) < 0) return false;
    NodeValue copied;
    copyNode(&node, copied);
    api.freeNodeContents(&node);
    for (const auto& entry : copied.list)
        for (const auto& [key, value] : entry.map)
            if (key == "driver" && value.text == name.toStdString()) return true;
    return false;
}

QJsonObject observedOutput(MpvHandle& handle, double nativeFps = 0) {
    const int width = int(number(handle, "video-out-params/w", 0));
    const int height = int(number(handle, "video-out-params/h", 0));
    double fps = nativeFps > 0 ? nativeFps : number(handle, "estimated-vf-fps", 0);
    if (!(fps > 0)) fps = number(handle, "container-fps", 0);
    QJsonObject output{{QStringLiteral("width"), width > 0 ? QJsonValue(width) : QJsonValue()},
                       {QStringLiteral("height"), height > 0 ? QJsonValue(height) : QJsonValue()},
                       {QStringLiteral("fpsNumerator"), QJsonValue()},
                       {QStringLiteral("fpsDenominator"), QJsonValue()}};
    // libmpv exposes a measured double here, not an AVStream rational.
    // Keep exact numerator/denominator unknown rather than manufacturing one.
    output.insert(QStringLiteral("measuredFps"),
                  fps > 0 && fps < 1000 ? QJsonValue(fps) : QJsonValue());

    return output;
}

struct Manifest {
    QByteArray bytes;
    QStringList segments;
    double duration = 0;
    bool complete = false;
};

bool readManifest(const QString& directory, const QString& name, Manifest* result,
                  QString* error = nullptr) {
    QFile file(QDir(directory).filePath(name));
    if (!file.exists()) return false;
    if (!file.open(QIODevice::ReadOnly) || file.size() > kManifestLimit) {
        if (error) *error = QStringLiteral("output");
        return false;
    }
    Manifest parsed;
    parsed.bytes = file.readAll();
    if (!parsed.bytes.startsWith("#EXTM3U\n") ||
        !parsed.bytes.contains("#EXT-X-PLAYLIST-TYPE:EVENT\n")) {
        if (error) *error = QStringLiteral("output");
        return false;
    }
    const QRegularExpression segmentName(QStringLiteral("^segment-[0-9]{8}\\.ts$"));
    bool waiting = false;
    const auto root = QFileInfo(directory).canonicalFilePath();
    for (const auto& raw : parsed.bytes.split('\n')) {
        const auto line = raw.trimmed();
        if (line.startsWith("#EXTINF:")) {
            bool ok = false;
            const auto seconds = line.mid(8).split(',').value(0).toDouble(&ok);
            if (!ok || !std::isfinite(seconds) || seconds <= 0 || waiting) {
                if (error) *error = QStringLiteral("output");
                return false;
            }
            parsed.duration += seconds;
            if (!std::isfinite(parsed.duration)) {
                if (error) *error = QStringLiteral("output");
                return false;
            }
            waiting = true;
        } else if (line == "#EXT-X-ENDLIST") {
            parsed.complete = true;
        } else if (!line.isEmpty() && !line.startsWith('#')) {
            const auto segment = QString::fromUtf8(line);
            const QFileInfo info(QDir(directory).filePath(segment));
            if (!waiting || !segmentName.match(segment).hasMatch() || !info.isFile() ||
                info.isSymLink() || info.size() < 188 ||
                QFileInfo(info.canonicalFilePath()).absolutePath() != root ||
                parsed.segments.contains(segment)) {
                if (error) *error = QStringLiteral("output");
                return false;
            }
            waiting = false;
            parsed.segments.append(segment);
        } else if (line.startsWith("#EXT-X-KEY") || line.startsWith("#EXT-X-MAP") ||
                   line.startsWith("#EXT-X-STREAM-INF")) {
            if (error) *error = QStringLiteral("output");
            return false;
        }
    }
    if (waiting || parsed.segments.isEmpty()) return false;
    *result = parsed;
    return true;
}

bool publishManifest(const QString& directory, Manifest manifest, bool endListCommitted,
                     QSet<QString>* verified, QString* error) {
    for (const auto& segment : manifest.segments) {
        if (verified && verified->contains(segment)) continue;
        if (!detail::segmentHasH264Video(QDir(directory).filePath(segment))) {
            if (error) *error = QStringLiteral("output");
            return false;
        }
        if (verified) verified->insert(segment);
    }
    if (!endListCommitted) manifest.bytes.replace("#EXT-X-ENDLIST\n", "");
    QSaveFile output(QDir(directory).filePath(QString::fromLatin1(kStreamPlaylist)));
    if (!output.open(QIODevice::WriteOnly) || output.write(manifest.bytes) != manifest.bytes.size() ||
        !output.commit()) {
        if (error) *error = QStringLiteral("output");
        return false;
    }
    return true;
}

bool approvedManifest(const QString& directory, const QByteArray& digest, Manifest* manifest,
                      QString* error) {
    if (digest.size() != 64 ||
        !readManifest(directory, QString::fromLatin1(kApprovedPlaylist), manifest, error) ||
        QCryptographicHash::hash(manifest->bytes, QCryptographicHash::Sha256).toHex() != digest) {
        if (error) *error = QStringLiteral("output");
        return false;
    }
    return true;
}

struct ApprovalControl {
    std::mutex mutex;
    QByteArray pending;
    QByteArray acknowledged;

    bool accept(const QByteArray& bytes) {
        const auto object = QJsonDocument::fromJson(bytes).object();
        if (object.size() != 2 || object.value(QStringLiteral("kind")) != QLatin1String("ack"))
            return false;
        const auto digest = object.value(QStringLiteral("sha256")).toString().toLatin1();
        const std::lock_guard lock(mutex);
        if (pending.isEmpty() || digest != pending) return false;
        acknowledged = digest;
        return true;
    }
    bool available() {
        const std::lock_guard lock(mutex);
        if (!pending.isEmpty() && acknowledged == pending) {
            pending.clear();
            acknowledged.clear();
        }
        return pending.isEmpty();
    }
    bool offer(const QString& directory, const Manifest& manifest, const QJsonObject& effective,
               double duration, bool complete) {
        if (!available()) return false;
        const auto digest = QCryptographicHash::hash(manifest.bytes, QCryptographicHash::Sha256).toHex();
        QSaveFile output(QDir(directory).filePath(QString::fromLatin1(kApprovedPlaylist)));
        if (!output.open(QIODevice::WriteOnly) || output.write(manifest.bytes) != manifest.bytes.size() ||
            !output.commit()) return false;
        {
            const std::lock_guard lock(mutex);
            pending = digest;
        }
        return emitMessage({{QStringLiteral("kind"), QStringLiteral("manifest")},
                            {QStringLiteral("sha256"), QString::fromLatin1(digest)},
                            {QStringLiteral("stage"), complete ? QStringLiteral("complete") : QStringLiteral("processing")},
                            {QStringLiteral("confirmed"), true},
                            {QStringLiteral("complete"), complete},
                            {QStringLiteral("duration"), duration},
                            {QStringLiteral("effective"), effective}});
    }
    bool waitForAck() {
        QElapsedTimer elapsed;
        elapsed.start();
        while (!available() && elapsed.elapsed() < 15000) QThread::msleep(10);
        return available();
    }
};

bool enoughSpace(const QString& directory) {
    qint64 bytes = 0;
    const auto files = QDir(directory).entryInfoList(
        {QStringLiteral("segment-*"), QStringLiteral("*.m3u8*")}, QDir::Files);
    for (const auto& file : files) {
        if (file.isSymLink()) return false;
        bytes += file.size();
        if (bytes > kOutputLimit) return false;
    }
    QStorageInfo storage(directory);
    return storage.isValid() && storage.isReady() && storage.bytesAvailable() >= kFreeReserve;
}

} // namespace

void setPreparedProcessingResolver(PreparedProcessingResolver resolver) {
    const std::lock_guard lock(resolverMutex);
    preparedResolver = std::move(resolver);
}

namespace detail {

void ProgressiveDecoderObservation::observe(const std::optional<QString>& actualDecoder) {
    unavailable_ = !actualDecoder.has_value();
    if (unavailable_) return;
    if (!native::decoderFeedsNativeBackend(*actualDecoder, backend_)) {
        invalid_ = true;
        return;
    }
    verifiedDecoder_ = *actualDecoder;
}

DecoderReadiness ProgressiveDecoderObservation::readiness(bool cleanEof) const {
    if (invalid_) return DecoderReadiness::Failed;
    if (verifiedDecoder_.isEmpty())
        return cleanEof ? DecoderReadiness::Failed : DecoderReadiness::Pending;
    if (unavailable_ && !cleanEof) return DecoderReadiness::Pending;
    return DecoderReadiness::Ready;
}

QString progressiveEncoderFilters(const QJsonArray& stages, int preparing, bool hardwareOutput) {
    QStringList filters;
    bool previousShader = false;
    for (qsizetype i = 0; i < stages.size(); ++i) {
        const auto stage = stages.at(i).toObject();
        const bool aji = stage.value(QStringLiteral("aji")).toBool();
        QString filter = stage.value(QStringLiteral("filter")).toString();
        if (aji && previousShader) {
            // libplacebo returns the exact configured NV12 shader output in
            // system memory. Unlike a display VO, lavc supplies no upload
            // device registry. Restore CUDA frames without changing those
            // pixels before the next native stage adopts their device.
            // The pinned forced-headless nvdec path also creates ordinal 0;
            // config/user scripts cannot substitute another device here.
            filters.append(QStringLiteral("@mikai_cast_upload_%1:lavfi=graph=").arg(i) +
                escapedOption(QStringLiteral("hwupload_cuda=device=0")));
        }
        if (aji)
            filter += i == preparing ? QStringLiteral(":stream-mode=prepare")
                                     : QStringLiteral(":stream-mode=required");
        filters.append(filter);
        previousShader = !aji;
        if (i == preparing) break;
    }
    if (preparing < 0 && !hardwareOutput) filters.append(QStringLiteral("format=fmt=yuv420p"));
    return filters.join(QLatin1Char(','));
}

bool segmentHasH264Video(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QByteArray bytes = file.read(4 * 1024 * 1024);
    int pmt = -1, video = -1;
    QByteArray elementary;
    for (qsizetype at = 0; at + 188 <= bytes.size(); at += 188) {
        const auto* packet = reinterpret_cast<const unsigned char*>(bytes.constData() + at);
        if (packet[0] != 0x47 || (packet[1] & 0x80)) return false;
        const int pid = ((packet[1] & 0x1f) << 8) | packet[2];
        const bool start = packet[1] & 0x40;
        const int adaptation = (packet[3] >> 4) & 3;
        if (!(adaptation & 1)) continue;
        int offset = 4;
        if (adaptation & 2) offset += 1 + packet[4];
        if (offset >= 188) continue;
        if ((pid == 0 || pid == pmt) && start) {
            offset += 1 + packet[offset];
            if (offset + 12 > 188) continue;
            const auto* section = packet + offset;
            const int size = 3 + ((section[1] & 15) << 8) + section[2];
            if (offset + size > 188) continue;
            if (pid == 0 && section[0] == 0) {
                for (int i = 8; i + 4 <= size - 4; i += 4)
                    if (section[i] || section[i + 1]) {
                        pmt = ((section[i + 2] & 31) << 8) | section[i + 3];
                        break;
                    }
            } else if (pid == pmt && section[0] == 2) {
                int i = 12 + ((section[10] & 15) << 8) + section[11];
                while (i + 5 <= size - 4) {
                    if (section[i] == 0x1b)
                        video = ((section[i + 1] & 31) << 8) | section[i + 2];
                    i += 5 + ((section[i + 3] & 15) << 8) + section[i + 4];
                }
            }
        } else if (pid == video) {
            if (start) {
                if (offset + 9 > 188 || packet[offset] || packet[offset + 1] ||
                    packet[offset + 2] != 1 || (packet[offset + 3] & 0xf0) != 0xe0) continue;
                offset += 9 + packet[offset + 8];
            }
            if (offset < 188)
                elementary.append(reinterpret_cast<const char*>(packet + offset), 188 - offset);
        }
    }
    bool sps = false, pps = false, idr = false;
    for (qsizetype i = 0; i + 4 < elementary.size(); ++i) {
        if (elementary[i] || elementary[i + 1]) continue;
        qsizetype nal = -1;
        if (elementary[i + 2] == 1) nal = i + 3;
        else if (!elementary[i + 2] && elementary[i + 3] == 1) nal = i + 4;
        if (nal < 0 || nal >= elementary.size()) continue;
        const int type = static_cast<unsigned char>(elementary[nal]) & 31;
        sps |= type == 7;
        pps |= type == 8;
        idr |= type == 5;
        if (sps && pps && idr) return true;
    }
    return false;
}

bool publishEncoderPlaylist(const QString& directory, bool processingConfirmed, QString* error,
                            bool endListCommitted) {
    if (error) error->clear();
    if (!processingConfirmed) return false;
    Manifest manifest;
    if (!readManifest(directory, QString::fromLatin1(kPrivatePlaylist), &manifest, error)) return false;
    return publishManifest(directory, manifest, endListCommitted, nullptr, error);
}

bool publishApprovedEncoderPlaylist(const QString& directory, const QByteArray& digest,
                                    bool processingConfirmed, bool endListCommitted,
                                    QString* error) {
    if (error) error->clear();
    if (!processingConfirmed) return false;
    Manifest manifest;
    return approvedManifest(directory, digest, &manifest, error) &&
           publishManifest(directory, manifest, endListCommitted, nullptr, error);
}

ProgressiveSourceInfo inspectProgressiveSource(const Source& source, const QString& directory,
                                               const std::atomic_bool& cancelled) {
    ProgressiveSourceInfo info;
    const auto runtime = runtimeRequest();
    if (runtime.isEmpty()) {
        info.error = failureText(QStringLiteral("runtime"));
        info.errorKey = QStringLiteral("processing.runtime");
        return info;
    }
    auto request = processRequest({{QStringLiteral("mode"), QStringLiteral("probe")},
                                   {QStringLiteral("runtime"), runtime},
                                   {QStringLiteral("input"), source.url}}, directory);
    request.deadlineMs = 30000;
    QString code;
    const auto result = runEncoderProcess(request, cancelled,
        [&](const QByteArray& bytes, const auto&) {
            const auto object = QJsonDocument::fromJson(bytes).object();
            const auto kind = object.value(QStringLiteral("kind")).toString();
            if (kind == QLatin1String("error")) {
                code = object.value(QStringLiteral("code")).toString();
                return true;
            }
            if (kind != QLatin1String("source")) return false;
            info.size = QSize(object.value(QStringLiteral("width")).toInt(),
                              object.value(QStringLiteral("height")).toInt());
            info.fps = object.value(QStringLiteral("fps")).toDouble();
            info.duration = object.value(QStringLiteral("duration")).toDouble(-1);
            info.hdr = object.value(QStringLiteral("hdr")).toBool();
            return true;
        });
    if (!result.succeeded || !info.size.isValid()) {
        info.size = {};
        if (!result.cancelled) {
            const auto cause = result.timedOut ? QStringLiteral("timeout") :
                code.isEmpty() ? QStringLiteral("source") : code;
            info.error = failureText(cause);
            info.errorKey = QStringLiteral("processing.") + cause;
        }
    }
    return info;
}

} // namespace detail

PreparedMedia prepareProgressiveMedia(
    const Source& source, native::AnimeJanaiPlan plan, const QSize& sourceSize,
    const QString& directory, const std::atomic_bool& cancelled, const Progress& progress) {
    if (source.processing.family == ProcessingFamily::PreparedNative)
        return {{}, failureText(QStringLiteral("preparedNative")), QStringLiteral("processing.preparedNative")};
    if (source.hdr) return {{}, failureText(QStringLiteral("hdr")), QStringLiteral("processing.hdr")};
    if (plan.enabled && !plan.available)
        return {{}, plan.reason.isEmpty() ? failureText(QStringLiteral("processing")) : plan.reason,
                plan.reasonKey};
    QString backendReasonKey, backendReason;
    if (!validateProcessingStreamPlan(plan, &backendReasonKey, &backendReason))
        return {{}, backendReason, backendReasonKey};
    const auto runtime = runtimeRequest();
    if (runtime.isEmpty()) return {{}, failureText(QStringLiteral("runtime")), QStringLiteral("processing.runtime")};

    const auto nativePipeline = native::nativePipelineFor(plan, sourceSize);
    QJsonArray stages;
    if (!plan.stages.isEmpty()) {
        for (const auto& stage : plan.stages)
            stages.append(QJsonObject{{QStringLiteral("filter"), QString::fromUtf8(stage.filterSpec)},
                                      {QStringLiteral("aji"), stage.kind == native::AnimeJanaiPlanStage::Kind::Aji},
                                      {QStringLiteral("label"), stage.filterLabel}});
    } else if (!nativePipeline.vf.isEmpty()) {
        stages.append(QJsonObject{{QStringLiteral("filter"), nativePipeline.vf},
                                  {QStringLiteral("aji"), plan.requiresAji},
                                  {QStringLiteral("label"), QString::fromLatin1(native::kAnimeJanaiFilterLabel)}});
    }
    if (!source.processing.anime4kId.isEmpty()) {
        QString shaderError;
        const auto shader = anime4k::filterShaderProgramForCandidate(source.processing.anime4kId,
                                                                     {}, &shaderError);
        if (shader.isEmpty()) return {{}, shaderError, QStringLiteral("processing.shaderMissing")};
        const QString path = QDir(directory).filePath(QStringLiteral("finishing-anime4k.glsl"));
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(shader) != shader.size() || !file.commit())
            return {{}, failureText(QStringLiteral("output")), QStringLiteral("processing.output")};
        const int scale = source.processing.anime4kScale;
        if (scale != 1 && scale != 2 && scale != 4) return {{}, failureText(QStringLiteral("processing")), QStringLiteral("processing.processing")};
        const QString filter = QStringLiteral("@mikai_cast_download:format=fmt=nv12,"
            "@mikai_cast_shader:libplacebo=custom_shader_path=") + escapedOption(path) +
            QStringLiteral(":w=iw*%1:h=ih*%1:format=nv12").arg(scale);
        stages.append(QJsonObject{{QStringLiteral("filter"), filter},
                                  {QStringLiteral("aji"), false},
                                  {QStringLiteral("label"), QStringLiteral("mikai_cast_shader")}});
    }
    if (stages.isEmpty()) return {{}, failureText(QStringLiteral("processing")), QStringLiteral("processing.processing")};
    QJsonObject effective = processingEffectiveDescription(source.processing, plan);
    effective.insert(QStringLiteral("colorPolicy"), QStringLiteral("sdr"));
    effective.insert(QStringLiteral("progressive"), true);
    effective.insert(QStringLiteral("streamEncoding"), streamEncodingToJson(source.streamEncoding));
    // The exact selected chain supplies the expected cadence; the preparation
    // receipt can refine it before opening the encoder (especially RIFE).
    double expectedFps = source.sourceFps > 0 ? source.sourceFps : 24;
    if (plan.sourceMatchedChain && plan.sourceMatchedChain->rifeEnabled)
        expectedFps *= double(plan.sourceMatchedChain->rifeFactorNumerator) /
            qMax(1, plan.sourceMatchedChain->rifeFactorDenominator);
    double width = sourceSize.width(), height = sourceSize.height();
    if (plan.sourceMatchedChain && plan.sourceMatchedChain->upscaleEnabled) {
        for (const auto& step : plan.sourceMatchedChain->steps) {
            if (step.resizeHeightBeforeUpscale > 0 && height > 0) {
                width *= double(step.resizeHeightBeforeUpscale) / height;
                height = step.resizeHeightBeforeUpscale;
            } else if (step.resizeFactorBeforeUpscale > 0) {
                width *= step.resizeFactorBeforeUpscale / 100.0;
                height *= step.resizeFactorBeforeUpscale / 100.0;
            }
            width *= qMax(1, step.scaleFactor);
            height *= qMax(1, step.scaleFactor);
        }
    }
    if (!source.processing.anime4kId.isEmpty()) {
        width *= source.processing.anime4kScale;
        height *= source.processing.anime4kScale;
    }
    const QSize expectedSize(qRound(qBound(2.0, width, 32768.0)), qRound(qBound(2.0, height, 32768.0)));
    QJsonObject message{{QStringLiteral("mode"), QStringLiteral("encode")},
                        {QStringLiteral("runtime"), runtime},
                        {QStringLiteral("input"), source.url},
                        {QStringLiteral("position"), std::max(0.0, source.position)},
                        {QStringLiteral("duration"), source.duration},
                        {QStringLiteral("directory"), directory},
                        {QStringLiteral("backend"), int(plan.backend)},
                        {QStringLiteral("requiresAji"), plan.requiresAji},
                        {QStringLiteral("videoEncoder"), videoEncoderName(source.videoEncoder)},
                        {QStringLiteral("streamEncoding"), streamEncodingToJson(source.streamEncoding)},
                        {QStringLiteral("expectedFps"), expectedFps},
                        {QStringLiteral("expectedWidth"), expectedSize.width()},
                        {QStringLiteral("expectedHeight"), expectedSize.height()},
                        {QStringLiteral("hwdec"), plan.requiresAji ? nativePipeline.hwdec : QStringLiteral("no")},
                        {QStringLiteral("backendLibDirs"), strings(plan.backendLibDirs)},
                        {QStringLiteral("stages"), stages},
                        {QStringLiteral("effective"), effective}};
    auto request = processRequest(message, directory);
    ProcessingProgress detail;
    detail.stage = QStringLiteral("starting");
    detail.sourceDurationSeconds = source.duration > source.position ? source.duration - source.position : -1;
    detail.effectiveProcessing = effective;
    QString failure;
    QSet<QString> verifiedSegments;
    qint64 publishedBytes = 0;
    QSet<QString> countedSegments;
    double previousDuration = 0;
    qint64 previousAt = -1;
    QElapsedTimer work, tick;
    work.start();
    tick.start();
    qint64 lastProgress = 0;
    int stageIndex = -1;
    bool completeMessage = false;
    const auto report = [&] {
        if (source.progressDetail) source.progressDetail(detail);
    };
    report();
    progress(PreparationPhase::ApplyingAnimeJanai, -1);
    const auto watch = [&] {
        if (tick.elapsed() < 1000) return true;
        tick.restart();
        if (!enoughSpace(directory)) { failure = QStringLiteral("space"); return false; }
        const qint64 limit = detail.stage == QLatin1String("preparing")
            ? kPreparationTimeout : kProducerStallTimeout;
        if (work.elapsed() - lastProgress > limit) { failure = QStringLiteral("timeout"); return false; }
        return true;
    };
    const auto result = detail::runEncoderProcess(request, cancelled,
        [&](const QByteArray& bytes, const auto& reply) {
            const auto object = QJsonDocument::fromJson(bytes).object();
            const auto kind = object.value(QStringLiteral("kind")).toString();
            if (kind == QLatin1String("error")) {
                failure = object.value(QStringLiteral("code")).toString();
                return true;
            }
            if (kind != QLatin1String("progress") && kind != QLatin1String("manifest")) return false;
            const QString phase = object.value(QStringLiteral("stage")).toString();
            const int currentStage = object.value(QStringLiteral("stageIndex")).toInt(-1);
            if (phase != detail.stage || currentStage != stageIndex) {
                lastProgress = work.elapsed();
                detail.progress = -1;
            }
            detail.stage = phase;
            stageIndex = currentStage;
            const auto duration = object.value(QStringLiteral("duration"));
            if (duration.isDouble() && duration.toDouble() > 0)
                detail.sourceDurationSeconds = duration.toDouble();
            if (object.value(QStringLiteral("effective")).isObject())
                detail.effectiveProcessing = object.value(QStringLiteral("effective")).toObject();
            if (kind == QLatin1String("manifest")) {
                if (!enoughSpace(directory)) {
                    failure = QStringLiteral("space");
                    return false;
                }
                const auto digest = object.value(QStringLiteral("sha256")).toString().toLatin1();
                const bool complete = object.value(QStringLiteral("complete")).toBool();
                Manifest manifest;
                if (!object.value(QStringLiteral("confirmed")).toBool() ||
                    !approvedManifest(directory, digest, &manifest, &failure) ||
                    (complete && !manifest.complete) ||
                    !publishManifest(directory, manifest, complete, &verifiedSegments, &failure))
                    return false;
                detail.processingConfirmed = true;
                detail.producedUntilSeconds = manifest.duration;
                for (const auto& segment : manifest.segments) {
                    if (countedSegments.contains(segment)) continue;
                    countedSegments.insert(segment);
                    publishedBytes += QFileInfo(QDir(directory).filePath(segment)).size();
                }
                if (manifest.duration > 0)
                    detail.bitrateKbps = double(publishedBytes) * 8.0 / (manifest.duration * 1000.0);
                const qint64 now = work.elapsed();
                if (previousAt >= 0 && now > previousAt && manifest.duration > previousDuration) {
                    const double speed = (manifest.duration - previousDuration) * 1000.0 / double(now - previousAt);
                    detail.processingSpeed = detail.processingSpeed < 0 ? speed : .25 * speed + .75 * detail.processingSpeed;
                    const double fps = detail.effectiveProcessing.value(QStringLiteral("output")).toObject()
                        .value(QStringLiteral("measuredFps")).toDouble();
                    if (fps > 0) detail.processingFps = fps * detail.processingSpeed;
                }
                if (manifest.duration > previousDuration) { previousDuration = manifest.duration; previousAt = now; }
                detail.endListCommitted = complete;
                completeMessage |= complete;
                if (complete) detail.sourceFetchComplete = true;
                if (detail.sourceDurationSeconds > 0)
                    detail.progress = int(std::clamp(100.0 * manifest.duration /
                        detail.sourceDurationSeconds, 0.0, complete ? 100.0 : 99.0));
                lastProgress = work.elapsed();
                // The helper cannot overwrite its approval snapshot until the
                // exact bytes have been committed to the public namespace.
                const QJsonObject ack{{QStringLiteral("kind"), QStringLiteral("ack")},
                                      {QStringLiteral("sha256"), QString::fromLatin1(digest)}};
                if (!reply(QJsonDocument(ack).toJson(QJsonDocument::Compact))) return false;
            }
            progress(phase == QLatin1String("preparing") ? PreparationPhase::ApplyingAnimeJanai
                                                        : PreparationPhase::Buffering, -1);
            report();
            return true;
        }, watch);
    // Native/cache leases remain held until the complete helper tree retires.
    const auto publicPath = QDir(directory).filePath(QString::fromLatin1(kStreamPlaylist));
    if (!result.succeeded || !completeMessage || !detail.processingConfirmed ||
        !detail.endListCommitted || !streamHasInitialBuffer(publicPath)) {
        QFile::remove(publicPath);
        if (result.cancelled) return {};
        const auto cause = result.timedOut ? QStringLiteral("timeout") :
            !failure.isEmpty() ? failure : QStringLiteral("output");
        return {{}, failureText(cause), QStringLiteral("processing.") + cause};
    }
    detail.stage = QStringLiteral("complete");
    detail.progress = 100;
    report();
    return {publicPath, {}};

}

namespace {

struct HelperPlan {
    QString input;
    QString directory;
    QString hwdec;
    native::Backend backend = native::Backend::TensorRT;
    bool requiresAji = false;
    VideoEncoder videoEncoder = VideoEncoder::Auto;
    StreamEncoding encoding;
    double fps = 24;
    QSize size;
    double position = 0;
    QJsonArray stages;
    QJsonObject effective;
};

bool decodePlan(const QJsonObject& request, HelperPlan* plan) {
    plan->input = inputArgument(request.value(QStringLiteral("input")).toString());
    plan->directory = request.value(QStringLiteral("directory")).toString();
    plan->hwdec = request.value(QStringLiteral("hwdec")).toString();
    const int backend = request.value(QStringLiteral("backend")).toInt(-1);
    if (backend < int(native::Backend::TensorRT) || backend > int(native::Backend::TensorRTRTX)) return false;
    plan->backend = native::Backend(backend);
    plan->requiresAji = request.value(QStringLiteral("requiresAji")).toBool();
    const auto encoder = parseVideoEncoder(request.value(QStringLiteral("videoEncoder")).toString());
    if (!encoder) return false;
    plan->videoEncoder = *encoder;
    if (!request.value(QStringLiteral("streamEncoding")).isObject() ||
        !parseStreamEncoding(request.value(QStringLiteral("streamEncoding")).toObject(), &plan->encoding)) return false;
    plan->fps = request.value(QStringLiteral("expectedFps")).toDouble();
    plan->size = QSize(request.value(QStringLiteral("expectedWidth")).toInt(), request.value(QStringLiteral("expectedHeight")).toInt());
    if (!std::isfinite(plan->fps) || plan->fps <= 0 || plan->fps > 240 || !plan->size.isValid() ||
        plan->size.width() < 2 || plan->size.height() < 2) return false;
    plan->position = request.value(QStringLiteral("position")).toDouble();
    plan->stages = request.value(QStringLiteral("stages")).toArray();
    plan->effective = request.value(QStringLiteral("effective")).toObject();
    if (plan->input.isEmpty() || !std::isfinite(plan->position) || plan->position < 0 ||
        plan->stages.isEmpty() || plan->stages.size() > 64 ||
        QFileInfo(plan->directory).canonicalFilePath() != QFileInfo(QDir::currentPath()).canonicalFilePath())
        return false;
    int nativeStages = 0;
    bool previousShader = false;
    for (const auto& entry : plan->stages) {
        if (!entry.isObject()) return false;
        const auto object = entry.toObject();
        const auto filter = object.value(QStringLiteral("filter")).toString();
        if (filter.isEmpty() || filter.contains(QLatin1Char('\n')) ||
            filter.contains(QStringLiteral(":stream-mode="))) return false;
        const bool aji = object.value(QStringLiteral("aji")).toBool();
        if (aji) {
            // No cross-backend substitution at a software/hardware boundary.
            // The selected pinned runtime has no standalone D3D11 upload path.
            if (previousShader && !native::isTensorRtFamily(plan->backend)) return false;
            ++nativeStages;
            if (object.value(QStringLiteral("label")).toString().isEmpty()) return false;
        }
        previousShader = !aji;
    }
    if (plan->requiresAji != (nativeStages > 0)) return false;
    return plan->hwdec == (plan->requiresAji
        ? (native::isTensorRtFamily(plan->backend) ? QStringLiteral("nvdec") : QStringLiteral("d3d11va"))
        : QStringLiteral("no"));
}

struct NativeSignals {
    int active = 0;
    double fps = 0;
    bool building = false;
    bool failed = false;
    bool encoderFailed = false;
    bool backendSubstituted = false;
    bool hardwareEncode = false;
    QJsonArray receipts;
};

void observeLog(const mpv_event_log_message& log, NativeSignals* observations,
                native::Backend expectedBackend) {
    const QString line = QString::fromUtf8(log.text ? log.text : "").trimmed();
    const QString prefix = QString::fromUtf8(log.prefix ? log.prefix : "").toLower();
    if (line.startsWith(QLatin1String("AJN_STREAM_V1 "))) {
        const auto fields = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.size() != 10) { observations->failed = true; return; }
        // V1 reports the actual frame/device interop family. It does not
        // distinguish TensorRT-RTX from classic TensorRT; the pinned dispatcher's
        // config-aware policy explicitly refuses RTX streaming before creation.
        const QString expectedFamily = native::isTensorRtFamily(expectedBackend)
            ? QStringLiteral("TensorRT") : QStringLiteral("DirectML");
        if (fields.at(2) != expectedFamily) {
            observations->backendSubstituted = true;
            observations->failed = true;
            return;
        }
        const auto state = fields.at(1);
        if (state == QLatin1String("active")) {
            ++observations->active;
            observations->fps = fields.last().toDouble();
            QJsonObject receipt{{QStringLiteral("backend"), fields.at(2)},
                {QStringLiteral("slot"), fields.at(3).toInt()},
                {QStringLiteral("inputWidth"), fields.at(4).toInt()},
                {QStringLiteral("inputHeight"), fields.at(5).toInt()},
                {QStringLiteral("outputWidth"), fields.at(6).toInt()},
                {QStringLiteral("outputHeight"), fields.at(7).toInt()},
                {QStringLiteral("rife"), fields.at(8) == QLatin1String("1")},
                {QStringLiteral("fps"), observations->fps}};
            // These are observed semantic tuples, not invented per-stage IDs.
            // Reinitializing one filter cannot manufacture another stage receipt.
            if (!observations->receipts.contains(receipt) && observations->receipts.size() < 64)
                observations->receipts.append(receipt);
        } else if (state == QLatin1String("building")) {
            observations->building = true;
        } else {
            observations->failed = true;
        }
    }
    const QString lower = line.toLower();
    if (lower.contains(QStringLiteral("encoding hardware frames directly: cuda[")))
        observations->hardwareEncode = true;
    if (lower.contains(QStringLiteral("using tensorrt instead")) ||
        lower.contains(QStringLiteral("falling back to tensorrt"))) observations->backendSubstituted = true;
    if (log.log_level <= MPV_LOG_LEVEL_ERROR) {
        // Retry only video-encoder initialization, never inference, shader,
        // decoder, audio-encoder or muxer errors.
        const bool encoder = prefix.contains(QLatin1String("vo/lavc")) ||
            prefix.contains(QLatin1String("ffmpeg/video")) ||
            lower.contains(QLatin1String("h264_nvenc")) || lower.contains(QLatin1String("libx264"));
        if (encoder) observations->encoderFailed = true;
        else observations->failed = true;
    }
}

int sourceProbe(const QString& input) {
    auto options = baseOptions(input);
    options.insert(options.end(), {{"vo", "null"}, {"audio", "no"},
                                   {"pause", "yes"}, {"hwdec", "no"}});
    MpvHandle handle(options);
    const auto api = MpvApi::instance().functions();
    api.requestLogMessages(handle.get(), "error");
    if (!load(handle, input)) return helperFailure("source");
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < 20000) {
        const auto* event = api.waitEvent(handle.get(), 0.05);
        if (event && event->event_id == MPV_EVENT_END_FILE) return helperFailure("source");
        const int width = int(number(handle, "video-params/w", 0));
        const int height = int(number(handle, "video-params/h", 0));
        if (width <= 0 || height <= 0) continue;
        const auto transfer = string(handle, "video-params/gamma").toLower();
        const bool hdr = transfer == QLatin1String("pq") || transfer == QLatin1String("hlg") ||
                         transfer == QLatin1String("smpte2084") || transfer == QLatin1String("arib-std-b67");
        const double fps = number(handle, "container-fps", 0);
        const double duration = number(handle, "duration");
        return emitMessage({{QStringLiteral("kind"), QStringLiteral("source")},
                            {QStringLiteral("width"), width}, {QStringLiteral("height"), height},
                            {QStringLiteral("fps"), fps}, {QStringLiteral("duration"), duration},
                            {QStringLiteral("hdr"), hdr}}) ? 0 : 1;
    }
    return helperFailure("timeout");
}

bool prepareStage(HelperPlan& plan, int index, QString* failure) {
    emitMessage({{QStringLiteral("kind"), QStringLiteral("progress")},
                 {QStringLiteral("stage"), QStringLiteral("preparing")},
                 {QStringLiteral("stageIndex"), index}});
    auto options = baseOptions(plan.input);
    // Encoding to the null muxer supplies the same decode/device factory as
    // the final encoder. stream-mode=prepare retains its first frame, and no
    // preparation output can enter the job's public media namespace.
    options.insert(options.end(), {{"audio", "no"}, {"hwdec", option(plan.hwdec)},
        {"hwdec-codecs", "all"}, {"o", option(QProcess::nullDevice())}, {"of", "null"},
        {"ovc", "rawvideo"}, {"vf", option(detail::progressiveEncoderFilters(plan.stages, index))}});
    if (plan.position > 0) {
        options.emplace_back("start", option(QString::number(plan.position, 'f', 6)));
        options.emplace_back("hr-seek", "yes");
    }
    MpvHandle handle(options);
    const auto api = MpvApi::instance().functions();
    api.requestLogMessages(handle.get(), "v");
    if (!load(handle, plan.input)) { *failure = QStringLiteral("source"); return false; }
    int expected = 0;
    for (int i = 0; i <= index; ++i)
        expected += plan.stages.at(i).toObject().value(QStringLiteral("aji")).toBool() ? 1 : 0;
    NativeSignals observations;
    detail::ProgressiveDecoderObservation decoder(plan.backend);
    bool ended = false, sourceFailed = false;
    const auto eventReceived = [&](const mpv_event* event) {
        if (!event) return;
        if (event->event_id == MPV_EVENT_LOG_MESSAGE && event->data)
            observeLog(*static_cast<const mpv_event_log_message*>(event->data), &observations, plan.backend);
        else if (event->event_id == MPV_EVENT_QUEUE_OVERFLOW)
            observations.failed = true;
        else if ((event->event_id == MPV_EVENT_VIDEO_RECONFIG ||
                  event->event_id == MPV_EVENT_PLAYBACK_RESTART) &&
                 number(handle, "video-out-params/w", 0) > 0)
            decoder.observe(decoderObservation(handle));
        else if (event->event_id == MPV_EVENT_END_FILE && event->data) {
            const auto& end = *static_cast<const mpv_event_end_file*>(event->data);
            sourceFailed |= end.reason != MPV_END_FILE_REASON_EOF || end.error < 0;
            ended = true;
        }
    };
    const auto bad = [&] {
        return observations.failed || observations.backendSubstituted ||
               observations.encoderFailed || sourceFailed;
    };
    QElapsedTimer elapsed, poll;
    elapsed.start();
    poll.start();
    while (elapsed.elapsed() < kPreparationTimeout) {
        eventReceived(api.waitEvent(handle.get(), 0.05));
        if (bad()) { *failure = QStringLiteral("preparation"); return false; }
        if (observations.active >= expected) {
            decoder.observe(decoderObservation(handle));
            // A property read may race decoder retirement before END_FILE is
            // delivered. Resolve already-queued errors/EOF before admitting.
            for (;;) {
                const auto* event = api.waitEvent(handle.get(), 0);
                if (!event || event->event_id == MPV_EVENT_NONE) break;
                eventReceived(event);
            }
            if (bad()) { *failure = QStringLiteral("preparation"); return false; }
            const auto readiness = decoder.readiness(ended && !sourceFailed);
            if (readiness == detail::DecoderReadiness::Ready) {
                if (observations.fps > 0 && observations.fps <= 240) plan.fps = observations.fps;
                return true;
            }
            if (readiness == detail::DecoderReadiness::Failed) {
                *failure = QStringLiteral("decoder");
                return false;
            }
        }
        if (decoder.readiness(false) == detail::DecoderReadiness::Failed) {
            *failure = QStringLiteral("decoder");
            return false;
        }
        if (ended) { *failure = QStringLiteral("preparation"); return false; }
        if (observations.building && poll.elapsed() > 100) {
            poll.restart();
            for (int i = 0; i <= index; ++i) {
                const auto stage = plan.stages.at(i).toObject();
                if (!stage.value(QStringLiteral("aji")).toBool()) continue;
                const auto bytes = stage.value(QStringLiteral("label")).toString().toUtf8();
                const char* args[] = {"vf-command", bytes.constData(), "poll", "", nullptr};
                api.command(handle.get(), args);
            }
        }
    }
    *failure = QStringLiteral("timeout");
    return false;
}

enum class Attempt { Complete, EncoderUnavailable, Failed };

Attempt encodeAttempt(const HelperPlan& plan, const QString& encoder, bool hardwareOutput,
                      const std::shared_ptr<ApprovalControl>& approval, QString* failure) {
    auto options = baseOptions(plan.input);
    const auto playlist = QDir(plan.directory).filePath(QString::fromLatin1(kPrivatePlaylist));
    const auto segments = QDir(plan.directory).filePath(QString::fromLatin1(kStreamSegmentPattern));
    const auto& encoding = plan.encoding;
    const int capFps = streamDeliveryFps(encoding);
    const double fps = capFps > 0 ? std::min(plan.fps, double(capFps)) : plan.fps;
    const auto size = streamDeliverySize(encoding, plan.size);
    const int gop = streamGop(fps, encoding.segmentSeconds);
    const int maxRate = streamBitrate(encoding, size.width(), size.height(), fps);
    const bool nvenc = encoder == QLatin1String("h264_nvenc");
    QString encoderOptions = QStringLiteral("preset=%1,g=%2,keyint_min=%2,bf=%3,maxrate=%4,bufsize=%5")
        .arg(streamPreset(encoding, nvenc)).arg(gop).arg(streamBFrames(encoding))
        .arg(maxRate * 1000).arg(maxRate * 2000);
    if (nvenc)
        encoderOptions += QStringLiteral(",rc=vbr,cq=%1,b=0,rc-lookahead=0,multipass=disabled,forced-idr=1,no-scenecut=1")
            .arg(streamQuality(encoding));
    else {
        encoderOptions += QStringLiteral(",crf=%1,sc_threshold=0").arg(streamQuality(encoding));
        if (encoding.cpuThreads > 0) encoderOptions += QStringLiteral(",threads=%1").arg(encoding.cpuThreads);
        if (encoding.preset == QLatin1String("speed")) encoderOptions += QStringLiteral(",tune=zerolatency");
        else encoderOptions += QStringLiteral(",rc-lookahead=0");
    }
    QString filters = detail::progressiveEncoderFilters(plan.stages, -1, hardwareOutput);
    // A bounded delivery profile changes the encoded output, not the immutable
    // native graph. Keep the CPU boundary explicit for this post-filter.
    if (encoding.delivery != QLatin1String("native")) {
        const QSize bound = encoding.delivery == QLatin1String("720p30") ? QSize(1280,720) :
            encoding.delivery == QLatin1String("4k60") ? QSize(3840,2160) : QSize(1920,1080);
        QString graph = QStringLiteral("scale=w='min(iw,%1)':h='min(ih,%2)':force_original_aspect_ratio=decrease:force_divisible_by=2")
            .arg(bound.width()).arg(bound.height());
        if (capFps > 0 && plan.fps > capFps + .01)
            graph += QStringLiteral(",fps=%1").arg(capFps);
        filters += QStringLiteral(",@mikai_delivery:lavfi=graph=") + escapedOption(graph);
    }
    options.insert(options.end(), {
        {"hwdec", option(plan.hwdec)}, {"hwdec-codecs", "all"},
        {"o", option(playlist)}, {"of", "hls"},
        {"ofopts", option(QStringLiteral("hls_time=%1,hls_list_size=0,hls_playlist_type=event,"
             "hls_flags=independent_segments+temp_file,hls_segment_filename=").arg(encoding.segmentSeconds) + escapedOption(segments))},
        {"ovc", option(encoder)}, {"ovcopts", option(encoderOptions)},
        {"oac", "aac"}, {"oacopts", "b=192000"}, {"audio-channels", "stereo"},
        {"vf", option(filters)}});
    if (hardwareOutput) options.emplace_back("ovc-hwframes", "yes");
    if (plan.position > 0) {
        options.emplace_back("start", option(QString::number(plan.position, 'f', 6)));
        options.emplace_back("hr-seek", "yes");
    }
    auto handleOwner = std::make_unique<MpvHandle>(options);
    auto& handle = *handleOwner;
    const auto api = MpvApi::instance().functions();
    api.requestLogMessages(handle.get(), "v");
    if (!load(handle, plan.input)) { *failure = QStringLiteral("source"); return Attempt::Failed; }
    NativeSignals observations;
    detail::ProgressiveDecoderObservation decoder(plan.backend);
    bool confirmed = false, ended = false, shutdown = false, sourceFailed = false;
    double duration = -1;
    QJsonObject effective = plan.effective;
    effective.insert(QStringLiteral("videoEncoder"), encoder);
    effective.insert(QStringLiteral("streamEncoding"), streamEncodingToJson(encoding));
    effective.insert(QStringLiteral("gopFrames"), gop);
    effective.insert(QStringLiteral("maxBitrateKbps"), maxRate);
    effective.insert(QStringLiteral("hardwareFrames"), false);
    QElapsedTimer reporting;
    reporting.start();
    QSet<QString> checkedSegments;
    QByteArray lastOffered;
    const auto observeOutput = [&] {
        const auto output = observedOutput(handle, encoding.delivery == QLatin1String("native")
            ? observations.fps : 0);
        effective.insert(QStringLiteral("hardwareFrames"), observations.hardwareEncode);
        if (output.value(QStringLiteral("width")).toInt() > 0) {
            effective.insert(QStringLiteral("output"), output);
            if (plan.requiresAji) {
                decoder.observe(decoderObservation(handle));
                if (!decoder.verifiedDecoder().isEmpty())
                    effective.insert(QStringLiteral("decoder"), decoder.verifiedDecoder());
            } else {
                const auto actualDecoder = string(handle, "hwdec-current");
                if (!actualDecoder.isEmpty())
                    effective.insert(QStringLiteral("decoder"), actualDecoder);
            }
        }
        const double currentDuration = number(handle, "duration");
        if (currentDuration > plan.position) duration = currentDuration - plan.position;
    };
    const auto eventReceived = [&](const mpv_event* event) {
        if (!event) return;
        if (event->event_id == MPV_EVENT_LOG_MESSAGE && event->data)
            observeLog(*static_cast<const mpv_event_log_message*>(event->data), &observations, plan.backend);
        else if (event->event_id == MPV_EVENT_QUEUE_OVERFLOW)
            observations.failed = true;
        else if (event->event_id == MPV_EVENT_VIDEO_RECONFIG ||
                 event->event_id == MPV_EVENT_PLAYBACK_RESTART)
            observeOutput();
        else if (event->event_id == MPV_EVENT_END_FILE && event->data) {
            const auto& end = *static_cast<const mpv_event_end_file*>(event->data);
            sourceFailed |= end.reason != MPV_END_FILE_REASON_EOF || end.error < 0;
            ended = true;
        } else if (event->event_id == MPV_EVENT_SHUTDOWN) {
            shutdown = true;
        }
    };
    const auto drain = [&] {
        for (;;) {
            const auto* event = api.waitEvent(handle.get(), 0);
            if (!event || event->event_id == MPV_EVENT_NONE) break;
            eventReceived(event);
        }
    };
    const auto bad = [&] {
        return observations.failed || observations.backendSubstituted ||
               observations.encoderFailed || sourceFailed ||
               (plan.requiresAji && decoder.readiness(false) == detail::DecoderReadiness::Failed);
    };
    const auto failedAttempt = [&] {
        if (observations.failed || observations.backendSubstituted) {
            *failure = QStringLiteral("processing");
            return Attempt::Failed;
        }
        if (plan.requiresAji && decoder.readiness(false) == detail::DecoderReadiness::Failed) {
            *failure = QStringLiteral("decoder");
            return Attempt::Failed;
        }
        if (observations.encoderFailed) {
            *failure = QStringLiteral("encoder");
            return confirmed ? Attempt::Failed : Attempt::EncoderUnavailable;
        }
        *failure = QStringLiteral("source");
        return Attempt::Failed;
    };
    enum class Approval { Published, Deferred, Failed };
    const auto approve = [&](const Manifest& snapshot, bool complete) {
        // Snapshot bytes/closed segments are observed BEFORE the log drain.
        // The pinned filter emits bypass/failure synchronously before enqueueing
        // its frame. If such a frame reached this closed segment, its log is
        // already queued. Overflow invalidates the proof rather than losing it.
        for (const auto& segment : snapshot.segments) {
            if (checkedSegments.contains(segment)) continue;
            if (!detail::segmentHasH264Video(QDir(plan.directory).filePath(segment))) {
                *failure = QStringLiteral("output");
                return Approval::Failed;
            }
            checkedSegments.insert(segment);
        }
        drain();
        if (bad() || (plan.requiresAji && observations.active == 0)) return Approval::Failed;
        if (plan.requiresAji) {
            const auto readiness = decoder.readiness(ended && !sourceFailed);
            if (readiness == detail::DecoderReadiness::Pending) {
                // Decoder teardown can be visible before the clean EOF event.
                // Keep the last verified identity, but expose no new segment
                // while that lifetime transition is unresolved.
                return Approval::Deferred;
            }
            if (readiness == detail::DecoderReadiness::Failed) {
                *failure = QStringLiteral("decoder");
                return Approval::Failed;
            }
        }
        effective.insert(QStringLiteral("hardwareFrames"), observations.hardwareEncode);
        effective.insert(QStringLiteral("nativeProcessingConfirmed"), true);
        effective.insert(QStringLiteral("nativeObservations"), observations.receipts);
        if (!approval->offer(plan.directory, snapshot, effective, duration, complete)) {
            *failure = QStringLiteral("output");
            return Approval::Failed;
        }
        confirmed = true;
        lastOffered = snapshot.bytes;
        return Approval::Published;
    };
    emitMessage({{QStringLiteral("kind"), QStringLiteral("progress")},
                 {QStringLiteral("stage"), QStringLiteral("processing")},
                 {QStringLiteral("effective"), effective}});
    while (!ended && !shutdown) {
        eventReceived(api.waitEvent(handle.get(), 0.05));
        if (bad()) return failedAttempt();
        if (reporting.elapsed() < 250 && !ended) continue;
        reporting.restart();
        observeOutput();
        if (bad()) return failedAttempt();
        Manifest snapshot;
        if (approval->available() &&
            readManifest(plan.directory, QString::fromLatin1(kPrivatePlaylist), &snapshot) &&
            snapshot.bytes != lastOffered) {
            if (approve(snapshot, false) == Approval::Failed)
                return bad() ? failedAttempt() : Attempt::Failed;
        }
        if (!emitMessage({{QStringLiteral("kind"), QStringLiteral("progress")},
                          {QStringLiteral("stage"), QStringLiteral("processing")},
                          {QStringLiteral("duration"), duration},
                          {QStringLiteral("effective"), effective}})) return Attempt::Failed;
    }
    if (!ended || sourceFailed) { *failure = QStringLiteral("source"); return Attempt::Failed; }
    // EOF does not flush the muxer by itself. Quit flushes it while the client
    // remains alive, so late encoder/filter errors can still be drained.
    const char* quit[] = {"quit", nullptr};
    if (!shutdown && api.command(handle.get(), quit) < 0) {
        *failure = QStringLiteral("output");
        return Attempt::Failed;
    }
    QElapsedTimer flushing;
    flushing.start();
    while (!shutdown && flushing.elapsed() < 30000) {
        eventReceived(api.waitEvent(handle.get(), 0.05));
        if (bad()) return failedAttempt();
    }
    if (!shutdown || !approval->waitForAck()) {
        *failure = QStringLiteral("timeout");
        return Attempt::Failed;
    }
    Manifest finalManifest;
    if (!readManifest(plan.directory, QString::fromLatin1(kPrivatePlaylist), &finalManifest) ||
        !finalManifest.complete) {
        *failure = QStringLiteral("output");
        return Attempt::Failed;
    }
    if (duration > 0 && finalManifest.duration + std::max(2.0, 0.02 * duration) < duration) {
        *failure = QStringLiteral("source");
        return Attempt::Failed;
    }
    if (approve(finalManifest, true) != Approval::Published)
        return bad() ? failedAttempt() : Attempt::Failed;
    if (!approval->waitForAck()) {
        *failure = QStringLiteral("timeout");
        return Attempt::Failed;
    }
    handleOwner.reset();
    return Attempt::Complete;
}

} // namespace

int runProgressiveEncoderHelper() {
    QByteArray bytes;
    const auto approval = std::make_shared<ApprovalControl>();
    if (!detail::readEncoderRequest(&bytes) ||
        !detail::monitorEncoderParent([approval](const QByteArray& message) {
            return approval->accept(message);
        })) return 2;
    const auto request = QJsonDocument::fromJson(bytes).object();
    if (!loadRequestedRuntime(request.value(QStringLiteral("runtime")).toObject()))
        return helperFailure("runtime");
    try {
        const auto mode = request.value(QStringLiteral("mode")).toString();
        if (mode == QLatin1String("probe")) {
            const auto input = inputArgument(request.value(QStringLiteral("input")).toString());
            return input.isEmpty() ? helperFailure("source") : sourceProbe(input);
        }
        if (mode != QLatin1String("encode")) return helperFailure("processing");
        HelperPlan plan;
        if (!decodePlan(request, &plan)) return helperFailure("processing");
        QStringList backendDirectories;
        for (const auto& value : request.value(QStringLiteral("backendLibDirs")).toArray()) {
            if (!value.isString()) return helperFailure("runtime");
            backendDirectories.append(value.toString());
        }
        native::preloadAnimeJanaiBackendLibs(backendDirectories);
        QString failure;
        QStringList encoders;
        const QSize deliverySize = streamDeliverySize(plan.encoding, plan.size);
        const bool withinNvencH264Limit = deliverySize.width() <= 4096 && deliverySize.height() <= 4096;
        if (plan.videoEncoder != VideoEncoder::Cpu &&
            (plan.videoEncoder == VideoEncoder::Nvenc || withinNvencH264Limit) &&
            encoderAvailable(QStringLiteral("h264_nvenc")))
            encoders.append(QStringLiteral("h264_nvenc"));
        if (plan.videoEncoder != VideoEncoder::Nvenc && encoderAvailable(QStringLiteral("libx264")))
            encoders.append(QStringLiteral("libx264"));
        if (encoders.isEmpty()) return helperFailure("encoder");
        // The final native preparation already traverses all earlier stages.
        // Do not reopen the source and create a CUDA context per stage.
        int lastNative = -1;
        for (int i = 0; i < plan.stages.size(); ++i)
            if (plan.stages.at(i).toObject().value(QStringLiteral("aji")).toBool()) lastNative = i;
        if (lastNative >= 0 && !prepareStage(plan, lastNative, &failure))
            return helperFailure(failure.toLatin1().constData());
        bool succeeded = false;
        for (const auto& encoder : encoders) {
            const bool direct = encoder == QLatin1String("h264_nvenc") && plan.requiresAji &&
                native::isTensorRtFamily(plan.backend) &&
                plan.stages.last().toObject().value(QStringLiteral("aji")).toBool() &&
                plan.encoding.delivery == QLatin1String("native");
            for (const bool hardware : direct ? QVector<bool>{true, false} : QVector<bool>{false}) {
                const auto result = encodeAttempt(plan, encoder, hardware, approval, &failure);
                if (result == Attempt::Complete) { succeeded = true; break; }
                if (result != Attempt::EncoderUnavailable) return helperFailure(failure.toLatin1().constData());
                // Retry only the compression path before any public media. An
                // explicit NVENC choice may retry software frames, not x264.
                const auto files = QDir(plan.directory).entryInfoList(
                    {QStringLiteral("encoder.m3u8*"), QStringLiteral("segment-*.ts*")}, QDir::Files);
                for (const auto& file : files)
                    if (file.isSymLink() || !QFile::remove(file.absoluteFilePath()))
                        return helperFailure("output");
            }
            if (succeeded) break;
        }
        if (!succeeded) return helperFailure("encoder");
        return 0;
    } catch (const MpvError& error) {
        // MpvError generated by our wrapper contains option/property names and
        // numeric API diagnostics, never the input URL or the option value.
        std::fprintf(stderr, "Progressive core: %s\n", error.what());
        return helperFailure("runtime");
    } catch (const std::exception&) {
        return helperFailure("processing");
    }
}

} // namespace mplayer::cast
