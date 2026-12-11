#include "TestUpdateCheck.hpp"

#include <backend/UpdateCheck.hpp>
#include <backend/UpdateInstallerScripts.hpp>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QNetworkRequest>
#include <QDeadlineTimer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>

#include <algorithm>
#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <cerrno>
#include <csignal>
#include <sys/prctl.h>
#include <sys/wait.h>
#endif

namespace {
struct UpdateToolResult {
    int exitCode = -1;
    QByteArray output;
};

bool writeUpdateFixtureFile(const QString& path, const QByteArray& bytes, bool executable = false) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return false;
    file.close();
    return file.error() == QFile::NoError &&
        (!executable || QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner));
}

QByteArray readUpdateFixtureFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

UpdateToolResult runUpdateTool(const QString& program, const QStringList& arguments,
                              const QString& workingDirectory,
                              const QProcessEnvironment& environment = QProcessEnvironment::systemEnvironment()) {
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setWorkingDirectory(workingDirectory);
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForStarted(5000)) return {-1, process.errorString().toUtf8()};
    if (!process.waitForFinished(20000)) {
        process.kill();
        process.waitForFinished(1000);
        return {-1, process.readAll() + QByteArrayLiteral("updater fixture timed out")};
    }
    return {process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1, process.readAll()};
}

#ifdef Q_OS_LINUX
UpdateToolResult runLinuxFixture(mikai::backend::InstallKind kind, const QStringList& arguments,
                                 const QProcessEnvironment& environment = QProcessEnvironment::systemEnvironment()) {
    // The fixtures are finite and launched through the production detached
    // path. Reap only the process reported by that path under the strict launcher.
    int wasSubreaper = 0;
    if (prctl(PR_GET_CHILD_SUBREAPER, &wasSubreaper) != 0 ||
        prctl(PR_SET_CHILD_SUBREAPER, 1) != 0) {
        return {-1, "Could not adopt the detached update fixture."};
    }
    const auto restoreSubreaper = qScopeGuard([&] { prctl(PR_SET_CHILD_SUBREAPER, wasSubreaper); });
    UpdateToolResult result;
    result.exitCode = mikai::backend::runLinuxUpdateHelper(kind, arguments, environment, &result.output);
    static const QRegularExpression pidLine(QStringLiteral("Replacement process started: ([0-9]+)\\n"));
    const auto match = pidLine.match(QString::fromLocal8Bit(result.output));
    if (!match.hasMatch()) return result;
    const auto pid = static_cast<pid_t>(match.captured(1).toInt());
    if (pid <= 0) return {-1, result.output + "Invalid update fixture PID."};
    int status = 0;
    QDeadlineTimer deadline(5000);
    while (!deadline.hasExpired()) {
        const pid_t reaped = waitpid(pid, &status, WNOHANG);
        if (reaped == pid) return result;
        if (reaped < 0 && errno != EINTR) return {-1, result.output + "Could not reap the update fixture."};
        QTest::qSleep(5);
    }
    if (waitpid(pid, &status, WNOHANG) == 0) {
        kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    }
    return {-1, result.output + "The update fixture did not exit."};
}

QByteArray linuxFixtureExecutable(bool startupProtocol = false) {
    const QByteArray prefix = "#!/bin/sh\nif [ \"$1\" = --version ]; then\n";
    return prefix +
        (startupProtocol ? "    printf '%s\\n' mikai-update-ready-v1\n" : "") +
        "    exit 0\nfi\n"
        "printf launched > \"$0.launched\"\n"
        "if [ -n \"$MIKAI_UPDATE_STARTUP_FILE\" ]; then\n"
        "    printf %s mikai-update-ready-v1 > \"$MIKAI_UPDATE_STARTUP_FILE\"\n"
        "fi\n";
}
#endif

class PortableUpdateFixture {
public:
    QTemporaryDir temp;
    // Preserve the literal brackets: Start-Process -WorkingDirectory treats
    // these as wildcard syntax even though they are valid Windows path text.
    QString target = temp.filePath(QStringLiteral("install [portable] 'quoted'"));
    QString source = temp.filePath(QStringLiteral("archive source"));
    QString packageName = QStringLiteral("mikai-9.9.9-fixture");
    QString payload = QDir(source).filePath(packageName);
#ifdef Q_OS_WIN
    mikai::backend::InstallKind kind = mikai::backend::InstallKind::WindowsPortable;
    QString relativeExe = QStringLiteral("mikai.cmd");
    QString archive = temp.filePath(QStringLiteral("update.zip"));
    QByteArray replacement = QByteArrayLiteral("@echo off\r\n> \"%~f0.launched\" echo launched\r\n");
#else
    mikai::backend::InstallKind kind = mikai::backend::InstallKind::LinuxTarball;
    QString relativeExe = QStringLiteral("bin/mikai");
    QString archive = temp.filePath(QStringLiteral("update.tar.gz"));
    QByteArray replacement = linuxFixtureExecutable();
#endif
    QByteArray original = QByteArrayLiteral("original executable bytes\n");
    QByteArray lastOutput;

