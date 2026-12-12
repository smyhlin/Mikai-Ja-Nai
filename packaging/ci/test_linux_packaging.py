"""Exercise Linux runtime pinning and packaging without a full release build."""
import hashlib
import io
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


@unittest.skipUnless(platform.system() == 'Linux' and shutil.which('ninja'), 'requires Linux and Ninja')
class CMakeMpvPinContracts(Fixture):
    def setUp(self):
        super().setUp()
        self.project = self.write('project/CMakeLists.txt', '''cmake_minimum_required(VERSION 3.25)
project(mpv-pin LANGUAGES C)
set(CMAKE_INSTALL_BINDIR bin)
# The fixture libraries have ELF magic but no real dynamic sections.
set(CMAKE_READELF "")
include(cmake/MikaiLinuxMpv.cmake)
add_executable(player main.c)
set(MIKAI_LINUX_MPV_BUILD_LIBRARIES "${MIKAI_LINUX_MPV_INSTALL_LIBRARIES}")
mikai_linux_deploy_mpv_build_tree(player "Deploying fixture mpv")
''').parent
        self.write('project/main.c', 'int main(void) { return 0; }\n')
        for path in ('cmake/MikaiLinuxMpv.cmake', 'cmake/MikaiPatchelf.cmake',
                     'cmake/MikaiSyncLinuxMpvDir.cmake'):
            target = self.project / path
            target.parent.mkdir(exist_ok=True)
            shutil.copyfile(ROOT / path, target)
        self.patchelf = self.write('patchelf', '#!/bin/sh\nexit 0\n', executable=True)
        self.build_dir = self.root / 'build'

    def make_archive(self, name, extra_libraries=()):
        archive = self.project / 'release-artifacts' / name
        archive.parent.mkdir(exist_ok=True)
        payload = b'\x7fELF' + name.encode()
        with tarfile.open(archive, 'w') as tar:
            libraries = ('libmpv.so.2', 'ajn-mvtools.so', 'libavfilter.so.12', 'libplacebo.so.387',
                         'libavcodec.so.63', 'libx264.so.163', 'libavformat.so.64', 'libssl.so.3',
                         *extra_libraries)
            for member in (*libraries, 'licenses/mvtools/LICENSE', 'licenses/mvtools/UPSTREAM.md'):
                data = payload if member in libraries else b'fixture notice'
                entry = tarfile.TarInfo(member)
                entry.size = len(data)
                tar.addfile(entry, io.BytesIO(data))
        return hashlib.sha256(archive.read_bytes()).hexdigest(), payload

    def set_pin(self, name, digest):
        self.write('project/packaging/mpv/linux-runtime.sha256', f'{digest}  {name}\n')

    def configure(self, *args, check=True):
        return self.command(CMAKE, '-S', self.project, '-B', self.build_dir, '-G', 'Ninja',
                            '-DMIKAI_LINUX_BUNDLE_MPV=ON', f'-DMIKAI_PATCHELF_EXECUTABLE={self.patchelf}',
                            *args, check=check)

    def assert_digest_refused(self, result, expected, actual):
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn('The Linux mpv archive SHA-256 does not match the configured expectation',
                      result.stdout)
        self.assertIn(f'expected {expected}', result.stdout)
        self.assertIn(f'got {actual}', result.stdout)

    def test_incremental_build_follows_changed_pin(self):
        first_digest, first_payload = self.make_archive('first.tar', ('libold-private.so.7',))
        second_digest, second_payload = self.make_archive('second.tar', ('libnew-private.so.8',))
        self.set_pin('first.tar', first_digest)
        self.configure()
        self.command(CMAKE, '--build', self.build_dir)
        deployed = self.build_dir / 'mpv/libmpv.so.2'
        self.assertEqual(deployed.read_bytes(), first_payload)
        self.assertTrue((self.build_dir / 'mpv/libold-private.so.7').is_file())
        unrelated = self.write(self.build_dir / 'mpv/unrelated-note.txt', 'keep me\n')

        self.set_pin('second.tar', second_digest)
        self.command(CMAKE, '--build', self.build_dir)
        self.assertEqual(deployed.read_bytes(), second_payload)
        self.assertTrue((self.build_dir / 'mpv/libnew-private.so.8').is_file())
        self.assertFalse((self.build_dir / 'mpv/libold-private.so.7').exists())
        self.assertEqual(unrelated.read_text(), 'keep me\n')

    def test_explicit_digest_survives_pin_change_until_cleared(self):
        first_digest, _ = self.make_archive('first.tar')
        second_digest, second_payload = self.make_archive('second.tar')
        self.set_pin('first.tar', first_digest)
        self.configure(f'-DMIKAI_LINUX_MPV_EXPECTED_SHA256={first_digest}')

        self.set_pin('second.tar', second_digest)
        result = self.configure(check=False)
        self.assert_digest_refused(result, first_digest, second_digest)

        self.configure('-U', 'MIKAI_LINUX_MPV_EXPECTED_SHA256')
        self.command(CMAKE, '--install', self.build_dir, '--prefix', self.root / 'install')
        self.assertEqual((self.root / 'install/bin/mpv/libmpv.so.2').read_bytes(), second_payload)

    def test_mismatched_archive_is_refused(self):
        published_digest, _ = self.make_archive('published.tar')
        other_digest, _ = self.make_archive('other.tar')
        self.set_pin('published.tar', published_digest)
        result = self.configure(f'-DMIKAI_LINUX_MPV_ARCHIVE={self.project / "release-artifacts/other.tar"}',
                                check=False)
        self.assert_digest_refused(result, published_digest, other_digest)


