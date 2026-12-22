"""Validate trusted release refs, assemble source/provenance, and fail closed on rights."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def version():
    text = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
    match = re.search(r'project\(mikai\s+VERSION\s+(\d+\.\d+\.\d+(?:\.\d+)?)', text, re.IGNORECASE)
    if not match:
        raise RuntimeError('CMake project(mikai VERSION x.y.z ...) must declare the release version')
    return match.group(1)


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def validate(tag):
    if not re.fullmatch(r'v\d+\.\d+\.\d+(?:\.\d+)?', tag):
        raise RuntimeError('Release tag must be an existing exact vMAJOR.MINOR.PATCH[.TWEAK] tag')
    default = os.environ['DEFAULT_BRANCH']
    event = os.environ['GITHUB_EVENT_NAME']
    if event == 'workflow_dispatch' and os.environ['GITHUB_REF'] != f'refs/heads/{default}':
        raise RuntimeError('Manual release workflow must run from the repository default branch')
    if event == 'push' and os.environ['GITHUB_REF'] != f'refs/tags/{tag}':
        raise RuntimeError('Tag event and requested release tag differ')
    if event not in ('push', 'workflow_dispatch'):
        raise RuntimeError('Only trusted tag pushes and explicit default-branch dispatches may prepare releases')
    commit = git('rev-parse', '--verify', f'refs/tags/{tag}^{{commit}}')
    ancestry = subprocess.run(
        ['git', 'merge-base', '--is-ancestor', commit, f'refs/remotes/origin/{default}'],
        cwd=ROOT, check=False, capture_output=True, text=True)
    if ancestry.returncode:
        raise RuntimeError(
            f'Release tag {tag} commit {commit} is not reachable from default branch {default}')
    cmake = git('show', f'{commit}:CMakeLists.txt')
    match = re.search(r'project\(mikai\s+VERSION\s+(\d+\.\d+\.\d+(?:\.\d+)?)', cmake, re.IGNORECASE)
    if not match or tag != 'v' + match.group(1):
        raise RuntimeError('Tag does not match the tagged CMake project version')
    if os.getenv('GITHUB_OUTPUT'):
        with open(os.environ['GITHUB_OUTPUT'], 'a', encoding='utf-8') as stream:
            stream.write(f'tag={tag}\ncommit={commit}\n')
    print(f'Validated existing tag {tag} at {commit}, reachable from default branch {default}')


def validate_nightly(commit=None):
    """A rolling build may only originate from the repository's default branch."""
    default = os.environ['DEFAULT_BRANCH']
    if (os.environ['GITHUB_EVENT_NAME'] not in ('schedule', 'workflow_dispatch')
            or os.environ['GITHUB_REF'] != f'refs/heads/{default}'):
        raise RuntimeError('Nightly workflows must run from the repository default branch')
    checked_out = git('rev-parse', 'HEAD')
    if commit is not None and (not re.fullmatch(r'[0-9a-f]{40}', commit) or commit != checked_out):
        raise RuntimeError('Nightly commit must exactly match the checked-out source')
    ancestry = subprocess.run(
        ['git', 'merge-base', '--is-ancestor', checked_out, f'refs/remotes/origin/{default}'],
        cwd=ROOT, check=False, capture_output=True, text=True)
    if ancestry.returncode:
        raise RuntimeError('Nightly source is not reachable from the repository default branch')
    if os.getenv('GITHUB_OUTPUT'):
        with open(os.environ['GITHUB_OUTPUT'], 'a', encoding='utf-8') as stream:
            stream.write(f'commit={checked_out}\n')
    return checked_out


def package_names(release_version, profile):
    return ([f'mikai-{release_version}-windows-x64-portable.zip',
             f'mikai-{release_version}-windows-x64-setup.exe']
            if profile == 'windows-x64'
            else [f'mikai-{release_version}-linux-x86_64.tar.gz'])


def optional_package_names(release_version, profile):
    return [f'mikai-{release_version}-x86_64.AppImage'] if profile == 'linux-x86_64' else []