    QString executable() const { return QDir(target).filePath(relativeExe); }
    QStringList recoveryDirectories() const {
        return QDir(temp.path()).entryList({QStringLiteral(".mikai-update*")},
                                          QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    }
    QString backup(const QString& recovery) const {
        return QDir(temp.filePath(recovery)).filePath(QStringLiteral("previous"));
    }
    bool initialize() {
        return temp.isValid() &&
            writeUpdateFixtureFile(executable(), original, true) &&
            writeUpdateFixtureFile(QDir(target).filePath(QStringLiteral("native/model.bin")), "user model") &&
            writeUpdateFixtureFile(QDir(target).filePath(QStringLiteral(".custom-setting")), "user setting") &&
            writeUpdateFixtureFile(QDir(payload).filePath(relativeExe), replacement, true);
    }
    bool createArchive() {
#ifdef Q_OS_WIN
        const QString creator = temp.filePath(QStringLiteral("archive.ps1"));
        if (!writeUpdateFixtureFile(creator, QByteArrayLiteral(
                "param([string]$Source, [string]$Destination)\n"
                "$ErrorActionPreference = 'Stop'\n"
                "Add-Type -AssemblyName System.IO.Compression.FileSystem\n"
                "[IO.Compression.ZipFile]::CreateFromDirectory($Source, $Destination)\n"))) return false;
        const auto result = runUpdateTool(QStringLiteral("powershell.exe"),
            {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
             QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
             QStringLiteral("-File"), creator, source, archive}, temp.path());
#else
        const auto result = runUpdateTool(QStringLiteral("tar"),
            {QStringLiteral("-czf"), archive, QStringLiteral("-C"), source, QStringLiteral(".")}, temp.path());
#endif
        lastOutput = result.output;
        return result.exitCode == 0;
    }
    UpdateToolResult run(qint64 pid = 2147483647,
                         const QProcessEnvironment& environment = QProcessEnvironment::systemEnvironment()) {
#ifdef Q_OS_WIN
        const QString script = temp.filePath(QStringLiteral("apply-update.ps1"));
        if (!writeUpdateFixtureFile(script, mikai::backend::updateInstallerScript(kind))) return {};
        return runUpdateTool(QStringLiteral("powershell.exe"),
            {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
             QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
             QStringLiteral("-File"), script, QString::number(pid), archive, target, relativeExe,
             QStringLiteral("0")}, temp.path(), environment);
#else
        const QString script = temp.filePath(QStringLiteral("apply-update.sh"));
        if (!writeUpdateFixtureFile(script, mikai::backend::updateInstallerScript(kind))) return {};
        return runLinuxFixture(kind,
            {script, QString::number(pid), archive, target, relativeExe, QStringLiteral("0")}, environment);
#endif
    }
};

#ifdef Q_OS_LINUX
QString shellQuote(QString value) {
    return QLatin1Char('\'') + value.replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

bool failingUpdateTool(const QTemporaryDir& temp, const QString& tool, bool failRollback,
                       bool failAfterCopy, QProcessEnvironment* environment) {
    const QString realTool = QStandardPaths::findExecutable(tool);
    if (realTool.isEmpty()) return false;
    const QString toolsDir = temp.filePath(QStringLiteral("fixture tools"));
    const QString condition = failRollback ? QStringLiteral("-ge") : QStringLiteral("-eq");
    const QString invoke = QStringLiteral("exec %1 \"$@\"\n").arg(shellQuote(realTool));
    const QString failure = failAfterCopy
        ? QStringLiteral("%1 \"$@\"\nexit 73\n").arg(shellQuote(realTool))
        : QStringLiteral("exit 73\n");
    const QString script = QStringLiteral(
        "#!/bin/sh\ncount=0\n"
        "[ ! -f \"$MIKAI_UPDATER_FIXTURE_COUNTER\" ] || count=$(cat \"$MIKAI_UPDATER_FIXTURE_COUNTER\")\n"
        "count=$((count+1))\nprintf '%s\\n' \"$count\" > \"$MIKAI_UPDATER_FIXTURE_COUNTER\"\n"
        "if [ \"$count\" %1 2 ]; then\n%2fi\n%3").arg(condition, failure, invoke);
    if (!writeUpdateFixtureFile(QDir(toolsDir).filePath(tool), script.toUtf8(), true)) return false;
    environment->insert(QStringLiteral("MIKAI_UPDATER_FIXTURE_COUNTER"), temp.filePath(QStringLiteral("counter")));
    environment->insert(QStringLiteral("PATH"), toolsDir + QDir::listSeparator() + environment->value(QStringLiteral("PATH")));
    return true;
}
#endif
}  // namespace

using mikai::backend::UpdateCheckStatus;
using mikai::backend::parseLatestReleaseResponse;

namespace {
QByteArray payload(const QByteArray& tag, const QByteArray& url = {},
                  bool draft = false, bool prerelease = false) {
    const QByteArray releaseUrl = url.isEmpty()
        ? QByteArray("https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/") + tag : url;
    return QByteArray("{\"tag_name\":\"") + tag + "\",\"html_url\":\"" + releaseUrl +
           "\",\"draft\":" + (draft ? "true" : "false") +
           ",\"prerelease\":" + (prerelease ? "true" : "false") + "}";
}

QJsonObject releaseAsset(const QString& tag, const char* name, qint64 id) {
    const QString fileName = QString::fromLatin1(name);
    return QJsonObject{
        {QStringLiteral("name"), fileName},
        {QStringLiteral("id"), id},
        {QStringLiteral("size"), 4096},
        {QStringLiteral("browser_download_url"),
         QStringLiteral("https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/") +
             tag + QLatin1Char('/') + fileName}};
}

QJsonObject releaseWithAssets(const QString& tag, QJsonArray assets, bool nightly = false) {
    auto release = QJsonDocument::fromJson(payload(tag.toLatin1(), {}, false, nightly)).object();
    release.insert(QStringLiteral("assets"), assets);
    return release;
}

QJsonObject versionedNightlyFixture(const QString& commit, const QString& published, bool draft = false) {
    const QString tag = QStringLiteral("nightly-%1-9742-2").arg(commit);
    QJsonArray assets;
    qint64 id = 100;
    for (const char* name : {"mikai-0.2.4.2-windows-x64-portable.zip",
                            "mikai-0.2.4.2-windows-x64-setup.exe",
                            "mikai-0.2.4.2-linux-x86_64.tar.gz",
                            "mikai-0.2.4.2-windows-x64-verification.zip",
                            "mikai-0.2.4.2-linux-x86_64-verification.zip",
                            "mikai-0.2.4.2-source.tar.gz", "SHA256SUMS",
                            "third-party.json", "provenance.json", "RELEASE-NOTES.txt"}) {
        assets.append(releaseAsset(tag, name, ++id));
    }
    auto release = releaseWithAssets(tag, assets, true);
    release.insert(QStringLiteral("published_at"), published);
    release.insert(QStringLiteral("name"), QStringLiteral("Nightly fixture"));
    release.insert(QStringLiteral("draft"), draft);
    return release;
}

constexpr auto kStableImage = "mikai-0.2.4.2-x86_64.AppImage";
constexpr auto kNightlyTarball = "mikai-0.2.4.1-linux-x86_64.tar.gz";

QByteArray stableAppImageFixture(const QString& tag, const char* imageName, qint64 firstId) {
    return QJsonDocument(releaseWithAssets(tag, {releaseAsset(tag, imageName, firstId),
                                                releaseAsset(tag, "SHA256SUMS", firstId + 1)})).toJson();
}

QByteArray checksummedName(const char* name) {
    return QByteArray(64, '0') + "  " + name + '\n';
}

}  // namespace

void TestUpdateCheck::comparesNumericVersionComponents() {
    auto result = parseLatestReleaseResponse(payload("v1.10.0"), QStringLiteral("1.9.9"));
    QCOMPARE(result.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(result.version, QStringLiteral("1.10.0"));
    result = parseLatestReleaseResponse(payload("v1.2.3"), QStringLiteral("1.2.3"));
    QCOMPARE(result.status, UpdateCheckStatus::UpToDate);
    result = parseLatestReleaseResponse(payload("v1.2.3"), QStringLiteral("1.2.4"));
    QCOMPARE(result.status, UpdateCheckStatus::UpToDate);
    result = parseLatestReleaseResponse(payload("v0.2.3.1"), QStringLiteral("0.2.3"));
    QCOMPARE(result.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(result.version, QStringLiteral("0.2.3.1"));
    result = parseLatestReleaseResponse(payload("v0.2.3"), QStringLiteral("0.2.3.1"));
    QCOMPARE(result.status, UpdateCheckStatus::UpToDate);
    QCOMPARE(parseLatestReleaseResponse(payload("v2.0.0"), QStringLiteral("invalid")).status,
             UpdateCheckStatus::Failed);
}

void TestUpdateCheck::rejectsMalformedAndUnsafeResponses() {
    QCOMPARE(parseLatestReleaseResponse("not json", QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
    QCOMPARE(parseLatestReleaseResponse(payload("v1.2"), QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
    QCOMPARE(parseLatestReleaseResponse(payload("v1.2.3", "https://github.com.evil.test/x"),
                                        QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
    QCOMPARE(parseLatestReleaseResponse(payload("v1.2.3", "http://github.com/x"),
                                        QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
}

void TestUpdateCheck::ignoresPrereleaseAndDrafts() {
    QCOMPARE(parseLatestReleaseResponse(payload("v2.0.0", "https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v2.0.0", false, true),
                                        QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
    QCOMPARE(parseLatestReleaseResponse(payload("v2.0.0", "https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v2.0.0", true),
                                        QStringLiteral("1.0.0")).status,
             UpdateCheckStatus::Failed);
}

void TestUpdateCheck::parsesReleaseAssetsAndSha256Sums() {
    const QByteArray json =
        R"({"tag_name":"v1.5.0","html_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v1.5.0","draft":false,"prerelease":false,"assets":[)"
        R"({"name":"Mikai-1.5.0-x86_64.AppImage","id":100,"size":1048576,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/v1.5.0/Mikai-1.5.0-x86_64.AppImage"},)"
        R"({"name":"SHA256SUMS","id":101,"size":128,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/v1.5.0/SHA256SUMS"},)"
        R"({"name":"evil.AppImage","id":102,"size":10,"browser_download_url":"https://evil.example/evil.AppImage"},)"
        R"({"name":"wrong-tag.AppImage","id":103,"size":10,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/v1.5.1/wrong-tag.AppImage"},)"
        R"({"name":"no-id.AppImage","size":10,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/v1.5.0/no-id.AppImage"}]})";
    const auto parsed = parseLatestReleaseResponse(json, QStringLiteral("1.4.0"));
    QCOMPARE(parsed.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(parsed.assets.size(), 2);
    const QByteArray sumText =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef  Mikai-1.5.0-x86_64.AppImage\n";
    const auto appImg = mikai::backend::selectUpdateAsset(
        parsed, mikai::backend::InstallKind::LinuxAppImage, sumText);
    QVERIFY(appImg.has_value());
    QCOMPARE(appImg->name, QStringLiteral("Mikai-1.5.0-x86_64.AppImage"));
    auto unsafe = parsed;
    unsafe.assets = {
        {QStringLiteral("../../payload.AppImage"), 100, 10},
        {QStringLiteral("..\\payload.AppImage"), 101, 10},
    };
    QVERIFY(!mikai::backend::selectUpdateAsset(
                 unsafe, mikai::backend::InstallKind::LinuxAppImage, sumText));
    QVERIFY(mikai::backend::findChecksumsAsset(parsed.assets));
    QCOMPARE(mikai::backend::parseSha256Sums(sumText, appImg->name),
             QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    QVERIFY(mikai::backend::parseSha256Sums(sumText + sumText, appImg->name).isEmpty());
    QCOMPARE(mikai::backend::detectInstallKind(QStringLiteral("/usr/bin/mikai"), QString()),
             mikai::backend::InstallKind::SystemPackage);
}

void TestUpdateCheck::selectsExactlyOneChecksummedPlatformPackage() {
    using namespace mikai::backend;
    constexpr auto portable = "mikai-0.2.4.1-windows-x64-portable.zip";
    constexpr auto setup = "mikai-0.2.4.1-windows-x64-setup.exe";
    constexpr auto tarball = "mikai-0.2.4.1-linux-x86_64.tar.gz";
    constexpr auto oldPortable = "mikai-0.2.3.2-windows-x64-portable.zip";
    UpdateCheckResult release;
    release.channel = UpdateChannel::Nightly;
    QByteArray sums;
    for (const char* name : {portable, setup, tarball, "mikai-0.2.4.1-windows-x64-verification.zip",
                             "mikai-0.2.4.1-source.tar.gz", "VulkanRT-X64-1.4.363.0-Installer.exe"}) {
        sums += checksummedName(name);
        release.assets.append(UpdateAsset{QString::fromLatin1(name), 1, 100});
    }
    for (const char* name : {oldPortable, "mikai-0.2.3.2-windows-x64-setup.exe",
                             "mikai-0.2.3.2-linux-x86_64.tar.gz"}) {
        release.assets.prepend(UpdateAsset{QString::fromLatin1(name), 2, 100});
    }
    const auto expect = [&](InstallKind kind, const char* expected) {
        const auto asset = selectUpdateAsset(release, kind, sums);
        QVERIFY(asset.has_value());
        QCOMPARE(asset->name, QString::fromLatin1(expected));
    };
    for (int order = 0; order < 2; ++order) {
        expect(InstallKind::WindowsPortable, portable);
        expect(InstallKind::WindowsInstaller, setup);
        expect(InstallKind::LinuxTarball, tarball);
        QVERIFY(!selectUpdateAsset(release, InstallKind::LinuxAppImage, sums));
        std::reverse(release.assets.begin(), release.assets.end());
    }

    QVERIFY(!selectUpdateAsset(release, InstallKind::WindowsPortable, sums + checksummedName(oldPortable)));
    QVERIFY(!selectUpdateAsset(release, InstallKind::WindowsPortable, sums + checksummedName(portable)));
    release.assets.append(UpdateAsset{QString::fromLatin1(portable), 3, 100});
    QVERIFY(!selectUpdateAsset(release, InstallKind::WindowsPortable, sums));
    release.assets.removeLast();

    release.channel = UpdateChannel::Stable;
    release.version = QStringLiteral("0.2.3.2");
    QVERIFY(!selectUpdateAsset(release, InstallKind::WindowsPortable, sums));
    sums += checksummedName(oldPortable);
    expect(InstallKind::WindowsPortable, oldPortable);
}

void TestUpdateCheck::parsesNightlyPrereleaseAndChannelSwitch() {
    const QByteArray json =
        R"({"tag_name":"nightly","name":"Nightly 20261120-abcdef1","target_commitish":"abcdef1234567890","html_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/nightly","draft":false,"prerelease":true,"assets":[)"
        R"({"name":"Mikai-nightly-x86_64.AppImage","id":100,"size":2048,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/nightly/Mikai-nightly-x86_64.AppImage"},)"
        R"({"name":"SHA256SUMS","id":101,"size":128,"browser_download_url":"https://github.com/smyhlin/Mikai-Ja-Nai/releases/download/nightly/SHA256SUMS"}]})";
    const auto newerNightly =
        mikai::backend::parseNightlyReleaseResponse(json, QStringLiteral("1111111"), false);
    QCOMPARE(newerNightly.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(newerNightly.channel, mikai::backend::UpdateChannel::Nightly);
    QCOMPARE(newerNightly.commitSha, QStringLiteral("abcdef1"));
    QCOMPARE(newerNightly.assets.size(), 2);

    const auto sameNightly =
        mikai::backend::parseNightlyReleaseResponse(json, QStringLiteral("abcdef1"), false);
    QCOMPARE(sameNightly.status, UpdateCheckStatus::UpToDate);

    const auto forcedSwitch =
        mikai::backend::parseNightlyReleaseResponse(json, QStringLiteral("abcdef1"), true);
    QCOMPARE(forcedSwitch.status, UpdateCheckStatus::UpdateAvailable);
}

void TestUpdateCheck::selectsNewestCompleteVersionedNightly() {
    const QString expected(40, QLatin1Char('b'));
    auto earlier = versionedNightlyFixture(QString(40, QLatin1Char('a')), QStringLiteral("2026-11-25T00:00:00Z"));
    auto latest = versionedNightlyFixture(expected, QStringLiteral("2026-11-26T00:00:00Z"));
    auto draft = versionedNightlyFixture(QString(40, QLatin1Char('c')), QStringLiteral("2026-11-27T00:00:00Z"), true);
    auto incomplete = versionedNightlyFixture(QString(40, QLatin1Char('d')), QStringLiteral("2026-11-28T00:00:00Z"));
    auto incompleteAssets = incomplete.value(QStringLiteral("assets")).toArray();
    incompleteAssets.removeLast();
    incomplete.insert(QStringLiteral("assets"), incompleteAssets);
    const QByteArray json = QJsonDocument(QJsonArray{draft, earlier, incomplete, latest}).toJson();
    using mikai::backend::parseNightlyReleaseListResponse;
    const auto available = parseNightlyReleaseListResponse(json, QString(40, QLatin1Char('a')));
    QCOMPARE(available.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(available.commitSha, expected);
    QCOMPARE(available.assets.size(), 10);
    QCOMPARE(parseNightlyReleaseListResponse(json, expected).status, UpdateCheckStatus::UpToDate);
    const QString samePrefix = expected.left(7) + QString(33, QLatin1Char('f'));
    QCOMPARE(parseNightlyReleaseListResponse(json, samePrefix).status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(parseNightlyReleaseListResponse("[{}]").status, UpdateCheckStatus::Failed);
}

void TestUpdateCheck::gatesManualAndAutomaticOffersByInstallFormat() {
    using namespace mikai::backend;
    const QString legacyTag = QStringLiteral("nightly");
    const auto legacy = parseNightlyReleaseResponse(QJsonDocument(releaseWithAssets(legacyTag,
        {releaseAsset(legacyTag, "mikai-0.2.3.2-linux-x86_64.tar.gz", 100),
         releaseAsset(legacyTag, kNightlyTarball, 101),
         releaseAsset(legacyTag, "SHA256SUMS", 102)}, true)).toJson(), QStringLiteral("1111111"));
    const auto versioned = parseNightlyReleaseListResponse(QJsonDocument(QJsonArray{
        versionedNightlyFixture(QString(40, QLatin1Char('c')), QStringLiteral("2026-11-26T00:00:00Z"))
    }).toJson(), QStringLiteral("1111111"));
    const auto stable = parseLatestReleaseResponse(
        stableAppImageFixture(QStringLiteral("v0.2.4.2"), kStableImage, 200), QStringLiteral("0.2.4.1"));
    QCOMPARE(legacy.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(versioned.status, UpdateCheckStatus::UpdateAvailable);
    QCOMPARE(stable.status, UpdateCheckStatus::UpdateAvailable);
    for (bool automatic : {false, true}) {
        for (const auto* nightly : {&legacy, &versioned}) {
            const auto appImage = decideUpdateOffer(*nightly, InstallKind::LinuxAppImage, UpdateChannel::Nightly, automatic);
            QCOMPARE(appImage.block, UpdateInstallBlock::MissingPackage);
            QVERIFY(!appImage.automaticallyDownload);
            const auto tarball = decideUpdateOffer(*nightly, InstallKind::LinuxTarball, UpdateChannel::Nightly, automatic);
            QCOMPARE(tarball.block, UpdateInstallBlock::None);
            QCOMPARE(tarball.automaticallyDownload, automatic);
        }
        const auto appImage = decideUpdateOffer(stable, InstallKind::LinuxAppImage, UpdateChannel::Stable, automatic);
        QCOMPARE(appImage.block, UpdateInstallBlock::None);
        QCOMPARE(appImage.automaticallyDownload, automatic);
        const auto systemPackage = decideUpdateOffer(stable, InstallKind::SystemPackage, UpdateChannel::Stable, automatic);
        QCOMPARE(systemPackage.block, UpdateInstallBlock::ManagedExternally);
        QVERIFY(!systemPackage.automaticallyDownload);
    }

    const QString stableTag = QStringLiteral("v0.2.4.2");
    const auto wrongVersion = parseLatestReleaseResponse(
        stableAppImageFixture(stableTag, "mikai-0.2.4.1-x86_64.AppImage", 400), QStringLiteral("0.2.4.1"));
    QCOMPARE(decideUpdateOffer(wrongVersion, InstallKind::LinuxAppImage, UpdateChannel::Stable, true).block,
             UpdateInstallBlock::MissingPackage);
    const auto unsignedRelease = parseLatestReleaseResponse(
        QJsonDocument(releaseWithAssets(stableTag, {releaseAsset(stableTag, kStableImage, 500)})).toJson(),
        QStringLiteral("0.2.4.1"));
    QCOMPARE(decideUpdateOffer(unsignedRelease, InstallKind::LinuxAppImage, UpdateChannel::Stable, true).block,
             UpdateInstallBlock::MissingChecksums);
}

void TestUpdateCheck::refusesAnOpenOfferAfterChannelChange() {
    using namespace mikai::backend;
    const auto offer = parseLatestReleaseResponse(
        stableAppImageFixture(QStringLiteral("v0.2.4.2"), kStableImage, 200), QStringLiteral("0.2.4.1"));
    QCOMPARE(decideUpdateOffer(offer, InstallKind::LinuxAppImage, UpdateChannel::Stable).block,
             UpdateInstallBlock::None);
    for (bool automatic : {false, true}) {
        const auto changed = decideUpdateOffer(offer, InstallKind::LinuxAppImage, UpdateChannel::Nightly, automatic);
        QCOMPARE(changed.block, UpdateInstallBlock::ChannelChanged);
        QVERIFY(!changed.automaticallyDownload);
    }
}

void TestUpdateCheck::keepsTheOfferedAssetsAfterPublication() {
    using namespace mikai::backend;
    const auto expectRequests = [](const UpdateCheckResult& offer, InstallKind kind,
                                   const char* package, qint64 packageId, qint64 checksumsId) {
        const auto asset = selectUpdateAsset(offer, kind, checksummedName(package));
        const auto sums = findChecksumsAsset(offer.assets);
        QVERIFY(asset);
        QVERIFY(sums);
        const auto expectRequest = [](const QNetworkRequest& request, qint64 id) {
            QCOMPARE(request.url(), QUrl(QStringLiteral(
                "https://api.github.com/repos/smyhlin/Mikai-Ja-Nai/releases/assets/%1").arg(id)));
            QCOMPARE(request.rawHeader("Accept"), QByteArrayLiteral("application/octet-stream"));
            QVERIFY(!request.hasRawHeader("Authorization"));
        };
        expectRequest(updateAssetRequest(*sums), checksumsId);
        expectRequest(updateAssetRequest(*asset), packageId);
    };

    const QString localVersion = QStringLiteral("0.2.4.1");
    constexpr qint64 kImageId = 4'000'000'200;
    const auto stableOffer = parseLatestReleaseResponse(
        stableAppImageFixture(QStringLiteral("v0.2.4.2"), kStableImage, kImageId), localVersion);
    const auto stablePublication = parseLatestReleaseResponse(
        stableAppImageFixture(QStringLiteral("v0.2.4.3"), "mikai-0.2.4.3-x86_64.AppImage", 300), localVersion);
    QCOMPARE(stablePublication.status, UpdateCheckStatus::UpdateAvailable);
    QVERIFY(!selectUpdateAsset(stableOffer, InstallKind::LinuxAppImage,
                               checksummedName("mikai-0.2.4.3-x86_64.AppImage")));
    expectRequests(stablePublication, InstallKind::LinuxAppImage, "mikai-0.2.4.3-x86_64.AppImage", 300, 301);
    expectRequests(stableOffer, InstallKind::LinuxAppImage, kStableImage, kImageId, kImageId + 1);

    const auto legacyNightly = [](const QString& commit, qint64 firstId) {
        const QString tag = QStringLiteral("nightly");
        auto release = releaseWithAssets(tag, {releaseAsset(tag, kNightlyTarball, firstId),
                                               releaseAsset(tag, "SHA256SUMS", firstId + 1)}, true);
        release.insert(QStringLiteral("target_commitish"), commit);
        return parseNightlyReleaseResponse(QJsonDocument(release).toJson(), QStringLiteral("1111111"));
    };
    // Legacy uploads can reuse the public tag, filenames and sizes. Only the
    // immutable IDs keep the offered checksum and package on the old build.
    const auto nightlyOffer = legacyNightly(QString(40, QLatin1Char('a')), 100);
    const auto nightlyPublication = legacyNightly(QString(40, QLatin1Char('b')), 110);
    QCOMPARE(nightlyPublication.status, UpdateCheckStatus::UpdateAvailable);
    expectRequests(nightlyPublication, InstallKind::LinuxTarball, kNightlyTarball, 110, 111);
    expectRequests(nightlyOffer, InstallKind::LinuxTarball, kNightlyTarball, 100, 101);
}

void TestUpdateCheck::portablePackageRootRequiresSafePackageLayout() {
    using mikai::backend::InstallKind;
    using mikai::backend::portableUpdateRoot;
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString root = temp.filePath(QStringLiteral("portable"));
    const QString exe = QDir(root).filePath(QStringLiteral("bin/mikai"));
    QVERIFY(writeUpdateFixtureFile(exe, "fixture", true));
    QVERIFY(portableUpdateRoot(exe, InstallKind::LinuxTarball).isEmpty());
    QVERIFY(writeUpdateFixtureFile(QDir(root).filePath(QStringLiteral("VERSION")), "fixture"));
    QVERIFY(writeUpdateFixtureFile(QDir(root).filePath(QStringLiteral("share/licenses/mikai/third-party.json")), "{}"));
    QCOMPARE(portableUpdateRoot(exe, InstallKind::LinuxTarball), root);
    const QString windowsExe = QDir(root).filePath(QStringLiteral("mikai.exe"));
    QVERIFY(writeUpdateFixtureFile(windowsExe, "fixture"));
    QVERIFY(portableUpdateRoot(windowsExe, InstallKind::WindowsPortable).isEmpty());
    QVERIFY(writeUpdateFixtureFile(QDir(root).filePath(QStringLiteral("third-party.json")), "{}"));
    QCOMPARE(portableUpdateRoot(windowsExe, InstallKind::WindowsPortable), root);
    const QString buildExe = temp.filePath(QStringLiteral("build/mikai"));
    QVERIFY(writeUpdateFixtureFile(buildExe, "fixture", true));
    QVERIFY(portableUpdateRoot(buildExe, InstallKind::LinuxTarball).isEmpty());
#ifndef Q_OS_WIN
    const QString alias = temp.filePath(QStringLiteral("linked portable"));
    QVERIFY(QFile::link(root, alias));
    QVERIFY(portableUpdateRoot(QDir(alias).filePath(QStringLiteral("bin/mikai")), InstallKind::LinuxTarball).isEmpty());
    QVERIFY(QFile::rename(QDir(root).filePath(QStringLiteral("bin")), QDir(root).filePath(QStringLiteral("real-bin"))));
    QVERIFY(QFile::link(QDir(root).filePath(QStringLiteral("real-bin")), QDir(root).filePath(QStringLiteral("bin"))));
    QVERIFY(portableUpdateRoot(exe, InstallKind::LinuxTarball).isEmpty());
#endif
}

void TestUpdateCheck::portableUpdaterPublishesVersionedPackageAndPreservesUserFiles() {
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY2(result.exitCode == 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.replacement);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))), QByteArray("user model"));
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral(".custom-setting"))), QByteArray("user setting"));
    QVERIFY(!QFileInfo::exists(QDir(fixture.target).filePath(fixture.packageName)));
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fixture.executable() + QStringLiteral(".launched")), 5000);
    const QStringList recoveries = fixture.recoveryDirectories();
    QCOMPARE(recoveries.size(), 1);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.backup(recoveries.first())).filePath(fixture.relativeExe)), fixture.original);
}

