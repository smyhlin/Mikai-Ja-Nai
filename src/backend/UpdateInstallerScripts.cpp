#include "UpdateInstallerScripts.hpp"
#include "Downloads.hpp"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QThread>

#include <cstdio>

#include <QDir>
#include <QFileInfo>

namespace mikai::backend {
namespace {

// Helpers run outside the installation. GNU coreutils/tar are already the Linux
// package tools; no interpreter or archive library is added to the runtime.
constexpr auto kLinuxPrelude = R"SH(#!/bin/sh
set -eu
umask 077
PID_WAIT=$1
PACKAGE=$2
TARGET=$3
WAIT_SECONDS=30
WORK=
BACKUP=
die() { printf '%s\n' "$*" >&2; exit 1; }
exists() { [ -e "$1" ] || [ -L "$1" ]; }
move_new() {
    ! exists "$2" || return 1
    mv -T -n -- "$1" "$2" || return 1
    ! exists "$1"
}
cleanup() {
    update_status=$?
    trap - 0
    if [ -n "$BACKUP" ] && exists "$BACKUP" && ! exists "$TARGET"; then
        move_new "$BACKUP" "$TARGET" ||
            printf 'Could not restore installation; previous version retained at %s\n' "$BACKUP" >&2
    fi
    if [ -n "$WORK" ]; then
        if [ -n "$BACKUP" ] && exists "$BACKUP"; then
            rm -rf -- "$WORK/extract" "$WORK/next" "$WORK/members" 2>/dev/null || true
            printf 'Previous installation retained at %s\n' "$BACKUP" >&2
        else
            rm -rf -- "$WORK" 2>/dev/null || true
        fi
    fi
    exit "$update_status"
}
trap cleanup 0
trap 'exit 1' 1 2 15
case "$PID_WAIT" in ''|0|*[!0-9]*) die 'Invalid process identifier.' ;; esac
case "$TARGET" in /*) ;; *) die 'The update target must be absolute.' ;; esac
[ "$TARGET" != / ] && [ "$TARGET" != "${HOME:-}" ] || die 'Unsafe update target.'
[ ! -L "$TARGET" ] || die 'The update target is a symbolic link.'
[ -f "$PACKAGE" ] && [ ! -L "$PACKAGE" ] || die 'The staged package is not a regular file.'
PARENT=$(dirname -- "$TARGET")
[ "$(readlink -f -- "$PARENT")" = "$PARENT" ] || die 'The update parent contains a symbolic link.'
launch_replacement() {
    printf '%s\n' 'MIKAI_UPDATER_LAUNCH'
    IFS= read -r launch_result ||
        die 'The launch result is unknown; both installations were preserved.'
    case "$launch_result" in
        ready) retain_confirmed_backup ;;
        started) ;;
        rejected)
            if ! move_new "$TARGET" "$WORK/failed" || ! move_new "$BACKUP" "$TARGET"; then
                die 'The replacement could not be launched or rolled back; see the recovery directory.'
            fi
            die 'The replacement could not be launched; the previous version was restored.'
            ;;
        *) die 'Startup was not confirmed; both installations were preserved.' ;;
    esac
}
retain_confirmed_backup() {
    # Retire only older recovery copies recorded by this protocol for this
    # exact installation. Unmarked, failed and ambiguous copies are preserved.
    printf '%s' "$TARGET" > "$WORK/confirmed-target" || return 0
    owner=$(id -u) || return 0
    for prior in "$PARENT"/.mikai-update.????????; do
        [ "$prior" != "$WORK" ] && [ -d "$prior" ] && [ ! -L "$prior" ] || continue
        [ "$(stat -c '%u:%a' -- "$prior")" = "$owner:700" ] || continue
        [ -f "$prior/confirmed-target" ] && [ ! -L "$prior/confirmed-target" ] || continue
        cmp -s -- "$WORK/confirmed-target" "$prior/confirmed-target" || continue
        [ ! -L "$prior/previous" ] || continue
        rm -rf --one-file-system -- "$prior/previous" || continue
        rm -- "$prior/confirmed-target" || continue
        rmdir -- "$prior" 2>/dev/null || true
    done
}
verify_package() {
    bytes=$(stat -c %s -- "$1") || die 'Could not measure the staged update.'
    [ "$bytes" = "$EXPECTED_BYTES" ] || die 'The staged update failed its integrity check.'
    digest=$(sha256sum < "$1") || die 'Could not hash the staged update.'
    [ "${digest%% *}" = "$EXPECTED_SHA" ] || die 'The staged update failed its integrity check.'
}
wait_for_exit() {
    case "$WAIT_SECONDS" in ''|*[!0-9]*) die 'Invalid wait timeout.' ;; esac
    [ "$WAIT_SECONDS" -le 120 ] || die 'Invalid wait timeout.'
    ticks=$((WAIT_SECONDS * 5))
    while kill -0 "$PID_WAIT" 2>/dev/null && [ "$ticks" -gt 0 ]; do
        sleep 0.2
        ticks=$((ticks - 1))
    done
    ! kill -0 "$PID_WAIT" 2>/dev/null || die 'The application is still running; installation left unchanged.'
}
)SH";

constexpr auto kLinuxTarball = R"SH(
RELATIVE_EXE=$4
WAIT_SECONDS=$5
EXPECTED_BYTES=$6
EXPECTED_SHA=$7
case "$RELATIVE_EXE" in ''|/*|..|../*|*/../*|*/..|*\\*) die 'Unsafe executable path.' ;; esac
[ -d "$TARGET" ] || die 'The portable installation is missing.'
[ -f "$TARGET/$RELATIVE_EXE" ] || die 'The current executable is missing.'
CURRENT_EXE_DIR=$(dirname -- "$TARGET/$RELATIVE_EXE")
[ "$(readlink -f -- "$CURRENT_EXE_DIR")" = "$CURRENT_EXE_DIR" ] || die 'The current executable has linked ancestors.'
case "$(readlink -f -- "$TARGET/$RELATIVE_EXE")" in
    "$TARGET"/*) ;;
    *) die 'The current executable escapes its installation.' ;;
esac
wait_for_exit
WORK=$(mktemp -d "$PARENT/.mikai-update.XXXXXXXX")
BACKUP=$WORK/previous
mkdir -- "$WORK/extract" "$WORK/next"
cp --reflink=auto -- "$PACKAGE" "$WORK/package.tar.gz"
PACKAGE=$WORK/package.tar.gz
verify_package "$PACKAGE"
# Check names before extraction as well as the resulting package layout. This
# archive already passed the release SHA-256 and exact-byte-length checks.
LC_ALL=C tar -tzf "$PACKAGE" > "$WORK/members"
while IFS= read -r member; do
    case "$member" in ''|/*|..|../*|*/../*|*/..|*\\*) die 'Unsafe archive member.' ;; esac
