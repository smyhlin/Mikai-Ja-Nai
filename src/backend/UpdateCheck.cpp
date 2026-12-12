#include "UpdateCheck.hpp"

#include "Cancellation.hpp"
#include "Downloads.hpp"
#include "HttpTransport.hpp"
#include "UpdateInstallerScripts.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <limits>

namespace mikai::backend {
namespace {

constexpr auto kLatestReleaseEndpoint = "https://api.github.com/repos/smyhlin/Mikai-Ja-Nai/releases/latest";
constexpr auto kNightlyReleaseEndpoint = "https://api.github.com/repos/smyhlin/Mikai-Ja-Nai/releases?per_page=50";
constexpr int kTimeoutMs = 10000;

bool parseVersion(QString value, int (&parts)[4], QString* canonical = nullptr, bool requireV = false) {
    if (value.startsWith(QLatin1Char('v'))) {
        value.remove(0, 1);
    } else if (requireV) {
        return false;
    }
    static const QRegularExpression pattern(
        QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)(?:\\.(0|[1-9][0-9]*))?$"));
    const auto match = pattern.match(value);
    if (!match.hasMatch()) return false;
    const bool hasFourth = !match.captured(4).isEmpty();
    for (int i = 0; i < 3; ++i) {
        bool ok = false;
        const qulonglong number = match.captured(i + 1).toULongLong(&ok);
        if (!ok || number > static_cast<qulonglong>(std::numeric_limits<int>::max())) return false;
        parts[i] = static_cast<int>(number);
    }
    if (hasFourth) {
        bool ok = false;
        const qulonglong number = match.captured(4).toULongLong(&ok);
        if (!ok || number > static_cast<qulonglong>(std::numeric_limits<int>::max())) return false;
        parts[3] = static_cast<int>(number);
    } else {
        parts[3] = 0;
    }
    if (canonical) {
        *canonical = hasFourth
                         ? QStringLiteral("%1.%2.%3.%4").arg(parts[0]).arg(parts[1]).arg(parts[2]).arg(parts[3])
                         : QStringLiteral("%1.%2.%3").arg(parts[0]).arg(parts[1]).arg(parts[2]);
    }
    return true;
}

bool newer(const int (&a)[4], const int (&b)[4]) {
    for (int i = 0; i < 4; ++i) {
        if (a[i] != b[i]) return a[i] > b[i];
    }
    return false;
}

QVector<UpdateAsset> parseReleaseAssets(const QJsonObject& release, const QString& tag) {
    const QString downloadPrefix = QStringLiteral("/smyhlin/Mikai-Ja-Nai/releases/download/") +
                                   tag + QLatin1Char('/');
    QVector<UpdateAsset> assets;
    const QJsonArray rawAssets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& item : rawAssets) {
        const QJsonObject obj = item.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        const QUrl browserUrl(obj.value(QStringLiteral("browser_download_url")).toString().trimmed(),
                             QUrl::StrictMode);
        const qint64 id = obj.value(QStringLiteral("id")).toInteger();
        const qint64 size = obj.value(QStringLiteral("size")).toInteger();
        if (id <= 0 || size <= 0 || name.isEmpty() ||
            name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) ||
            name == QLatin1String(".") || name == QLatin1String("..") ||
            !browserUrl.isValid() || browserUrl.scheme() != QLatin1String("https") ||
            browserUrl.host() != QLatin1String("github.com") || browserUrl.port() != -1 ||
            !browserUrl.userName().isEmpty() || !browserUrl.password().isEmpty() ||
            browserUrl.hasQuery() || browserUrl.hasFragment() ||
            browserUrl.path() != downloadPrefix + name) {
            continue;
        }
        assets.append(UpdateAsset{name, id, size});
    }
    return assets;
}

}  // namespace