void TestUpdateCheck::portableUpdaterResolvesVersionedLauncher() {
#ifndef Q_OS_LINUX
    QSKIP("CMake's Linux package uses a versioned executable and stable launcher symlink.");
#else
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    const QString oldVersioned = QDir(fixture.target).filePath(QStringLiteral("bin/mikai-0.2.4.2"));
    const QString newVersioned = QDir(fixture.payload).filePath(QStringLiteral("bin/mikai-0.2.4.3"));
    QVERIFY(QFile::rename(fixture.executable(), oldVersioned));
    QVERIFY(QFile::rename(QDir(fixture.payload).filePath(fixture.relativeExe), newVersioned));
    QCOMPARE(runUpdateTool(QStringLiteral("ln"), {QStringLiteral("-s"), QStringLiteral("mikai-0.2.4.2"), fixture.executable()}, fixture.temp.path()).exitCode, 0);
    QCOMPARE(runUpdateTool(QStringLiteral("ln"), {QStringLiteral("-s"), QStringLiteral("mikai-0.2.4.3"), QDir(fixture.payload).filePath(fixture.relativeExe)}, fixture.temp.path()).exitCode, 0);
    QVERIFY(writeUpdateFixtureFile(QDir(fixture.payload).filePath(QStringLiteral("share/mikai/shaders/shader.glsl")), "fixture shader"));
    QCOMPARE(runUpdateTool(QStringLiteral("ln"), {QStringLiteral("-s"), QStringLiteral("../share/mikai/shaders"), QDir(fixture.payload).filePath(QStringLiteral("bin/shaders"))}, fixture.temp.path()).exitCode, 0);
    QVERIFY(writeUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("VERSION")), "fixture"));
    QVERIFY(writeUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("share/licenses/mikai/third-party.json")), "{}"));
    QCOMPARE(mikai::backend::portableUpdateRoot(fixture.executable(), fixture.kind), fixture.target);
    QCOMPARE(mikai::backend::portableUpdateRoot(oldVersioned, fixture.kind), fixture.target);
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY2(result.exitCode == 0, result.output.constData());
    QVERIFY(QFileInfo(fixture.executable()).isSymLink());
    QVERIFY(QFileInfo(fixture.executable()).symLinkTarget().endsWith(QLatin1String("/mikai-0.2.4.3")));
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.replacement);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("bin/shaders/shader.glsl"))), QByteArray("fixture shader"));
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fixture.executable() + QStringLiteral(".launched")), 5000);
    const QStringList recoveries = fixture.recoveryDirectories();
    QCOMPARE(recoveries.size(), 1);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.backup(recoveries.first())).filePath(fixture.relativeExe)), fixture.original);
