#include <QDateTime>
#include "UpdateCheck.hpp"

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
#include <QLockFile>
#include <QStandardPaths>
#include <QUrl>

#include <limits>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_UNIX)
#include <cerrno>
#include <csignal>
#endif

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

    QVector<UpdateAsset> assets;
    const QJsonArray rawAssets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& item : rawAssets) {
        const QJsonObject obj = item.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        const QUrl downloadUrl(
            obj.value(QStringLiteral("browser_download_url")).toString().trimmed(),
            QUrl::StrictMode);
        const qint64 size = obj.value(QStringLiteral("size")).toVariant().toLongLong();
        if (name.isEmpty() || size <= 0 || !downloadUrl.isValid() ||
            downloadUrl.scheme() != QLatin1String("https") ||
            downloadUrl.host() != QLatin1String("github.com") || downloadUrl.port() != -1 ||
            !downloadUrl.userName().isEmpty() || !downloadUrl.password().isEmpty() ||
            !downloadUrl.query().isEmpty() || !downloadUrl.fragment().isEmpty() ||
            !downloadUrl.path().startsWith(QStringLiteral("/smyhlin/Mikai-Ja-Nai/releases/download/"))) {
            continue;
        }
        assets.append(UpdateAsset{name, downloadUrl, size});
    }

    UpdateCheckResult out;
    out.status = newer(latest, current) ? UpdateCheckStatus::UpdateAvailable
                                        : UpdateCheckStatus::UpToDate;
    out.version = version;
    out.releaseUrl = releaseUrl;
    out.tagName = release.value(QStringLiteral("tag_name")).toString();
    out.assets = std::move(assets);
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

    QVector<UpdateAsset> assets;
    const QJsonArray rawAssets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& item : rawAssets) {
        const QJsonObject obj = item.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        const QUrl downloadUrl(
            obj.value(QStringLiteral("browser_download_url")).toString().trimmed(),
            QUrl::StrictMode);
        const qint64 size = obj.value(QStringLiteral("size")).toVariant().toLongLong();
        if (name.isEmpty() || size <= 0 || !downloadUrl.isValid() ||
            downloadUrl.scheme() != QLatin1String("https") ||
            downloadUrl.host() != QLatin1String("github.com") || downloadUrl.port() != -1 ||
            !downloadUrl.userName().isEmpty() || !downloadUrl.password().isEmpty() ||
            !downloadUrl.query().isEmpty() || !downloadUrl.fragment().isEmpty() ||
            name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) ||
            name == QLatin1String(".") || name == QLatin1String("..") ||
            downloadUrl.path() != QStringLiteral("/smyhlin/Mikai-Ja-Nai/releases/download/") +
                                      tag + QLatin1Char('/') + name) {
            continue;
        }
        assets.append(UpdateAsset{name, downloadUrl, size});
    }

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
    out.isPrerelease = true;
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

}  // namespace

std::optional<UpdateAsset> selectUpdateAsset(const UpdateCheckResult& release, InstallKind kind,
                                           const QByteArray& checksumContents) {
    constexpr QStringView prefix = u"mikai-";
    const QStringView suffix = packageSuffix(kind);
    if (suffix.isEmpty()) return std::nullopt;

    const auto checksums = readChecksums(checksumContents);
    std::optional<UpdateAsset> selected;
    for (const UpdateAsset& asset : release.assets) {
        const QStringView name(asset.name);
        if (!name.startsWith(prefix, Qt::CaseInsensitive) ||
            !name.endsWith(suffix, Qt::CaseInsensitive) ||
            name.size() <= prefix.size() + suffix.size() ||
            checksums.value(asset.name).isEmpty()) {
            continue;
        }
        const QString version = name.mid(prefix.size(), name.size() - prefix.size() - suffix.size()).toString();
        int parts[4]{};
        QString canonicalVersion;
        const bool legacyNightlyImage = release.isPrerelease && kind == InstallKind::LinuxAppImage &&
                                        version == QLatin1String("nightly");
        if ((!legacyNightlyImage &&
             (!parseVersion(version, parts, &canonicalVersion) || version != canonicalVersion)) ||
            (!release.isPrerelease && version != release.version)) {
            continue;
        }
        if (selected) return std::nullopt;
        selected = asset;
    }
    return selected;
}

