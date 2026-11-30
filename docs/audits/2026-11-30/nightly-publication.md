# Nightly publication audit and correction (#355)


## Current publication contract

1. The read-only workflow validates the default-branch commit and assembles the checksummed package cohort and provenance from the matching per-platform verification reports.
2. A separate release-environment job checks the same bundle and the checked-in redistribution manifest before any GitHub write. It also requires the commit to still be the default-branch tip.
3. An attempt owns a new `nightly-<commit>-<run-id>-<attempt>` tag and its draft. The job uploads assets, verifies the exact remote inventory and each byte count and digest, and confirms both the tag and source tip before promoting the draft.
4. The app selects a complete published versioned prerelease by publication time. It keeps compatibility with the existing `nightly` release. Stable discovery still uses GitHub's stable-only endpoint.

An incomplete draft remains unpublished. A workflow rerun uses a new attempt identifier. Older public releases and the legacy `nightly` tag are preserved. Both checked-in base profiles currently have `publicReleaseReady: false`, so the workflow retains its Actions artifact and public promotion stops at the gate.

## Historical rolling publisher

The remainder records the earlier scheme. Its in-place replacement and tag movement are historical.

The previous nightly workflow recursively collected every `.exe`, `.zip`, `.tar.gz` and `.AppImage` found beneath downloaded CI artifacts. That bypassed `verification.json` package selection, source-commit binding, source/provenance assembly and the repository's existing redistribution gate. Updating a release's `target_commitish` does not move its existing Git tag, and uploading with `--clobber` only replaces equal filenames; old-version asset names survive. Root's remote audit observed a mixed-version nightly release. This source change does not repair, publish or delete any live release.

## Corrected contract

1. A scheduled or manually dispatched nightly must run from the repository's default branch. The checked-out commit must be reachable from its fetched default-branch ref. Publication rechecks that authority and exact commit.
2. The same release assembler now supports the `nightly` identity with an explicit validated commit. It selects the two exact Windows packages and one Linux archive by current project version, requires passing profile-specific verification reports at that commit, checks package SHA-256 values and excludes optional native payloads. The bundle contains those three packages, two verification archives, source archive, rights manifest, provenance, notes and SHA256SUMS. Unrelated executables in the package directories are not promoted or tucked into verification archives; only named and checksum-verified package evidence is retained.
3. Preparation is retained as a GitHub Actions artifact even when publication is blocked. The existing `release` environment applies to the nightly publish job; its allowed-branch policy must include the default branch for a future nightly to publish. No environment policy is changed by this patch.
4. Before any GitHub mutation, the publisher checks the existing rights/checksum gate and requires the exact bundle names, matching project version/source tree/commit, package provenance and source-controlled rights manifest. Current `publicReleaseReady=false` entries therefore block nightly publication as they already block stable publication. No clearance flags are changed.
5. Every expected asset is uploaded, with SHA256SUMS last. The remote asset list is read through all pages. Uploaded state, exact size and server SHA-256 are verified; when a server digest is absent, the asset is streamed to a temporary file and hashed. A missing, partial, wrong-size or wrong-digest asset prevents stale-name cleanup and tag advancement.
6. Only after the complete new set is verified are stale remote asset IDs deleted. The exact remaining set is checked again. Release metadata is then updated and the Git reference `refs/tags/nightly` is explicitly created or force-updated to the verified commit, followed by a read-back check. Updating metadata alone is never treated as a tag move. An interrupted first publication remains a draft and can be resumed.

## Atomicity limit

GitHub does not offer an atomic transaction spanning multiple release assets, metadata and a Git tag. `gh release upload --clobber` deletes an existing equal-name asset before uploading its replacement; a network failure can leave that one filename missing or a partially replaced rolling release. This implementation does not claim otherwise. It preserves other stale names and the old tag on upload/hash failure and advances the tag last so the next scheduled run can retry an incomplete update. A new release is initially a draft. Complete preservation of a previous public release during every failure would require immutable per-build asset/release identities and a separate promotion mechanism, which is outside this focused correction.

## Verification performed

`python3 packaging/ci/test_release.py -v`: 14 tests passed on the isolated player worktree, including the existing stable-release contracts and eight new nightly/API cases. The tests use temporary local Git repositories and a stateful mocked `gh` process boundary; no credentials, network writes or real GitHub releases are used. Coverage includes default-branch/event/source rejection, rights refusal before API access, exact artifact selection, unexpected checksum-covered assets, duplicate checksums, upload failure, remote size/digest failure, paginated remote assets, stale cleanup ordering, explicit tag movement, first draft publication/retry, missing server-digest download verification, and distinguishing authorization failure from a missing release.

PyYAML parsed the workflow and confirmed the check/build/prepare/publish job topology. `git diff --check` passed. `actionlint` was unavailable on this machine. Hosted Actions execution, GitHub release API writes and Windows/Linux package builds were not performed for this change; root's integrated build and contract tests are tracked separately. The installer tests added independently by root are not present in this worktree's 14-test result and must be included in the integrated run.

## API references

- [GitHub CLI release upload](https://cli.github.com/manual/gh_release_upload): documents clobber replacement and its failure caveat.
- [GitHub CLI release edit](https://cli.github.com/manual/gh_release_edit): distinguishes release metadata updates from Git reference management.
- [GitHub REST release assets](https://docs.github.com/en/rest/releases/assets): documents asset state, size, digest and binary download via `Accept: application/octet-stream`.
- [GitHub REST Git references](https://docs.github.com/en/rest/git/refs): documents explicit reference creation/update and forced updates.

The three changed implementation/test files are `.github/workflows/nightly-build.yml`, `packaging/ci/release.py` and `packaging/ci/test_release.py`. They were added to this agent's ownership after the player coverage snapshot, so their targeted implementation review and mocked execution evidence is recorded here instead of retroactively inflating the earlier player inventory.