#endif
}

void TestUpdateCheck::portableUpdaterRejectsEscapingLauncher_data() {
    QTest::addColumn<QString>("mode");
    QTest::newRow("absolute executable link") << QStringLiteral("absolute");
    QTest::newRow("relative escaping executable link") << QStringLiteral("relative");
    QTest::newRow("linked executable ancestor") << QStringLiteral("ancestor");
}

void TestUpdateCheck::portableUpdaterRejectsEscapingLauncher() {
#ifndef Q_OS_LINUX
    QSKIP("The Linux tarball's relative symlink policy is Linux-specific.");
#else
    QFETCH(QString, mode);
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    const QString payloadExe = QDir(fixture.payload).filePath(fixture.relativeExe);
    if (mode == QLatin1String("ancestor")) {
        const QString bin = QDir(fixture.payload).filePath(QStringLiteral("bin"));
        QVERIFY(QDir().rename(bin, QDir(fixture.payload).filePath(QStringLiteral("real-bin"))));
        QCOMPARE(runUpdateTool(QStringLiteral("ln"), {QStringLiteral("-s"), QStringLiteral("real-bin"), bin}, fixture.temp.path()).exitCode, 0);
    } else {
        const QString outside = fixture.temp.filePath(QStringLiteral("external-executable"));
        QVERIFY(writeUpdateFixtureFile(outside, fixture.replacement, true));
        QVERIFY(QFile::remove(payloadExe));
        const QString link = mode == QLatin1String("absolute") ? outside : QStringLiteral("../../../external-executable");
        QCOMPARE(runUpdateTool(QStringLiteral("ln"), {QStringLiteral("-s"), link, payloadExe}, fixture.temp.path()).exitCode, 0);
    }
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY2(result.exitCode != 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QVERIFY(!QFileInfo::exists(fixture.temp.filePath(QStringLiteral("external-executable.launched"))));
    QVERIFY(fixture.recoveryDirectories().isEmpty());
#endif
}

void TestUpdateCheck::portableUpdaterRejectsArchiveLinkTraversal() {
#ifndef Q_OS_LINUX
    QSKIP("The hostile tar member fixture targets the Linux tar helper.");
#else
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    const QString outside = fixture.temp.filePath(QStringLiteral("outside extraction"));
    QVERIFY(writeUpdateFixtureFile(QDir(outside).filePath(QStringLiteral("sentinel")), "external bytes"));
    QVERIFY(QFile::link(outside, QDir(fixture.payload).filePath(QStringLiteral("link"))));
    const QString injection = fixture.temp.filePath(QStringLiteral("injection source"));
    QVERIFY(writeUpdateFixtureFile(QDir(injection).filePath(QStringLiteral("injected")), "must not escape"));
    // The second member is deliberately placed after a link to an external
    // directory. GNU tar's default extraction must refuse to traverse it;
    // the updater must stop and leave both the installation and sentinel intact.
    const QString transform = QStringLiteral("--transform=s|^injected$|%1/link/escaped|").arg(fixture.packageName);
    const auto packed = runUpdateTool(QStringLiteral("tar"),
        {QStringLiteral("-czf"), fixture.archive, transform, QStringLiteral("-C"), fixture.source,
         fixture.packageName, QStringLiteral("-C"), injection, QStringLiteral("injected")}, fixture.temp.path());
    QVERIFY2(packed.exitCode == 0, packed.output.constData());
    const auto result = fixture.run();
    QVERIFY2(result.exitCode != 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QCOMPARE(readUpdateFixtureFile(QDir(outside).filePath(QStringLiteral("sentinel"))), QByteArray("external bytes"));
    QVERIFY(!QFileInfo::exists(QDir(outside).filePath(QStringLiteral("escaped"))));
    QVERIFY(fixture.recoveryDirectories().isEmpty());
#endif
}

void TestUpdateCheck::portableUpdaterRefusesRunningApplication() {
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run(QCoreApplication::applicationPid());
    QVERIFY(result.exitCode != 0);
    QVERIFY2(result.output.contains("still running"), result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QVERIFY(fixture.recoveryDirectories().isEmpty());
    QVERIFY(!QFileInfo::exists(fixture.executable() + QStringLiteral(".launched")));
}

void TestUpdateCheck::portableUpdaterRejectsMalformedArchiveAndPayload_data() {
    QTest::addColumn<QString>("mode");
    QTest::newRow("corrupt archive") << QStringLiteral("corrupt");
    QTest::newRow("missing executable") << QStringLiteral("missing");
    QTest::newRow("multiple roots") << QStringLiteral("multiple");
}

void TestUpdateCheck::portableUpdaterRejectsMalformedArchiveAndPayload() {
    QFETCH(QString, mode);
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    if (mode == QLatin1String("missing")) {
        QVERIFY(QFile::remove(QDir(fixture.payload).filePath(fixture.relativeExe)));
    } else if (mode == QLatin1String("multiple")) {
        QVERIFY(writeUpdateFixtureFile(QDir(fixture.source).filePath(QStringLiteral("unexpected.txt")), "extra root"));
    }
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    if (mode == QLatin1String("corrupt")) QVERIFY(writeUpdateFixtureFile(fixture.archive, "not an archive"));
    const auto result = fixture.run();
    QVERIFY2(result.exitCode != 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))), QByteArray("user model"));
    QVERIFY(fixture.recoveryDirectories().isEmpty());
}

