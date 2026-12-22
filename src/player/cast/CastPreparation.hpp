#pragma once

#include "../native/components/AnimeJanaiRuntime.hpp"
#include "ProcessingSelection.hpp"
#include <QString>
#include <QJsonObject>
#include <QSize>
#include <optional>
#include <atomic>
#include <functional>

class QUrl;

namespace mplayer::cast {

enum class VideoMode { OriginalMp4, Compatible, AnimeJanai };

// Output compression is deliberately independent of the neural backend.
enum class VideoEncoder { Auto, Cpu, Nvenc };
QString videoEncoderName(VideoEncoder encoder);
std::optional<VideoEncoder> parseVideoEncoder(const QString& name);

// Immutable transport settings. These affect compression and delivery only,
// not the selected ONNX graph or its runtime/cache identity.
struct StreamEncoding {
    QString preset = QStringLiteral("balanced");
    int quality = -1; // use the profile default
    int maxBitrateKbps = 0; // automatic ceiling
    int segmentSeconds = 2;
    int cpuThreads = 0; // automatic
    QString delivery = QStringLiteral("native");
};
QJsonObject streamEncodingToJson(const StreamEncoding& settings);
bool parseStreamEncoding(const QJsonObject& object, StreamEncoding* settings);
int streamQuality(const StreamEncoding& settings);
int streamGop(double fps, int segmentSeconds);
int streamBitrate(const StreamEncoding& settings, int width, int height, double fps);
QString streamPreset(const StreamEncoding& settings, bool nvenc);
int streamBFrames(const StreamEncoding& settings);
QSize streamDeliverySize(const StreamEncoding& settings, QSize input);
int streamDeliveryFps(const StreamEncoding& settings);

struct ProcessingProgress {
    QString stage;
    int progress = -1;
    double sourceDurationSeconds = -1;
    double producedUntilSeconds = -1;
    double processingFps = -1;
    double processingSpeed = -1;
    double bitrateKbps = -1;
    std::optional<bool> sourceFetchComplete;
    bool processingConfirmed = false;
    bool endListCommitted = false;
    QJsonObject effectiveProcessing;
};

struct Source {
    QString url;
    QString title{};
    double duration = 0;
    double position = 0;
    native::AnimeJanaiPlan animeJanai{};
    bool hdr = false;
    QString cataloguePreset{}; // Legacy built-in selection; migrated to processing below.
    ProcessingSelection processing{};
    ProcessingRuntime processingRuntime{};
    // Worker callback: capture immutable/shared job state, never a GUI object.
    std::function<void(const ProcessingProgress&)> progressDetail{};
    std::shared_ptr<const native::AnimeJanaiConfig> processingConfig{};
    VideoEncoder videoEncoder = VideoEncoder::Auto;
    StreamEncoding streamEncoding{};
    double sourceFps = 0;
    // -1 = container default (first audio track), -2 = explicit Audio Off, >= 0 = 0-based audio stream index.
    int audioTrackIndex = -1;
};

struct PreparedMedia {
    QString path;
    QString error;
    QString errorKey{};
};

enum class PreparationPhase { Starting, Downloading, ApplyingAnimeJanai, Converting, Buffering };

using Progress = std::function<void(PreparationPhase, int percent)>;

QString localMp4(const QString& source);
bool supportsProgressiveProcessing(const native::AnimeJanaiPlan& plan);
PreparedMedia prepareMedia(const Source& source, VideoMode mode, const QString& directory,
                           const std::atomic_bool& cancelled, const Progress& progress);

namespace detail {

// Blocking worker-only operation. The app-owned archive is size/SHA-256 checked
// on every reuse; a cancellation-aware cross-process lock remains held while
// consume reads/extracts it. Extracted media and tools stay in the caller's job
// directory. Exposed here so contracts can use a tiny local pinned fixture.
bool withCachedArchive(const QUrl& url, const QString& name, qint64 expectedBytes,
                       const QString& sha256, const std::atomic_bool& cancelled,
                       const std::function<bool(const QString&)>& consume,
                       QString* error = nullptr);

} // namespace detail

} // namespace mplayer::cast
