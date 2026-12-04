"""CI failure propagation, retained evidence and trusted dependency acquisition."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).with_name('build.py')
SPEC = importlib.util.spec_from_file_location('mikai_ci_build', SCRIPT)
build_ci = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(build_ci)


class FailedBuildEvidenceTests(unittest.TestCase):
    def test_failed_ctest_retains_canary_verdict_and_frame_timing(self):
        for host in ('win32', 'linux'):
            with self.subTest(host=host), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                build = root / 'build'
                evidence = root / 'evidence'
                compiler = root / 'toolchain' / 'g++.exe'
                compiler.parent.mkdir()
                (compiler.parent / 'libwinpthread-1.dll').write_bytes(b'fixture')
                runtime = root / 'runtime.tar.zst'
                runtime.write_bytes(b'fixture')
                verdict = b'{"event":"hoverCanary","result":"INVALID","reason":"no video"}\n'
                timing = b'paint newframe=1 skip_reason=paced paint_delay_ms=42\n'

                def run(command, **kwargs):
                    if command[0] == 'cmake' and '-S' in command:
                        (build / 'CMakeCache.txt').write_text('fixture\n', encoding='utf-8')
                    failed = 'ctest' in command
                    if failed:
                        testing = build / 'Testing' / 'Temporary'
                        testing.mkdir(parents=True)
                        (testing / 'LastTestsFailed.log').write_text(
                            '77:HoverPlaybackCanary\n', encoding='utf-8')
                        canary = build / '_hover-canary'
                        canary.mkdir()
                        (canary / 'samples.jsonl').write_bytes(verdict)
                        (canary / 'hover-canary-frame-timing.jsonl').write_bytes(timing)
                    return subprocess.CompletedProcess(command, 8 if failed else 0)

                arguments = ['build.py', '--build-dir', str(build),
                             '--output-dir', str(root / 'packages'),
                             '--evidence', str(evidence), '--qt-prefix', str(root / 'qt')]
                with patch.object(build_ci, 'ROOT', root), \
                     patch.object(build_ci.sys, 'platform', host), \
                     patch.object(build_ci.sys, 'argv', arguments), \
                     patch.object(build_ci, 'ensure_linux_runtime', return_value=runtime), \
                     patch.object(build_ci.shutil, 'which', return_value=str(compiler)), \
                     patch.object(build_ci.subprocess, 'run', side_effect=run), \
                     contextlib.redirect_stdout(io.StringIO()):
                    with self.assertRaisesRegex(RuntimeError, 'ctest failed with exit 8'):
                        build_ci.main()

                self.assertEqual((evidence / '_hover-canary' / 'samples.jsonl').read_bytes(),
                                 verdict)
                self.assertEqual((evidence / '_hover-canary' /
                                  'hover-canary-frame-timing.jsonl').read_bytes(), timing)
                self.assertEqual((evidence / 'Testing' / 'Temporary' /
                                  'LastTestsFailed.log').read_text(encoding='utf-8'),
                                 '77:HoverPlaybackCanary\n')
                result = json.loads((evidence / 'verification.json').read_text(encoding='utf-8'))
                self.assertEqual(result['status'], 'failed')


class WindowsRendererRuntimeTests(unittest.TestCase):
    def test_renderer_stages_the_configured_compiler_dlls(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            compiler = root / 'compiler'
            compiler.mkdir()
            stage = root / 'renderer'
            stage.mkdir()
            names = ('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')
            for name in names:
                (compiler / name).write_bytes(name.encode())
                (stage / name).write_bytes(b'alternate DLL')
            pins = build_ci.stage_windows_renderer_runtime(compiler, stage)
            self.assertEqual(set(pins), set(names))
            for name in names:
                self.assertEqual((stage / name).read_bytes(), name.encode())
                self.assertEqual(pins[name]['sha256'], build_ci.digest(compiler / name))
            (compiler / names[-1]).unlink()
            with self.assertRaisesRegex(RuntimeError, 'Configured MinGW renderer runtime is missing'):
                build_ci.stage_windows_renderer_runtime(compiler, stage)


class RuntimeDocumentationTests(unittest.TestCase):
    def test_current_sections_agree_with_platform_manifests(self):
        root = SCRIPT.resolve().parents[2]
        docs = (root / 'docs/redistribution.md').read_text(encoding='utf-8')
        provenance = root / 'packaging/provenance'
        linux = json.loads((provenance / 'linux-runtime.json').read_text(encoding='utf-8'))
        windows = json.loads((provenance / 'windows-runtime.json').read_text(encoding='utf-8'))
        linux_archive = next(component['archive'] for component in linux['components']
                             if component.get('archive', {}).get('file', '').startswith('mpv-linux-'))
        windows_mpv = windows['build']['mpv']
        for platform, assets in {
            'Linux': [linux_archive, linux_archive['derivedFrom']],
            'Windows': [windows_mpv['asset'], windows_mpv['ffmpeg']['siblingCliArchive']],
        }.items():
            current = docs.split(f'### Current {platform} mpv input', 1)[1].split('### Superseded', 1)[0]
            self.assertIn(windows_mpv['sourceCommit'], current)
            for asset in assets:
                filename = asset['file'] if 'file' in asset else asset['url'].rsplit('/', 1)[1]
                self.assertIn(f'| {filename} | {asset["bytes"]:,} | {asset["sha256"]} |', current)


class RuntimeAcquisitionFailureTests(unittest.TestCase):
    def test_runtime_dependency_failure_records_failure_before_configure(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            build = root / 'build'
            evidence = root / 'evidence'
            packages = root / 'packages'
            runtime_script = str(root / 'packaging/mpv/build-tls-archive.sh')
            commands = []

            def run(command, **kwargs):
                command = [str(item) for item in command]
                commands.append(command)
                if command[:2] == ['bash', runtime_script]:
                    self.assertTrue(kwargs.get('check'))
                    raise subprocess.CalledProcessError(100, command)
                return subprocess.CompletedProcess(command, 0)

            arguments = ['build.py', '--build-dir', str(build),
                         '--output-dir', str(packages), '--evidence', str(evidence),
                         '--qt-prefix', str(root / 'qt')]
            with patch.object(build_ci, 'ROOT', root), \
                 patch.object(build_ci.sys, 'platform', 'linux'), \
                 patch.object(build_ci.sys, 'argv', arguments), \
                 patch.object(build_ci.shutil, 'which', return_value='fixture-docker'), \
                 patch.object(build_ci.subprocess, 'run', side_effect=run), \
                 contextlib.redirect_stdout(io.StringIO()):
                with self.assertRaises(subprocess.CalledProcessError) as failure:
                    build_ci.main()

            self.assertEqual(failure.exception.returncode, 100)
            self.assertEqual(failure.exception.cmd[:2], ['bash', runtime_script])
            self.assertEqual(sum(command[:2] == ['bash', runtime_script]
                                 for command in commands), 1)
            self.assertFalse(any(command[0] == 'cmake' and
                                 ('-S' in command or '--build' in command)
                                 for command in commands))
            self.assertFalse(any('ctest' in command or
                                 any('package.sh' in part or 'package.ps1' in part
                                     for part in command)
                                 for command in commands))
            verdict = json.loads((evidence / 'verification.json').read_text(encoding='utf-8'))
            self.assertEqual(verdict['status'], 'failed')
            self.assertNotIn('artifacts', verdict)
            self.assertFalse((evidence / 'linux-mpv-runtime.json').exists())
            self.assertFalse((build / 'CMakeCache.txt').exists())
            self.assertFalse(packages.exists())


@unittest.skipUnless(sys.platform.startswith('linux') and shutil.which('bash'),
                     'Ubuntu dependency helper requires Linux and Bash')
class UbuntuDependencyAcquisitionTests(unittest.TestCase):
    """Exercise the real shell helper without network, system APT or packages."""

    PACKAGES = ('ca-certificates', 'libssl-dev', 'zlib1g-dev')
    FAKE_APT = r'''
import json
import os
from pathlib import Path
import sys

arguments = sys.argv[1:]
options = {}
for index, argument in enumerate(arguments):
    if argument in ('-o', '--option'):
        key, value = arguments[index + 1].split('=', 1)
        options[key.lower()] = value
operation = next((item for item in arguments if item in ('update', 'install')), '')
with Path(os.environ['MIKAI_TEST_APT_LOG']).open('a', encoding='utf-8') as log:
    log.write(json.dumps({'operation': operation, 'arguments': arguments,
                          'options': options}) + '\n')
scenario = os.environ['MIKAI_TEST_APT_SCENARIO']
if operation == 'update':
    if scenario == 'soft-index-failure':
        # APT may warn and accept stale indexes unless strict update mode is set.
        print('W: Some index files failed to download. They have been ignored.',
              file=sys.stderr)
        sys.exit(100 if options.get('apt::update::error-mode') == 'any' else 0)
    sys.exit(100 if scenario == 'update-failure' else 0)
if operation == 'install':
    sys.exit(100 if scenario == 'install-failure' else 0)
sys.exit(64)
'''

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='mikai-apt-contract-')
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.apt = self.root / 'apt'
        self.parts = self.apt / 'sources.list.d'
        self.parts.mkdir(parents=True)
        (self.apt / 'sources.list').write_text(
            'deb http://archive.ubuntu.com/ubuntu jammy main\n', encoding='utf-8')
        self.ca = self.root / 'trusted bootstrap ca.pem'
        self.ca.write_text('fixture public CA bundle\n', encoding='utf-8')
        self.log = self.root / 'apt-calls.jsonl'
        self.build_sentinel = self.root / 'build-reached'
        self.fake_bin = self.root / 'bin'
        self.fake_bin.mkdir()
        self.fake_driver = self.root / 'fake-apt.py'
        self.fake_driver.write_text(self.FAKE_APT, encoding='utf-8')
        fake_apt = self.fake_bin / 'apt-get'
        fake_apt.write_text('#!/bin/sh\n'
                            'exec "$MIKAI_TEST_PYTHON" "$MIKAI_TEST_APT_DRIVER" "$@"\n',
                            encoding='utf-8')
        fake_apt.chmod(0o755)
        self.helper = Path(__file__).with_name('ubuntu-dependencies.sh').resolve()
        self.assertTrue(self.helper.is_file(), self.helper)

    def run_helper(self, *, scenario='success', context='if', ca=None):
        self.log.unlink(missing_ok=True)
        self.build_sentinel.unlink(missing_ok=True)
        environment = os.environ.copy()
        for key in ('BASH_ENV', 'ENV', 'APT_CONFIG'):
            environment.pop(key, None)
        environment.update(
            PATH=str(self.fake_bin) + os.pathsep + os.defpath,
            MIKAI_TEST_PYTHON=sys.executable,
            MIKAI_TEST_APT_DRIVER=str(self.fake_driver),
            MIKAI_TEST_APT_LOG=str(self.log),
            MIKAI_TEST_APT_SCENARIO=scenario,
        )
        script = (
            'source "$1"\nshift\n'
            'fixture_apt="$1"\nfixture_ca="$2"\nfixture_sentinel="$3"\nshift 3\n'
        )
        invocation = 'mikai_install_ubuntu_dependencies "$fixture_apt" "$fixture_ca" "$@"'
        if context == 'if':
            script += (f'if {invocation}; then\n'
                       '  printf "build reached\\n" > "$fixture_sentinel"\n'
                       'else\n  exit "$?"\nfi\n')
        elif context == 'and':
            script += invocation + ' && printf "build reached\\n" > "$fixture_sentinel"\n'
        else:
            raise AssertionError(f'Unknown shell context: {context}')
        result = subprocess.run(
            [shutil.which('bash'), '-c', script, 'mikai-apt-contract',
             str(self.helper), str(self.apt), str(self.ca if ca is None else ca),
             str(self.build_sentinel), *self.PACKAGES],
            cwd=self.root, env=environment, text=True, capture_output=True,
            timeout=15, check=False)
        calls = [json.loads(line) for line in self.log.read_text(encoding='utf-8').splitlines()] \
            if self.log.exists() else []
        return result, calls

    def assert_stopped_before_install(self, result, calls):
        self.assertEqual(result.returncode, 100, result.stdout + result.stderr)
        self.assertEqual([call['operation'] for call in calls], ['update'])
        self.assertFalse(self.build_sentinel.exists())

    def test_soft_index_failure_is_fatal_inside_if_and_and_list(self):
        for context in ('if', 'and'):
            with self.subTest(context=context):
                self.assert_stopped_before_install(*self.run_helper(
                    scenario='soft-index-failure', context=context))

    def test_permanent_update_failure_prevents_install_and_build(self):
        self.assert_stopped_before_install(*self.run_helper(scenario='update-failure'))

    def test_install_failure_propagates_without_build(self):
        result, calls = self.run_helper(scenario='install-failure')
        self.assertEqual(result.returncode, 100, result.stdout + result.stderr)
        self.assertEqual([call['operation'] for call in calls], ['update', 'install'])
        self.assertFalse(self.build_sentinel.exists())

    def test_invalid_supplied_ca_fails_before_apt_or_source_mutation(self):
        empty = self.root / 'empty-ca.pem'
        empty.touch()
        original = (self.apt / 'sources.list').read_bytes()
        for ca in (self.root / 'missing-ca.pem', empty, self.root):
            with self.subTest(ca=ca.name):
                result, calls = self.run_helper(ca=ca)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(calls, [])
                self.assertFalse(self.build_sentinel.exists())
                self.assertEqual((self.apt / 'sources.list').read_bytes(), original)

    def test_unreadable_ca_fails_before_apt(self):
        self.ca.chmod(0)
        self.addCleanup(self.ca.chmod, 0o600)
        if os.access(self.ca, os.R_OK):
            self.skipTest('Current account can read mode-000 files')
        result, calls = self.run_helper()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(calls, [])
        self.assertFalse(self.build_sentinel.exists())

    def test_success_keeps_acquisition_bounded_and_trusted(self):
        result, calls = self.run_helper()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual([call['operation'] for call in calls], ['update', 'install'])
        self.assertTrue(self.build_sentinel.exists())
        for call in calls:
            options = call['options']
            self.assertEqual(options['acquire::retries'], '3')
            self.assertEqual(options['acquire::http::timeout'], '30')
            self.assertEqual(options['acquire::https::timeout'], '30')
            self.assertEqual(options['acquire::https::verify-peer'], 'true')
            self.assertEqual(options['acquire::https::verify-host'], 'true')
            self.assertEqual(options['acquire::https::cainfo'], str(self.ca))
            self.assertEqual(options['dir::etc::sourcelist'], str(self.apt / 'sources.list'))
            self.assertEqual(options['dir::etc::sourceparts'], str(self.parts))
            self.assertNotIn('--allow-unauthenticated', call['arguments'])
            self.assertNotIn('--allow-insecure-repositories', call['arguments'])
            for key in ('apt::get::allowunauthenticated',
                        'acquire::allowinsecurerepositories',
                        'acquire::allowdowngradetoinsecurerepositories'):
                self.assertNotIn(options.get(key, 'false').lower(), ('true', '1', 'yes'))
        self.assertEqual(calls[0]['options']['apt::update::error-mode'], 'any')
        install = calls[1]['arguments']
        self.assertEqual(install[install.index('install'):],
                         ['install', '--no-install-recommends', '-y', '--', *self.PACKAGES])

    def test_empty_ca_argument_uses_default_trust(self):
        result, calls = self.run_helper(ca='')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual([call['operation'] for call in calls], ['update', 'install'])
        for call in calls:
            self.assertNotIn('acquire::https::cainfo', call['options'])
            self.assertEqual(call['options']['acquire::https::verify-peer'], 'true')
            self.assertEqual(call['options']['acquire::https::verify-host'], 'true')

    def test_only_official_ubuntu_uris_change_in_list_and_deb822_sources(self):
        primary = (
            '# Repository signing and distributions must survive the rewrite.\n'
            'deb [arch=amd64 signed-by=/usr/share/keyrings/ubuntu.gpg] '
            'http://azure.archive.ubuntu.com/ubuntu jammy main restricted\n'
            'deb-src https://gb.archive.ubuntu.com/ubuntu jammy-updates universe\n'
            'deb http://security.ubuntu.com/ubuntu jammy-security main\n'
            'deb http://ports.ubuntu.com/ubuntu-ports jammy main\n'
            'deb http://packages.example.invalid/ubuntu stable main\n'
            'deb http://archive.ubuntu.com.example.invalid/ubuntu stable main\n'
            'deb http://notarchive.ubuntu.com/ubuntu stable main\n'
        )
        extra = 'deb http://archive.ubuntu.com/ubuntu jammy-backports main universe\n'
        deb822 = (
            'Types: deb deb-src\n'
            'URIs: http://us.archive.ubuntu.com/ubuntu http://security.ubuntu.com/ubuntu\n'
            'Suites: noble noble-updates noble-security\n'
            'Components: main restricted universe multiverse\n'
            'Architectures: amd64\n'
            'Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg\n\n'
            'Types: deb\n'
            'URIs: http://ports.ubuntu.com/ubuntu-ports\n'
            'Suites: noble\nComponents: main\n'
            'Signed-By: /usr/share/keyrings/ubuntu-ports.gpg\n\n'
            'Types: deb\nURIs: http://packages.example.invalid/repo\n'
            'Suites: stable\nComponents: main\n'
            'Signed-By: /usr/share/keyrings/vendor.gpg\n'
        )
        (self.apt / 'sources.list').write_text(primary, encoding='utf-8')
        extra_file = self.parts / 'backports.list'
        extra_file.write_text(extra, encoding='utf-8')
        deb822_file = self.parts / 'ubuntu.sources'
        deb822_file.write_text(deb822, encoding='utf-8')
        ignored = self.parts / 'saved.list.disabled'
        ignored.write_text(extra, encoding='utf-8')

        result, _ = self.run_helper()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual((self.apt / 'sources.list').read_text(encoding='utf-8'),
                         primary.replace('http://azure.archive.ubuntu.com/', 'https://archive.ubuntu.com/')
                         .replace('https://gb.archive.ubuntu.com/', 'https://archive.ubuntu.com/')
                         .replace('http://security.ubuntu.com/', 'https://security.ubuntu.com/')
                         .replace('http://ports.ubuntu.com/', 'https://ports.ubuntu.com/'))
        self.assertEqual(extra_file.read_text(encoding='utf-8'),
                         'deb https://archive.ubuntu.com/ubuntu jammy-backports main universe\n')
        self.assertEqual(deb822_file.read_text(encoding='utf-8'),
                         deb822.replace('http://us.archive.ubuntu.com/', 'https://archive.ubuntu.com/')
                         .replace('http://security.ubuntu.com/', 'https://security.ubuntu.com/')
                         .replace('http://ports.ubuntu.com/', 'https://ports.ubuntu.com/'))
        self.assertEqual(ignored.read_text(encoding='utf-8'), extra)


if __name__ == '__main__':
    unittest.main()