void TestUpdateCheck::portableUpdaterLeavesOriginalOnCopyFailure() {
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
#ifdef Q_OS_WIN
    const QString lockedPath = QDir(fixture.target).filePath(QStringLiteral("native/model.bin"));
    struct OwnedHandle {
        HANDLE handle = INVALID_HANDLE_VALUE;
        ~OwnedHandle() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    } locked;
    locked.handle = CreateFileW(reinterpret_cast<const wchar_t*>(lockedPath.utf16()), GENERIC_READ,
                                0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(locked.handle != INVALID_HANDLE_VALUE);
    const auto result = fixture.run();
#elif defined(Q_OS_LINUX)
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QVERIFY(failingUpdateTool(fixture.temp, QStringLiteral("cp"), false, true, &environment));
    const auto result = fixture.run(2147483647, environment);
#else
    QSKIP("Portable updater fixtures run on Windows and Linux.");
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    QVERIFY2(result.exitCode != 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QVERIFY(fixture.recoveryDirectories().isEmpty());
#endif
}

void TestUpdateCheck::portableUpdaterDoesNotFollowDestinationLinks() {
#ifndef Q_OS_LINUX
    QSKIP("The Linux helper replaces copied destination links; the Windows helper rejects reparse points.");
#else
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    const QString outside = fixture.temp.filePath(QStringLiteral("outside installation"));
    QVERIFY(writeUpdateFixtureFile(QDir(outside).filePath(QStringLiteral("library")), "external bytes"));
    QVERIFY(QFile::link(outside, QDir(fixture.target).filePath(QStringLiteral("lib"))));
    QVERIFY(writeUpdateFixtureFile(QDir(fixture.payload).filePath(QStringLiteral("lib/library")), "replacement library"));
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QCOMPARE(result.exitCode, 0);
    QCOMPARE(readUpdateFixtureFile(QDir(outside).filePath(QStringLiteral("library"))), QByteArray("external bytes"));
    QVERIFY(!QFileInfo(QDir(fixture.target).filePath(QStringLiteral("lib"))).isSymLink());
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("lib/library"))), QByteArray("replacement library"));
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fixture.executable() + QStringLiteral(".launched")), 5000);
#endif
}

