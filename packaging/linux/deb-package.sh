#!/usr/bin/env bash
# Builds the Debian package in a Debian trixie container against a Qt 6.12 SDK.
#
# The container is not a convenience: the package's glibc floor is the base
# image's, so a binary built on a rolling host would not start on the
# distribution the package is for.
set -euo pipefail
usage() {
  printf '%s\n' 'Usage: bash packaging/linux/deb-package.sh --output-dir FRESH_DIR --qt-dir QT_SDK [--work-dir DIR] [--image TAG] [--mpv-archive FILE] [--mpv-expected-sha256 SHA256] [--anime4k-archive FILE] [--rebuild-image]'
}
output_dir=''
qt_dir=''
work_dir=''
mpv_archive=''
mpv_digest=''
anime4k_archive_arg=''
image='mikai-deb-builder:trixie'
rebuild=0
while (($#)); do
  case "$1" in
    --output-dir|--qt-dir|--work-dir|--image|--mpv-archive|--mpv-expected-sha256|--anime4k-archive)
      if (($# < 2)) || [[ -z "$2" ]]; then usage >&2; exit 2; fi
      case "$1" in
        --output-dir) output_dir="$2" ;;
        --qt-dir) qt_dir="$2" ;;
        --work-dir) work_dir="$2" ;;
        --image) image="$2" ;;
        --mpv-archive) mpv_archive="$2" ;;
        --mpv-expected-sha256) mpv_digest="$2" ;;
        --anime4k-archive) anime4k_archive_arg="$2" ;;
      esac
      shift 2 ;;
    --rebuild-image) rebuild=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown argument: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done
if [[ -z "$output_dir" || -z "$qt_dir" ]]; then usage >&2; exit 2; fi
if [[ ! -d "$qt_dir/lib/cmake/Qt6" ]]; then
  printf 'Not a Qt 6 SDK directory: %s\n' "$qt_dir" >&2
  exit 2
fi
if [[ ! -x "$qt_dir/bin/lrelease" ]]; then
  printf 'The Qt SDK has no lrelease; translation compilation would fail: %s\n' "$qt_dir" >&2
  exit 2
fi
if ! command -v docker >/dev/null 2>&1; then
  printf '%s\n' 'Docker is required to build a package on a different distribution than this host.' >&2
  exit 1
fi
qt_dir="$(cd -- "$qt_dir" && pwd -P)"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
repo_root="$(cd -- "$script_dir/../.." && pwd -P)"

resolve_existing_file() {
  local target="$1"
  printf '%s/%s\n' "$(cd -- "$(dirname -- "$target")" && pwd -P)" "$(basename -- "$target")"
}

source "$script_dir/mpv-input.sh"
resolve_mpv_input

# The container has no guaranteed network path, and the Anime4K shaders are
# staged at configure time; hand it the cached pinned tarball when one exists.
anime4k_pin="$(sed -n 's/.*"commit"[[:space:]]*:[[:space:]]*"\([0-9a-f]*\)".*/\1/p' \
  "$repo_root/packaging/shaders/anime4k-manifest.json" | head -1)"
anime4k_archive="${anime4k_archive_arg:-${MIKAI_ANIME4K_ARCHIVE:-}}"
if [[ -n "$anime4k_archive" ]]; then
  if [[ ! -f "$anime4k_archive" ]]; then
    printf 'Anime4K archive not found: %s\n' "$anime4k_archive" >&2
    exit 2
  fi
  anime4k_archive="$(resolve_existing_file "$anime4k_archive")"
elif [[ -n "$anime4k_pin" ]]; then
  for candidate in \
      "${XDG_CACHE_HOME:-$HOME/.cache}/mikai/anime4k/anime4k-$anime4k_pin.tar.gz" \
      "$repo_root"/build/*/_dist-cache/anime4k/anime4k-$anime4k_pin.tar.gz; do
    if [[ -f "$candidate" ]]; then anime4k_archive="$(resolve_existing_file "$candidate")"; break; fi
  done
fi

if [[ -e "$output_dir" ]]; then
  if [[ ! -d "$output_dir" || -n "$(ls -A "$output_dir")" ]]; then
    printf 'Output directory is not an empty directory: %s\n' "$output_dir" >&2
    exit 1
  fi
fi
mkdir -p "$output_dir"
output_dir="$(cd -- "$output_dir" && pwd -P)"

if ((rebuild)) || ! docker image inspect "$image" >/dev/null 2>&1; then
  docker build -t "$image" -f "$repo_root/packaging/debian/docker/Dockerfile" "$repo_root/packaging/debian/docker"
fi

revision="$(git -C "$repo_root" rev-parse --short HEAD)"
if [[ -n "$(git -C "$repo_root" status --porcelain --untracked-files=no)" ]]; then
  revision="$revision-dirty"
fi

# The container writes as root; a failed run must still leave nothing behind.
cleanup() {
  rm -rf "$work_dir" 2>/dev/null && return 0
  docker run --rm -v "$(dirname "$work_dir"):/parent" --entrypoint rm "$image" \
    -rf "/parent/$(basename "$work_dir")" >/dev/null 2>&1 || true
}
if [[ -z "$work_dir" ]]; then
  work_dir="$(mktemp -d /var/tmp/mikai-deb.XXXXXX)"
  trap cleanup EXIT
else
  mkdir -p "$work_dir"
  work_dir="$(cd -- "$work_dir" && pwd -P)"
fi

anime4k_mount=()
if [[ -n "$anime4k_archive" ]]; then
  anime4k_mount=(-v "$anime4k_archive:/anime4k.tar.gz:ro")
fi
docker run --rm \
  -e REVISION="$revision" \
  -e MIKAI_LINUX_MPV_EXPECTED_SHA256="$mpv_digest" \
  -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
  -v "$repo_root:/src:ro" \
  -v "$qt_dir:/qt:ro" \
  -v "$mpv_archive:/mpv/runtime.tar.zst:ro" \
  "${anime4k_mount[@]}" \
  -v "$work_dir:/work" \
  "$image" \
  bash /src/packaging/debian/in-container.sh

shopt -s nullglob
packages=("$work_dir"/mikai-deb-session.*/out/*.deb)
if (( ${#packages[@]} == 0 )); then
  packages=("$work_dir"/out/*.deb)
fi
if (( ${#packages[@]} == 0 )); then
  printf '%s\n' 'The container produced no package.' >&2
  exit 3
fi
for package in "${packages[@]}"; do
  cp -- "$package" "$output_dir/"
done
chown "$(id -u):$(id -g)" "$output_dir"/*.deb 2>/dev/null || true
printf 'Created %s\n' "$output_dir"/*.deb