UpdateCheckResult parseLatestReleaseResponse(const QByteArray& response, const QString& currentVersion) {
    int current[4]{};
    if (!parseVersion(currentVersion, current)) return {};
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(response, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return {};
    const QJsonObject release = document.object();
    if (!release.value(QStringLiteral("draft")).isBool() ||
        !release.value(QStringLiteral("prerelease")).isBool() ||
        !release.value(QStringLiteral("tag_name")).isString() ||
        !release.value(QStringLiteral("html_url")).isString()) return {};
    if (release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool()) return {};

    int latest[4]{};
    QString version;
    if (!parseVersion(release.value(QStringLiteral("tag_name")).toString(), latest, &version, true)) return {};
    const QUrl releaseUrl(release.value(QStringLiteral("html_url")).toString(), QUrl::StrictMode);
    const QString expectedPath = QStringLiteral("/smyhlin/Mikai-Ja-Nai/releases/tag/v%1").arg(version);
    if (!releaseUrl.isValid() || releaseUrl.scheme() != QLatin1String("https") ||
        releaseUrl.host() != QLatin1String("github.com") || releaseUrl.port() != -1 ||
        !releaseUrl.userName().isEmpty() || !releaseUrl.password().isEmpty() ||
        !releaseUrl.query().isEmpty() || !releaseUrl.fragment().isEmpty() ||
        releaseUrl.path() != expectedPath) return {};

    UpdateCheckResult out;
    out.status = newer(latest, current) ? UpdateCheckStatus::UpdateAvailable
                                        : UpdateCheckStatus::UpToDate;
    out.version = version;
    out.releaseUrl = releaseUrl;
    out.tagName = release.value(QStringLiteral("tag_name")).toString();
    out.assets = parseReleaseAssets(release, out.tagName);
    return out;
}

UpdateChannel parseUpdateChannel(const QString& value) {
    return value.trimmed().compare(QLatin1String("nightly"), Qt::CaseInsensitive) == 0
               ? UpdateChannel::Nightly
               : UpdateChannel::Stable;
}

QString updateChannelName(UpdateChannel channel) {
    return channel == UpdateChannel::Nightly ? QStringLiteral("nightly")
                                             : QStringLiteral("stable");
}

UpdateCheckResult parseNightlyReleaseResponse(const QByteArray& response,
                                              const QString& currentBuildRevision,
                                              bool allowChannelSwitch) {
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(response, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return {};
    const QJsonObject release = document.object();
    if (!release.value(QStringLiteral("draft")).isBool() ||
        !release.value(QStringLiteral("prerelease")).isBool() ||
        !release.value(QStringLiteral("tag_name")).isString() ||
        !release.value(QStringLiteral("html_url")).isString()) {
        return {};
    }
    if (release.value(QStringLiteral("draft")).toBool() ||
        !release.value(QStringLiteral("prerelease")).toBool()) {
        return {};
    }
    const QString tag = release.value(QStringLiteral("tag_name")).toString().trimmed();
    static const QRegularExpression versionedTag(
        QStringLiteral("\\Anightly-([0-9a-f]{40})-[1-9][0-9]{0,19}-[1-9][0-9]{0,9}\\z"));
    const auto versionedMatch = versionedTag.match(tag);
    const bool legacy = tag == QLatin1String("nightly");
    if (!legacy && !versionedMatch.hasMatch()) return {};

    const QUrl releaseUrl(release.value(QStringLiteral("html_url")).toString(), QUrl::StrictMode);
    if (!releaseUrl.isValid() || releaseUrl.scheme() != QLatin1String("https") ||
        releaseUrl.host() != QLatin1String("github.com") || releaseUrl.port() != -1 ||
        !releaseUrl.userName().isEmpty() || !releaseUrl.password().isEmpty() ||
        !releaseUrl.query().isEmpty() || !releaseUrl.fragment().isEmpty() ||
        releaseUrl.path() != QStringLiteral("/smyhlin/Mikai-Ja-Nai/releases/tag/") + tag) {
        return {};
    }

    QVector<UpdateAsset> assets = parseReleaseAssets(release, tag);

    QString commitSha = legacy ? release.value(QStringLiteral("target_commitish")).toString().trimmed()
                               : versionedMatch.captured(1);
    if (!legacy) {
        // Count the cohort expected from the publisher; a draft or a partially
        // visible release is never better than the previous complete nightly.
        QSet<QString> names;
        QString packageVersion;
        static const QRegularExpression portable(
            QStringLiteral("\\Amikai-([0-9]+(?:\\.[0-9]+){2,3})-windows-x64-portable\\.zip\\z"));
        for (const UpdateAsset& asset : assets) {
            if (names.contains(asset.name)) return {};
            names.insert(asset.name);
            const auto match = portable.match(asset.name);
            if (match.hasMatch()) {
                if (!packageVersion.isEmpty()) return {};
                packageVersion = match.captured(1);
            }
        }
        if (packageVersion.isEmpty()) return {};
        const QString stem = QStringLiteral("mikai-") + packageVersion;
        const QSet<QString> required = {
            stem + QStringLiteral("-windows-x64-portable.zip"),
            stem + QStringLiteral("-windows-x64-setup.exe"),
            stem + QStringLiteral("-linux-x86_64.tar.gz"),
            stem + QStringLiteral("-windows-x64-verification.zip"),
            stem + QStringLiteral("-linux-x86_64-verification.zip"),
            stem + QStringLiteral("-source.tar.gz"),
            QStringLiteral("third-party.json"), QStringLiteral("provenance.json"),
            QStringLiteral("RELEASE-NOTES.txt"), QStringLiteral("SHA256SUMS")};
        if (names != required) return {};
    }
    const QString title = release.value(QStringLiteral("name")).toString().trimmed();
    // Prefer the trailing SHA token (e.g. "Nightly 20261121-2cd1d64") so an
    // 8-digit YYYYMMDD date prefix is never mistaken for the commit hash.
    static const QRegularExpression trailingShaPattern(
        QStringLiteral("(?:^|[-_\\s])([0-9a-fA-F]{7,40})$"));
    static const QRegularExpression fallbackShaPattern(QStringLiteral("([0-9a-fA-F]{7,40})"));
    if (legacy && (commitSha.isEmpty() || commitSha == QLatin1String("main"))) {
        auto match = trailingShaPattern.match(title);
        if (!match.hasMatch()) match = fallbackShaPattern.match(title);
        if (match.hasMatch()) commitSha = match.captured(1);
    }
    const QString shortRemote = commitSha.left(7).toLower();
    const QString local = currentBuildRevision.trimmed().toLower();
    const bool compareFull = !legacy && local.size() == 40;
    const bool sameCommit = !shortRemote.isEmpty() && !local.isEmpty() &&
        (compareFull ? commitSha == local : shortRemote == local.left(7));

    UpdateCheckResult out;
    out.status = (allowChannelSwitch || !sameCommit) ? UpdateCheckStatus::UpdateAvailable
                                                     : UpdateCheckStatus::UpToDate;
    out.version = title.isEmpty()
                      ? (shortRemote.isEmpty() ? QStringLiteral("nightly")
                                               : QStringLiteral("nightly-%1").arg(shortRemote))
                      : title;
    out.releaseUrl = releaseUrl;
    out.tagName = tag;
    out.assets = std::move(assets);
    out.channel = UpdateChannel::Nightly;
    out.commitSha = legacy ? shortRemote : commitSha;
    return out;
}

UpdateCheckResult parseNightlyReleaseListResponse(const QByteArray& response,
                                                  const QString& currentBuildRevision,
                                                  bool allowChannelSwitch) {
    const QJsonDocument document = QJsonDocument::fromJson(response);
    if (!document.isArray()) return {};
    UpdateCheckResult latest;
    UpdateCheckResult legacy;
    QDateTime latestPublished;
    bool foundNightlyEntry = false;
    for (const auto& item : document.array()) {
        const QJsonObject release = item.toObject();
        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        if (tag != QLatin1String("nightly") && !tag.startsWith(QLatin1String("nightly-"))) continue;
        if (release.value(QStringLiteral("draft")) == QJsonValue(true)) continue;
        foundNightlyEntry = true;
        if (release.value(QStringLiteral("prerelease")) != QJsonValue(true)) continue;
        auto candidate = parseNightlyReleaseResponse(
            QJsonDocument(release).toJson(QJsonDocument::Compact), currentBuildRevision,
            allowChannelSwitch);
        if (candidate.status == UpdateCheckStatus::Failed) continue;
        if (candidate.tagName == QLatin1String("nightly")) {
            legacy = std::move(candidate);
            continue;
        }
        const QDateTime published = QDateTime::fromString(
            release.value(QStringLiteral("published_at")).toString(), Qt::ISODate);
        if (published.isValid() && (!latestPublished.isValid() || published > latestPublished)) {
            latestPublished = published;
            latest = std::move(candidate);
        }
    }
    if (latestPublished.isValid()) return latest;
    if (legacy.status != UpdateCheckStatus::Failed) return legacy;
    if (!foundNightlyEntry) legacy.errorKind = UpdateCheckErrorKind::NoReleasePublished;
    return legacy;
}

UpdateCheckResult checkForUpdates(const QString& currentVersion, UpdateChannel channel,
                                  const QString& currentBuildRevision, bool allowChannelSwitch) {
    if (channel == UpdateChannel::Stable) {
        int parsed[4]{};
        if (!parseVersion(currentVersion, parsed)) return {};
    }
    const char* endpoint = channel == UpdateChannel::Nightly ? kNightlyReleaseEndpoint
                                                             : kLatestReleaseEndpoint;
    QNetworkRequest request{QUrl(QString::fromLatin1(endpoint))};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mikai-Ja-Nai update checker"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(kTimeoutMs);
    HttpFetchOptions options;
    options.timeoutMs = kTimeoutMs;
    options.maxResponseBytes = channel == UpdateChannel::Nightly ? 2 * 1024 * 1024 : 256 * 1024;
    const HttpFetchResult response = runBlockingFetch(transportManagerForThread(), request, options);
    if (response.cancelled || response.timedOut || response.responseTooLarge || response.status != 200) {
        UpdateCheckResult failed;
        failed.status = UpdateCheckStatus::Failed;
        if (response.timedOut) {
            failed.errorKind = UpdateCheckErrorKind::Timeout;
        } else if (response.status == 404) {
            failed.errorKind = UpdateCheckErrorKind::NoReleasePublished;
        } else if (response.status == 403 || response.status == 429) {
            failed.errorKind = UpdateCheckErrorKind::RateLimited;
        } else if (response.status == 0) {
            failed.errorKind = UpdateCheckErrorKind::Offline;
            failed.errorDetail = response.networkError;
        } else {
            failed.errorKind = UpdateCheckErrorKind::HttpError;
            failed.errorDetail = QStringLiteral("HTTP %1").arg(response.status);
        }
        return failed;
    }
    UpdateCheckResult parsed = channel == UpdateChannel::Nightly
                                   ? parseNightlyReleaseListResponse(response.body, currentBuildRevision, allowChannelSwitch)
                                   : parseLatestReleaseResponse(response.body, currentVersion);
    if (parsed.status == UpdateCheckStatus::Failed && parsed.errorKind == UpdateCheckErrorKind::None) {
        parsed.errorKind = UpdateCheckErrorKind::InvalidResponse;
    }
    if (channel == UpdateChannel::Stable && allowChannelSwitch &&
        parsed.status == UpdateCheckStatus::UpToDate) {
        parsed.status = UpdateCheckStatus::UpdateAvailable;
    }
    return parsed;
}

InstallKind detectInstallKind(const QString& applicationFilePath, const QString& appImageEnv) {
    const QString exePath = applicationFilePath.isEmpty()
                                ? QCoreApplication::applicationFilePath()
                                : applicationFilePath;
#ifdef Q_OS_WIN
    Q_UNUSED(appImageEnv);
    const QFileInfo exeInfo(exePath);
    const QDir installDir = exeInfo.dir();
    if (QFileInfo::exists(installDir.filePath(QStringLiteral("unins000.exe")))) {
        return InstallKind::WindowsInstaller;
    }
    if (!portableUpdateRoot(exePath, InstallKind::WindowsPortable).isEmpty()) {
        return InstallKind::WindowsPortable;
    }
    return InstallKind::SystemPackage;
#elif defined(Q_OS_LINUX)
    const QString appImage = appImageEnv.isEmpty() ? qEnvironmentVariable("APPIMAGE") : appImageEnv;
    if (!appImage.isEmpty()) {
        const QFileInfo info(appImage);
        if (info.isFile() && !info.isSymLink() && QFileInfo(info.absolutePath()).isWritable()) {
            return InstallKind::LinuxAppImage;
        }
        return InstallKind::SystemPackage;
    }
    const QString canonical = QFileInfo(exePath).absoluteFilePath();
    if (canonical.startsWith(QLatin1String("/usr/")) ||
        canonical.startsWith(QLatin1String("/opt/")) ||
        canonical.startsWith(QLatin1String("/var/")) ||
        canonical.startsWith(QLatin1String("/snap/")) ||
        canonical.startsWith(QLatin1String("/nix/"))) {
        return InstallKind::SystemPackage;
    }
    if (!portableUpdateRoot(canonical, InstallKind::LinuxTarball).isEmpty()) {
        return InstallKind::LinuxTarball;
    }
    return InstallKind::SystemPackage;
#else
    Q_UNUSED(exePath);
    Q_UNUSED(appImageEnv);
    return InstallKind::Unknown;
#endif
}

bool isSelfUpdatable(InstallKind kind) {
    return kind == InstallKind::WindowsInstaller || kind == InstallKind::WindowsPortable ||
           kind == InstallKind::LinuxAppImage || kind == InstallKind::LinuxTarball;
}

namespace {

QHash<QString, QString> readChecksums(const QByteArray& content) {
    static const QRegularExpression linePattern(
        QStringLiteral("\\A([0-9a-fA-F]{64})\\s+\\*?([A-Za-z0-9][A-Za-z0-9._+-]*)\\z"));
    QHash<QString, QString> checksums;
    const QString text = QString::fromUtf8(content);
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        const auto match = linePattern.match(line.trimmed());
        if (!match.hasMatch()) continue;
        const QString name = match.captured(2);
        const QString digest = checksums.contains(name) ? QString() : match.captured(1).toLower();
        checksums.insert(name, digest);
    }
    return checksums;
}

QStringView packageSuffix(InstallKind kind) {
    switch (kind) {
        case InstallKind::WindowsInstaller: return u"-windows-x64-setup.exe";
        case InstallKind::WindowsPortable: return u"-windows-x64-portable.zip";
        case InstallKind::LinuxAppImage: return u"-x86_64.AppImage";
        case InstallKind::LinuxTarball: return u"-linux-x86_64.tar.gz";
        case InstallKind::SystemPackage:
        case InstallKind::Unknown: return {};
    }
    return {};
}

bool isPackageCandidate(const UpdateAsset& asset, const UpdateCheckResult& release, InstallKind kind) {
    constexpr QStringView prefix = u"mikai-";
    const QStringView suffix = packageSuffix(kind);
    const QStringView name(asset.name);
    if (suffix.isEmpty() || !name.startsWith(prefix, Qt::CaseInsensitive) ||
        !name.endsWith(suffix, Qt::CaseInsensitive) || name.size() <= prefix.size() + suffix.size()) {
        return false;
    }
    const QStringView version = name.mid(prefix.size(), name.size() - prefix.size() - suffix.size());
    if (release.channel == UpdateChannel::Stable) return version == release.version;
    if (kind == InstallKind::LinuxAppImage && version == u"nightly") return true;
    int parts[4]{};
    return !version.startsWith(QLatin1Char('v')) && parseVersion(version.toString(), parts);
}

bool releaseAssetGone(int httpStatus) {
    return httpStatus == 404 || httpStatus == 410;
}

QString releaseAssetGoneReason() {
    return QCoreApplication::translate(
        "UpdateCheck", "The offered release is no longer available. Check for updates again before downloading.");
}

}  // namespace

std::optional<UpdateAsset> selectUpdateAsset(const UpdateCheckResult& release, InstallKind kind,
                                           const QByteArray& checksumContents) {
    const auto checksums = readChecksums(checksumContents);
    std::optional<UpdateAsset> selected;
    for (const UpdateAsset& asset : release.assets) {
        if (!isPackageCandidate(asset, release, kind) || checksums.value(asset.name).isEmpty()) continue;
        if (selected) return std::nullopt;
        selected = asset;
    }
    return selected;
}

std::optional<UpdateAsset> findChecksumsAsset(const QVector<UpdateAsset>& assets) {
    std::optional<UpdateAsset> selected;
    for (const UpdateAsset& asset : assets) {
        if (asset.name.compare(QLatin1String("SHA256SUMS"), Qt::CaseInsensitive) != 0 &&
            asset.name.compare(QLatin1String("SHA256SUMS.TXT"), Qt::CaseInsensitive) != 0) continue;
        if (selected) return std::nullopt;
        selected = asset;
    }
    return selected;
}

QString parseSha256Sums(const QByteArray& content, const QString& assetName) {
    return readChecksums(content).value(assetName);
}

UpdateOfferDecision decideUpdateOffer(const UpdateCheckResult& release, InstallKind kind,
                                      UpdateChannel currentChannel, bool allowAutomaticDownload) {
    if (release.channel != currentChannel) return {UpdateInstallBlock::ChannelChanged, false};
    if (!isSelfUpdatable(kind)) return {UpdateInstallBlock::ManagedExternally, false};
    // A mutable legacy Nightly can retain old packages under other versions.
    // A candidate is enough here; the pinned checksum file disambiguates it.
    if (std::none_of(release.assets.cbegin(), release.assets.cend(), [&](const UpdateAsset& asset) {
            return isPackageCandidate(asset, release, kind);
        })) {
        return {UpdateInstallBlock::MissingPackage, false};
    }
    if (!findChecksumsAsset(release.assets)) return {UpdateInstallBlock::MissingChecksums, false};
    return {UpdateInstallBlock::None, allowAutomaticDownload};
}

QString updateInstallBlockReason(UpdateInstallBlock block) {
    switch (block) {
        case UpdateInstallBlock::ChannelChanged:
            return QCoreApplication::translate(
                "UpdateCheck", "The selected update channel changed. Check for updates again before downloading.");
        case UpdateInstallBlock::ManagedExternally:
            return QCoreApplication::translate(
                "UpdateCheck", "This installation is managed externally and cannot self-update.");
        case UpdateInstallBlock::MissingPackage:
            return QCoreApplication::translate("UpdateCheck", "This release has no package for your installation format.");
        case UpdateInstallBlock::MissingChecksums:
            return QCoreApplication::translate(
                "UpdateCheck", "Release checksums (SHA256SUMS) are missing; refusing unverified update.");
        case UpdateInstallBlock::None:
            return {};
    }
    return {};
}

QNetworkRequest updateAssetRequest(const UpdateAsset& asset) {
    QNetworkRequest request(QUrl(QStringLiteral(
        "https://api.github.com/repos/smyhlin/Mikai-Ja-Nai/releases/assets/%1").arg(asset.id)));
    request.setRawHeader("Accept", "application/octet-stream");
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mikai-Ja-Nai updater"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return request;
}

bool downloadAndVerifyUpdate(const UpdateCheckResult& release, InstallKind kind, UpdateChannel currentChannel,
                             const std::function<void(qint64 received, qint64 total)>& progress,
                             StagedUpdate* out, QString* error,
                             const std::function<bool()>& cancelled) {
    auto fail = [error](const QString& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    const WorkCancellationScope cancellation(cancelled);
    if (WorkCancellationScope::cancellationRequested()) {
        return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
    }
    const auto decision = decideUpdateOffer(release, kind, currentChannel);
    if (decision.block != UpdateInstallBlock::None) {
        return fail(updateInstallBlockReason(decision.block));
    }
    const auto checksums = findChecksumsAsset(release.assets);
    HttpFetchOptions sumOptions;
    sumOptions.timeoutMs = 15000;
    sumOptions.maxResponseBytes = 256 * 1024;
    const HttpFetchResult sumFetch =
        runBlockingFetch(transportManagerForThread(), updateAssetRequest(*checksums), sumOptions);
    if (sumFetch.cancelled) {
        return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
    }
    if (releaseAssetGone(sumFetch.status)) return fail(releaseAssetGoneReason());
    if (sumFetch.timedOut || sumFetch.status != 200 || sumFetch.body.size() != checksums->size) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not download release SHA256SUMS."));
    }
    const auto asset = selectUpdateAsset(release, kind, sumFetch.body);
    if (!asset) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "No matching release package was found for this platform."));
    }
    const QString expectedSha = parseSha256Sums(sumFetch.body, asset->name);

    const QString baseData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    static const QRegularExpression kSafeVersionRe(QStringLiteral("[^A-Za-z0-9._+-]"));
    const QString safeVersion = QString(release.version).replace(kSafeVersionRe, QStringLiteral("_"));
    const QString updatesRoot = QDir(baseData).filePath(QStringLiteral("updates"));
    if (baseData.isEmpty() || !QDir().mkpath(updatesRoot)) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
    }

    // Reuse an already-staged verified package for this exact release asset
    // instead of re-downloading when a previous restart prompt was deferred.
    if (!expectedSha.isEmpty()) {
        QDir updatesDir(updatesRoot);
        const QString prefix = safeVersion + QLatin1Char('-');
        const QFileInfoList existingDirs =
            updatesDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        for (const QFileInfo& dirInfo : existingDirs) {
            if (dirInfo.isSymLink() || !dirInfo.fileName().startsWith(prefix)) continue;
            const QString candidateDir = dirInfo.absoluteFilePath();
            const QString candidateFile = QDir(candidateDir).filePath(asset->name);
            const QFileInfo fileInfo(candidateFile);
            if (!fileInfo.isFile() || fileInfo.isSymLink()) continue;
            if (asset->size > 0 && fileInfo.size() != asset->size) continue;
            QFile existing(candidateFile);
            if (!existing.open(QIODevice::ReadOnly)) continue;
            QCryptographicHash hasher(QCryptographicHash::Sha256);
            if (!hasher.addData(&existing)) continue;
            const QString actualSha = QString::fromLatin1(hasher.result().toHex());
            if (actualSha.compare(expectedSha, Qt::CaseInsensitive) == 0) {
                if (progress) {
                    const qint64 total = asset->size > 0 ? asset->size : fileInfo.size();
                    progress(total, total);
                }
                if (out != nullptr) {
                    out->stagedPath = candidateFile;
                    out->stagingDir = candidateDir;
                    out->assetName = asset->name;
                    out->version = release.version;
                    out->installKind = kind;
                }
                return true;
            }
        }
    }

    QTemporaryDir stage(QDir(updatesRoot).filePath(safeVersion + QStringLiteral("-XXXXXX")));
    if (!stage.isValid()) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
    }
    const QString stagingDir = stage.path();
    const QString destPath = QDir(stagingDir).filePath(asset->name);

    QString dlReason;
    int httpStatus;
    if (!downloadToFile(updateAssetRequest(*asset), destPath, asset->size, expectedSha,
                        progress, {}, &dlReason, &httpStatus)) {
        if (WorkCancellationScope::cancellationRequested()) {
            return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
        }
        if (releaseAssetGone(httpStatus)) return fail(releaseAssetGoneReason());
        return fail(dlReason.isEmpty()
                        ? QCoreApplication::translate(
                              "UpdateCheck", "Failed to download or verify update package.")
                        : dlReason);
    }

    stage.setAutoRemove(false);
    if (out != nullptr) {
        out->stagedPath = destPath;
        out->stagingDir = stagingDir;
        out->assetName = asset->name;
        out->version = release.version;
        out->installKind = kind;
    }
    return true;
}

