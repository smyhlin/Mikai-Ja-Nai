"""Exercise AppImage staging and distro digest gates without a full release build."""
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
CMAKE = os.environ.get('CMAKE', 'cmake')


class Fixture(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix='mikai-package-')
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.env = {**os.environ, 'LC_ALL': 'C'}

    def write(self, path, content, *, executable=False):
        path = self.root / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding='utf-8')
        if executable:
            path.chmod(0o755)
        return path

    def command(self, *args, check=True):
        result = subprocess.run(args, cwd=self.root, env=self.env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
        if check:
            self.assertEqual(result.returncode, 0, result.stdout)
        return result


@unittest.skipUnless(platform.system() == 'Linux', 'AppImage packaging requires Linux')
class AppImageContracts(Fixture):
    def stage(self, subdir, *, include_module=True, bundled=True):
        fixture = self.root / 'fixture'
        fixture.mkdir(exist_ok=True)
        if not (fixture / 'cmake').exists():
            (fixture / 'cmake').symlink_to(ROOT / 'cmake', target_is_directory=True)
        self.write('fixture/CMakeLists.txt', '''cmake_minimum_required(VERSION 3.25)
project(mikai VERSION 1.2.3 LANGUAGES NONE)
set(CMAKE_INSTALL_BINDIR bin)
set(CMAKE_INSTALL_DATADIR share)
set(MIKAI_LINUX_DEPLOY_QT ON)
set(MIKAI_LINUX_MPV_TLS ON)
configure_file("$ENV{MIKAI_SOURCE}/packaging/linux/release-config.cmake.in" mikai-linux-release.cmake @ONLY)
include(cmake/MikaiBenchmarks.cmake)
foreach(clip IN LISTS MIKAI_BENCHMARK_CLIPS)
  file(WRITE "${CMAKE_CURRENT_SOURCE_DIR}/${MIKAI_BENCHMARK_SOURCE_SUBDIR}/${clip}" "fixture")
endforeach()
install(DIRECTORY "${MIKAI_BENCHMARK_SOURCE_SUBDIR}/" DESTINATION share/mikai/benchmarks)
install(DIRECTORY payload/ DESTINATION . USE_SOURCE_PERMISSIONS)
if(INCLUDE_MODULE)
  install(FILES libmpv.so.2 DESTINATION "${MIKAI_LINUX_MPV_INSTALL_SUBDIR}")
endif()
''')
        if include_module:
            self.write('fixture/libmpv.so.2', 'fixture module')
        self.write('fixture/payload/bin/mikai', '''#!/bin/sh
printf '%s\\n' "$LD_LIBRARY_PATH" "$MIKAI_ORIG_LD_LIBRARY_PATH" "$1"
''', executable=True)
        self.write('fixture/payload/bin/qt.conf', '[Paths]\nPrefix=..\n')
        for path in ('share/applications/mikai.desktop', 'share/icons/hicolor/512x512/apps/mikai.png',
                     'share/metainfo/mikai.metainfo.xml', 'plugins/platforms/libqoffscreen.so'):
            self.write(f'fixture/payload/{path}', 'fixture')
        for module in ('QtQuick', 'QtQuick/Controls', 'QtQuick/Controls/Basic', 'QtQuick/Dialogs'):
            for entry in ('qmldir', 'libplugin.so'):
                self.write(f'fixture/payload/qml/{module}/{entry}', 'fixture')
        for library in ('Core', 'Gui', 'Qml', 'Quick', 'QuickControls2'):
            self.write(f'fixture/payload/lib/libQt6{library}.so.6', 'fixture')
        tool = self.write('appimagetool', '#!/bin/sh\ntest -x "$1/AppRun" && printf fixture > "$2"\n',
                          executable=True)
        self.env['MIKAI_SOURCE'] = str(ROOT)
        with tempfile.TemporaryDirectory(dir=self.root) as scratch:
            build = Path(scratch) / 'build'
            self.command(CMAKE, '-S', fixture, '-B', build, '-DCMAKE_BUILD_TYPE=Release',
                         f'-DMIKAI_LINUX_MPV_INSTALL_SUBDIR={subdir}',
                         f'-DMIKAI_LINUX_MPV_BUNDLE={"ON" if bundled else "OFF"}',
                         f'-DINCLUDE_MODULE={"ON" if include_module else "OFF"}')
            output = self.root / (Path(scratch).name + '-output')
            result = self.command(CMAKE, f'-DBUILD_DIR={build}', f'-DOUTPUT_DIR={output}',
                                  f'-DAPPIMAGE_TOOL={tool}', '-DMIKAI_PATCHELF_EXECUTABLE=/usr/bin/false',
                                  '-P', ROOT / 'packaging/linux/AppImage.cmake', check=False)
        return result, output / 'Mikai.AppDir'

    def test_staged_module_and_launcher_match(self):
        self.env['LD_LIBRARY_PATH'] = '/fixture-host-libs'
        for subdir in ('bin/mpv', 'lib/mikai/mpv', "lib/quoted '$path'/mpv", ''):
            with self.subTest(subdir=subdir):
                result, appdir = self.stage(subdir, include_module=bool(subdir), bundled=bool(subdir))
                self.assertEqual(result.returncode, 0, result.stdout)
                expected_path = str(appdir / 'usr/lib')
                if subdir:
                    self.assertTrue((appdir / 'usr' / subdir / 'libmpv.so.2').is_file())
                    expected_path += ':' + str(appdir / 'usr' / subdir)
                launch = self.command(appdir / 'AppRun', 'video file')
                self.assertEqual(launch.stdout.splitlines(),
                                 [expected_path + ':/fixture-host-libs', '/fixture-host-libs', 'video file'])

    def test_missing_module_names_configured_path(self):
        result, appdir = self.stage('lib/mikai/mpv', include_module=False)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn('The install tree is incomplete, missing', result.stdout)
        self.assertIn(str(appdir / 'usr/lib/mikai/mpv/libmpv.so.2'), result.stdout)
        self.assertFalse((appdir.parent / 'mikai-1.2.3-x86_64.AppImage').exists())


@unittest.skipUnless(platform.system() == 'Linux' and platform.machine() == 'x86_64',
                     'the distro drivers build Linux x86_64 packages')
class DistroDigestContracts(Fixture):
    def setUp(self):
        super().setUp()
        self.project = self.write('mikai-1.2.3/CMakeLists.txt', '''cmake_minimum_required(VERSION 3.25)
project(mikai VERSION 1.2.3 LANGUAGES NONE)
set(CMAKE_INSTALL_BINDIR bin)
include("$ENV{MIKAI_SOURCE}/cmake/MikaiLinuxMpv.cmake")
''').parent
        for path in ('arch/PKGBUILD', 'debian/in-container.sh', 'linux/arch-package.sh',
                     'linux/deb-package.sh', 'linux/mpv-input.sh', 'mpv/linux-runtime.sha256',
                     'shaders/anime4k-manifest.json'):
            source = ROOT / 'packaging' / path
            target = self.project / 'packaging' / path
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
        provenance = json.loads((ROOT / 'packaging/provenance/linux-runtime.json').read_text(encoding='utf-8'))
        self.published = next(component['archive'] for component in provenance['components']
                              if component['id'] == 'pinned-mpv-bundle-and-private-closure')
        self.archive = self.root / 'staging folder' / 'local.tar.zst'
        self.archive.parent.mkdir()
        # A real tar for the hash/extraction path, intentionally without a runtime.
        with tarfile.open(self.archive, 'w'):
            pass
        self.digest = hashlib.sha256(self.archive.read_bytes()).hexdigest()
        self.write('qt/lib/cmake/Qt6/.fixture', '')
        self.write('qt/bin/lrelease', '#!/bin/sh\nexit 1\n', executable=True)
        self.env.update(MIKAI_SOURCE=str(ROOT), FIXTURE_REPO=str(self.root), REAL_CMAKE=CMAKE,
                        XDG_CACHE_HOME=str(self.root / 'cache'), MIKAI_ANIME4K_ARCHIVE='',
                        PATH=str(self.root / 'bin') + os.pathsep + self.env['PATH'])
        self.env.pop('MIKAI_LINUX_MPV_EXPECTED_SHA256', None)
        self.write('bin/pacman', '#!/bin/sh\nexit 0\n', executable=True)
        self.write('bin/patchelf', '#!/bin/sh\nexit 1\n', executable=True)
        self.write('bin/git', '''#!/bin/bash
set -eu
if [[ $1 == -C ]]; then shift 2; fi
case "$1" in
  status) ;;
  rev-parse) printf '012abcd\\n' ;;
  archive) tar -czf "$5" -C "$FIXTURE_REPO" mikai-1.2.3/CMakeLists.txt ;;
  *) exit 2 ;;
esac
''', executable=True)
        # Execute the real build() only after its declared checksums pass.
        self.write('bin/makepkg', '''#!/bin/bash
set -euo pipefail
source ./PKGBUILD
for i in "${!source[@]}"; do
  printf '%s  %s\\n' "${sha256sums[$i]}" "${source[$i]}" | sha256sum --check || {
    printf 'makepkg fixture expected %s\\n' "${sha256sums[$i]}" >&2
    exit 1
  }
done
srcdir="$PWD/src"
mkdir "$srcdir"
tar -xzf "${source[0]}" -C "$srcdir"
cp -- "${source[1]}" "$srcdir/"
build
''', executable=True)
        # Emulate only Docker's mounts/environment, then run the real container recipe.
        self.write('bin/docker', '''#!/bin/bash
set -eu
if [[ $1 == image && $2 == inspect ]]; then exit 0; fi
[[ $1 == run && $2 == --rm ]]
shift 2
while [[ $1 == -e || $1 == -v ]]; do
  if [[ $1 == -e ]]; then
    export "$2"
  else
    case "$2" in
      *:/src:ro) export SRC="${2%:/src:ro}" ;;
      *:/qt:ro) export QT_DIR="${2%:/qt:ro}" ;;
      *:/mpv/runtime.tar.zst:ro) export MOUNTED_MPV="${2%:/mpv/runtime.tar.zst:ro}" ;;
      *:/work) export WORK="${2%:/work}" ;;
      *) exit 2 ;;
    esac
  fi
  shift 2
done
[[ $2 == bash && $3 == /src/packaging/debian/in-container.sh ]]
exec bash "$SRC/packaging/debian/in-container.sh"
''', executable=True)
        self.write('bin/cmake', '''#!/bin/bash
set -eu
args=()
for arg; do
  if [[ $arg == -DMIKAI_LINUX_MPV_ARCHIVE=/mpv/runtime.tar.zst ]]; then
    arg="-DMIKAI_LINUX_MPV_ARCHIVE=$MOUNTED_MPV"
  fi
  args+=("$arg")
done
exec "$REAL_CMAKE" "${args[@]}"
''', executable=True)
        self.env['REAL_CMAKE'] = shutil.which(CMAKE)

    def package(self, distro, *args):
        flags = ['--qt-dir', self.root / 'qt'] if distro == 'deb' else []
        return self.command('bash', self.project / f'packaging/linux/{distro}-package.sh',
                            '--output-dir', self.root / f'{distro}-out', '--work-dir',
                            self.root / f'{distro}-work', *flags, *args, check=False)

    def test_explicit_rebuild_digest_reaches_extraction(self):
        for distro in ('arch', 'deb'):
            with self.subTest(distro=distro):
                result = self.package(distro, '--mpv-archive', self.archive.relative_to(self.root),
                                      '--mpv-expected-sha256', self.digest.upper())
                self.assertNotEqual(result.returncode, 0, result.stdout)
                self.assertIn('must contain a regular libmpv.so.2', result.stdout)

    def assert_digest_refused(self, distro, result, expected):
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(expected, result.stdout)
        diagnostic = ('makepkg fixture expected' if distro == 'arch' else
                      'The Linux mpv archive SHA-256 does not match the configured expectation')
        self.assertIn(diagnostic, result.stdout)
        self.assertFalse(any((self.root / f'{distro}-out').iterdir()))

    def test_published_pin_is_default(self):
        published_path = self.project / 'release-artifacts' / self.published['file']
        published_path.parent.mkdir()
        published_path.write_bytes(self.archive.read_bytes())
        for distro in ('arch', 'deb'):
            with self.subTest(distro=distro):
                self.assert_digest_refused(distro, self.package(distro), self.published['sha256'])

    def test_explicit_mismatch_is_refused(self):
        wrong = '0' * 64
        for distro in ('arch', 'deb'):
            with self.subTest(distro=distro):
                result = self.package(distro, '--mpv-archive', self.archive,
                                      '--mpv-expected-sha256', wrong)
                self.assert_digest_refused(distro, result, wrong)


if __name__ == '__main__':
    unittest.main()
