# Repository audit — 2026-11-30

This audit supplies fixes for playback, catalogue state, bounded resource use, installation safety and release integrity through [PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357). The baseline is [811f997, v0.2.4.2](https://github.com/smyhlin/Mikai-Ja-Nai/tree/811f997b39642cc258a7d818a0c131c65d4fd023).

**Implemented does not mean validated or ready to close.** [validation.md](validation.md) owns final integration results; focused runs below retain their exact source and platform limits.

## Closure follow-up

The ledger below describes the intake and original integration pass. The follow-up adds an in-app Teams Directory (#134), card-based scroll recovery (#335), and coalesced history serialization (#179). Tier 2 client methods and contract tests exist for #37. Desktop login and account synchronization are outside that API-client coverage.

The implementation for #340 pins each subtitle GET to a validated address, keeps the logical TLS identity, and refuses a route that requires a proxy for the file download. The implementation for #355 prepares a versioned release draft, verifies its exact assets, and promotes only that draft. The checked-in redistribution gate still blocks public promotion. See [subtitle transport](subtitle-connection-policy.md) and the [nightly release contract](nightly-publication.md).

## Scope and coverage tiers

The baseline contains **890 tracked files**. The GitHub intake contains **328 issues, 24 PRs and 96 discussion comments**: 290 closed issues, 38 open issues, 21 merged PRs and three closed unmerged PRs. Records #1–352 were reconciled. No PR reviews, inline comments or linked GitHub image/video attachments were present. New findings #353–356 and #358 expand the backlog ledger to **43 issues**: **42 supplied implementations and one partial implementation**. PR #357 is separate. New findings occupy a separate matrix section; the original intake is preserved.

Coverage has four distinct levels:

| Tier | Evidence and meaning |
|---|---|
| Complete inventory | All 890 baseline paths are identified in [repository-inventory.json](repository-inventory.json), with identity/size data and scan provenance. The path set comes from `811f997`; content scans read immutable blobs at `2d820ba`: 788 UTF-8 text files and 102 binary/non-UTF-8 files. This is neither a final-head inventory nor a claim that every line received semantic review. |
| Exhaustive GitHub intake | Every original issue/PR body and discussion was retrieved and totals reconciled; the [inventory](github-inventory.md) and [matrix](github-issue-matrix.json) preserve requirements, dispositions and links. |
| Focused semantic review | Named call paths, ownership and failure handling were traced; manifests distinguish semantic reads from inventory-only and delegated files. |
| Executed verification | Recorded execution, source inspection, mocked services and hardware checks establish different evidence levels. |

Backend/player manifests cover 235/333 files at separate workstream snapshots, with overlapping scopes; do not add them into a deep-review total. Closed issues were reconciled, not individually re-proven. The [intake inventory](github-inventory.md) preserves the original authentication, Teams navigation and updater dispositions. The closure follow-up above records newer implementation.

## Main risk and fix groups

**Playback and catalogue state.** Explicit timestamps, saved-history offers, source refresh and playlists preserve their distinct intent. Failed transitions report to the requesting player. Keyboard, PiP, mute and speed behavior match their controls. Search cancellation, team sorting, structured license filters, dictionary retry, localized chips and scroll restoration receive targeted fixes.

**Bounded work and lifetimes.** Sparse ranges retain actual sources plus visible placeholders; shared ownership retires episode records after their consumers finish. Caches expire, empty card indexes retire, and artwork receives byte/pixel limits. Models stream through exact-pin verification and bounded 64 KiB publication copies.

**Durability and trust.** Updaters stage verified replacement payloads and check rollback; uninstall respects ownership; credential failures remain retryable. Current-release native recovery shares installer/pruner locks and preserves historical or ambiguous copies. Window teardown preserves borrowed dependencies. The original integration supplied OpenSubtitles hop guards and nightly staging. The closure follow-up above records the subsequent connection and publication boundaries.

## Complete 43-issue backlog ledger

**I** = implementation supplied, with acceptance evidence governed by the reports; **P** = partial implementation with a material remaining boundary. These are audit dispositions, not GitHub closure decisions. The first 38 rows existed at intake; the last five are newly documented defects.

| Issue | Result or remaining boundary | Status |
|---|---|---|
| [#315](https://github.com/smyhlin/Mikai-Ja-Nai/issues/315) | Initial Watch selection skips persisted watched runs. | I |
| [#316](https://github.com/smyhlin/Mikai-Ja-Nai/issues/316) | Negative source cache expires and supports explicit retry. | I |
| [#317](https://github.com/smyhlin/Mikai-Ja-Nai/issues/317) | Sparse ranges create only visible missing slots; maximum-range sanitizer case passed. | I |
| [#318](https://github.com/smyhlin/Mikai-Ja-Nai/issues/318) | Label-only episodes retain identity in selection and links. | I |
| [#319](https://github.com/smyhlin/Mikai-Ja-Nai/issues/319) | OS playback-link registration and command parsing added. | I |
| [#320](https://github.com/smyhlin/Mikai-Ja-Nai/issues/320) | Browser/copy actions resolve a canonical slug before dispatch. | I |
| [#321](https://github.com/smyhlin/Mikai-Ja-Nai/issues/321) | Detail lookup separates in-flight requests from expiring success cache. | I |
| [#322](https://github.com/smyhlin/Mikai-Ja-Nai/issues/322) | Artwork download and decode receive byte/pixel ceilings. | I |
| [#323](https://github.com/smyhlin/Mikai-Ja-Nai/issues/323) | Retired cards remove empty lookup buckets. | I |
| [#324](https://github.com/smyhlin/Mikai-Ja-Nai/issues/324) | Shared episode ownership replaces permanent retention; targeted retirement/delayed-lookup sanitizer cases passed. | I |
| [#325](https://github.com/smyhlin/Mikai-Ja-Nai/issues/325) | Chosen source owns subsequent playlist; unavailable gaps stay explicit. | I |
| [#326](https://github.com/smyhlin/Mikai-Ja-Nai/issues/326) | Current-release recovery, shared locks and checked rollback supplied; 17 isolated cases passed; historical/ambiguous copies preserved. | I |
| [#327](https://github.com/smyhlin/Mikai-Ja-Nai/issues/327) | Initialize application identity before native-store discovery; safe legacy fallback. | I |
| [#328](https://github.com/smyhlin/Mikai-Ja-Nai/issues/328) | Typed extraction failures reach the requesting live player. | I |
| [#329](https://github.com/smyhlin/Mikai-Ja-Nai/issues/329) | AJI validation/extraction observes operation cancellation. | I |
| [#330](https://github.com/smyhlin/Mikai-Ja-Nai/issues/330) | Explicit link offsets, including zero, use exact start intent. | I |
| [#331](https://github.com/smyhlin/Mikai-Ja-Nai/issues/331) | Cancel restores actionable results and rejects late responses. | I |
| [#332](https://github.com/smyhlin/Mikai-Ja-Nai/issues/332) | Sort/order preserve team scope; explicit navigation also wins over queued initial home loading. | I |
| [#333](https://github.com/smyhlin/Mikai-Ja-Nai/issues/333) | License-holder chips use structured filters and removable state. | I |
| [#334](https://github.com/smyhlin/Mikai-Ja-Nai/issues/334) | Checkbox indicator, row and Space each toggle once. | I |
| [#335](https://github.com/smyhlin/Mikai-Ja-Nai/issues/335) | Grid return restores saved scroll after layout. | I |
| [#336](https://github.com/smyhlin/Mikai-Ja-Nai/issues/336) | Dictionary retry refreshes the open dialog while preserving drafts. | I |
| [#337](https://github.com/smyhlin/Mikai-Ja-Nai/issues/337) | Active filter chips use localized dictionary labels. | I |
| [#338](https://github.com/smyhlin/Mikai-Ja-Nai/issues/338) | Real rewind clears stale offsets; unresolved resume offers suppress writes. | I |
| [#339](https://github.com/smyhlin/Mikai-Ja-Nai/issues/339) | Refresh/retry preserve playhead and pause intent. | I |
| [#340](https://github.com/smyhlin/Mikai-Ja-Nai/issues/340) | Original integration supplied redirect guards. The follow-up adds direct connection pinning. | P |
| [#341](https://github.com/smyhlin/Mikai-Ja-Nai/issues/341) | Sidecars survive deferred source admission and retire on reopen; custom links use the strict app parser. | I |
| [#342](https://github.com/smyhlin/Mikai-Ja-Nai/issues/342) | Streamed pinned files, bounded publication, cancellation and immutable-store behavior; five real graph proofs passed. | I |
| [#343](https://github.com/smyhlin/Mikai-Ja-Nai/issues/343) | F11 matches fullscreen help and PiP controls. | I |
| [#344](https://github.com/smyhlin/Mikai-Ja-Nai/issues/344) | Skip/resume use the shared seek gate. | I |
| [#345](https://github.com/smyhlin/Mikai-Ja-Nai/issues/345) | Unknown duration preserves elapsed time and relative seeking. | I |
| [#346](https://github.com/smyhlin/Mikai-Ja-Nai/issues/346) | Speed domain, slider binding and keyboard focus agree. | I |
| [#347](https://github.com/smyhlin/Mikai-Ja-Nai/issues/347) | Multiple downloaded subtitles retain distinct live files. | I |
| [#348](https://github.com/smyhlin/Mikai-Ja-Nai/issues/348) | PiP preserves fullscreen intent; Escape leaves PiP first. | I |
| [#349](https://github.com/smyhlin/Mikai-Ja-Nai/issues/349) | Positive volume changes unmute playback. | I |
| [#350](https://github.com/smyhlin/Mikai-Ja-Nai/issues/350) | Early short duration does not consume pending resume intent. | I |
| [#351](https://github.com/smyhlin/Mikai-Ja-Nai/issues/351) | HDR, playback and update settings have separate cards. | I |
| [#352](https://github.com/smyhlin/Mikai-Ja-Nai/issues/352) | Episode shortcuts and help cover forward/backward navigation. | I |
| [#353](https://github.com/smyhlin/Mikai-Ja-Nai/issues/353) | Uninstall no longer bypasses foreign-registration ownership checks. | I |
| [#354](https://github.com/smyhlin/Mikai-Ja-Nai/issues/354) | Portable update payload placement, process checks and rollback corrected. | I |
| [#355](https://github.com/smyhlin/Mikai-Ja-Nai/issues/355) | Original integration staged verified assets with read-only permissions. The follow-up promotes complete versioned drafts under the existing rights gate. | I |
| [#356](https://github.com/smyhlin/Mikai-Ja-Nai/issues/356) | Credential write/delete failure prevents false Saved feedback. | I |
| [#358](https://github.com/smyhlin/Mikai-Ja-Nai/issues/358) | MainWindow destroys pages while their borrowed worker/cache dependencies are alive. | I |

## Executed evidence and pending verification

Separate runs establish separate claims. The combined Linux gate passed 82/82 at c6234ed; later bounded source changes passed their affected suites. [validation.md](validation.md) records exact revisions, process results and limitations. Hosted Linux/Windows checks remain a separate execution on the pushed PR revision.

| Check | Recorded result | Interpretation / pending work |
|---|---|---|
| Baseline build | Succeeded | Establishes a compilable starting point. |
| Baseline CTest | 76/81 suites passed in shared-XCB parallel execution | Failures require isolated/sequential comparison; no all-green baseline claim. |
| Combined integration build at c6234ed | Succeeded, no compiler warning/error diagnostics | Later bounded changes also rebuilt successfully; exact results in validation.md. |
| Release contracts | 16 passed | Mocked API/process boundaries; no live release was published. |
| Standalone updater suite | 23 passed; one Windows-only skip | Does not replace execution of Windows updater helpers. |
| Packaging Python suite | 46 executed: 45 passed, one Windows SystemRoot skip, zero failures/errors | One additional collected case requires native ISCC/PowerShell and was excluded locally; not reported as 47 passes. |
| Cross-built PE and format checks | Three PE checks and two format checks passed | Fixture/package-contract evidence, not native installer execution. |
| Focused ASan/UBSan at `2d820ba` | Five selected suites passed; three critical FeedRender cases explicitly ran without skips | Linux/offscreen, leak detection disabled; see [sanitizer report](sanitizer-validation.md). Not final-head coverage. |
| Later ASan/UBSan at 1b4a42a | Full PublicApiUi: 46 Qt passes, zero failures/skips; actual sanitizer linkage and three lifecycle cases verified | [Complete current-window-code proof](latest-ui-sanitizer-validation.md); leak detection disabled; exact source/platform scope retained. |
| Native FeedRender focus/layout at `0bbe34f` | Two targeted cases passed; four Qt passes including initialization/cleanup, no skips | Private XCB/Openbox and software OpenGL; not the whole native suite. |
| [Native VideoScaling](native-scaling-validation.md) at `179921b` / integrated `e3c11e4` | 14 passed, zero failed/skipped | Real presentation and fresh-frame fixtures; Linux software OpenGL. |
| Native Debug PlaybackControls at `7edcd64` / integrated `405ed32` | 28 passed, zero failed/skipped; launcher exit 0 | Real mpv and private XCB/Openbox; [follow-up report](player-native-followup.md). No Windows/device/inference claim. |
| Model streaming at `2539e7b` / integrated `70d2e10` | Native catalogue 17 passed; Downloads 30 passed/one opt-in skip; five real graph proofs passed | [Recorded proof](backend-model-streaming-proof.json): all four HF graphs plus the smallest pinned spatial graph; no Windows or inference claim. |
| Combined local CTest and affected reruns | 82/82 at c6234ed; 3/3 at 6b6751e; 1/1 at 460e523; all process exits 0 | [Exact evidence](validation.md). These are suite/contract counts, not individual assertions. Hosted Linux/Windows results are on PR #357. |
| Hardware playback and installer execution | Pending | No GPU-performance, native Windows installer or all-device claim. |

## Priority and remaining acceptance work

The combined #326 recovery and #358 destruction suites passed; the latest affected PublicApiUi run also passed. The initial destruction fixture had passing Qt assertions but launcher exit 2; that failed process remains recorded, and the corrected fixture performs the production worker drain. The original #340 integration stopped at host and hop validation. The follow-up binds validation to the actual direct connection.

The #317/#324 critical cases have frozen-source sanitizer proof, and the later full PublicApiUi sanitizer run covers the current window-lifecycle code. Broader multi-player teardown and all-final-source sanitizer coverage remain separate. Concurrent-player/EOF failures, cache eviction, canonical links, grid scroll and localized-chip transitions retain their missing acceptance fixtures.

Hosted Windows TestUpdateCheck passed at1b4a42a. The subsequent Windows player/download failures and narrow fixes are recorded in [windows-ci-followup.md](windows-ci-followup.md). Native installer/registration scenarios, hardware decoding/HDR/native enhancement and supported GPU/driver combinations retain separate acceptance requirements. Five model downloads do not prove every catalogue row or inference. Hosted nightly execution retains its publication gates.

## Detailed evidence

- [Complete original issue/PR inventory](github-inventory.md) and [per-record matrix](github-issue-matrix.json).
- [Catalogue, history, links and ownership](catalogue-results.md).
- [Player behavior and focused review](player-audit.md), with [per-file player coverage](player-coverage.json).
- [Backend/native audit](backend-audit.md), with [per-file backend coverage](backend-coverage.json).
- [Nightly publication contract, failure limits and API references](nightly-publication.md).
- [Windows portable updater literal-path analysis](windows-updater-paths.md) and [hosted Windows follow-up](windows-ci-followup.md).
- [Latest window-lifecycle sanitizer proof](latest-ui-sanitizer-validation.md) with [execution and hash manifest](latest-ui-sanitizer-validation.json).
- [OpenSubtitles DNS, TLS, HTTP/2 and proxy follow-up](subtitle-connection-policy.md), based on pinned official Qt source.
- [Repository inventory and coverage provenance](repository-inventory.json).
- [Frozen-source sanitizer proof](sanitizer-validation.md), [native player follow-up](player-native-followup.md), [model streaming proof](backend-model-streaming-proof.json), and [final integration validation](validation.md).
- [Integration PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357), which supplies the final reviewable changes and CI history.

## Repository security settings follow-up

Dependency alerts/graph and Dependabot security-update PRs were enabled and verified. Existing secret scanning and push protection were already enabled. Code-scanning analysis and an appropriate main-branch policy remain separate follow-ups; see the [recorded settings evidence](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357#issuecomment-7266641104).

## Post-CI verification appendix

This evidence-only descendant records results obtained after the tested PR head c1a5136. [Final hosted CI](final-hosted-ci.md) passed Linux **82/82** and Windows **83/83**, with both actual checkout logs and source-tree equivalence recorded. The [exact Linux package proof](package-smoke-proof.md) preserves two passing observations and the failed package-only helper Qt condition separately. Raw hosted logs and the selected package evidence are included; the [publication index](evidence-publication.json) identifies the omitted large archives/executables by hash. These additional records do not change the implementation ledger or assert that this later documentation commit was itself the tested source.
