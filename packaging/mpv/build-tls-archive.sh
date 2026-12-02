#!/usr/bin/env bash
# Rebuilds the pinned Linux libmpv runtime with TLS, encoded Anime4K filters,
# and software H.264 encoding. The upstream libplacebo remains byte-identical;
# its pinned matching public headers are used to enable FFmpeg's libplacebo
# filter. mpv's VO shaders alone do not process an encoded output stream.
# The same FFmpeg source tag is rebuilt with OpenSSL, libplacebo and libx264.
# OpenSSL and libx264 from the Ubuntu 22.04 baseline travel with the bundle.
#
# Usage: bash packaging/mpv/build-tls-archive.sh [--output DIR]
set -euo pipefail

output_dir=''
while (($#)); do
  case "$1" in
    --output)
      [[ $# -ge 2 && -n "$2" ]] || { printf 'Usage: %s [--output DIR]\n' "$0" >&2; exit 2; }
      output_dir="$2"; shift 2 ;;
    -h|--help) sed -n '2,18p' "$0"; exit 0 ;;
    *) printf 'Unknown argument: %s\n' "$1" >&2; exit 2 ;;
  esac
done

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
repo_root="$(cd -- "$script_dir/../.." && pwd -P)"
output_dir="${output_dir:-$repo_root/release-artifacts}"
mkdir -p "$output_dir"

upstream_name='mpv-linux-x64-2026-11-15-41868e1.tar.zst'
upstream_sha='361f4340546bedc302ceeb7dbef33807e3e903d8c8b10df99ab1a7f22c6ed58c'
upstream_url="https://github.com/the-database/mpv/releases/download/2026-11-15-41868e1/$upstream_name"
ffmpeg_tag='n9.0.2'
ffmpeg_commit='946fcce07b6dcd0331c8cc609192aeff5e1924f8'
ffnvcodec_tag='n13.0.19.0'
ffnvcodec_commit='e844e5b26f46bb77479f063029595293aa8f812d'
placebo_tag='v7.387.0'
placebo_commit='275f7dea27924cdd34ab2e6c20e448b6bc4fab65'
vulkan_headers_tag='v1.4.363'
vulkan_headers_commit='6802bb4733b63ed5efd3adb308a6c885ef180ea1'
result_name='mpv-linux-x64-2026-11-15-41868e1-tls-streaming.tar.zst'

command -v docker >/dev/null 2>&1 || { printf 'docker is required\n' >&2; exit 1; }
command -v curl >/dev/null 2>&1 || { printf 'curl is required\n' >&2; exit 1; }
command -v readelf >/dev/null 2>&1 || { printf 'readelf (binutils) is required\n' >&2; exit 1; }

work="$(mktemp -d /var/tmp/mikai-mpv-tls.XXXXXX)"
trap 'rm -rf "$work"' EXIT

# The minimal Ubuntu image may not have ca-certificates yet. Borrow the host
# trust bundle only for authenticated package acquisition; it never enters the
# resulting runtime archive and does not overlay a package-managed file.
trusted_ca="${CURL_CA_BUNDLE:-${SSL_CERT_FILE:-}}"
if [[ -z "$trusted_ca" ]]; then
  for candidate in /etc/ssl/certs/ca-certificates.crt \
      /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/cert.pem; do
    if [[ -f "$candidate" && -r "$candidate" && -s "$candidate" ]]; then
      trusted_ca="$candidate"
      break
    fi
  done
fi
if [[ -z "$trusted_ca" || ! -f "$trusted_ca" || ! -r "$trusted_ca" || ! -s "$trusted_ca" ]]; then
  printf 'A readable host CA bundle is required to bootstrap Ubuntu HTTPS; set CURL_CA_BUNDLE or SSL_CERT_FILE.\n' >&2
  exit 2
fi
cp -L -- "$trusted_ca" "$work/ubuntu-bootstrap-ca.pem"
# APT drops network acquisition to _apt; a restrictive caller umask must not
# make these public trust anchors unreadable inside the container.
chmod 0644 -- "$work/ubuntu-bootstrap-ca.pem"

curl -fsSL -o "$work/$upstream_name" "$upstream_url"
printf '%s  %s\n' "$upstream_sha" "$work/$upstream_name" | sha256sum -c -

mkdir -p "$work/base" "$work/fflibs"
tar --zstd -xf "$work/$upstream_name" -C "$work/base"

cat > "$work/ffmpeg-build.sh" <<'FFMPEG'
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
bash /run/mikai-ubuntu-dependencies.sh --ca-file /run/mikai-bootstrap-ca.pem \
  build-essential pkg-config libssl-dev libx264-dev nasm git ca-certificates python3
git clone --depth 1 -b "${FFNVCODEC_TAG}" https://github.com/FFmpeg/nv-codec-headers.git /work/nv
test "$(git -C /work/nv rev-parse HEAD)" = "${FFNVCODEC_COMMIT}"
make -C /work/nv PREFIX=/opt/ff install >/dev/null
# The existing libplacebo binary is part of the hash-verified upstream closure.
# Install only its exact public API headers; do not replace it with a host build.
git clone --depth 1 -b "${PLACEBO_TAG}" https://github.com/haasn/libplacebo.git /work/libplacebo
test "$(git -C /work/libplacebo rev-parse HEAD)" = "${PLACEBO_COMMIT}"
git clone --depth 1 -b "${VULKAN_HEADERS_TAG}" https://github.com/KhronosGroup/Vulkan-Headers.git /work/vulkan-headers
test "$(git -C /work/vulkan-headers rev-parse HEAD)" = "${VULKAN_HEADERS_COMMIT}"
cp -a /work/libplacebo/src/include/libplacebo /opt/ff/include/
cp -a /work/vulkan-headers/include/vulkan /work/vulkan-headers/include/vk_video /opt/ff/include/
# config.h carries only API constants and public feature tests. The imported
# binary's Vulkan and LCMS support is required by its ELF dependency closure.
python3 - <<'HEADERS'
from pathlib import Path
p = Path('/opt/ff/include/libplacebo/config.h.in')
s = p.read_text().replace('@majorver@', '7').replace('@apiver@', '387')
s = s.replace('@extra_defs@', '#define PL_HAVE_VULKAN 1\n#define PL_HAVE_LCMS 1')
p.with_suffix('').write_text(s)
HEADERS
cp -a /work/base/libplacebo.so.387 /opt/ff/lib/
ln -s libplacebo.so.387 /opt/ff/lib/libplacebo.so
cp -a /work/base/libvulkan.so.1 /opt/ff/lib/
ln -s libvulkan.so.1 /opt/ff/lib/libvulkan.so
cat > /opt/ff/lib/pkgconfig/libplacebo.pc <<'PLACEBO'
prefix=/opt/ff
libdir=${prefix}/lib
includedir=${prefix}/include
Name: libplacebo
Description: Pinned upstream libplacebo public API and binary
Version: 7.387.0
Libs: -L${libdir} -lplacebo
Cflags: -I${includedir}
PLACEBO
cat > /opt/ff/lib/pkgconfig/vulkan.pc <<'VULKAN'
prefix=/opt/ff
libdir=${prefix}/lib
includedir=${prefix}/include
Name: Vulkan-Loader
Description: Pinned upstream Vulkan loader and headers
Version: 1.4.363
Libs: -L${libdir} -lvulkan
Cflags: -I${includedir}
VULKAN
export PKG_CONFIG_PATH=/opt/ff/lib/pkgconfig
export LD_LIBRARY_PATH=/opt/ff/lib:/work/base
git clone --depth 1 -b "${FFMPEG_TAG}" https://github.com/FFmpeg/FFmpeg.git /work/ffmpeg
test "$(git -C /work/ffmpeg rev-parse HEAD)" = "${FFMPEG_COMMIT}"
cd /work/ffmpeg
# Native mixed chains require the libplacebo filter in libavfilter; the
# renderer's libplacebo support does not provide this filter. libx264 ensures
# processed streaming also works without an NVENC-capable encoder.
./configure --prefix=/opt/ff --enable-gpl --enable-version3 \
  --enable-shared --disable-static --enable-ffnvcodec --enable-nvdec --enable-cuvid \
  --enable-nvenc --enable-openssl --enable-libplacebo --enable-libx264 --disable-programs --disable-doc --disable-debug \
  --extra-cflags="-I/opt/ff/include" --extra-ldflags="-L/opt/ff/lib -Wl,-rpath-link,/work/base"
make -j"${BUILD_JOBS:-8}" >/dev/null
make install >/dev/null
cp -a /opt/ff/lib/libav*.so* /opt/ff/lib/libsw*.so* /work/out/fflibs/
cp -aL /lib/x86_64-linux-gnu/libssl.so.3 /lib/x86_64-linux-gnu/libcrypto.so.3 /usr/lib/x86_64-linux-gnu/libx264.so.163 /work/out/fflibs/
FFMPEG

docker run --rm --network host \
  -e FFMPEG_TAG="$ffmpeg_tag" -e FFNVCODEC_TAG="$ffnvcodec_tag" \
  -e FFMPEG_COMMIT="$ffmpeg_commit" -e FFNVCODEC_COMMIT="$ffnvcodec_commit" \
  -e PLACEBO_TAG="$placebo_tag" -e PLACEBO_COMMIT="$placebo_commit" \
  -e VULKAN_HEADERS_TAG="$vulkan_headers_tag" -e VULKAN_HEADERS_COMMIT="$vulkan_headers_commit" \
  -v "$work/base:/work/base:ro" -v "$work/fflibs:/work/out/fflibs" \
  -v "$work/ffmpeg-build.sh:/build.sh:ro" \
  -v "$repo_root/packaging/ci/ubuntu-dependencies.sh:/run/mikai-ubuntu-dependencies.sh:ro" \
  -v "$work/ubuntu-bootstrap-ca.pem:/run/mikai-bootstrap-ca.pem:ro" \
  ubuntu:22.04 bash /build.sh

cp -a "$work/base" "$work/bundle"
python3 - "$work" <<'PY'
import glob, os, shutil, sys
work = sys.argv[1]
# The archive keeps unversioned soname files; the TLS build names its outputs
# libX.so.MAJOR.MINOR.PATCH, so the versioned file is copied onto that name.
mapping = {'avcodec': '63', 'avdevice': '63', 'avfilter': '12', 'avformat': '63',
           'avutil': '61', 'swresample': '7', 'swscale': '10'}
for family, major in mapping.items():
    candidates = sorted(glob.glob(f'{work}/fflibs/lib{family}.so.*.*'))
    if not candidates:
        raise SystemExit(f'missing built lib{family}')
    shutil.copy2(candidates[0], f'{work}/bundle/lib{family}.so.{major}')
for lib in ('libssl.so.3', 'libcrypto.so.3', 'libx264.so.163'):
    shutil.copy2(f'{work}/fflibs/{lib}', f'{work}/bundle/{lib}')
PY

# Do NOT test TLS support by grepping the binary for the "recompile FFmpeg
# with openssl" advice text: libavformat/avio.c url_find_protocol() carries it
# unconditionally, so it is present in every build, TLS-enabled or not, and
# that test rejected a correct rebuild with exit 3 on every Linux CI run
# (before configure ever ran). Read the backend from libavformat's own
# dynamic requirements instead, the same test configure applies in
# cmake/MikaiLinuxMpv.cmake: a TLS backend is present only when libavformat
# needs a TLS library.
if ! readelf -d "$work/bundle/libavformat.so.63" | grep -Eq 'NEEDED.*lib(ssl|crypto|gnutls|mbedtls)\.so'; then
  printf 'The rebuilt libavformat has no TLS backend (no TLS library in its NEEDED entries).\n' >&2
  exit 3
fi
# Fail the package build if its private filter/codec closure is incomplete.
if ! readelf -d "$work/bundle/libavfilter.so.12" | grep -q 'NEEDED.*libplacebo.so.387'; then
  printf 'The rebuilt libavfilter has no pinned libplacebo dependency.\n' >&2
  exit 3
fi
if ! readelf -d "$work/bundle/libavcodec.so.63" | grep -q 'NEEDED.*libx264.so.163'; then
  printf 'The rebuilt libavcodec has no software H.264 encoder dependency.\n' >&2
  exit 3
fi
rm -f "$work/bundle/mpv"
tar --zstd -C "$work/bundle" -cf "$output_dir/$result_name" .
sha256sum "$output_dir/$result_name"
printf 'Created %s\n' "$output_dir/$result_name"