def release_names(release_version, include_appimage=False):
    names = {name for profile in ('windows-x64', 'linux-x86_64')
             for name in package_names(release_version, profile)} | {
        f'mikai-{release_version}-{profile}-verification.zip'
        for profile in ('windows-x64', 'linux-x86_64')} | {
        f'mikai-{release_version}-source.tar.gz', 'third-party.json',
        'provenance.json', 'RELEASE-NOTES.txt', 'SHA256SUMS'}
    if include_appimage:
        names.update(optional_package_names(release_version, 'linux-x86_64'))
    return names


def assemble(artifacts, output, tag, expected_commit=None):
    if output.exists() and any(output.iterdir()):
        raise RuntimeError(f'Refusing populated release output {output}')
    output.mkdir(parents=True, exist_ok=True)
    commit = git('rev-parse', 'HEAD')
    if tag == 'nightly':
        if expected_commit != commit or not re.fullmatch(r'[0-9a-f]{40}', expected_commit or ''):
            raise RuntimeError('Nightly assembly requires the exact validated source commit')
    elif git('rev-parse', f'refs/tags/{tag}^{{commit}}') != commit or tag != 'v' + version():
        raise RuntimeError('Checked-out source/tag/version identity does not agree')
    records = []
    for profile in ('windows-x64', 'linux-x86_64'):
        directory = artifacts / f'mikai-{profile}'
        evidence = directory / 'evidence'
        report = json.loads((evidence / 'verification.json').read_text(encoding='utf-8'))
        if report.get('schema') != 'mikai.ci.verification/1' or report.get('profile') != profile:
            raise RuntimeError(f'{profile}: invalid verification report')
        if report.get('status') != 'passed' or report.get('commit') != commit or report.get('optionalNativeIncluded') is not False:
            raise RuntimeError(f'{profile}: build/test/package evidence does not establish this release commit')
        expected = package_names(version(), profile)
        indexed = {item['file']: item for item in report['artifacts']}
        if len(indexed) != len(report['artifacts']):
            raise RuntimeError(f'{profile}: duplicate artifact records in verification report')
        for name in expected:
            path = directory / 'packages' / name
            if (name not in indexed or path.is_symlink() or not path.is_file()
                    or digest(path) != indexed[name]['sha256']):
                raise RuntimeError(f'{profile}: missing or modified verified artifact {name}')
            shutil.copy2(path, output / name)
            records.append({'file': name, 'sha256': digest(path), 'bytes': path.stat().st_size,
                            'profile': profile})
        for name in optional_package_names(version(), profile):
            path = directory / 'packages' / name
            if not path.exists() and name not in indexed:
                continue
            if (name not in indexed or path.is_symlink() or not path.is_file()
                    or digest(path) != indexed[name]['sha256']):
                raise RuntimeError(f'{profile}: missing or modified verified artifact {name}')
            smoke = report.get('appimageSmoke', {})
            if (not isinstance(smoke, dict) or smoke.get('status') != 'passed'
                    or smoke.get('file') != name or smoke.get('sha256') != digest(path)):
                raise RuntimeError(f'{profile}: AppImage entry-point smoke verification missing or mismatched for {name}')
            shutil.copy2(path, output / name)
            records.append({'file': name, 'sha256': digest(path), 'bytes': path.stat().st_size,
                            'profile': profile})
        with zipfile.ZipFile(output / f'mikai-{version()}-{profile}-verification.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(evidence.rglob('*')):
                if path.is_file():
                    archive.write(path, path.relative_to(evidence))
            extra_evidence = ['SHA256SUMS']
            if profile == 'windows-x64':
                extra_evidence.append(f'mikai-{version()}-windows-x64-release.json')
            for name in extra_evidence:
                path = directory / 'packages' / name
                if not path.exists():
                    continue
                if (path.is_symlink() or not path.is_file() or name not in indexed
                        or digest(path) != indexed[name]['sha256']):
                    raise RuntimeError(f'{profile}: modified package evidence {name}')
                archive.write(path, Path('package-evidence') / name)
    archive = output / f'mikai-{version()}-source.tar.gz'
    subprocess.run(['git', 'archive', '--format=tar.gz', f'--prefix=mikai-{version()}/',
                    '-o', str(archive), commit], cwd=ROOT, check=True)
    shutil.copy2(ROOT / 'packaging/third-party.json', output / 'third-party.json')
    provenance = {'schema': 'mikai.release.provenance/1', 'version': version(), 'tag': tag,
                  'commit': commit, 'tree': git('rev-parse', 'HEAD^{tree}'),
                  'channel': 'nightly' if tag == 'nightly' else 'stable',
                  'repository': os.getenv('GITHUB_REPOSITORY'), 'runId': os.getenv('GITHUB_RUN_ID'),
                  'runAttempt': os.getenv('GITHUB_RUN_ATTEMPT'), 'artifacts': records,
                  'optionalNativeIncluded': False,
                  'claim': 'Workflow-recorded build inputs and verification logs; not a signed SLSA attestation.'}
    (output / 'provenance.json').write_text(json.dumps(provenance, indent=2) + '\n', encoding='utf-8')
    has_appimage = any(r['file'].endswith('.AppImage') for r in records)
    linux_note = ('Linux: x86_64 archive and verified standalone AppImage.\n'
                  if has_appimage else
                  'Linux: dependency-based x86_64 archive; not a standalone AppImage.\n')
    (output / 'RELEASE-NOTES.txt').write_text(
        (f'Nightly prerelease from commit {commit}. Experimental, unreleased changes.\n\n'
         if tag == 'nightly' else '') +
        f'Mikai {version()}\n\nWindows: unsigned portable ZIP and per-user setup.\n'
        + linux_note +
        'Optional native inference components and acquired models are excluded.\n'
        'See bundled licenses, third-party.json, source archive and verification logs.\n'
        'Preparation is not publication or legal clearance.\n', encoding='utf-8')
    sums = ''.join(f'{digest(path)}  {path.name}\n' for path in sorted(output.iterdir()) if path.is_file())
    (output / 'SHA256SUMS').write_text(sums, encoding='utf-8')


def gate(directory):
    manifest = json.loads((directory / 'third-party.json').read_text(encoding='utf-8'))
    if manifest.get('schema') != 'mikai.packaging.third-party/1':
        raise RuntimeError('Unsupported packaging rights manifest')
    errors = []
    for profile in ('windows-x64', 'linux-x86_64'):
        decision = manifest.get('profiles', {}).get(profile, {})
        if decision.get('publicReleaseReady') is not True:
            errors.append(f'{profile}: ' + '; '.join(decision.get('blockers', ['No explicit redistribution clearance'])))
    provenance = json.loads((directory / 'provenance.json').read_text(encoding='utf-8'))
    if provenance.get('commit') != git('rev-parse', 'HEAD') or provenance.get('optionalNativeIncluded') is not False:
        errors.append('Release provenance commit/native exclusion mismatch')
    listed = {}
    for line in (directory / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
        match = re.fullmatch(r'([0-9a-f]{64})  ([^/\\]+)', line)
        if not match:
            raise RuntimeError('Malformed release SHA256SUMS record')
        path = directory / match.group(2)
        if path.is_symlink() or not path.is_file() or digest(path) != match.group(1):
            raise RuntimeError(f'Release checksum mismatch: {path.name}')
        if path.name in listed or path.name in ('.', '..', 'SHA256SUMS'):
            raise RuntimeError('Duplicate or invalid release SHA256SUMS record')
        listed[path.name] = match.group(1)
    if (any(path.is_symlink() or not path.is_file() for path in directory.iterdir())
            or set(listed) != {path.name for path in directory.iterdir() if path.name != 'SHA256SUMS'}):
        errors.append('Release files do not exactly match SHA256SUMS')
    if errors:
        raise RuntimeError('PUBLICATION BLOCKED:\n' + '\n'.join(errors))
    print('Base profiles explicitly cleared; optional-native manifest blocks remain separate and excluded.')
    return listed


def nightly_manifest(directory, commit):
    checksums = gate(directory)
    provenance = json.loads((directory / 'provenance.json').read_text(encoding='utf-8'))
    release_version = version()
    if (provenance.get('schema') != 'mikai.release.provenance/1'
            or provenance.get('channel') != 'nightly' or provenance.get('tag') != 'nightly'
            or provenance.get('version') != release_version or provenance.get('commit') != commit
            or provenance.get('tree') != git('rev-parse', 'HEAD^{tree}')
            or digest(directory / 'third-party.json') != digest(ROOT / 'packaging/third-party.json')):
        raise RuntimeError('Nightly provenance does not identify this source and rights manifest')
    checksums['SHA256SUMS'] = digest(directory / 'SHA256SUMS')
    if set(checksums) != release_names(release_version):
        raise RuntimeError('Nightly assets do not exactly match the verified release bundle')
    expected_packages = {name: profile for profile in ('windows-x64', 'linux-x86_64')
                         for name in package_names(release_version, profile)}
    records = provenance.get('artifacts', [])
    if (not isinstance(records, list) or len(records) != len(expected_packages)
            or {item.get('file') for item in records} != set(expected_packages)):
        raise RuntimeError('Nightly provenance package inventory is incomplete or duplicated')
    for item in records:
        name = item['file']
        if (item.get('profile') != expected_packages[name] or item.get('sha256') != checksums[name]
                or item.get('bytes') != (directory / name).stat().st_size):
            raise RuntimeError(f'Nightly package provenance mismatch: {name}')
    return checksums


def verify_nightly(directory, commit):
    validate_nightly(commit)
    nightly_manifest(directory, commit)
    print(f'Verified nightly package set at {commit}.')



def gh(*args, **kwargs):
    return subprocess.run(['gh', *args], cwd=ROOT, check=True, **kwargs)


def github_pages(path):
    pages = json.loads(gh('api', '--paginate', '--slurp', path, capture_output=True,
                          text=True).stdout)
    return [row for page in pages for row in page]


def nightly_release_tag(commit):
    run_id = os.environ['GITHUB_RUN_ID']
    attempt = os.environ['GITHUB_RUN_ATTEMPT']
    if not re.fullmatch(r'[1-9][0-9]{0,19}', run_id) or not re.fullmatch(r'[1-9][0-9]{0,9}', attempt):
        raise RuntimeError('Invalid nightly workflow run identity')
    return f'nightly-{commit}-{run_id}-{attempt}'


def require_current_nightly_source(commit):
    branch = f'refs/heads/{os.environ["DEFAULT_BRANCH"]}'
    if git('ls-remote', '--heads', 'origin', branch) != f'{commit}\t{branch}':
        raise RuntimeError('Nightly source was superseded before promotion')


def require_nightly_tag(tag, commit):
    ref = f'refs/tags/{tag}'
    record = f'{commit}\t{ref}'
    existing = git('ls-remote', '--refs', 'origin', ref)
    if not existing:
        gh('api', '--method', 'POST', 'repos/{owner}/{repo}/git/refs',
           '-f', f'ref={ref}', '-f', f'sha={commit}', stdout=subprocess.DEVNULL)
        existing = git('ls-remote', '--refs', 'origin', ref)
    if existing != record:
        raise RuntimeError('Nightly version tag does not identify the verified source commit')


def verify_remote_nightly_assets(release_id, directory, checksums):
    remote = github_pages(f'repos/{{owner}}/{{repo}}/releases/{release_id}/assets?per_page=100')
    by_name = {asset['name']: asset for asset in remote}
    if len(by_name) != len(remote) or set(by_name) != set(checksums):
        raise RuntimeError('Nightly remote asset set does not match the verified bundle')
    for name, sha in checksums.items():
        asset = by_name[name]
        if (asset.get('state') != 'uploaded' or asset.get('size') != (directory / name).stat().st_size
                or type(asset.get('id')) is not int or asset['id'] <= 0):
            raise RuntimeError(f'Nightly asset upload incomplete: {name}')
        server_digest = asset.get('digest')
        if not server_digest:
            with tempfile.TemporaryFile() as stream:
                gh('api', f'repos/{{owner}}/{{repo}}/releases/assets/{asset["id"]}',
                   '-H', 'Accept: application/octet-stream', stdout=stream)
                stream.seek(0)
                server_digest = 'sha256:' + hashlib.file_digest(stream, 'sha256').hexdigest()
        if server_digest != 'sha256:' + sha:
            raise RuntimeError(f'Nightly asset digest mismatch: {name}')


def publish_nightly(directory, commit):
    validate_nightly(commit)
    checksums = nightly_manifest(directory, commit)
    require_current_nightly_source(commit)
    tag = nightly_release_tag(commit)
    listings = github_pages('repos/{owner}/{repo}/releases?per_page=100')
    existing = [row for row in listings if row.get('tag_name') == tag]
    if existing:
        # An attempt owns a new tag. Restarting an incomplete attempt with a
        # different bundle would mix assets, so an Actions rerun gets a new tag.
        if len(existing) != 1 or existing[0].get('draft') is not False:
            raise RuntimeError('A nightly draft already exists for this attempt; rerun the workflow')
        require_nightly_tag(tag, commit)
        verify_remote_nightly_assets(existing[0]['id'], directory, checksums)
        return

    require_nightly_tag(tag, commit)
    title = f'Nightly {datetime.now(timezone.utc):%Y%m%d}-{commit[:7]}'
    gh('release', 'create', tag, '--verify-tag', '--draft', '--prerelease',
       '--title', title, '--notes-file', str(directory / 'RELEASE-NOTES.txt'))
    drafts = [row for row in github_pages('repos/{owner}/{repo}/releases?per_page=100')
              if row.get('tag_name') == tag and row.get('draft') is True
              and row.get('prerelease') is True]
    if len(drafts) != 1 or type(drafts[0].get('id')) is not int or drafts[0]['id'] <= 0:
        raise RuntimeError('Could not identify the new nightly draft')
    release_id = drafts[0]['id']
    names = sorted(set(checksums) - {'SHA256SUMS'}) + ['SHA256SUMS']
    gh('release', 'upload', tag, *(str(directory / name) for name in names))
    verify_remote_nightly_assets(release_id, directory, checksums)
    require_nightly_tag(tag, commit)
    require_current_nightly_source(commit)
    response = gh('api', '--method', 'PATCH', f'repos/{{owner}}/{{repo}}/releases/{release_id}',
                  '-F', 'draft=false', '-F', 'prerelease=true', '-f', 'make_latest=false',
                  capture_output=True, text=True)
    published = json.loads(response.stdout)
    if (published.get('tag_name') != tag or published.get('draft') is not False
            or published.get('prerelease') is not True):
        raise RuntimeError('Published nightly identity does not match the verified draft')
    print(f'Published verified nightly {tag}')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    check = sub.add_parser('validate')
    check.add_argument('--tag', required=True)
    prepare = sub.add_parser('assemble')
    prepare.add_argument('--tag', required=True)
    prepare.add_argument('--commit', help='Exact validated source commit for a nightly assembly')
    prepare.add_argument('--artifacts', type=Path, required=True)
    prepare.add_argument('--output', type=Path, required=True)
    publish = sub.add_parser('gate')
    publish.add_argument('--directory', type=Path, required=True)
    nightly_check = sub.add_parser('validate-nightly')
    nightly_check.add_argument('--commit')
    nightly_verify = sub.add_parser('verify-nightly')
    nightly_verify.add_argument('--directory', type=Path, required=True)
    nightly_verify.add_argument('--commit', required=True)
    nightly_publish = sub.add_parser('publish-nightly')
    nightly_publish.add_argument('--directory', type=Path, required=True)
    nightly_publish.add_argument('--commit', required=True)
    args = parser.parse_args()
    if args.command == 'validate':
        validate(args.tag)
    elif args.command == 'assemble':
        assemble(args.artifacts.resolve(), args.output.resolve(), args.tag, args.commit)
    elif args.command == 'validate-nightly':
        validate_nightly(args.commit)
    elif args.command == 'verify-nightly':
        verify_nightly(args.directory.resolve(), args.commit)
    elif args.command == 'publish-nightly':
        publish_nightly(args.directory.resolve(), args.commit)
    else:
        gate(args.directory.resolve())


if __name__ == '__main__':
    main()