void TestUpdateCheck::portableUpdaterPreservesPreviousOnPublishFailure_data() {
    QTest::addColumn<bool>("failRollback");
    QTest::newRow("publication fails; rollback succeeds") << false;
    QTest::newRow("publication and rollback fail; backup retained") << true;
}

void TestUpdateCheck::portableUpdaterPreservesPreviousOnPublishFailure() {
#ifndef Q_OS_LINUX
    QSKIP("The Linux helper's rename failure is injected with a private fixture tool.");
#else
    QFETCH(bool, failRollback);
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QVERIFY(failingUpdateTool(fixture.temp, QStringLiteral("mv"), failRollback, false, &environment));
    const auto result = fixture.run(2147483647, environment);
    QVERIFY2(result.exitCode != 0, result.output.constData());
    if (failRollback) {
        QVERIFY(!QFileInfo::exists(fixture.target));
        const QStringList recoveries = fixture.recoveryDirectories();
        QCOMPARE(recoveries.size(), 1);
        QCOMPARE(readUpdateFixtureFile(QDir(fixture.backup(recoveries.first())).filePath(fixture.relativeExe)), fixture.original);
        QVERIFY2(result.output.contains("previous version retained"), result.output.constData());
    } else {
        QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
        QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))), QByteArray("user model"));
        QVERIFY(fixture.recoveryDirectories().isEmpty());
    }
