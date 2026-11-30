# Repository audit — 2026-11-30

This audit produced coordinated fixes for playback continuity, catalogue state, bounded resource use, installation safety and release integrity. The integration vehicle is [PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357). The baseline is [811f997, v0.2.4.2](https://github.com/smyhlin/Mikai-Ja-Nai/tree/811f997b39642cc258a7d818a0c131c65d4fd023). Findings and tests below distinguish the original repository from changes proposed during the audit.

**Implemented does not mean fully validated or ready to close.** The acceptance boundary is the executed evidence table and the limitations in each component report. The integrating maintainer will replace the interim results with final build, CTest, CI and sanitizer results before deciding which issues can close.

## Scope and coverage tiers

The baseline contains **890 tracked files**. The complete GitHub intake contains **328 issues and 24 pull requests**, with **96 discussion comments**: 290 closed issues, 38 open issues, 21 merged PRs and three closed unmerged PRs. All numbered records from #1 through #352 were reconciled. There were no PR reviews, inline review comments or linked GitHub image/video attachments in that intake. New findings #353–356 expand the open-backlog ledger to **42 issues**; PR #357 is separate from that count.

Coverage has four distinct levels:

| Tier | Evidence and meaning |
|---|---|
| Complete inventory | All 890 baseline paths are identified in [repository-inventory.json](repository-inventory.json), with identity/size data and scan provenance. Pattern scans read immutable Git blobs at the recorded scan revision; this is not a claim that every line received semantic review. |
| Exhaustive GitHub intake | Every original issue/PR body and discussion was retrieved with pagination and reconciled totals. The [inventory](github-inventory.md) and [structured matrix](github-issue-matrix.json) preserve disposition, requirement excerpts, evidence links and follow-ups. |
| Focused semantic review | Agents traced named call paths, ownership, failure handling and issue acceptance conditions. Component manifests distinguish these reads from inventory-only files and delegated work. |
| Executed verification | Only recorded builds, tests and experiments count as execution evidence. Added tests, source inspection, mocked services and native hardware checks are different kinds of evidence. |

The backend manifest covers 235 files; the player manifest covers 333. Their scopes overlap delegated app and test ownership, so these counts must not be added to infer unique deep coverage. Historical closed issues were reconciled, not individually re-proven at the current head. Examples needing that distinction include deferred account/device authentication in #37, the first-class Teams view expectation in #134, and stale status prose in #15/#16. Existing false-positive closures are preserved instead of generating duplicate findings.

## Main risk and fix groups

**Playback intent and source identity.** Shared timestamps, saved-history offers, seek gates, source refresh and playlist changes now have distinct responsibilities. A successful dub/provider change commits the matching playlist; a failed transition reports a nonfatal error in the requesting player. Resume logic waits for usable duration, and temporary subtitle files survive subsequent attachments. Keyboard, PiP, mute and speed controls are brought into agreement with their advertised behavior. Multi-session, EOF and native-window acceptance scenarios still matter.

**Bounded GUI and network work.** Sparse numeric catalogues retain actual sources plus visible placeholders instead of allocating the declared range. Shared episode ownership replaces permanent retention across release and player changes. Negative source and card-detail caches recover and expire; empty result-index buckets retire. Artwork gains byte and pixel limits. Model downloads enforce catalogue-derived byte ceilings, but still buffer within those ceilings: streaming to disk is not claimed.

**Durability and recovery.** Updater helpers now target the package payload correctly and protect against modifying a running installation or losing a previous payload during failure. Uninstall cleanup respects registration ownership. Credential storage failures remain visible and retryable instead of reporting Saved. Interrupted native-runtime installations now recover under the same process lock as acquisition and pruning, using verified component identity; ambiguous copies remain preserved with diagnostics.

**Trust boundaries and release provenance.** OpenSubtitles redirects are checked per hop with a narrow HTTPS host/port policy. DNS-to-connection pinning remains unresolved. Nightly publication now uses validated package selection, source/provenance and existing rights gates, verifies remote assets, and explicitly moves the tag after verification. GitHub release assets and tags cannot be updated as one atomic transaction; the detailed report states the remaining interruption behavior.

**Catalogue usability.** Cancellation, team-scoped sorting, structured license filters, checkbox activation, dictionary retry, localized chips and scroll restoration receive targeted fixes. Settings separate HDR, ordinary playback and update controls. These changes preserve a user's current intent across asynchronous completion and navigation.

## Complete 42-issue backlog ledger

**I** = implementation supplied, with acceptance evidence still governed by the tables/reports; **P** = partial implementation with a material remaining boundary; **W** = further implementation in progress. These are audit dispositions, not GitHub closure decisions. The first 38 rows existed at intake; the last four are newly documented defects.

| Issue | Result or remaining boundary | Status |
|---|---|---|
| [#315](https://github.com/smyhlin/Mikai-Ja-Nai/issues/315) | Initial Watch selection skips persisted watched runs. | I |
| [#316](https://github.com/smyhlin/Mikai-Ja-Nai/issues/316) | Negative source cache expires and supports explicit retry. | I |
| [#317](https://github.com/smyhlin/Mikai-Ja-Nai/issues/317) | Sparse ranges create only visible missing slots; boundary fixtures added. | I |
| [#318](https://github.com/smyhlin/Mikai-Ja-Nai/issues/318) | Label-only episodes retain identity in selection and links. | I |
| [#319](https://github.com/smyhlin/Mikai-Ja-Nai/issues/319) | OS playback-link registration and command parsing added. | I |
| [#320](https://github.com/smyhlin/Mikai-Ja-Nai/issues/320) | Browser/copy actions resolve a canonical slug before dispatch. | I |
| [#321](https://github.com/smyhlin/Mikai-Ja-Nai/issues/321) | Detail lookup separates in-flight requests from expiring success cache. | I |
| [#322](https://github.com/smyhlin/Mikai-Ja-Nai/issues/322) | Artwork download and decode receive byte/pixel ceilings. | I |
| [#323](https://github.com/smyhlin/Mikai-Ja-Nai/issues/323) | Retired cards remove empty lookup buckets. | I |
| [#324](https://github.com/smyhlin/Mikai-Ja-Nai/issues/324) | Shared episode ownership and retirement plateau fixtures replace permanent retention. | I |
| [#325](https://github.com/smyhlin/Mikai-Ja-Nai/issues/325) | Chosen source owns subsequent playlist; unavailable gaps stay explicit. | I |
| [#326](https://github.com/smyhlin/Mikai-Ja-Nai/issues/326) | Verified recovery, shared install/prune locks and checked rollback implemented; 17 isolated transaction tests passed. | I |
| [#327](https://github.com/smyhlin/Mikai-Ja-Nai/issues/327) | Initialize application identity before native-store discovery; safe legacy fallback. | I |
| [#328](https://github.com/smyhlin/Mikai-Ja-Nai/issues/328) | Typed extraction failures reach the requesting live player. | I |
| [#329](https://github.com/smyhlin/Mikai-Ja-Nai/issues/329) | AJI validation/extraction observes operation cancellation. | I |
| [#330](https://github.com/smyhlin/Mikai-Ja-Nai/issues/330) | Explicit link offsets, including zero, use exact start intent. | I |
| [#331](https://github.com/smyhlin/Mikai-Ja-Nai/issues/331) | Cancel restores actionable results and rejects late responses. | I |
| [#332](https://github.com/smyhlin/Mikai-Ja-Nai/issues/332) | Sort/order preserve team scope and query. | I |
| [#333](https://github.com/smyhlin/Mikai-Ja-Nai/issues/333) | License-holder chips use structured filters and removable state. | I |
| [#334](https://github.com/smyhlin/Mikai-Ja-Nai/issues/334) | Checkbox indicator, row and Space each toggle once. | I |
| [#335](https://github.com/smyhlin/Mikai-Ja-Nai/issues/335) | Grid return restores saved scroll after layout. | I |
| [#336](https://github.com/smyhlin/Mikai-Ja-Nai/issues/336) | Dictionary retry refreshes the open dialog while preserving drafts. | I |
| [#337](https://github.com/smyhlin/Mikai-Ja-Nai/issues/337) | Active filter chips use localized dictionary labels. | I |
| [#338](https://github.com/smyhlin/Mikai-Ja-Nai/issues/338) | Real rewind clears stale offsets; unresolved resume offers suppress writes. | I |
| [#339](https://github.com/smyhlin/Mikai-Ja-Nai/issues/339) | Refresh/retry preserve playhead and pause intent. | I |
| [#340](https://github.com/smyhlin/Mikai-Ja-Nai/issues/340) | Redirect guards implemented; DNS connection pinning remains open. | P |
| [#341](https://github.com/smyhlin/Mikai-Ja-Nai/issues/341) | Sidecars attach correctly; custom links route to the strict app parser. | I |
| [#342](https://github.com/smyhlin/Mikai-Ja-Nai/issues/342) | Catalogue byte ceilings implemented; downloads remain buffered. | P |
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
| [#355](https://github.com/smyhlin/Mikai-Ja-Nai/issues/355) | Nightly asset verification, stale cleanup and explicit tag movement corrected. | I |
| [#356](https://github.com/smyhlin/Mikai-Ja-Nai/issues/356) | Credential write/delete failure prevents false Saved feedback. | I |

## Executed evidence and pending verification

This table records the integrator's interim observations. Final combined-run evidence must supersede these entries, especially after the sparse-ownership and runtime-recovery follow-ups.

| Check | Recorded result | Interpretation / pending work |
|---|---|---|
| Baseline build | Succeeded | Establishes a compilable starting point. |
| Baseline CTest | 76/81 suites passed in shared-XCB parallel execution | Failures require isolated/sequential comparison; no all-green baseline claim. |
| First integrated batch build | Succeeded | Later follow-ups still require the final combined build. |
| Release contracts | 16 passed | Mocked API/process boundaries; no live release was published. |
| Standalone updater suite | 23 passed; one Windows-only skip | Does not replace execution of Windows updater helpers. |
| Packaging Python suite | 47-case suite; one case unexecutable here without ISCC/PowerShell, one Qt SDK skip | Final environment-qualified result pending; not reported as 47 passes. |
| Cross-built PE and format checks | Three PE checks and two format checks passed | Fixture/package-contract evidence, not native installer execution. |
| Final Linux/Windows CI and CTest | Pending | Record exact revision, environment, failures, skips and reruns. |
| ASan and hardware playback | Pending | No sanitizer-clean or GPU-performance claim. |

## Priority and remaining acceptance work

First, exercise the combined #326 startup worker, inventory refresh and prompt gate alongside the full suite. Its isolated transaction and production-validator proofs are recorded in the backend report. Retain #340 as partial until hostname validation is bound to the actual network connection; redirect checks alone cannot provide that guarantee.

Next, execute the final integrated suites and investigate differences against baseline. #317/#324 specifically need the maximum-range, delayed-extraction, release-switch and retirement tests plus sanitizer evidence. The broader playback matrix must cover concurrent players, failed EOF advance, source gaps, explicit-zero links and unresolved history offers. Component reports retain smaller missing fixtures, including cache eviction, canonical-link context menus, grid scroll and localized chip transitions.

Finally, validate Windows registration/uninstall and updater execution, actual desktop link launches, hardware decoding/HDR/native enhancement, real streaming and supported GPU/driver combinations. Hosted nightly execution must satisfy existing publication gates; this audit neither grants redistribution clearance nor promises atomic GitHub release replacement.

## Detailed evidence

- [Complete original issue/PR inventory](github-inventory.md) and [per-record matrix](github-issue-matrix.json).
- [Catalogue, history, links and ownership](catalogue-results.md).
- [Player behavior and focused review](player-audit.md), with [per-file player coverage](player-coverage.json).
- [Backend/native audit](backend-audit.md), with [per-file backend coverage](backend-coverage.json).
- [Nightly publication contract, failure limits and API references](nightly-publication.md).
- [OpenSubtitles DNS, TLS, HTTP/2 and proxy follow-up](subtitle-connection-policy.md), based on pinned official Qt source.
- [Repository inventory and coverage provenance](repository-inventory.json).
- [Integration PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357), which supplies the final reviewable changes and CI history.