done < "$WORK/members"
tar -xpzf "$PACKAGE" --no-same-owner -C "$WORK/extract"
rm -- "$PACKAGE"
PAYLOAD=
for entry in "$WORK/extract"/* "$WORK/extract"/.[!.]* "$WORK/extract"/..?*; do
    exists "$entry" || continue
    [ -z "$PAYLOAD" ] || die 'The archive must contain one portable package directory.'
    [ -d "$entry" ] && [ ! -L "$entry" ] || die 'The archive root must be a regular directory.'
    case "${entry##*/}" in mikai-*) ;; *) die 'Unexpected portable package root.' ;; esac
    PAYLOAD=$entry
done
[ -n "$PAYLOAD" ] || die 'The archive does not contain a portable package.'
# The real Linux package includes bin/mikai -> mikai-<version> and
# bin/shaders -> ../share/mikai/shaders. Keep those relative links, but reject
# absolute, dangling, cyclic or escaping links anywhere in the payload.
validate_links() (
    link_root=$1
    link_entry=$2
    if [ -L "$link_entry" ]; then
        case "$(readlink -- "$link_entry")" in ''|/*) exit 1 ;; esac
        resolved_link=$(readlink -f -- "$link_entry") || exit 1
        case "$resolved_link" in "$link_root"/*) ;; *) exit 1 ;; esac
        [ -e "$resolved_link" ] || exit 1
    elif [ -d "$link_entry" ]; then
        for child in "$link_entry"/* "$link_entry"/.[!.]* "$link_entry"/..?*; do
            exists "$child" || continue
            validate_links "$link_root" "$child" || exit 1
        done
    fi
)
validate_links "$PAYLOAD" "$PAYLOAD" || die 'An archive link escapes its portable package.'
PAYLOAD_EXE_DIR=$(dirname -- "$PAYLOAD/$RELATIVE_EXE")
[ "$(readlink -f -- "$PAYLOAD_EXE_DIR")" = "$PAYLOAD_EXE_DIR" ] &&
    [ -f "$PAYLOAD/$RELATIVE_EXE" ] && [ -x "$PAYLOAD/$RELATIVE_EXE" ] ||
    die 'The archive does not contain the expected executable.'
# Clone first to retain user-added files and native stores. Reflinks avoid
# duplicating model bytes when supported; a full-copy failure is equally safe.
cp -a --reflink=auto -- "$TARGET/." "$WORK/next/"
# Never follow a destination link while merging the package into the clone.
# Each directory is checked before descending; leaf entries are replaced only
# inside this private staging tree. The running tree remains untouched.
overlay() (
    source_entry=$1
    target_entry=$2
    if [ -d "$source_entry" ] && [ ! -L "$source_entry" ]; then
        if [ -L "$target_entry" ] || { exists "$target_entry" && [ ! -d "$target_entry" ]; }; then
            rm -rf -- "$target_entry" || exit 1
        fi
        mkdir -p -- "$target_entry" || exit 1
        for child in "$source_entry"/* "$source_entry"/.[!.]* "$source_entry"/..?*; do
            exists "$child" || continue
            overlay "$child" "$target_entry/${child##*/}" || exit 1
        done
        chmod --reference="$source_entry" -- "$target_entry" || exit 1
    else
        rm -rf -- "$target_entry" || exit 1
        cp -a -- "$source_entry" "$target_entry" || exit 1
    fi
)
overlay "$PAYLOAD" "$WORK/next"
[ -x "$WORK/next/$RELATIVE_EXE" ] || die 'The replacement executable is not runnable.'
move_new "$TARGET" "$BACKUP" || die 'Could not preserve the previous installation.'
move_new "$WORK/next" "$TARGET" || die 'Could not publish the replacement installation.'
launch_replacement
)SH";