bool launchUpdateInstaller(const StagedUpdate& staged, qint64 currentPid, QString* error) {
    auto fail = [error](const QString& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    const QFileInfo package(staged.stagedPath);
    if (!package.isFile() || package.isSymLink()) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Staged update file no longer exists."));
    }
    if (currentPid <= 0) {
        return fail(QCoreApplication::translate("UpdateCheck", "Invalid application process identifier."));
    }

#ifdef Q_OS_WIN
    if (staged.installKind == InstallKind::WindowsInstaller) {
        QProcess proc;
        proc.setProgram(staged.stagedPath);
        proc.setArguments({QStringLiteral("/SILENT"), QStringLiteral("/CLOSEAPPLICATIONS"),
                           QStringLiteral("/RESTARTAPPLICATIONS")});
        proc.setWorkingDirectory(staged.stagingDir);
        if (!proc.startDetached()) {
            return fail(QCoreApplication::translate(
                "UpdateCheck", "Could not start the Windows update installer."));
        }
        return true;
    }
    if (staged.installKind != InstallKind::WindowsPortable) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Unsupported Windows installation type for automatic updates."));
    }
    const QString target = portableUpdateRoot(QCoreApplication::applicationFilePath(), staged.installKind);
    const QString relativeExecutable = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
    const QString scriptName = QStringLiteral("apply-update.ps1");
    const QString program = QStringLiteral("powershell.exe");
    QStringList arguments{QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                          QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                          QStringLiteral("-File")};