std::optional<UpdateAsset> findChecksumsAsset(const QVector<UpdateAsset>& assets) {
    std::optional<UpdateAsset> selected;
    for (const UpdateAsset& asset : assets) {
        const QString upper = asset.name.toUpper();
        if (upper != QLatin1String("SHA256SUMS") && upper != QLatin1String("SHA256SUMS.TXT")) continue;
        if (selected) return std::nullopt;
        selected = asset;
    }
    return selected;
}

QString parseSha256Sums(const QByteArray& content, const QString& assetName) {
    return readChecksums(content).value(assetName);
}

namespace {

constexpr auto kStageMarkerName = ".mikai-stage";
constexpr auto kStageMarkerSchema = "mikai.update.stage/1";

QString stageLeasePath(const QString& path) { return path + QStringLiteral(".lock"); }

bool writeStageMarker(const QString& folder, qint64 installerPid = 0) {
    QSaveFile marker(QDir(folder).filePath(QString::fromLatin1(kStageMarkerName)));
    const QByteArray data = QByteArray(kStageMarkerSchema) + '\n' + QByteArray::number(installerPid) + '\n';
    return marker.open(QIODevice::WriteOnly) && marker.write(data) == data.size() && marker.commit();
}

bool processMayBeRunning(qint64 pid) {
    if (pid <= 0) return false;
#ifdef Q_OS_WIN
    if (pid > (std::numeric_limits<DWORD>::max)()) return false;
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!process) return GetLastError() == ERROR_ACCESS_DENIED;
    const bool live = WaitForSingleObject(process, 0) != WAIT_OBJECT_0;
    CloseHandle(process);
    return live;
#elif defined(Q_OS_UNIX)
    if (pid > std::numeric_limits<pid_t>::max()) return false;
    return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#else
    return true;
#endif
}

} // namespace

bool downloadAndVerifyUpdate(const UpdateCheckResult& release, InstallKind kind,
                             const std::function<void(qint64 received, qint64 total)>& progress,
                             StagedUpdate* out, QString* error,
                             const std::function<bool()>& cancelled) {
    auto fail = [error](const QString& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    if (cancelled && cancelled()) {
        return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
    }
    if (!isSelfUpdatable(kind)) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "This installation is managed externally and cannot self-update."));
    }
    const auto checksums = findChecksumsAsset(release.assets);
    if (!checksums) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Release checksums (SHA256SUMS) are missing; refusing unverified update."));
    }

    QNetworkRequest sumRequest(checksums->downloadUrl);
    sumRequest.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mikai-Ja-Nai updater"));
    sumRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                            QNetworkRequest::NoLessSafeRedirectPolicy);
    HttpFetchOptions sumOptions;
    sumOptions.timeoutMs = 15000;
    sumOptions.maxResponseBytes = 256 * 1024;
    const HttpFetchResult sumFetch =
        runBlockingFetch(transportManagerForThread(), sumRequest, sumOptions);
    if (sumFetch.cancelled || (cancelled && cancelled())) {
        return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
    }
    if (sumFetch.timedOut || sumFetch.status < 200 || sumFetch.status >= 300) {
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
    const QString updatesRoot = QDir(baseData).filePath(QStringLiteral("updates"));
    if (baseData.isEmpty() || !QDir().mkpath(updatesRoot)) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
    }
    QTemporaryDir stage(QDir(updatesRoot).filePath(QStringLiteral("mikai-stage-XXXXXX")));
    if (!stage.isValid()) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
    }
    const QString stagingDir = stage.path();
    auto lease = std::make_shared<QLockFile>(stageLeasePath(stagingDir));
    lease->setStaleLockTime(0);
    if (!lease->tryLock() || !writeStageMarker(stagingDir)) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
    }
    const QString destPath = QDir(stagingDir).filePath(asset->name);

    QString dlReason;
    if (!downloadToFile(asset->downloadUrl, destPath, asset->size, expectedSha, progress, cancelled, &dlReason)) {
        if (cancelled && cancelled()) {
            return fail(QCoreApplication::translate("UpdateCheck", "Update download was cancelled."));
        }
        return fail(dlReason.isEmpty()
                        ? QCoreApplication::translate(
                              "UpdateCheck", "Failed to download or verify update package.")
                        : dlReason);
    }

    if (out != nullptr) {
        stage.setAutoRemove(false);
        out->lease = std::move(lease);
        out->stagedPath = destPath;
        out->stagingDir = stagingDir;
        out->assetName = asset->name;
        out->version = release.version;
        out->expectedBytes = asset->size;
        out->expectedSha256 = expectedSha;
        out->installKind = kind;
    }
    return true;
}

