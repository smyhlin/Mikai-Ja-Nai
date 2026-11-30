"""Behavioral contract tests for the release publication boundary."""
import hashlib
import importlib.util
import json
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile
from unittest import mock


SCRIPT = Path(__file__).with_name('release.py')
SPEC = importlib.util.spec_from_file_location('mikai_release_contract_target', SCRIPT)
release = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(release)


class FakeNightlyGitHub:
    """Stateful gh boundary: tests never use credentials or a real release."""

    def __init__(self, initial='published', fail=None):
        self.current = None if initial == 'absent' else {
            'id': 7, 'tag_name': 'nightly', 'prerelease': True, 'draft': initial == 'draft'}
        self.tag = 'f' * 40 if initial == 'published' else None
        self.assets = {} if initial == 'absent' else {
            'old-installer.exe': {'id': 1, 'name': 'old-installer.exe', 'state': 'uploaded',
                                  'size': 3, 'digest': 'sha256:' + hashlib.sha256(b'old').hexdigest()}}
        self.payloads = {1: b'old'}
        self.next_id = 10
        self.fail = fail
        self.calls = []

    def __call__(self, *arguments, input=None, stdout=subprocess.PIPE):
        args = list(map(str, arguments))
        if args[:3] == ['release', 'upload', 'nightly']:
            path = Path(args[3])
            self.calls.append({'kind': 'upload', 'name': path.name})
            self.assets.pop(path.name, None)  # --clobber is deliberately not atomic.
            if self.fail == 'upload':
                raise subprocess.CalledProcessError(1, ['gh', *args], stderr='fixture upload failure')
            data = path.read_bytes()
            self.next_id += 1
            self.payloads[self.next_id] = data
            self.assets[path.name] = {
                'id': self.next_id, 'name': path.name, 'state': 'uploaded', 'size': len(data),
                'digest': None if self.fail == 'no-digest' else 'sha256:' + hashlib.sha256(data).hexdigest()}
            if self.fail == 'digest':
                self.assets[path.name]['digest'] = 'sha256:' + '0' * 64
            if self.fail == 'size':
                self.assets[path.name]['size'] += 1
            return subprocess.CompletedProcess(args, 0, stdout='', stderr='')
        if args[0] != 'api':
            raise AssertionError(f'Unexpected gh call: {args}')
        path = args[1].removeprefix('repos/fixture/repository/')
        method = args[args.index('--method') + 1] if '--method' in args else 'GET'
        data = json.loads(input) if input else None
        self.calls.append({'kind': 'api', 'path': path, 'method': method, 'data': data})
        result = None
        if path == 'releases/tags/nightly':
            if self.current is None or self.current['draft']:
                raise subprocess.CalledProcessError(1, ['gh', *args], stderr='gh: Not Found (HTTP 404)')
            result = self.current
        elif path == 'releases?per_page=100':
            result = [[self.current] if self.current else []]
        elif path == 'releases' and method == 'POST':
            self.current = {'id': 7, **data}
            result = self.current
        elif path == 'releases/7/assets?per_page=100':
            # Multiple pages exercise collection instead of an embedded/truncated list.
            values = list(self.assets.values())
            result = [values[:2], values[2:]]
        elif path.startswith('releases/assets/'):
            asset_id = int(path.rsplit('/', 1)[1])
            if method == 'DELETE':
                self.assets = {name: value for name, value in self.assets.items()
                               if value['id'] != asset_id}
            else:
                if 'Accept: application/octet-stream' not in args:
                    raise AssertionError('Asset fallback must download bytes')
                stdout.write(self.payloads[asset_id])
                return subprocess.CompletedProcess(args, 0, stdout='', stderr='')
        elif path == 'releases/7' and method == 'PATCH':
            self.current.update(data)
            result = self.current
        elif path == 'git/ref/tags/nightly':
            if self.tag is None:
                raise subprocess.CalledProcessError(1, ['gh', *args], stderr='gh: Not Found (HTTP 404)')
            result = {'ref': 'refs/tags/nightly', 'object': {'type': 'commit', 'sha': self.tag}}
        elif ((path == 'git/refs/tags/nightly' and method == 'PATCH')
              or (path == 'git/refs' and method == 'POST')):
            self.tag = data['sha']
            result = {'object': {'type': 'commit', 'sha': self.tag}}
        else:
            raise AssertionError(f'Unexpected API request: {method} {path}')
        return subprocess.CompletedProcess(args, 0,
                                           stdout=json.dumps(result) if result is not None else '', stderr='')


class ReleaseContractTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.fixture_number = 0
        self.old_root = release.ROOT
        release.ROOT = self.root
        self.git('init', '-b', 'main')
        self.git('config', 'user.name', 'Release contract fixture')
        self.git('config', 'user.email', 'release-contract@example.invalid')
        (self.root / 'CMakeLists.txt').write_text('project(mikai VERSION 0.1.0 LANGUAGES CXX)\n', encoding='utf-8')
        (self.root / 'packaging').mkdir()
        (self.root / 'packaging/third-party.json').write_text('{}\n', encoding='utf-8')
        self.git('add', '.')
        self.git('commit', '-m', 'fixture')
        self.commit = self.git('rev-parse', 'HEAD')
        self.git('tag', 'v0.1.0')
        self.git('update-ref', 'refs/remotes/origin/main', self.commit)

    def tearDown(self):
        release.ROOT = self.old_root
        self.temp.cleanup()

    def git(self, *args):
        return subprocess.check_output(['git', *args], cwd=self.root, text=True).strip()

    @staticmethod
    def checksum(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()

    def make_publication(self, ready=True):
        self.fixture_number += 1
        directory = self.root / f'publication-{self.fixture_number}'
        directory.mkdir()
        (directory / 'third-party.json').write_text(json.dumps({
            'schema': 'mikai.packaging.third-party/1',
            'profiles': {name: {'publicReleaseReady': ready, 'blockers': ['not cleared']}
                         for name in ('windows-x64', 'linux-x86_64')}}), encoding='utf-8')
        (directory / 'provenance.json').write_text(json.dumps({
            'commit': self.commit, 'optionalNativeIncluded': False}), encoding='utf-8')
        (directory / 'payload.zip').write_bytes(b'package bytes')
        (directory / 'SHA256SUMS').write_text(
            f'{self.checksum(directory / "payload.zip")}  payload.zip\n'
            f'{self.checksum(directory / "third-party.json")}  third-party.json\n'
            f'{self.checksum(directory / "provenance.json")}  provenance.json\n', encoding='utf-8')
        return directory

    def make_artifact_input(self, profile='windows-x64', report_commit=None, report_profile=None):
        self.fixture_number += 1
        base = self.root / f'artifacts-{self.fixture_number}'
        directory = base / f'mikai-{profile}'
        evidence = directory / 'evidence'
        packages = directory / 'packages'
        evidence.mkdir(parents=True)
        packages.mkdir()
        names = (['mikai-0.1.0-windows-x64-portable.zip', 'mikai-0.1.0-windows-x64-setup.exe']
                 if profile == 'windows-x64' else ['mikai-0.1.0-linux-x86_64.tar.gz'])
        artifact_records = []
        for name in names:
            path = packages / name
            path.write_bytes(name.encode())
            artifact_records.append({'file': name, 'sha256': self.checksum(path)})
        (evidence / 'verification.json').write_text(json.dumps({
            'schema': 'mikai.ci.verification/1', 'profile': report_profile or profile,
            'status': 'passed', 'commit': report_commit or self.commit,
            'optionalNativeIncluded': False, 'artifacts': artifact_records}), encoding='utf-8')
        return base, packages, evidence

    def test_rights_gate_requires_literal_true_for_each_profile(self):
        for readiness in (False, None, 1, 'true'):
            with self.subTest(readiness=readiness):
                directory = self.make_publication()
                manifest = json.loads((directory / 'third-party.json').read_text(encoding='utf-8'))
                manifest['profiles']['windows-x64']['publicReleaseReady'] = readiness
                (directory / 'third-party.json').write_text(json.dumps(manifest), encoding='utf-8')
                sums = (directory / 'SHA256SUMS').read_text(encoding='utf-8')
                lines = [line for line in sums.splitlines() if not line.endswith('  third-party.json')]
                lines.append(f'{self.checksum(directory / "third-party.json")}  third-party.json')
                (directory / 'SHA256SUMS').write_text('\n'.join(lines) + '\n', encoding='utf-8')
                with self.assertRaises(RuntimeError):
                    release.gate(directory)

    def test_gate_rejects_missing_or_tampered_digest_targets(self):
        directory = self.make_publication(ready=True)
        (directory / 'payload.zip').write_bytes(b'changed package')
        with self.assertRaises(RuntimeError):
            release.gate(directory)
        directory = self.make_publication(ready=True)
        (directory / 'payload.zip').unlink()
        with self.assertRaises(RuntimeError):
            release.gate(directory)

    def test_gate_rejects_missing_digest_record(self):
        directory = self.make_publication(ready=True)
        sums = (directory / 'SHA256SUMS').read_text(encoding='utf-8')
        (directory / 'SHA256SUMS').write_text('\n'.join(line for line in sums.splitlines()
                                                            if not line.endswith('  payload.zip')) + '\n', encoding='utf-8')
        with self.assertRaises(RuntimeError):
            release.gate(directory)

    def test_assembly_rejects_missing_or_modified_package_digest(self):
        for mode in ('missing', 'modified'):
            with self.subTest(mode=mode):
                artifacts, packages, evidence = self.make_artifact_input()
                target = packages / 'mikai-0.1.0-windows-x64-portable.zip'
                if mode == 'missing':
                    target.unlink()
                else:
                    target.write_bytes(b'tampered')
                with self.assertRaises(RuntimeError):
                    release.assemble(artifacts, self.root / 'out', 'v0.1.0')

        for mode in ('missing', 'tampered'):
            with self.subTest(evidence_digest=mode):
                artifacts, _, evidence = self.make_artifact_input()
                report_path = evidence / 'verification.json'
                report = json.loads(report_path.read_text(encoding='utf-8'))
                if mode == 'missing':
                    del report['artifacts'][0]['sha256']
                else:
                    report['artifacts'][0]['sha256'] = '0' * 64
                report_path.write_text(json.dumps(report), encoding='utf-8')
                with self.assertRaises((KeyError, RuntimeError)):
                    release.assemble(artifacts, self.root / 'out', 'v0.1.0')

    def test_assembly_rejects_profile_or_source_commit_mismatch(self):
        artifacts = self.root / 'valid-artifacts'
        for profile in ('windows-x64', 'linux-x86_64'):
            fixture, _, _ = self.make_artifact_input(profile=profile)
            source = fixture / f'mikai-{profile}'
            target = artifacts / source.name
            target.parent.mkdir(parents=True, exist_ok=True)
            source.rename(target)
        release.assemble(artifacts, self.root / 'valid-out', 'v0.1.0')

        for changed_profile, changed_commit in (('linux-x86_64', self.commit),
                                                ('windows-x64', '0' * 40)):
            with self.subTest(profile=changed_profile, commit=changed_commit):
                artifacts = self.root / f'mismatch-artifacts-{self.fixture_number}'
                artifacts.mkdir()
                for profile in ('windows-x64', 'linux-x86_64'):
                    fixture, _, _ = self.make_artifact_input(profile=profile)
                    source = fixture / f'mikai-{profile}'
                    target = artifacts / source.name
                    target.parent.mkdir(parents=True, exist_ok=True)
                    source.rename(target)
                report_path = artifacts / 'mikai-windows-x64/evidence/verification.json'
                report = json.loads(report_path.read_text(encoding='utf-8'))
                report['profile'] = changed_profile
                report['commit'] = changed_commit
                report_path.write_text(json.dumps(report), encoding='utf-8')
                with self.assertRaises(RuntimeError):
                    release.assemble(artifacts, self.root / f'out-{self.fixture_number}', 'v0.1.0')

    def make_nightly_bundle(self, ready=True):
        manifest = {'schema': 'mikai.packaging.third-party/1',
                    'profiles': {name: {'publicReleaseReady': ready, 'blockers': ['not cleared']}
                                 for name in ('windows-x64', 'linux-x86_64')}}
        (self.root / 'packaging/third-party.json').write_text(json.dumps(manifest), encoding='utf-8')
        self.git('add', 'packaging/third-party.json')
        self.git('commit', '--allow-empty', '-m', 'fixture redistribution evidence')
        self.commit = self.git('rev-parse', 'HEAD')
        self.git('update-ref', 'refs/remotes/origin/main', self.commit)
        self.fixture_number += 1
        artifacts = self.root / f'nightly-input-{self.fixture_number}'
        artifacts.mkdir()
        for profile in ('windows-x64', 'linux-x86_64'):
            fixture, packages, _ = self.make_artifact_input(profile)
            # Generic find previously promoted installer/tool executables too.
            (packages / 'unrelated-installer.exe').write_bytes(b'never publish this')
            (fixture / f'mikai-{profile}').rename(artifacts / f'mikai-{profile}')
        output = self.root / f'nightly-output-{self.fixture_number}'
        release.assemble(artifacts, output, 'nightly', self.commit)
        return output

    def nightly_environment(self):
        return mock.patch.dict(os.environ, {
            'GITHUB_EVENT_NAME': 'workflow_dispatch', 'GITHUB_REF': 'refs/heads/main',
            'DEFAULT_BRANCH': 'main', 'GITHUB_REPOSITORY': 'fixture/repository',
            'GITHUB_OUTPUT': str(self.root / 'nightly-fixture-output')}, clear=False)

    def test_nightly_assembly_reuses_verified_exact_bundle_without_unrelated_installers(self):
        directory = self.make_nightly_bundle()
        self.assertEqual({p.name for p in directory.iterdir()}, release.release_names('0.1.0'))
        manifest = release.nightly_manifest(directory, self.commit)
        self.assertEqual(set(manifest), release.release_names('0.1.0'))
        for profile in ('windows-x64', 'linux-x86_64'):
            with zipfile.ZipFile(directory / f'mikai-0.1.0-{profile}-verification.zip') as archive:
                self.assertEqual(archive.namelist(), ['verification.json'])
        with self.assertRaisesRegex(RuntimeError, 'exact validated source commit'):
            release.assemble(self.root, self.root / 'bad-nightly-output', 'nightly', '0' * 40)

    def test_nightly_default_branch_and_rights_gate_precede_all_github_calls(self):
        directory = self.make_nightly_bundle(ready=False)
        with self.nightly_environment(), mock.patch.object(release, 'gh') as github:
            with self.assertRaisesRegex(RuntimeError, 'PUBLICATION BLOCKED'):
                release.publish_nightly(directory, self.commit)
            github.assert_not_called()
        for event, ref in [('workflow_dispatch', 'refs/heads/feature'),
                           ('pull_request', 'refs/heads/main'), ('schedule', 'refs/tags/nightly')]:
            with self.nightly_environment(), mock.patch.dict(os.environ, {
                    'GITHUB_EVENT_NAME': event, 'GITHUB_REF': ref}), mock.patch.object(release, 'gh') as github:
                with self.assertRaisesRegex(RuntimeError, 'default branch'):
                    release.publish_nightly(directory, self.commit)
                github.assert_not_called()
        with self.nightly_environment(), mock.patch.object(release, 'gh') as github:
            with self.assertRaisesRegex(RuntimeError, 'exactly match'):
                release.publish_nightly(directory, '0' * 40)
            github.assert_not_called()

    def test_nightly_publication_verifies_complete_upload_before_cleanup_and_tag_move(self):
        directory = self.make_nightly_bundle()
        github = FakeNightlyGitHub()
        with self.nightly_environment(), mock.patch.object(release, 'gh', side_effect=github):
            release.publish_nightly(directory, self.commit)
        self.assertEqual(set(github.assets), release.release_names('0.1.0'))
        self.assertEqual(github.tag, self.commit)
        self.assertFalse(github.current['draft'])
        self.assertTrue(github.current['prerelease'])
        uploads = [i for i, call in enumerate(github.calls) if call['kind'] == 'upload']
        deletions = [i for i, call in enumerate(github.calls) if call.get('method') == 'DELETE']
        tag_moves = [i for i, call in enumerate(github.calls)
                     if call.get('path') == 'git/refs/tags/nightly' and call.get('method') == 'PATCH']
        self.assertEqual(len(uploads), len(release.release_names('0.1.0')))
        self.assertEqual(github.calls[uploads[-1]]['name'], 'SHA256SUMS')
        self.assertGreater(min(deletions), max(uploads))
        self.assertGreater(tag_moves[0], max(deletions))
        self.assertEqual(github.calls[tag_moves[0]]['data'], {'sha': self.commit, 'force': True})

    def test_nightly_upload_failure_or_bad_remote_content_retains_old_names_and_tag(self):
        directory = self.make_nightly_bundle()
        for mode in ('upload', 'digest', 'size'):
            with self.subTest(mode=mode):
                github = FakeNightlyGitHub(fail=mode)
                with self.nightly_environment(), mock.patch.object(release, 'gh', side_effect=github):
                    with self.assertRaises((RuntimeError, subprocess.CalledProcessError)):
                        release.publish_nightly(directory, self.commit)
                self.assertIn('old-installer.exe', github.assets)
                self.assertEqual(github.tag, 'f' * 40)
                self.assertFalse(any(call.get('method') in ('DELETE', 'PATCH') for call in github.calls))

    def test_nightly_first_publication_and_interrupted_draft_are_completed(self):
        directory = self.make_nightly_bundle()
        for initial in ('absent', 'draft'):
            with self.subTest(initial=initial):
                github = FakeNightlyGitHub(initial=initial)
                with self.nightly_environment(), mock.patch.object(release, 'gh', side_effect=github):
                    release.publish_nightly(directory, self.commit)
                created = [call for call in github.calls
                           if call.get('path') == 'releases' and call.get('method') == 'POST']
                self.assertEqual(len(created), 1 if initial == 'absent' else 0)
                if created:
                    self.assertTrue(created[0]['data']['draft'])
                self.assertFalse(github.current['draft'])
                self.assertEqual(github.tag, self.commit)
                self.assertTrue(any(call.get('path') == 'git/refs' and call.get('method') == 'POST'
                                    for call in github.calls))

    def test_nightly_assets_without_server_digests_are_downloaded_and_hashed(self):
        directory = self.make_nightly_bundle()
        github = FakeNightlyGitHub(fail='no-digest')
        with self.nightly_environment(), mock.patch.object(release, 'gh', side_effect=github):
            release.publish_nightly(directory, self.commit)
        downloaded = [call for call in github.calls if call.get('method') == 'GET'
                      and call.get('path', '').startswith('releases/assets/')]
        self.assertEqual(len(downloaded), 2 * len(release.release_names('0.1.0')))
        self.assertEqual(github.tag, self.commit)

    def test_nightly_rejects_extra_even_checksummed_files_and_duplicate_sums(self):
        directory = self.make_nightly_bundle()
        extra = directory / 'unrelated-installer.exe'
        extra.write_bytes(b'unrelated')
        with (directory / 'SHA256SUMS').open('a', encoding='utf-8') as stream:
            stream.write(f'{self.checksum(extra)}  {extra.name}\n')
        with self.nightly_environment(), mock.patch.object(release, 'gh') as github:
            with self.assertRaisesRegex(RuntimeError, 'exactly match'):
                release.publish_nightly(directory, self.commit)
            github.assert_not_called()
        sums = directory / 'SHA256SUMS'
        first_line = sums.read_text(encoding='utf-8').splitlines()[0]
        with sums.open('a', encoding='utf-8') as stream:
            stream.write(first_line + '\n')
        with self.assertRaisesRegex(RuntimeError, 'Duplicate'):
            release.gate(directory)

    def test_github_missing_lookup_never_treats_authorization_failure_as_absent(self):
        forbidden = subprocess.CalledProcessError(1, ['gh'], stderr='gh: Forbidden (HTTP 403)')
        with mock.patch.object(release, 'gh', side_effect=forbidden):
            with self.assertRaises(subprocess.CalledProcessError):
                release.gh_json('repos/fixture/repository/releases/tags/nightly', missing_ok=True)

    def test_tag_validation_rejects_bad_unreachable_and_wrong_event_tags(self):
        base_environment = {'DEFAULT_BRANCH': 'main', 'GITHUB_EVENT_NAME': 'push',
                            'GITHUB_REF': 'refs/tags/v0.1.0'}
        with mock.patch.dict(os.environ, base_environment, clear=False):
            release.validate('v0.1.0')
        for tag in ('v0.1.0; touch injected', 'v0.1', 'v0.1.0\n'):
            environment = {**base_environment, 'GITHUB_REF': f'refs/tags/{tag}'}
            with self.subTest(tag=tag), mock.patch.dict(os.environ, environment, clear=False):
                with self.assertRaises(RuntimeError):
                    release.validate(tag)
        with mock.patch.dict(os.environ, {**base_environment, 'GITHUB_REF': 'refs/tags/v0.1.1'}, clear=False):
            orphan = self.git('commit-tree', self.git('rev-parse', 'HEAD^{tree}'), '-m', 'unreachable')
            self.git('tag', 'v0.1.1', orphan)
            with self.assertRaisesRegex(RuntimeError, 'not reachable from default branch main'):
                release.validate('v0.1.1')
        with mock.patch.dict(os.environ, {**base_environment, 'GITHUB_REF': 'refs/tags/v0.1.1'}, clear=False):
            with self.assertRaises(RuntimeError):
                release.validate('v0.1.1')

        manual_environment = {'DEFAULT_BRANCH': 'main', 'GITHUB_EVENT_NAME': 'workflow_dispatch',
                              'GITHUB_REF': 'refs/heads/main'}
        with mock.patch.dict(os.environ, manual_environment, clear=False):
            release.validate('v0.1.0')



class InstallerOwnershipContractTests(unittest.TestCase):
    """Static guard for the destructive boundary; native registry tests cover registration."""

    def test_uninstall_recursive_cleanup_is_limited_to_application_settings(self):
        script = (SCRIPT.parents[2] / 'packaging/windows/mikai.iss').read_text(encoding='utf-8')
        self.assertNotRegex(script, r'Flags:[^\n]*\buninsdeletekey\b')
        targets = re.findall(r"RegDeleteKeyIncludingSubkeys\(HKCU,\s*'([^']+)'\)", script)
        self.assertEqual(targets, [r'Software\Mikai\Mikai Wrapper'])

    def test_installed_protocol_registration_requires_ownership_and_literal_uri(self):
        script = (SCRIPT.parents[2] / 'packaging/windows/mikai.iss').read_text(encoding='utf-8')
        section = script.split('[Registry]', 1)[1].split('[Code]', 1)[0]
        entries = [line for line in section.splitlines() if line.startswith('Root:')]
        self.assertEqual(len(entries), 10)
        for entry in entries:
            self.assertIn('Check: CanRegisterPlaybackLinks', entry)
            self.assertNotIn('uninsdelete', entry)
        commands = [line for line in entries if r'\shell\open\command' in line]
        self.assertEqual(len(commands), 2)
        for command in commands:
            self.assertIn('""{app}\\mikai.exe"" -- ""%1""', command)
        self.assertIn("RemovePlaybackLinkRegistration(PlaybackProgIdKey, LinkCommand, Icon)", script)
        self.assertIn("RemovePlaybackLinkRegistration(PlaybackProtocolKey, LinkCommand, Icon)", script)

if __name__ == '__main__':
    unittest.main()