constexpr auto kLinuxAppImage = R"SH(
WAIT_SECONDS=$4
EXPECTED_BYTES=$5
EXPECTED_SHA=$6
[ -f "$TARGET" ] || die 'The current AppImage is missing.'
wait_for_exit
WORK=$(mktemp -d "$PARENT/.mikai-update.XXXXXXXX")
BACKUP=$WORK/previous
# Copy onto the target filesystem before either rename. A download under a
# different mount can never turn publication into a partial cross-device copy.
cp -- "$PACKAGE" "$WORK/next"
verify_package "$WORK/next"
chmod --reference="$TARGET" -- "$WORK/next"
chmod u+x -- "$WORK/next"
move_new "$TARGET" "$BACKUP" || die 'Could not preserve the previous AppImage.'
move_new "$WORK/next" "$TARGET" || die 'Could not publish the replacement AppImage.'
launch_replacement
)SH";

constexpr auto kWindowsPortable = R"PS(param(
    [int]$PidToWait,
    [string]$ZipPath,
    [string]$TargetDir,
    [string]$RelativeExe,
    [ValidateRange(0, 120)][int]$WaitSeconds,
    [long]$ExpectedBytes,
    [string]$ExpectedSha
)
$ErrorActionPreference = 'Stop'
$work = $null
$backup = $null
$published = $false
$failed = $false
function Assert-PlainPath([string]$Path) {
    $entry = Get-Item -LiteralPath $Path -Force
    if (($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "Refusing reparse point: $Path"
    }
    return $entry
}
function Copy-Tree([string]$Source, [string]$Destination) {
    $entry = Assert-PlainPath $Source
    if (Test-Path -LiteralPath $Destination) {
        $existing = Assert-PlainPath $Destination
        if ($existing.PSIsContainer -ne $entry.PSIsContainer) {
            Remove-Item -LiteralPath $Destination -Recurse -Force
        }
    }
    if ($entry.PSIsContainer) {
        if (-not (Test-Path -LiteralPath $Destination)) {
            [IO.Directory]::CreateDirectory($Destination) | Out-Null
        }
        foreach ($child in @(Get-ChildItem -LiteralPath $Source -Force)) {
            Copy-Tree $child.FullName (Join-Path $Destination $child.Name)
        }
    } else {
        [IO.File]::Copy($Source, $Destination, $true)
    }
}
try {
    if ($PidToWait -le 0) { throw 'Invalid process identifier.' }
    $TargetDir = [IO.Path]::GetFullPath($TargetDir).TrimEnd('\', '/')
    $ZipPath = [IO.Path]::GetFullPath($ZipPath)
    if ($TargetDir -eq [IO.Path]::GetPathRoot($TargetDir).TrimEnd('\', '/') -or
        $TargetDir -eq [Environment]::GetFolderPath('UserProfile').TrimEnd('\', '/')) {
        throw 'Unsafe update target.'
    }
    if ([string]::IsNullOrWhiteSpace($RelativeExe) -or
        [IO.Path]::IsPathRooted($RelativeExe) -or $RelativeExe.Contains(':') -or
        ($RelativeExe -split '[/\\]') -contains '..') {
        throw 'Unsafe executable path.'
    }
    $parent = [IO.Directory]::GetParent($TargetDir).FullName
    $ancestor = $TargetDir
    while ($ancestor) {
        $null = Assert-PlainPath $ancestor
        $nextAncestor = [IO.Directory]::GetParent($ancestor)
        $ancestor = if ($nextAncestor) { $nextAncestor.FullName } else { $null }
    }
    $null = Assert-PlainPath $ZipPath
    $waiting = Get-Process -Id $PidToWait -ErrorAction SilentlyContinue
    if ($waiting -and -not $waiting.WaitForExit($WaitSeconds * 1000)) {
        throw 'The application is still running; installation left unchanged.'
    }
    $work = Join-Path $parent ('.mikai-update-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $work | Out-Null
    $backup = Join-Path $work 'previous'
    $copy = Join-Path $work 'package.zip'
    [IO.File]::Copy($ZipPath, $copy)
    if ($ExpectedBytes -le 0 -or $ExpectedSha -notmatch '\A[0-9A-Fa-f]{64}\z' -or
        (Get-Item -LiteralPath $copy).Length -ne $ExpectedBytes -or
        (Get-FileHash -LiteralPath $copy -Algorithm SHA256).Hash -ne $ExpectedSha) {
        throw 'The staged update failed its integrity check.'
    }
    $ZipPath = $copy
    $extract = Join-Path $work 'extract'
    $replacement = Join-Path $work 'next'
    [IO.Directory]::CreateDirectory($extract) | Out-Null
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        $prefix = $extract + [IO.Path]::DirectorySeparatorChar
        foreach ($entry in $archive.Entries) {
            $name = $entry.FullName.Replace('/', '\')
            if ([IO.Path]::IsPathRooted($name) -or $name.Contains(':') -or
                ($name -split '\\') -contains '..' -or
                (($entry.ExternalAttributes -shr 16) -band 0xf000) -eq 0xa000) {
                throw 'Unsafe ZIP member.'
            }
            $destination = [IO.Path]::GetFullPath((Join-Path $extract $name))
            if (-not $destination.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
                throw 'ZIP member escapes the extraction directory.'
            }
        }
    } finally { $archive.Dispose() }
    [IO.Compression.ZipFile]::ExtractToDirectory($ZipPath, $extract)
    [IO.File]::Delete($ZipPath)
    $roots = @(Get-ChildItem -LiteralPath $extract -Force)
    if ($roots.Count -ne 1 -or -not $roots[0].PSIsContainer -or
        $roots[0].Name -notlike 'mikai-*') {
        throw 'The archive must contain one portable package directory.'
    }
    $payload = $roots[0].FullName
    $candidate = Assert-PlainPath (Join-Path $payload $RelativeExe)
    if ($candidate.PSIsContainer) { throw 'The archive executable is not a regular file.' }
    Copy-Tree $TargetDir $replacement
    Copy-Tree $payload $replacement
    [IO.Directory]::Move($TargetDir, $backup)
    [IO.Directory]::Move($replacement, $TargetDir)
    $published = $true
    # Start-Process resolves WorkingDirectory through PowerShell's wildcard
    # provider. Native path properties preserve literal brackets/apostrophes.
    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = [IO.Path]::Combine($TargetDir, $RelativeExe)
    $startInfo.WorkingDirectory = $TargetDir
    $startInfo.UseShellExecute = $true
    [Diagnostics.Process]::Start($startInfo) | Out-Null
} catch {
    $failed = $true
    Write-Warning $_.Exception.Message
    if ($backup -and (Test-Path -LiteralPath $backup)) {
        try {
            if ($published) {
                [IO.Directory]::Move($TargetDir, (Join-Path $work 'failed'))
            }
            if (-not (Test-Path -LiteralPath $TargetDir)) {
                [IO.Directory]::Move($backup, $TargetDir)
            }
        } catch {
            Write-Warning "Could not restore installation; previous version retained at $backup"
        }
    }
} finally {
    if ($work -and (Test-Path -LiteralPath $work)) {
        if ($backup -and (Test-Path -LiteralPath $backup)) {
            foreach ($name in @('extract', 'next')) {
                $owned = Join-Path $work $name
                if (Test-Path -LiteralPath $owned) {
                    Remove-Item -LiteralPath $owned -Recurse -Force -ErrorAction SilentlyContinue
                }
            }
            Write-Warning "Previous installation retained at $backup"
        } else {
            Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
if ($failed) { exit 1 }
)PS";

}  // namespace

#ifdef Q_OS_LINUX
namespace {

constexpr auto kUpdateStartupFile = "MIKAI_UPDATE_STARTUP_FILE";
constexpr auto kUpdateLaunchRequest = "MIKAI_UPDATER_LAUNCH";
constexpr int kLaunchTimeoutMs = 5000;
constexpr int kStartupTimeoutMs = 15000;

QByteArray launchLinuxReplacement(const QString& executable, QProcessEnvironment environment,
                                   const std::function<void(const QByteArray&)>& log) {
    const QString workingDirectory = QFileInfo(executable).absolutePath();
    QProcess probe;
    probe.setProgram(executable);
    probe.setArguments({QStringLiteral("--version"), QString::fromLatin1(kLinuxUpdateProtocolFlag)});
    probe.setWorkingDirectory(workingDirectory);
    probe.setProcessEnvironment(environment);
    probe.start();
    if (!probe.waitForStarted(kLaunchTimeoutMs) || !probe.waitForFinished(kLaunchTimeoutMs)) {
        log("Replacement version check: " + probe.errorString().toLocal8Bit() + '\n');
        if (probe.state() == QProcess::NotRunning) return "rejected\n";
        probe.kill();
        probe.waitForFinished(kLaunchTimeoutMs);
        return "unknown\n";
    }
    if (probe.exitStatus() != QProcess::NormalExit || probe.exitCode() != 0) {
        log("Replacement version check failed.\n" + probe.readAllStandardError());
        return "rejected\n";
    }

    const bool expectStartup = probe.readAllStandardOutput().split('\n').contains(kLinuxUpdateReadyProtocol);
    QTemporaryDir receipt(QDir(QDir::tempPath()).filePath(QStringLiteral(".mikai-update-ready-XXXXXX")));
    if (expectStartup && !receipt.isValid()) return "rejected\n";
    const QString readyFile = expectStartup ? receipt.filePath(QStringLiteral("mikai-update-ready")) : QString();
    if (expectStartup) environment.insert(QString::fromLatin1(kUpdateStartupFile), readyFile);

    QProcess replacement;
    replacement.setProgram(executable);
    replacement.setWorkingDirectory(workingDirectory);
    replacement.setProcessEnvironment(environment);
    qint64 replacementPid = 0;
    if (!replacement.startDetached(&replacementPid)) {
        log("Replacement launch: " + replacement.errorString().toLocal8Bit() + '\n');
        return "rejected\n";
    }
    log("Replacement process started: " + QByteArray::number(replacementPid) + '\n');
    if (!expectStartup) return "started\n";

    QElapsedTimer deadline;
    deadline.start();
    while (deadline.elapsed() < kStartupTimeoutMs) {
        QFile ready(readyFile);
        if (ready.open(QIODevice::ReadOnly) && ready.read(32) == kLinuxUpdateReadyProtocol)
            return "ready\n";
        QThread::msleep(50);
    }
    // A process may be slow, or an AppImage runtime may fork. Preserve the
    // backup on timeout instead of guessing that it is safe to move the target.
    return "unknown\n";
}

}  // namespace

int runLinuxUpdateHelper(InstallKind kind, const QStringList& arguments,
                         const QProcessEnvironment& environment, QByteArray* diagnostics) {
    const auto log = [&](const QByteArray& message) {
        if (diagnostics) {
            diagnostics->append(message);
        } else {
            std::fwrite(message.constData(), 1, static_cast<size_t>(message.size()), stderr);
            std::fflush(stderr);
        }
    };
    const bool tarball = kind == InstallKind::LinuxTarball;
    const qsizetype fixedCount = tarball ? 5 : 4;
    static const QRegularExpression shaPattern(QStringLiteral("\\A[0-9a-fA-F]{64}\\z"));
    if ((!tarball && kind != InstallKind::LinuxAppImage) || arguments.size() != fixedCount + 3 ||
        !QDir::isAbsolutePath(arguments.first()) || arguments.at(fixedCount + 1).toLongLong() <= 0 ||
        !shaPattern.match(arguments.last()).hasMatch() ||
        (tarball && arguments.at(4) != QLatin1String("bin/mikai"))) {
        log("Invalid Linux update helper arguments.\n");
        return 1;
    }
    const QString& target = arguments.at(3);
    const QFileInfo installation(target);
    const QString parent = installation.absolutePath();
    if (!installation.isAbsolute() || target != QDir::cleanPath(target) ||
        installation.isSymLink() || QFileInfo(parent).canonicalFilePath() != parent) {
        log("Invalid Linux update target.\n");
        return 1;
    }
    const QString id = QString::fromLatin1(QCryptographicHash::hash(target.toUtf8(), QCryptographicHash::Sha256).toHex());
    const QString lockPath = QDir(parent).filePath(QStringLiteral(".mikai-update-%1.lock").arg(id));
    if (QFileInfo(lockPath).isSymLink()) {
        log("Invalid Linux update lock.\n");
        return 1;
    }
    QLockFile lock(lockPath);
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        log("Another update is active for this installation or its lock cannot be written.\n");
        return 1;
    }

    QProcessEnvironment host = hostToolEnvironment(environment);
    for (const auto name : {"APPIMAGE", "APPDIR", "ARGV0", "OWD", kUpdateStartupFile})
        host.remove(QString::fromLatin1(name));
    QProcess script;
    script.setProgram(QStringLiteral("/bin/sh"));
    auto scriptArguments = arguments;
    scriptArguments.last() = scriptArguments.last().toLower();
    script.setArguments(scriptArguments);
    script.setProcessEnvironment(host);
    script.setWorkingDirectory(QFileInfo(arguments.first()).absolutePath());
    script.setProcessChannelMode(QProcess::MergedChannels);
    script.start();
    if (!script.waitForStarted(kLaunchTimeoutMs)) {
        log(script.errorString().toLocal8Bit() + '\n');
        return 1;
    }

    bool requested = false;
    while (script.state() != QProcess::NotRunning) {
        while (script.canReadLine()) {
            const QByteArray line = script.readLine();
            if (!requested && line == QByteArray(kUpdateLaunchRequest) + '\n') {
                requested = true;
                const QString executable = tarball ? QDir(target).filePath(arguments.at(4)) : target;
                script.write(launchLinuxReplacement(executable, host, log));
                script.closeWriteChannel();
            } else {
                log(line);
            }
        }
        if (script.state() != QProcess::NotRunning) script.waitForReadyRead(-1);
    }
    log(script.readAll());
    return script.exitStatus() == QProcess::NormalExit ? script.exitCode() : 1;
}

void confirmLinuxUpdateStartup() {
    const QString path = qEnvironmentVariable(kUpdateStartupFile);
    qunsetenv(kUpdateStartupFile);
    if (path.isEmpty()) return;
    const QFileInfo file(path);
    const QFileInfo directory(file.absolutePath());
    if (!file.isAbsolute() || file.fileName() != QLatin1String("mikai-update-ready") ||
        !directory.fileName().startsWith(QLatin1String(".mikai-update-ready-")) ||
        directory.canonicalFilePath() != file.absolutePath()) {
        return;
    }
    QFile ready(path);
    if (ready.open(QIODevice::WriteOnly | QIODevice::NewOnly)) ready.write(kLinuxUpdateReadyProtocol);
}
#endif

QByteArray updateInstallerScript(InstallKind kind) {
    switch (kind) {
        case InstallKind::WindowsPortable:
            return QByteArray(kWindowsPortable);
        case InstallKind::LinuxAppImage:
            return QByteArray(kLinuxPrelude) + kLinuxAppImage;
        case InstallKind::LinuxTarball:
            return QByteArray(kLinuxPrelude) + kLinuxTarball;
        default:
            return {};
    }
}

QString portableUpdateRoot(const QString& executablePath, InstallKind kind) {
    const QFileInfo executable(executablePath);
    if (!executable.isAbsolute() || !executable.isFile()) return {};
    if (kind != InstallKind::LinuxTarball && executable.isSymLink()) return {};
    QDir root(executable.absolutePath());
    QString marker;
    if (kind == InstallKind::LinuxTarball) {
        if (root.dirName() != QLatin1String("bin") || !root.cdUp()) return {};
        marker = QStringLiteral("share/licenses/mikai/third-party.json");
    } else if (kind == InstallKind::WindowsPortable) {
        marker = QStringLiteral("third-party.json");
    } else {
        return {};
    }
    const QString path = QDir::cleanPath(root.absolutePath());
    // CMake installs a stable launcher symlink beside the versioned Linux
    // executable. Only its final file may be linked; it must resolve inside
    // this package, and the ancestor walk below still refuses directory links.
    const QString resolvedExecutable = executable.canonicalFilePath();
#ifdef Q_OS_WIN
    constexpr auto caseSensitivity = Qt::CaseInsensitive;
#else
    constexpr auto caseSensitivity = Qt::CaseSensitive;
#endif
    if (!resolvedExecutable.startsWith(path + QLatin1Char('/'), caseSensitivity) ||
        root.isRoot() || path.compare(QDir::cleanPath(QDir::homePath()), caseSensitivity) == 0 ||
        !QFileInfo(root.filePath(marker)).isFile() ||
        !QFileInfo(root.filePath(QStringLiteral("VERSION"))).isFile() ||
        !QFileInfo(path).isWritable() || !QFileInfo(QFileInfo(path).absolutePath()).isWritable()) {
        return {};
    }
    for (QDir ancestor(executable.absolutePath());;) {
        const QFileInfo info(ancestor.absolutePath());
        if (info.isSymLink()
#ifdef Q_OS_WIN
            || info.isJunction()
#endif
        ) {
            return {};
        }
        if (ancestor.isRoot() || !ancestor.cdUp()) break;
    }
    return path;
}

}  // namespace mikai::backend
