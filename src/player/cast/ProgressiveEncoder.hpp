#pragma once

#include "CastPreparation.hpp"
#include "native/prepare/NativePreparationContext.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QSize>
#include <memory>
#include <optional>

namespace mplayer::cast {

inline constexpr char kProgressiveEncoderFlag[] = "--mikai-internal-hls-encoder";

// The app supplies only its GUI-free canonical admission assembler. The
// observation belongs to this encoder's source/core, not to another player.
// ownership remains in the parent until the complete helper tree has retired.
struct PreparedProcessingAdmission {
    QJsonObject command;
    std::shared_ptr<void> ownership;
    QJsonObject effectiveProcessing;
};
using PreparedProcessingResolver = std::function<std::optional<PreparedProcessingAdmission>(
    const ProcessingSelection&, const native::NativePreparationContext&,
    const QString& requestId, quint64 revision, quint64 sourceEpoch,
    QString* reasonKey, QString* reason)>;

void setPreparedProcessingResolver(PreparedProcessingResolver resolver);

// Blocking worker API. The public receiver.m3u8 appears while work continues,
// after verified native/shader processing and a real H.264 segment are observed.
// plan and all its leases remain alive through helper process-tree retirement.
PreparedMedia prepareProgressiveMedia(
    const Source& source, native::AnimeJanaiPlan plan, const QSize& sourceSize,
    const QString& directory, const std::atomic_bool& cancelled, const Progress& progress);

// Called only by the internal early command-line dispatch, after constructing
// QCoreApplication and before GUI settings, runtime discovery or maintenance.
// The selected runtime identity and canonical plan arrive over the private pipe.
int runProgressiveEncoderHelper();

namespace detail {
// A missing property can precede the queued clean EOF event. Keep actual
// decoder proof, but withhold new media until the decoder returns or EOF is
// confirmed. A live software/wrong-backend decoder is a permanent failure.
enum class DecoderReadiness { Pending, Ready, Failed };
class ProgressiveDecoderObservation {
public:
    explicit ProgressiveDecoderObservation(native::Backend backend) : backend_(backend) {}
    void observe(const std::optional<QString>& actualDecoder);
    DecoderReadiness readiness(bool cleanEof) const;
    const QString& verifiedDecoder() const { return verifiedDecoder_; }

private:
    native::Backend backend_;
    QString verifiedDecoder_;
    bool unavailable_ = true;
    bool invalid_ = false;
};

// Compile already-admitted canonical stages for the private helper. The same
// transport boundaries are used during engine preparation and final encoding.
QString progressiveEncoderFilters(const QJsonArray& stages, int preparing = -1,
                                  bool hardwareOutput = false);

struct ProgressiveSourceInfo {
    QSize size;
    double fps = 0;
    double duration = -1;
    bool hdr = false;
    QString error;
    QString errorKey;
};
// Metadata is read through the same isolated private-pipe transport. In
// particular, a signed HTTP URL is never placed in an FFprobe command line.
ProgressiveSourceInfo inspectProgressiveSource(const Source& source,
    const QString& directory, const std::atomic_bool& cancelled);
// A manifest and an exit code can both look successful after an audio-only
// encoder failure. Require actual H.264 PES picture data before publication.
bool segmentHasH264Video(const QString& file);
// Validate relative segment ownership and publish a complete playlist atomically.
// Never expose a playlist before the selected processing has been confirmed.
bool publishEncoderPlaylist(const QString& directory, bool processingConfirmed,
                            QString* error = nullptr, bool endListCommitted = false);
// Rejects an absent, changed or unapproved helper snapshot. The caller only
// acknowledges its digest after the exact verified bytes are published.
bool publishApprovedEncoderPlaylist(const QString& directory, const QByteArray& digest,
                                    bool processingConfirmed, bool endListCommitted,
                                    QString* error = nullptr);
}

} // namespace mplayer::cast
