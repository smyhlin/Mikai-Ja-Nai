#include "UpdateInstallerScripts.hpp"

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
            rm -rf -- "$WORK/extract" "$WORK/next" 2>/dev/null || true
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
WAIT_SECONDS=${5:-30}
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
# Check names before extraction as well as the resulting package layout. This
# archive already passed the release SHA-256 and exact-byte-length checks.
LC_ALL=C tar -tzf "$PACKAGE" > "$WORK/members"
while IFS= read -r member; do
    case "$member" in ''|/*|..|../*|*/../*|*/..|*\\*) die 'Unsafe archive member.' ;; esac
done < "$WORK/members"
tar -xpzf "$PACKAGE" --no-same-owner -C "$WORK/extract"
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
"$TARGET/$RELATIVE_EXE" &
)SH";

constexpr auto kLinuxAppImage = R"SH(
WAIT_SECONDS=${4:-30}
[ -f "$TARGET" ] || die 'The current AppImage is missing.'
wait_for_exit
WORK=$(mktemp -d "$PARENT/.mikai-update.XXXXXXXX")
BACKUP=$WORK/previous
# Copy onto the target filesystem before either rename. A download under a
# different mount can never turn publication into a partial cross-device copy.
cp -- "$PACKAGE" "$WORK/next"
chmod --reference="$TARGET" -- "$WORK/next"
chmod u+x -- "$WORK/next"
move_new "$TARGET" "$BACKUP" || die 'Could not preserve the previous AppImage.'
move_new "$WORK/next" "$TARGET" || die 'Could not publish the replacement AppImage.'
"$TARGET" &
)SH";

constexpr auto kWindowsPortable = R"PS(param(
    [int]$PidToWait,
    [string]$ZipPath,
    [string]$TargetDir,
    [string]$RelativeExe,
    [ValidateRange(0, 120)][int]$WaitSeconds = 30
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