@unittest.skipUnless(platform.system() == 'Linux', 'AppImage packaging requires Linux')
class AppImageContracts(Fixture):
    integration_files = ('applications/mikai.desktop', 'icons/hicolor/512x512/apps/mikai.png',
                         'metainfo/mikai.metainfo.xml')

    def stage(self, subdir, *, bindir=None, datadir=None, missing=None):
        scratch = Path(tempfile.mkdtemp(dir=self.root))
        fixture = scratch / 'fixture'
        fixture.mkdir()
        (fixture / 'cmake').symlink_to(ROOT / 'cmake', target_is_directory=True)
        self.write(fixture / 'CMakeLists.txt', '''cmake_minimum_required(VERSION 3.25)
project(mikai VERSION 1.2.3 LANGUAGES NONE)
include(GNUInstallDirs)
set(MIKAI_LINUX_DEPLOY_QT ON)
set(MIKAI_LINUX_MPV_TLS ON)
configure_file("$ENV{MIKAI_SOURCE}/packaging/linux/release-config.cmake.in" mikai-linux-release.cmake @ONLY)
include(cmake/MikaiBenchmarks.cmake)
foreach(clip IN LISTS MIKAI_BENCHMARK_CLIPS)
  file(WRITE "${CMAKE_CURRENT_SOURCE_DIR}/${MIKAI_BENCHMARK_SOURCE_SUBDIR}/${clip}" "fixture")
endforeach()
install(DIRECTORY "${MIKAI_BENCHMARK_SOURCE_SUBDIR}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/mikai/benchmarks")
install(DIRECTORY payload/ DESTINATION .)
install(DIRECTORY integration/ DESTINATION "${CMAKE_INSTALL_DATADIR}")
install(PROGRAMS mikai DESTINATION "${CMAKE_INSTALL_BINDIR}" OPTIONAL)
file(RELATIVE_PATH qt_prefix "/${CMAKE_INSTALL_BINDIR}" "/")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/qt.conf" "[Paths]\\nPrefix=${qt_prefix}\\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/qt.conf" DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(MIKAI_LINUX_MPV_BUNDLE)
  install(FILES libmpv.so.2 DESTINATION "${MIKAI_LINUX_MPV_INSTALL_SUBDIR}" OPTIONAL)
endif()
''')
        if subdir and missing != 'libmpv.so.2':
            self.write(fixture / 'libmpv.so.2', 'fixture module')
        if missing != 'mikai':
            self.write(fixture / 'mikai', '''#!/bin/sh
printf '%s\\n' "$LD_LIBRARY_PATH" "$MIKAI_ORIG_LD_LIBRARY_PATH" "$1"
''')
        for path in self.integration_files:
            if path != missing:
                self.write(fixture / 'integration' / path, path)
        self.write(fixture / 'payload/plugins/platforms/libqoffscreen.so', 'fixture')
        for module in ('QtQuick', 'QtQuick/Controls', 'QtQuick/Controls/Basic', 'QtQuick/Dialogs'):
            for entry in ('qmldir', 'libplugin.so'):
                self.write(fixture / f'payload/qml/{module}/{entry}', 'fixture')
        for library in ('Core', 'Gui', 'Qml', 'Quick', 'QuickControls2'):
            self.write(fixture / f'payload/lib/libQt6{library}.so.6', 'fixture')
        tool = self.write(scratch / 'appimagetool', '#!/bin/sh\ntest -x "$1/AppRun" && printf fixture > "$2"\n',
                          executable=True)
        self.env['MIKAI_SOURCE'] = str(ROOT)
        install_dirs = [f'-DCMAKE_INSTALL_{kind}={value}' for kind, value in
                        (('BINDIR', bindir), ('DATADIR', datadir)) if value is not None]
        build = scratch / 'build'
        self.command(CMAKE, '-S', fixture, '-B', build, '-DCMAKE_BUILD_TYPE=Release',
                     '-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_INSTALL_LIBDIR=lib',
                     f'-DMIKAI_LINUX_MPV_INSTALL_SUBDIR={subdir}',
                     f'-DMIKAI_LINUX_MPV_BUNDLE={"ON" if subdir else "OFF"}', *install_dirs)
        output = scratch / 'output'
        result = self.command(CMAKE, f'-DBUILD_DIR={build}', f'-DOUTPUT_DIR={output}',
                              f'-DAPPIMAGE_TOOL={tool}', '-DMIKAI_PATCHELF_EXECUTABLE=/usr/bin/false',
                              '-P', ROOT / 'packaging/linux/AppImage.cmake', check=False)
        return result, output / 'Mikai.AppDir'

    def assert_staged_layout(self, appdir, subdir, bindir='bin', datadir='share'):
        self.assertTrue((appdir / 'usr' / bindir / 'mikai').is_file())
        for path in self.integration_files:
            self.assertEqual((appdir / 'usr' / datadir / path).read_text(), path)
            self.assertEqual((appdir / Path(path).name).read_text(), path)
        self.assertEqual(os.readlink(appdir / '.DirIcon'), 'mikai.png')
        expected_path = str(appdir / 'usr/lib')
        if subdir:
            self.assertTrue((appdir / 'usr' / subdir / 'libmpv.so.2').is_file())
            expected_path += ':' + str(appdir / 'usr' / subdir)
        launch = self.command(appdir / 'AppRun', 'video file')
        self.assertEqual(launch.stdout.splitlines(),
                         [expected_path + ':/fixture-host-libs', '/fixture-host-libs', 'video file'])

    def test_staged_module_and_launcher_match(self):
        self.env['LD_LIBRARY_PATH'] = '/fixture-host-libs'
        for subdir in ('bin/mpv', 'lib/mikai/mpv', "lib/quoted '$path'/mpv", ''):
            with self.subTest(subdir=subdir):
                result, appdir = self.stage(subdir)
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assert_staged_layout(appdir, subdir)

    def test_custom_install_paths_stage_and_launch(self):
        self.env['LD_LIBRARY_PATH'] = '/fixture-host-libs'
        subdir = 'lib/mikai/mpv'
        for dirs in (dict(bindir='libexec'), dict(datadir='data'), dict(bindir="libexec/quoted '$path'")):
            with self.subTest(**dirs):
                result, appdir = self.stage(subdir, **dirs)
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assert_staged_layout(appdir, subdir, **dirs)

    def assert_missing(self, result, appdir, path):
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn('The install tree is incomplete, missing', result.stdout)
        self.assertIn(str(appdir / 'usr' / path), result.stdout)
        self.assertFalse((appdir.parent / 'mikai-1.2.3-x86_64.AppImage').exists())

    def test_missing_file_names_configured_path(self):
        subdir = 'lib/mikai/mpv'
        for missing, configured, dirs in (
                ('mikai', 'libexec/mikai', dict(bindir='libexec')),
                ('applications/mikai.desktop', 'data/applications/mikai.desktop', dict(datadir='data'))):
            with self.subTest(missing=missing):
                result, appdir = self.stage(subdir, missing=missing, **dirs)
                self.assert_missing(result, appdir, configured)

    def test_missing_module_names_configured_path(self):
        result, appdir = self.stage('lib/mikai/mpv', missing='libmpv.so.2')
        self.assert_missing(result, appdir, 'lib/mikai/mpv/libmpv.so.2')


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

    def test_deb_wrapper_resolves_bare_relative_docker_mounts(self):
        caller = self.root / 'caller dir'
        caller.mkdir()
        qt_rel = Path('qt sdk')
        (caller / qt_rel / 'lib/cmake/Qt6').mkdir(parents=True)
        self.write(caller / qt_rel / 'bin/lrelease', '#!/bin/sh\nexit 0\n', executable=True)
        shader_rel = Path('anime4k shaders.tar.gz')
        (caller / shader_rel).write_bytes(b'fixture-shaders')
        mpv_rel = Path('mpv runtime.tar.zst')
        mpv_rel_path = caller / mpv_rel
        mpv_rel_path.write_bytes(self.archive.read_bytes())
        mounts_log = self.root / 'docker-mounts.log'
        self.write(self.root / 'bin/docker', f'''#!/usr/bin/env python3
import pathlib, sys
if sys.argv[1:3] == ['image', 'inspect']:
    sys.exit(0)
mounts = []
it = iter(sys.argv[1:])
for arg in it:
    if arg == '-v':
        mounts.append(next(it))
pathlib.Path({str(mounts_log)!r}).write_text('\\n'.join(mounts) + '\\n')
for m in mounts:
    host, _, rest = m.partition(':')
    if rest.startswith('/work'):
        out = pathlib.Path(host) / 'out'
        out.mkdir(parents=True, exist_ok=True)
        (out / 'mikai.deb').write_bytes(b'deb')
''', executable=True)

        for mode in ('flag', 'env'):
            with self.subTest(mode=mode):
                out_rel = f'deb out {mode}'
                work_rel = f'deb work {mode}'
                env = dict(self.env)
                args = ['bash', str(self.project / 'packaging/linux/deb-package.sh'),
                        '--output-dir', out_rel, '--qt-dir', str(qt_rel),
                        '--work-dir', work_rel, '--mpv-archive', str(mpv_rel),
                        '--mpv-expected-sha256', self.digest]
                if mode == 'flag':
                    args.extend(['--anime4k-archive', str(shader_rel)])
                else:
                    env['MIKAI_ANIME4K_ARCHIVE'] = str(shader_rel)
                result = subprocess.run(args, cwd=caller, env=env, text=True,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                self.assertEqual(result.returncode, 0, result.stdout)
                mounts = mounts_log.read_text().splitlines()
                expected = {
                    f'{(caller / qt_rel).resolve()}:/qt:ro',
                    f'{(caller / work_rel).resolve()}:/work',
                    f'{(caller / shader_rel).resolve()}:/anime4k.tar.gz:ro',
                    f'{mpv_rel_path.resolve()}:/mpv/runtime.tar.zst:ro',
                }
                for item in expected:
                    self.assertIn(item, mounts)


if __name__ == '__main__':
    unittest.main()