#endif
}

void TestUpdateCheck::appImageUpdaterStagesBeforeReplacingOriginal() {
#ifndef Q_OS_LINUX
    QSKIP("AppImage is available on Linux.");
#else
    for (const bool failCopy : {false, true}) {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString target = temp.filePath(QStringLiteral("Mikai [portable].AppImage"));
        const QString package = temp.filePath(QStringLiteral("new.AppImage"));
        const QString script = temp.filePath(QStringLiteral("apply.sh"));
        const QByteArray replacement = linuxFixtureExecutable();
        QVERIFY(writeUpdateFixtureFile(target, "old image", true));
        QVERIFY(writeUpdateFixtureFile(package, replacement));
        QVERIFY(writeUpdateFixtureFile(script, mikai::backend::updateInstallerScript(mikai::backend::InstallKind::LinuxAppImage)));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        if (failCopy) {
            QVERIFY(failingUpdateTool(temp, QStringLiteral("cp"), false, true, &environment));
            // The AppImage helper has one copy; start its counter at one so
            // that the injected error follows a real partial/staged write.
            QVERIFY(writeUpdateFixtureFile(temp.filePath(QStringLiteral("counter")), "1\n"));
        }
        const auto result = runLinuxFixture(mikai::backend::InstallKind::LinuxAppImage,
            {script, QStringLiteral("2147483647"), package, target, QStringLiteral("0")}, environment);
        QCOMPARE(readUpdateFixtureFile(package), replacement);
        if (failCopy) {
            QVERIFY(result.exitCode != 0);
            QCOMPARE(readUpdateFixtureFile(target), QByteArray("old image"));
        } else {
            QCOMPARE(result.exitCode, 0);
            QCOMPARE(readUpdateFixtureFile(target), replacement);
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(target + QStringLiteral(".launched")), 5000);
            const QStringList recoveries = QDir(temp.path()).entryList({QStringLiteral(".mikai-update*")}, QDir::Dirs | QDir::Hidden);
            QCOMPARE(recoveries.size(), 1);
            QCOMPARE(readUpdateFixtureFile(QDir(temp.filePath(recoveries.first())).filePath(QStringLiteral("previous"))), QByteArray("old image"));
        }
    }
#endif
}

#ifdef Q_OS_LINUX
void TestUpdateCheck::linuxUpdaterRollsBackUnlaunchableReplacement_data() {
    QTest::addColumn<bool>("appImage");
    QTest::addColumn<QByteArray>("replacement");
    const QByteArray missingInterpreter = "#!/nonexistent-mikai-fixture-interpreter\n";
    QTest::newRow("tarball-missing-interpreter") << false << missingInterpreter;
    QTest::newRow("appimage-missing-interpreter") << true << missingInterpreter;
    QTest::newRow("tarball-early-exit") << false << QByteArray("#!/bin/sh\nexit 1\n");
    QTest::newRow("appimage-invalid-format") << true << QByteArray("invalid executable format");
}

