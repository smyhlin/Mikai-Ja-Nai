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
            'GITHUB_OUTPUT': str(self.root / 'nightly-fixture-output'),
            'GITHUB_RUN_ID': '9742', 'GITHUB_RUN_ATTEMPT': '2'}, clear=False)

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

    def test_nightly_verifies_local_bundle_with_only_git_subprocesses(self):
        directory = self.make_nightly_bundle()
        original = subprocess.run
        before = {p.name: self.checksum(p) for p in directory.iterdir()}

        def only_git(arguments, *args, **kwargs):
            self.assertEqual(arguments[0], 'git')
            return original(arguments, *args, **kwargs)

        with self.nightly_environment(), mock.patch.object(release.subprocess, 'run', side_effect=only_git):
            release.verify_nightly(directory, self.commit)
        self.assertEqual({p.name: self.checksum(p) for p in directory.iterdir()}, before)

    def test_nightly_still_requires_rights_and_the_exact_source(self):
        directory = self.make_nightly_bundle(ready=False)
        with self.nightly_environment():
            with self.assertRaisesRegex(RuntimeError, 'PUBLICATION BLOCKED'):
                release.verify_nightly(directory, self.commit)
            with self.assertRaisesRegex(RuntimeError, 'exactly match'):
                release.verify_nightly(directory, '0' * 40)
        for event, ref in [('workflow_dispatch', 'refs/heads/feature'),
                           ('pull_request', 'refs/heads/main'), ('schedule', 'refs/tags/nightly')]:
            with self.nightly_environment(), mock.patch.dict(os.environ, {
                    'GITHUB_EVENT_NAME': event, 'GITHUB_REF': ref}):
                with self.assertRaisesRegex(RuntimeError, 'default branch'):
                    release.verify_nightly(directory, self.commit)

    def test_nightly_workflow_reserves_writes_for_verified_promotion(self):
        workflow = (SCRIPT.parents[2] / '.github/workflows/nightly-build.yml').read_text(encoding='utf-8')
        prepare, publish = workflow.split('\n  publish:\n')
        self.assertIn('release.py assemble --tag nightly', prepare)
        self.assertIn('release.py verify-nightly', prepare)
        self.assertIn('name: mikai-nightly-source-provenance', prepare)
        self.assertNotIn('contents: write', prepare)
        self.assertIn('needs: [check, prepare]', publish)
        self.assertIn('environment: release', publish)
        self.assertIn('contents: write', publish)
        self.assertIn('release.py publish-nightly', publish)

    def test_nightly_promotion_isolated_from_previous_release_and_ref(self):
        directory = self.make_nightly_bundle()
        tag = f'nightly-{self.commit}-9742-2'
        ref_path = f'refs/tags/{tag}'
        listing_path = 'repos/{owner}/{repo}/releases?per_page=100'
        previous = {'tag_name': 'nightly', 'draft': False, 'prerelease': True, 'id': 41}
        draft = {'tag_name': tag, 'draft': True, 'prerelease': True, 'id': 42}
        expected = sorted(p.name for p in directory.iterdir() if p.name != 'SHA256SUMS')
        expected.append('SHA256SUMS')
        remote = [{'name': name, 'size': (directory / name).stat().st_size,
                   'state': 'uploaded', 'id': index + 1,
                   'digest': 'sha256:' + self.checksum(directory / name)}
                  for index, name in enumerate(expected)]

        for corrupted in (True, False):
            with self.subTest(corrupted=corrupted):
                remote[0]['digest'] = ('sha256:' + '0' * 64 if corrupted
                                       else 'sha256:' + self.checksum(directory / expected[0]))
                listings = [previous.copy()]
                refs = {'refs/tags/nightly': 'a' * 40}
                events = []
                real_git = release.git

                def fake_git(*args):
                    if args == ('ls-remote', '--heads', 'origin', 'refs/heads/main'):
                        return f'{self.commit}\trefs/heads/main'
                    if args[:3] != ('ls-remote', '--refs', 'origin'):
                        return real_git(*args)
                    self.assertEqual(args[3], ref_path)
                    return f'{refs[ref_path]}\t{ref_path}' if ref_path in refs else ''

                def pages(path):
                    if path == listing_path:
                        return listings
                    self.assertEqual(path, 'repos/{owner}/{repo}/releases/42/assets?per_page=100')
                    events.append('assets-read')
                    return remote

                def fake_gh(*args, **kwargs):
                    if args[:4] == ('api', '--method', 'POST', 'repos/{owner}/{repo}/git/refs'):
                        self.assertEqual(args[4:], ('-f', f'ref={ref_path}', '-f', f'sha={self.commit}'))
                        self.assertNotIn(ref_path, refs)
                        refs[ref_path] = self.commit
                        events.append('tag-created')
                    elif args[:3] == ('release', 'create', tag):
                        self.assertIn('--draft', args)
                        self.assertIn('--prerelease', args)
                        self.assertIn('--verify-tag', args)
                        listings.append(draft.copy())
                        events.append('draft-created')
                    elif args[:3] == ('release', 'upload', tag):
                        self.assertEqual([Path(p).name for p in args[3:]], expected)
                        events.append('uploaded')
                    elif args[:4] == ('api', '--method', 'PATCH', 'repos/{owner}/{repo}/releases/42'):
                        self.assertIn('draft=false', args)
                        self.assertIn('make_latest=false', args)
                        listings[1]['draft'] = False
                        events.append('promoted')
                        return subprocess.CompletedProcess(args, 0, stdout=json.dumps(listings[1]))
                    else:
                        self.fail(f'unexpected remote operation: {args}')

                with self.nightly_environment(), mock.patch.object(release, 'git', side_effect=fake_git), \
                     mock.patch.object(release, 'github_pages', side_effect=pages), \
                     mock.patch.object(release, 'gh', side_effect=fake_gh):
                    if corrupted:
                        with self.assertRaisesRegex(RuntimeError, 'digest mismatch'):
                            release.publish_nightly(directory, self.commit)
                    else:
                        release.publish_nightly(directory, self.commit)
                        # A retry of a completed attempt is inspection only.
                        release.publish_nightly(directory, self.commit)
                self.assertEqual(listings[0], previous)
                self.assertEqual(refs['refs/tags/nightly'], 'a' * 40)
                self.assertEqual(events, ['tag-created', 'draft-created', 'uploaded', 'assets-read'] +
                                 ([] if corrupted else ['promoted', 'assets-read']))

    def test_public_nightly_checks_rights_before_any_remote_operation(self):
        directory = self.make_nightly_bundle(ready=False)
        with self.nightly_environment(), mock.patch.object(release, 'gh') as gh:
            with self.assertRaisesRegex(RuntimeError, 'PUBLICATION BLOCKED'):
                release.publish_nightly(directory, self.commit)
            gh.assert_not_called()

    def test_nightly_rejects_extra_even_checksummed_files_and_duplicate_sums(self):
        directory = self.make_nightly_bundle()
        extra = directory / 'unrelated-installer.exe'
        extra.write_bytes(b'unrelated')
        with (directory / 'SHA256SUMS').open('a', encoding='utf-8') as stream:
            stream.write(f'{self.checksum(extra)}  {extra.name}\n')
        with self.nightly_environment():
            with self.assertRaisesRegex(RuntimeError, 'exactly match'):
                release.verify_nightly(directory, self.commit)
        sums = directory / 'SHA256SUMS'
        first_line = sums.read_text(encoding='utf-8').splitlines()[0]
        with sums.open('a', encoding='utf-8') as stream:
            stream.write(first_line + '\n')
        with self.assertRaisesRegex(RuntimeError, 'Duplicate'):
            release.gate(directory)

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

    def test_appimage_assembly_requires_verified_smoke_and_checksum(self):
        manifest = {'schema': 'mikai.packaging.third-party/1',
                    'profiles': {name: {'publicReleaseReady': True, 'blockers': []}
                                 for name in ('windows-x64', 'linux-x86_64')}}
        (self.root / 'packaging/third-party.json').write_text(json.dumps(manifest), encoding='utf-8')
        self.git('add', 'packaging/third-party.json')
        self.git('commit', '--allow-empty', '-m', 'ready manifest for appimage')
        self.commit = self.git('rev-parse', 'HEAD')
        self.git('tag', '-f', 'v0.1.0', self.commit)
        self.git('update-ref', 'refs/remotes/origin/main', self.commit)
        artifacts = self.root / 'appimage-artifacts'
        artifacts.mkdir()
        for profile in ('windows-x64', 'linux-x86_64'):
            fixture, _, _ = self.make_artifact_input(profile=profile)
            (fixture / f'mikai-{profile}').rename(artifacts / f'mikai-{profile}')
        appimage_name = 'mikai-0.1.0-x86_64.AppImage'
        linux_dir = artifacts / 'mikai-linux-x86_64'
        appimage = linux_dir / 'packages' / appimage_name
        appimage.write_bytes(b'appimage-payload')
        appimage_sha = self.checksum(appimage)
        report_path = linux_dir / 'evidence' / 'verification.json'
        report = json.loads(report_path.read_text(encoding='utf-8'))
        report['artifacts'].append({'file': appimage_name, 'sha256': appimage_sha, 'bytes': appimage.stat().st_size})
        report_path.write_text(json.dumps(report), encoding='utf-8')
        # Missing appimageSmoke must be rejected.
        with self.assertRaisesRegex(RuntimeError, 'AppImage entry-point smoke'):
            release.assemble(artifacts, self.root / 'out-no-smoke', 'v0.1.0')
        # Valid appimageSmoke must assemble cleanly and pass gate().
        report['appimageSmoke'] = {'status': 'passed', 'file': appimage_name, 'sha256': appimage_sha,
                                   'versionOutput': f'mikai 0.1.0 ({self.commit[:7]})'}
        report_path.write_text(json.dumps(report), encoding='utf-8')
        out = self.root / 'out-with-appimage'
        release.assemble(artifacts, out, 'v0.1.0')
        self.assertEqual({p.name for p in out.iterdir()}, release.release_names('0.1.0', include_appimage=True))
        checksums = release.gate(out)
        self.assertEqual(checksums[appimage_name], appimage_sha)
        provenance = json.loads((out / 'provenance.json').read_text(encoding='utf-8'))
        self.assertIn(appimage_name, {a['file'] for a in provenance['artifacts']})
        self.assertIn('verified standalone AppImage', (out / 'RELEASE-NOTES.txt').read_text(encoding='utf-8'))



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