bool verifyStagedUpdate(const StagedUpdate& staged, QString* error) {
    const QFileInfo package(staged.stagedPath);
    QFile file(staged.stagedPath);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const bool verified = staged.expectedBytes > 0 && staged.expectedSha256.size() == 64 &&
        package.isFile() && !package.isSymLink() &&
        file.open(QIODevice::ReadOnly) && file.size() == staged.expectedBytes && hash.addData(&file) &&
        QString::fromLatin1(hash.result().toHex()).compare(staged.expectedSha256, Qt::CaseInsensitive) == 0;
    if (!verified && error) {
        *error = QCoreApplication::translate("UpdateCheck", "The staged update failed its integrity check.");
    }
    return verified;
}

bool launchUpdateInstaller(const StagedUpdate& staged, qint64 currentPid, QString* error) {
    auto fail = [error](const QString& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    if (!verifyStagedUpdate(staged, error)) return false;
    if (!staged.lease || !staged.lease->isLocked() || !writeStageMarker(staged.stagingDir)) {
        return fail(QCoreApplication::translate(
            "UpdateCheck", "Could not create update staging directory."));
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
        qint64 installerPid = 0;
        if (!proc.startDetached(&installerPid)) {
            return fail(QCoreApplication::translate(
                "UpdateCheck", "Could not start the Windows update installer."));
        }
        writeStageMarker(staged.stagingDir, installerPid);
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
    arguments << QStringLiteral("30") << QString::number(staged.expectedBytes) << staged.expectedSha256;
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
    qint64 installerPid = 0;
    if (!process.startDetached(&installerPid)) {
        return fail(QCoreApplication::translate("UpdateCheck", "Could not launch updater helper."));
    }
    writeStageMarker(staged.stagingDir, installerPid);
    return true;
#endif
}

QStringList pruneStagedUpdates(qint64 maxAgeSeconds) {
    QStringList removed;
    const QString baseData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (baseData.isEmpty()) return removed;
    QDir updatesDir(QDir(baseData).filePath(QStringLiteral("updates")));
    if (!updatesDir.exists() || QFileInfo(updatesDir.absolutePath()).isSymLink()) return removed;
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-qMax<qint64>(0, maxAgeSeconds));
    const auto entries = updatesDir.entryInfoList({QStringLiteral("mikai-stage-*")},
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& info : entries) {
        const QString path = info.absoluteFilePath();
        const QString markerPath = QDir(path).filePath(QString::fromLatin1(kStageMarkerName));
        if (!QFileInfo::exists(markerPath)) continue;
        QLockFile lease(stageLeasePath(path));
        lease.setStaleLockTime(0);
        if (!lease.tryLock()) continue;
        const QFileInfo markerInfo(markerPath);
        if (!markerInfo.isFile() || markerInfo.isSymLink() || markerInfo.lastModified().toUTC() > cutoff) continue;
        QFile marker(markerPath);
        if (!marker.open(QIODevice::ReadOnly) || marker.readLine(64).trimmed() != QByteArray(kStageMarkerSchema)) continue;
        bool ok = false;
        const qint64 installer = marker.readLine(32).trimmed().toLongLong(&ok);
        const bool complete = marker.atEnd();
        marker.close();
        if (!ok || !complete || installer < 0 || processMayBeRunning(installer)) continue;
        if (QDir(path).removeRecursively()) removed.append(info.fileName());
    }
    return removed;
}

}  // namespace mikai::backend
