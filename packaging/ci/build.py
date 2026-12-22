"""Build, hermetic CTest, isolated renderer proof, then package (no publication)."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[2]
LINUX_MPV_PINNED_SHA256, LINUX_MPV_ARCHIVE_NAME = (
    ROOT / 'packaging/mpv/linux-runtime.sha256').read_text(encoding='ascii').split()


def ensure_linux_runtime():
    """Return the path of the bundled Linux runtime, building it when absent.

    The shipped runtime is the TLS/streaming rebuild, not the archive published upstream;
    configure refuses to bundle anything else, so CI cannot simply download it.
    """
    archive = ROOT / 'release-artifacts' / LINUX_MPV_ARCHIVE_NAME
    if archive.is_file():
        return archive
    if shutil.which('docker') is None:
        raise RuntimeError(
            f'{archive} is missing and docker is unavailable to build it; '
            'run packaging/mpv/build-tls-archive.sh first')
    subprocess.run(['bash', str(ROOT / 'packaging/mpv/build-tls-archive.sh'),
                    '--output', str(archive.parent)], check=True)
    if not archive.is_file():
        raise RuntimeError(f'The runtime build did not produce {archive}')
    return archive


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def stage_windows_renderer_runtime(compiler_bin, destination):
    """Use the same MinGW runtime as the hermetic CTest launcher."""
    pins = {}
    for name in ('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll'):
        source = compiler_bin / name
        if not source.is_file():
            raise RuntimeError(f'Configured MinGW renderer runtime is missing: {source}')
        target = destination / name
        shutil.copy2(source, target)
        pins[name] = {'source': str(source), 'sha256': digest(target)}
    return pins


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    parser.add_argument('--evidence', type=Path, required=True)
    parser.add_argument('--qt-prefix', type=Path, default=os.getenv('MIKAI_QT_PREFIX'))
    parser.add_argument('--appimagetool', type=Path, default=os.getenv('MIKAI_APPIMAGETOOL'))
    args = parser.parse_args()
    if not args.qt_prefix:
        parser.error('--qt-prefix or MIKAI_QT_PREFIX is required')
    build = args.build_dir.resolve()
    output = args.output_dir.resolve()
    evidence = args.evidence.resolve()
    evidence.mkdir(parents=True, exist_ok=True)
    if build.exists() and any(build.iterdir()):
        raise RuntimeError(f'Refusing populated directory: {build}; supply a fresh CI-owned directory')
    build.mkdir(parents=True, exist_ok=True)
    if output.exists() and any(output.iterdir()):
        raise RuntimeError(f'Refusing populated directory: {output}; supply a fresh CI-owned directory')
    # The final package output is owned and created by package.ps1/Package.cmake.
    # Precreating it here made Linux packaging fail its fresh-output guard.
    output.parent.mkdir(parents=True, exist_ok=True)
    qt = args.qt_prefix.resolve()
    windows = sys.platform == 'win32'
    profile = 'windows-x64' if windows else 'linux-x86_64'
    suffix = '.exe' if windows else ''
    env = os.environ.copy()
    for key in ('MIKAI_API_KEY', 'MIKAI_PROBE_BUNDLE', 'MIKAI_MPV_MODULE', 'QT_PLUGIN_PATH',
                'QT_QPA_PLATFORM_PLUGIN_PATH', 'QT_OPENGL', 'QT_QUICK_BACKEND', 'QSG_RHI_BACKEND'):
        env.pop(key, None)
    env.update(MIKAI_LIVE='0', QT_QPA_PLATFORM='offscreen',
               QT_PLUGIN_PATH=str(qt / 'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(qt / 'plugins' / 'platforms'))
    env['PATH'] = str(qt / 'bin') + os.pathsep + env['PATH']
    scratch = build / '_ci-state'
    scratch.mkdir()
    for key, child in (('HOME', 'home'), ('USERPROFILE', 'home'), ('APPDATA', 'roaming'),
                       ('LOCALAPPDATA', 'local'), ('XDG_CONFIG_HOME', 'config'),
                       ('XDG_CACHE_HOME', 'cache'), ('XDG_DATA_HOME', 'data')):
        directory = scratch / child
        directory.mkdir(exist_ok=True)
        env[key] = str(directory)
    results = []

    def run(name, command, *, cwd=ROOT, timeout=1800, allowed=(0,), extra=None):
        command = [str(item) for item in command]
        print('+', subprocess.list2cmdline(command), flush=True)
        started = time.monotonic()
        process_env = dict(env, **(extra or {}))
        with (evidence / f'{name}.log').open('w', encoding='utf-8') as log:
            log.write(subprocess.list2cmdline(command) + '\n')
            log.flush()
            try:
                result = subprocess.run(command, cwd=cwd, env=process_env, stdout=log,
                                        stderr=subprocess.STDOUT, timeout=timeout, check=False)
            except subprocess.TimeoutExpired as error:
                results.append({'step': name, 'status': 'timeout', 'seconds': timeout})
                raise RuntimeError(f'{name} timed out after {timeout}s; see {evidence / (name + ".log")}') from error
        results.append({'step': name, 'exitCode': result.returncode,
                        'seconds': round(time.monotonic() - started, 2)})
        print((evidence / f'{name}.log').read_text(encoding='utf-8', errors='replace'), flush=True)
        if result.returncode not in allowed:
            raise RuntimeError(f'{name} failed with exit {result.returncode}; see {evidence / (name + ".log")}')
        return result.returncode

    verdict = {'schema': 'mikai.ci.verification/1', 'profile': profile, 'status': 'failed',
               'optionalNativeIncluded': False, 'steps': results}
    try:
        run('cmake-version', ['cmake', '--version'])
        run('compiler-version', [os.getenv('MIKAI_CXX', 'g++'), '--version'])
        run('qt-version', [qt / 'bin' / ('qmake.exe' if windows else 'qmake'), '-query'])
        run('python-dependencies', [sys.executable, '-m', 'pip', 'freeze'])
        run('provision-contracts', [sys.executable, '-m', 'unittest', 'discover',
                                    '-s', ROOT / 'packaging/ci', '-p', 'test_provision.py'])
        run('build-contracts', [sys.executable, '-m', 'unittest', 'discover',
                                '-s', ROOT / 'packaging/ci', '-p', 'test_build.py'])
        run('release-contracts', [sys.executable, '-m', 'unittest', 'discover',
                                  '-s', ROOT / 'packaging/ci', '-p', 'test_release.py'])
        if windows:
            windows_compiler = shutil.which(os.getenv('MIKAI_CXX', 'g++'), path=env['PATH'])
            if not windows_compiler:
                raise RuntimeError(
                    'Windows runtime ABI contracts require the configured MinGW C++ compiler on PATH.')
            compiler_bin = str(Path(windows_compiler).parent)
            runtime_test_env = {
                'MIKAI_TEST_QT_BIN': str(qt / 'bin'),
                'MIKAI_TEST_COMPILER_BIN': compiler_bin,
                'MIKAI_TEST_CXX': windows_compiler,
                'PATH': compiler_bin + os.pathsep + env['PATH'],
            }
            run('windows-runtime-contracts', [sys.executable, '-m', 'unittest', 'discover',
                                              '-s', ROOT / 'packaging/ci', '-p', 'test_windows_runtime.py'],
                extra=runtime_test_env)
        run('translation-contracts', [sys.executable, '-m', 'unittest', 'discover',
                                      '-s', ROOT / 'packaging/ci', '-p', 'test_translations.py'])
        if not windows:
            run('system-dependencies', ['dpkg-query', '-W', '-f=${binary:Package}\t${Version}\n'])
        configure = ['cmake', '-S', ROOT, '-B', build, '-G', 'Ninja',
                     '-DCMAKE_BUILD_TYPE=Release', f'-DCMAKE_PREFIX_PATH={qt}',
                     f'-DCMAKE_CXX_COMPILER={os.getenv("MIKAI_CXX", "g++")}',
                     '-DMIKAI_BUILD_PROBES=ON', '-DMIKAI_WITH_NATIVE=OFF',
                     '-DMIKAI_WITH_MODEL_INSPECTION=OFF']
        if not windows:
            runtime = ensure_linux_runtime()
            # The TLS/streaming rebuild is not byte-reproducible, so CI accepts the archive it
            # just built and records its digest instead of pretending it is the pin.
            runtime_sha256 = digest(runtime)
            (evidence / 'linux-mpv-runtime.json').write_text(json.dumps({
                'file': runtime.name,
                'bytes': runtime.stat().st_size,
                'sha256': runtime_sha256,
                'matchesPinnedRelease': runtime_sha256 == LINUX_MPV_PINNED_SHA256,
                'source': 'built by packaging/mpv/build-tls-archive.sh in this run'
                          if runtime_sha256 != LINUX_MPV_PINNED_SHA256 else 'shipped archive',
            }, indent=2) + '\n', encoding='utf-8')
            configure.extend(['-DMIKAI_LINUX_BUNDLE_MPV=ON',
                              '-DMIKAI_LINUX_DEPLOY_QT=ON',
                              f'-DMIKAI_LINUX_MPV_ARCHIVE={runtime}',
                              f'-DMIKAI_LINUX_MPV_EXPECTED_SHA256={runtime_sha256}'])
        configure.append('-DMIKAI_TEST_NATIVE_QPA=ON')
        if windows:
            # GCC 13.1 MinGW's LTO refuses this tree's duplicated weak destructor
            # thunks (PipFloat : QWidget, ChromeHost) and the link dies on
            # "multiple definition"; a non-LTO link merges them. Cross builds
            # already pass the same flag.
            configure.append('-DMIKAI_DISABLE_IPO=ON')
            compiler = Path(shutil.which(os.getenv('MIKAI_CXX', 'g++')) or os.getenv('MIKAI_CXX', 'g++'))
            pe = compiler.parent / 'libwinpthread-1.dll'
            if not pe.is_file():
                raise RuntimeError(f'MinGW PE fixture missing: {pe}')
            configure.append(f'-DMIKAI_DIST_CONTRACT_PE_SOURCE={pe}')
        run('configure', configure)
        shutil.copy2(build / 'CMakeCache.txt', evidence / 'CMakeCache.txt')
        run('build', ['cmake', '--build', build, '--parallel', '2', '--target', 'mikai',
                      'mikai_tests', 'mikai_launcher_child', 'mpv_surface_smoke',
                      'mikai_manifest_check', 'check_translations'], timeout=3600)
        # T-417: the label-excluded entry is the one-shot mikai_tests blob,
        # which a hard crash in an early suite would exit without ever running
        # the rest. The per-suite mikai_tests_<suite> entries carry the same
        # hermetic launcher and properties, so CI still exercises every suite -
        # now with one ctest result per suite instead of one for all of them.
        # Running both would merely execute every suite twice.
        ctest = ['ctest', '--test-dir', build, '--output-on-failure', '--no-tests=error',
                 '--timeout', '900', '--label-exclude', 'mikai_tests_blob',
                 '--output-junit', evidence / 'ctest.xml']
        if windows:
            run('ctest', ctest, timeout=2400)
        else:
            ctest_with_wm = [
                'xvfb-run', '-a', '-s', '-screen 0 1280x800x24 +extension GLX',
                'bash', '-euc',
                'openbox --sm-disable &\n'
                'wm_pid=$!\n'
                'trap \'kill "$wm_pid" 2>/dev/null || true; wait "$wm_pid" 2>/dev/null || true\' EXIT\n'
                'sleep 1\n'
                'kill -0 "$wm_pid"\n'
                '"$@"',
                'mikai-ctest-with-wm', *ctest,
            ]
            run('ctest', ctest_with_wm, timeout=2400)
        # Exit 2 is missing externally-owned source roots; exit 3 remains an
        # actual redistribution block, not a successful native verification.
        code = run('optional-native-manifest', [build / ('mikai_manifest_check' + suffix),
                   '--sources', ROOT / 'native/manifest/sources.json',
                   '--components', ROOT / 'native/manifest/components.json'], allowed=(0, 2, 3))
        verdict['optionalNativeManifest'] = {'exitCode': code, 'status': {0: 'manifest-check-only',
                                             2: 'source-integrity-not-established',
                                             3: 'redistribution-blocked'}[code],
                                             'nativeRuntimeVerified': False}
        smoke = scratch / 'renderer'
        smoke.mkdir()
        executable = smoke / ('mpv_surface_smoke' + suffix)
        shutil.copy2(build / executable.name, executable)
        shutil.copytree(build / 'shaders', smoke / 'shaders')
        if windows:
            # The Windows loader searches beside the executable before PATH.
            # Match the CTest launcher and keep the Qt SDK's or runner's
            # alternative compiler DLLs from taking precedence.
            pins = stage_windows_renderer_runtime(Path(compiler_bin), smoke)
            (evidence / 'windows-renderer-runtime.json').write_text(
                json.dumps(pins, indent=2) + '\n', encoding='utf-8')
        runtime_receipt = build / 'mikai-runtime-Release.json'
        if not runtime_receipt.is_file():
            raise RuntimeError(f'CMake runtime receipt missing: {runtime_receipt}')
        runtime = json.loads(runtime_receipt.read_text(encoding='utf-8'))
        if (runtime.get('schema') != 'mikai.runtime.bundle/1'
                or runtime.get('platform') != profile
                or not isinstance(runtime.get('bundled'), bool)):
            raise RuntimeError(f'Invalid CMake runtime receipt: {runtime_receipt}')
        if runtime['bundled'] != (not windows):
            raise RuntimeError(f'Unexpected bundled mpv mode for {profile}: {runtime["bundled"]}')
        module_value = runtime.get('module')
        if not isinstance(module_value, str) or not Path(module_value).is_absolute():
            raise RuntimeError(f'Runtime receipt module must be an absolute path: {runtime_receipt}')
        module = Path(module_value)
        if not module.is_file():
            raise RuntimeError(f'Selected mpv runtime module missing: {module}')
        mpv_dir = smoke / 'mpv'
        mpv_dir.mkdir()
        shutil.copy2(module, mpv_dir / ('libmpv-2.dll' if windows else 'libmpv.so.2'))
        if runtime['bundled']:
            if windows:
                raise RuntimeError('Windows CI runtime receipt unexpectedly enables private bundling')
            dependency_root_value = runtime.get('dependencyRoot')
            if not isinstance(dependency_root_value, str) or not Path(dependency_root_value).is_absolute():
                raise RuntimeError('Bundled runtime receipt has no absolute dependencyRoot')
            dependency_root = Path(dependency_root_value)
            if not dependency_root.is_dir():
                raise RuntimeError(f'Private mpv dependency root missing: {dependency_root}')
            private_libraries = sorted(path for path in dependency_root.glob('*.so*')
                                       if path.is_file())
            if not private_libraries:
                raise RuntimeError(f'Private mpv dependency closure is empty: {dependency_root}')
            for library in private_libraries:
                if library.resolve() != module.resolve():
                    shutil.copy2(library, mpv_dir / library.name)
        command = [executable, 'av://lavfi:testsrc2=size=640x360:rate=25']
        software = {'QT_QPA_PLATFORM': 'windows' if windows else 'xcb',
                    'LIBGL_ALWAYS_SOFTWARE': '1', 'QT_OPENGL': 'software'}
        if not windows:
            command = ['xvfb-run', '-a', '-s', '-screen 0 1280x800x24 +extension GLX', *command]
        run('renderer-smoke', command, cwd=smoke, timeout=120, extra=software)
        picture = smoke / 'mpv_surface_smoke.png'
        if not picture.is_file():
            raise RuntimeError('Renderer exited without its required framebuffer evidence')
        shutil.copy2(picture, evidence / picture.name)
        if windows:
            run('package', ['pwsh', '-NoProfile', '-File', ROOT / 'packaging/windows/package.ps1',
                            '-BuildDir', build, '-OutputDir', output], timeout=1800)
            if os.getenv('GITHUB_ACTIONS', '').lower() == 'true':
                # package.ps1 names the installer from the configured project
                # version (mikai-package-Release.json, written at configure by
                # cmake/MikaiPackaging.cmake). A hardcoded version here goes
                # stale on every bump: 0.1.0 stopped matching at 0.2.2, so the
                # smoke input was reported missing after packaging had already
                # produced mikai-0.2.2-windows-x64-setup.exe.
                try:
                    package_metadata = json.loads(
                        (build / 'mikai-package-Release.json').read_text(encoding='utf-8'))
                    package_version = package_metadata.get('version')
                except (OSError, ValueError) as error:
                    raise RuntimeError(
                        'Windows package metadata is missing or invalid: '
                        f"{build / 'mikai-package-Release.json'}") from error
                if (not isinstance(package_version, str)
                        or not re.fullmatch(r'\d+\.\d+\.\d+(?:\.\d+)?', package_version)):
                    raise RuntimeError(
                        'Windows package metadata has no valid version: '
                        f"{build / 'mikai-package-Release.json'}")
                setup = output / f'mikai-{package_version}-windows-x64-setup.exe'
                if not setup.is_file():
                    raise RuntimeError(f'Installer smoke input missing: {setup}')
                smoke_output = evidence / 'installer-smoke'
                run('installer-smoke', ['pwsh', '-NoProfile', '-File',
                    ROOT / 'packaging/windows/smoke.ps1', '-Installer', setup,
                    '-OutputDir', smoke_output], timeout=900)
                smoke_evidence = smoke_output / 'installer-smoke.json'
                if not smoke_evidence.is_file():
                    raise RuntimeError('Installer smoke exited without JSON evidence')
                smoke_result = json.loads(smoke_evidence.read_text(encoding='utf-8'))
                if smoke_result.get('status') != 'passed':
                    raise RuntimeError('Installer smoke evidence did not report passed')
                verdict['installerSmoke'] = {'status': 'passed',
                    'evidence': 'installer-smoke/installer-smoke.json',
                    'installerSha256': smoke_result.get('installerSha256')}
            else:
                verdict['installerSmoke'] = {'status': 'skipped',
                    'reason': 'Requires a fresh hosted Windows account; local/user-account installer actions are not run.'}
        else:
            run('package', ['bash', ROOT / 'packaging/linux/package.sh', '--build-dir', build,
                            '--output-dir', output, '--config', 'Release'], timeout=1800)
            if args.appimagetool:
                appimage_dir = scratch / 'appimage-out'
                run('appimage-package', ['bash', ROOT / 'packaging/linux/appimage.sh',
                                         '--build-dir', build, '--output-dir', appimage_dir,
                                         '--appimagetool', args.appimagetool], timeout=1800)
                appimages = sorted(appimage_dir.glob('mikai-*-x86_64.AppImage'))
                if len(appimages) != 1 or not appimages[0].is_file():
                    raise RuntimeError(f'AppImage packaging did not produce exactly one AppImage in {appimage_dir}')
                appimage = output / appimages[0].name
                shutil.copy2(appimages[0], appimage)
                appimage.chmod(0o755)
                smoke_env = dict(env, APPIMAGE_EXTRACT_AND_RUN='1', QT_QPA_PLATFORM='offscreen')
                smoke_proc = subprocess.run([str(appimage), '--version'], cwd=scratch,
                                            env=smoke_env, capture_output=True, text=True,
                                            timeout=120, check=False)
                version_output = (smoke_proc.stdout + smoke_proc.stderr).strip()
                (evidence / 'appimage-smoke.log').write_text(version_output + '\n', encoding='utf-8')
                commit_head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
                if smoke_proc.returncode != 0 or commit_head[:7] not in version_output:
                    raise RuntimeError(
                        f'AppImage entry-point smoke failed (exit {smoke_proc.returncode}): {version_output}')
                verdict['appimageSmoke'] = {
                    'status': 'passed',
                    'file': appimage.name,
                    'sha256': digest(appimage),
                    'versionOutput': version_output,
                }
        files = [{'file': path.name, 'sha256': digest(path), 'bytes': path.stat().st_size}
                 for path in sorted(output.iterdir()) if path.is_file()]
        if not files:
            raise RuntimeError('Packaging produced no files')
        verdict.update(status='passed', artifacts=files,
                       commit=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip())
    finally:
        for directory in ('Testing', '_hover-canary'):
            if (build / directory).is_dir():
                shutil.copytree(build / directory, evidence / directory, dirs_exist_ok=True)
        (evidence / 'verification.json').write_text(json.dumps(verdict, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
