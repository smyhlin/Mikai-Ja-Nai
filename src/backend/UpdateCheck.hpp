#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>
#include <optional>

class QNetworkRequest;

namespace mikai::backend {

enum class UpdateCheckStatus { UpdateAvailable, UpToDate, Failed };

enum class UpdateCheckErrorKind {
    None,
    Offline,
    Timeout,
    RateLimited,
    NoReleasePublished,
    HttpError,
    InvalidResponse,
};

enum class UpdateChannel { Stable, Nightly };

UpdateChannel parseUpdateChannel(const QString& value);
QString updateChannelName(UpdateChannel channel);

enum class InstallKind {
    WindowsInstaller,
    WindowsPortable,
    LinuxAppImage,
    LinuxTarball,
    SystemPackage,
    Unknown,
};

struct UpdateAsset {
    QString name;
    qint64 id = 0;
    qint64 size = 0;
};

struct UpdateCheckResult {
    UpdateCheckStatus status = UpdateCheckStatus::Failed;
    UpdateCheckErrorKind errorKind = UpdateCheckErrorKind::None;
    QString errorDetail;
    QString version;
    QUrl releaseUrl;
    QString tagName;
    QVector<UpdateAsset> assets;
    UpdateChannel channel = UpdateChannel::Stable;
    QString commitSha;
};

enum class UpdateInstallBlock { None, ChannelChanged, ManagedExternally, MissingPackage, MissingChecksums };

struct UpdateOfferDecision {
    UpdateInstallBlock block;
    bool automaticallyDownload;
};

struct StagedUpdate {
    QString stagedPath;
    QString stagingDir;
    QString assetName;
    QString version;
    InstallKind installKind = InstallKind::Unknown;
};

// Blocking network access: call only from a worker thread.
UpdateCheckResult checkForUpdates(const QString& currentVersion,
                                  UpdateChannel channel = UpdateChannel::Stable,
                                  const QString& currentBuildRevision = {},
                                  bool allowChannelSwitch = false);

// Deterministic parsers used by tests and the network implementation.
UpdateCheckResult parseLatestReleaseResponse(const QByteArray& response,
                                            const QString& currentVersion);
UpdateCheckResult parseNightlyReleaseResponse(const QByteArray& response,
                                              const QString& currentBuildRevision,
                                              bool allowChannelSwitch = false);
UpdateCheckResult parseNightlyReleaseListResponse(const QByteArray& response,
                                                   const QString& currentBuildRevision = {},
                                                   bool allowChannelSwitch = false);

// Detect how the current binary was installed so we only self-update writable
// installs and refuse to overwrite system-managed packages (/usr, /opt, etc.).
InstallKind detectInstallKind(const QString& applicationFilePath = {},
                              const QString& appImageEnv = {});
bool isSelfUpdatable(InstallKind kind);

// Decide what can be offered without downloading any assets. Staging still
// selects and verifies the uniquely checksummed package from the same offer.
UpdateOfferDecision decideUpdateOffer(const UpdateCheckResult& release, InstallKind kind,
                                      UpdateChannel currentChannel, bool allowAutomaticDownload = false);
QString updateInstallBlockReason(UpdateInstallBlock block);

// Resolve bytes by immutable asset ID, not by a tag/name that could be reused.
QNetworkRequest updateAssetRequest(const UpdateAsset& asset);

// Deterministic release asset & SHA256SUMS helpers.
// Stable packages match the release version. Legacy nightly releases must
// contain exactly one checksummed package for the requested installation type.
std::optional<UpdateAsset> selectUpdateAsset(const UpdateCheckResult& release, InstallKind kind,
                                           const QByteArray& checksumContents);
std::optional<UpdateAsset> findChecksumsAsset(const QVector<UpdateAsset>& assets);
QString parseSha256Sums(const QByteArray& content, const QString& assetName);

// Download SHA256SUMS + platform release asset into a staging folder and verify
// exact byte length and SHA-256 digest before returning true. Blocking; run on
// a worker thread.
bool downloadAndVerifyUpdate(const UpdateCheckResult& release, InstallKind kind, UpdateChannel currentChannel,
                             const std::function<void(qint64 received, qint64 total)>& progress,
                             StagedUpdate* out, QString* error,
                             const std::function<bool()>& cancelled = {});

// Launch a detached platform updater helper that waits for `currentPid`, backs
// up the previous binary/tree for rollback, applies `staged`, and relaunches.
bool launchUpdateInstaller(const StagedUpdate& staged, qint64 currentPid, QString* error);

// Remove stale staged update directories under AppDataLocation/updates/ older
// than `maxAgeSeconds` (default 24 h) so previous installers do not accumulate.
QStringList pruneStagedUpdates(qint64 maxAgeSeconds = 24 * 3600);

}  // namespace mikai::backend