#elif defined(Q_OS_LINUX)
    if (staged.installKind != InstallKind::LinuxTarball && staged.installKind != InstallKind::LinuxAppImage) {
        return fail(QCoreApplication::translate(
            "UpdateCheck",
            "This Linux installation cannot be self-updated; please update via your package manager or GitHub Releases."));
    }
    const QString target = staged.installKind == InstallKind::LinuxAppImage
        ? qEnvironmentVariable("APPIMAGE")
        : portableUpdateRoot(QCoreApplication::applicationFilePath(), staged.installKind);
    const QString relativeExecutable = QStringLiteral("bin/mikai");
    const QString scriptName = QStringLiteral("apply-update.sh");
    const QString program = QCoreApplication::applicationFilePath();
    QStringList arguments{QString::fromLatin1(kLinuxUpdateHelperFlag),
        staged.installKind == InstallKind::LinuxTarball ? QStringLiteral("tarball") : QStringLiteral("image")};
#else
    Q_UNUSED(currentPid);
    return fail(QCoreApplication::translate(
        "UpdateCheck", "Automatic updates are not supported on this platform."));
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    if (target.isEmpty() || QFileInfo(target).isSymLink() || !QFileInfo(target).isAbsolute()) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "The installation is not a writable portable package."));
    }
    const QString scriptPath = QDir(staged.stagingDir).filePath(scriptName);
    QSaveFile script(scriptPath);
    const QByteArray bytes = updateInstallerScript(staged.installKind);
    if (bytes.isEmpty() || !script.open(QIODevice::WriteOnly) ||
        script.write(bytes) != bytes.size() || !script.commit()) {
        return fail(QCoreApplication::translate("UpdateCheck", "Could not write updater helper."));
    }
    arguments << scriptPath << QString::number(currentPid) << staged.stagedPath << target;
    if (staged.installKind != InstallKind::LinuxAppImage) arguments << relativeExecutable;
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setWorkingDirectory(staged.stagingDir);
#ifdef Q_OS_WIN
    process.setProcessEnvironment(hostToolEnvironment());
#endif
    const QString logPath = QDir(staged.stagingDir).filePath(QStringLiteral("apply-update.log"));
    process.setStandardOutputFile(logPath, QIODevice::Append);
    process.setStandardErrorFile(logPath, QIODevice::Append);
    if (!process.startDetached()) {
        return fail(QCoreApplication::translate("UpdateCheck", "Could not launch updater helper."));
    }
    return true;
#endif
}

QStringList pruneStagedUpdates(qint64 maxAgeSeconds) {
    QStringList removed;
    const QString baseData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (baseData.isEmpty()) return removed;
    QDir updatesDir(QDir(baseData).filePath(QStringLiteral("updates")));
    if (!updatesDir.exists()) return removed;
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-qMax<qint64>(0, maxAgeSeconds));
    const QFileInfoList entries =
        updatesDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& info : entries) {
        if (info.lastModified().toUTC() > cutoff) continue;
        const QString path = info.absoluteFilePath();
        const bool ok = (info.isDir() && !info.isSymLink()) ? QDir(path).removeRecursively() : QFile::remove(path);
        if (ok) removed.append(info.fileName());
    }
    return removed;
}

}  // namespace mikai::backend