void TestUpdateCheck::linuxUpdaterRollsBackUnlaunchableReplacement() {
    using namespace mikai::backend;
    QFETCH(bool, appImage);
    QFETCH(QByteArray, replacement);
    if (appImage) {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString target = temp.filePath(QStringLiteral("Current.AppImage"));
        const QString package = temp.filePath(QStringLiteral("Next.AppImage"));
        const QString script = temp.filePath(QStringLiteral("apply.sh"));
        QVERIFY(writeUpdateFixtureFile(target, "original image", true));
        QVERIFY(writeUpdateFixtureFile(package, replacement, true));
        QVERIFY(writeUpdateFixtureFile(script, updateInstallerScript(InstallKind::LinuxAppImage)));
        const auto result = runLinuxFixture(InstallKind::LinuxAppImage,
            {script, QStringLiteral("2147483647"), package, target, QStringLiteral("0")});
        QVERIFY(result.exitCode > 0);
        QVERIFY2(result.output.contains("previous version was restored"), result.output.constData());
        QCOMPARE(readUpdateFixtureFile(target), QByteArray("original image"));
        QCOMPARE(readUpdateFixtureFile(package), replacement);
        return;
    }

    PortableUpdateFixture fixture;
    fixture.replacement = replacement;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY(result.exitCode > 0);
    QVERIFY2(result.output.contains("previous version was restored"), result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))),
             QByteArray("user model"));
    QVERIFY(fixture.recoveryDirectories().isEmpty());
}

void TestUpdateCheck::linuxUpdaterRefusesConcurrentTransaction() {
    PortableUpdateFixture fixture;
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const QString id = QString::fromLatin1(QCryptographicHash::hash(
        fixture.target.toUtf8(), QCryptographicHash::Sha256).toHex());
    QLockFile lock(fixture.temp.filePath(QStringLiteral(".mikai-update-%1.lock").arg(id)));
    QVERIFY(lock.tryLock());
    const auto result = fixture.run();
    QVERIFY(result.exitCode > 0);
    QVERIFY2(result.output.contains("Another update is active"), result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QVERIFY(fixture.recoveryDirectories().isEmpty());
}

void TestUpdateCheck::linuxUpdaterPreservesBackupWithoutStartupReceipt() {
    PortableUpdateFixture fixture;
    fixture.replacement = "#!/bin/sh\nif [ \"$1\" = --version ]; then\n"
                          "    printf '%s\\n' mikai-update-ready-v1\n"
                          "    exit 0\nfi\nexit 1\n";
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY(result.exitCode > 0);
    QVERIFY2(result.output.contains("Startup was not confirmed"), result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.replacement);
    const QStringList recoveries = fixture.recoveryDirectories();
    QCOMPARE(recoveries.size(), 1);
    const QString backup = fixture.backup(recoveries.first());
    QCOMPARE(readUpdateFixtureFile(QDir(backup).filePath(fixture.relativeExe)), fixture.original);
    QVERIFY(!QFileInfo::exists(QFileInfo(backup).dir().filePath(QStringLiteral("confirmed-target"))));
}

void TestUpdateCheck::linuxUpdaterRetainsOnlyOneConfirmedBackup() {
    PortableUpdateFixture fixture;
    fixture.replacement = linuxFixtureExecutable(true);
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const QString manual = fixture.temp.filePath(
        QStringLiteral(".mikai-update.unknown1/previous/user-backup"));
    QVERIFY(writeUpdateFixtureFile(manual, "unowned"));
    const QString other = fixture.temp.filePath(QStringLiteral(".mikai-update.foreign1"));
    QVERIFY(writeUpdateFixtureFile(QDir(other).filePath(QStringLiteral("confirmed-target")), "another installation"));
    QVERIFY(writeUpdateFixtureFile(QDir(other).filePath(QStringLiteral("previous/other-model")), "other model"));
    QVERIFY(QFile::setPermissions(other, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    for (int i = 0; i != 3; ++i) {
        const auto result = fixture.run();
        QCOMPARE(result.exitCode, 0);
        QCOMPARE(fixture.recoveryDirectories().size(), 3);
        QCOMPARE(readUpdateFixtureFile(manual), QByteArray("unowned"));
        QCOMPARE(readUpdateFixtureFile(QDir(other).filePath(QStringLiteral("previous/other-model"))), QByteArray("other model"));
        QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))),
                 QByteArray("user model"));
    }
}
#endif

void TestUpdateCheck::windowsUpdaterRollsBackUnlaunchableExecutable() {
#ifndef Q_OS_WIN
    QSKIP("Windows Start-Process rollback requires Windows.");
#else
    PortableUpdateFixture fixture;
    fixture.relativeExe = QStringLiteral("mikai.exe");
    fixture.replacement = QByteArrayLiteral("invalid executable fixture");
    QVERIFY(fixture.initialize());
    QVERIFY2(fixture.createArchive(), fixture.lastOutput.constData());
    const auto result = fixture.run();
    QVERIFY2(result.exitCode != 0, result.output.constData());
    QCOMPARE(readUpdateFixtureFile(fixture.executable()), fixture.original);
    QCOMPARE(readUpdateFixtureFile(QDir(fixture.target).filePath(QStringLiteral("native/model.bin"))), QByteArray("user model"));
    QVERIFY(fixture.recoveryDirectories().isEmpty());
#endif
}

int runTestUpdateCheck(int argc, char** argv) {
    TestUpdateCheck test;
    QStringList arguments;
    for (int index = 0; index < argc; ++index)
        arguments.append(QString::fromLocal8Bit(argv[index]));
    // This function-backed suite bypasses main's runOne report capture. The
    // default Qt logger was silent in Windows CI, leaving only rc=1 without a
    // failing assertion. Use the same file-backed failure reporting as the
    // other wrapper suites, while honoring an explicitly requested reporter.
    QTemporaryFile report;
    const bool captureReport = !arguments.contains(QStringLiteral("-o"));
    if (captureReport) {
        if (!report.open()) {
            std::fprintf(stderr, "[mikai_tests] cannot create report for TestUpdateCheck\n");
            return 2;
        }
        report.close();
        arguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
    }
    const int rc = QTest::qExec(&test, arguments);
    if (captureReport && rc != 0) {
        QFile output(report.fileName());
        if (output.open(QIODevice::ReadOnly)) {
            const QByteArray text = output.readAll();
            std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
        } else {
            std::fprintf(stderr, "[mikai_tests] cannot read report for TestUpdateCheck\n");
        }
    }
    std::fflush(stderr);
    return rc;
}
