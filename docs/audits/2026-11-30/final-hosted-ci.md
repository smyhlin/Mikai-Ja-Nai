## Final hosted validation — both platforms passed

[Run 46340974896](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46340974896) completed successfully on 2026-11-30 at 02:56:27 UTC.

| Gate | Linux x86_64 / Qt 6.12 | Windows x64 / Qt 6.12 |
|---|---|---|
| Complete CTest registry | **82/82 passed**, zero failed | **83/83 passed**, zero failed |
| PlaybackControls | Passed, 18.99 s | Passed, 57.36 s |
| Downloads | Passed, 1.46 s | Passed, 1.49 s |
| UpdateCheck | Passed, 0.64 s | Passed, 5.54 s |
| Build, ordinary renderer smoke and package job | Success | Success |

The previously failed Windows player path comparisons and deadline-error classification now pass in the complete Windows registry. Their original failed run remains recorded in [the follow-up report](https://github.com/smyhlin/Mikai-Ja-Nai/blob/c1a51366b0ba42d7698e261cbb4cb9783834d8ad/docs/audits/2026-11-30/windows-ci-followup.md); they were not reclassified as earlier passes.

### Exact revision provenance

- PR head: `c1a51366b0ba42d7698e261cbb4cb9783834d8ad`.
- Both completed runner logs explicitly report checkout `b35cd7db5c71646f617a5fedd09a67129e040cdb` from `git log -1 --format=%H`.
- The workflow selects `inputs.source-ref || github.sha`, so this pull-request execution uses GitHub's synthetic merge commit.
- The synthetic merge parents are the baseline `811f997b39642cc258a7d818a0c131c65d4fd023` and the PR head. GitHub's Git API independently reports the same tracked-file tree for merge and head: `e4a5b8a7b1ac55abda9c7f7662ba9a94e1b75bff`.
- This establishes identical tracked contents; it does not equate the two commit identities or claim byte-identical generated binaries.

Hosted source labels in the committed audit reports identify PR heads. Local source/hash records retain their actual local checkout identities. The current tree comparison is not silently generalized to older hosted runs.

### Separate proof and boundaries

The workflow's full sanitizer matrix and exact packaged-runtime-smoke jobs are manual `workflow_dispatch` lanes and were **skipped**, not counted as passes, on this PR. The [46-result full PublicApiUi ASan/UBSan proof](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357#issuecomment-7266819327) and the older selected-suite sanitizer proof are separate local/source-scoped executions. A CTest suite pass does not mean every OS-specific or opt-in Qt case executed.

The ordinary Linux renderer smoke already uses its prepared private libmpv closure. The additional exact-shipped-archive check is complete: unoverridden main/mpv dependency resolution passed, and the packaged mpv plus seven packaged FFmpeg libraries rendered successfully. The stronger package-only helper Qt condition remains false because its QtOpenGLWidgets dependency came from the host; the helper aggregate exit 1 is retained. [The complete scoped package proof](package-smoke-proof.md) distinguishes these outcomes and the unused Designer-plugin caveat. Hardware/GPU/HDR, complete native inference and real installation-upgrade acceptance remain distinct. #340 still has its documented DNS/actual-connection gap.

### Prepared CI artifacts

These are the artifacts from this successful run; they are not a published release.

| Artifact | ZIP bytes | GitHub expiry (UTC) |
|---|---:|---|
| [mikai-windows-x64](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46340974896/artifacts/15343885111) | 470,378,149 | 2026-12-14T02:54:43Z |
| [mikai-linux-x86_64](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46340974896/artifacts/15343192450) | 257,137,475 | 2026-12-14T02:56:08Z |

### Retained completed-job log fingerprints

| Job | SHA-256 of raw downloaded job log |
|---|---|
| linux-x86_64 / Qt 6.12 | `1ae34d60b88763946d5f622f7524a5bec9ae6828adca56bacb97c70b7b843c54` |
| windows-x64 / Qt 6.12 | `f7589446b91bcac9c8a83176f8422787ed2ce008f1af792e676dfc3a24502c3e` |

## Evidence recording identity

This appendix was committed after the successful tested revision. The source PR remains at c1a5136, and this evidence-only descendant changes files only under docs/audits/2026-11-30. Its own commit is not presented as the CI checkout. [Machine-readable hosted results](final-hosted-ci.json) preserve both actual checkout records.

Raw logs are losslessly compressed: [linux-x86_64 / Qt 6.12](ci-job-logs/github-ci-46340974896-job-141592303085.log.gz), [windows-x64 / Qt 6.12](ci-job-logs/github-ci-46340974896-job-141592303485.log.gz). The table above records their original uncompressed SHA-256 values; [the publication index](evidence-publication.json) also records each gzip digest.
