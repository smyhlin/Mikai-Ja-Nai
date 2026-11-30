# Integration validation — 2026-11-30

The complete local Linux gate passed **82/82 CTest entries at c6234ed**, with process exit 0. The later bounded source changes are recorded separately below. This report deliberately records the source, platform and process result for each run; a successful Qt assertion count does not override a failing launcher.

Machine-readable results, all 82 entry names and durations, source identities and evidence hashes are in [validation-results.json](validation-results.json). Implementation dispositions and the complete 43-issue ledger are in [README.md](README.md). Current hosted results are available on [PR #357 checks](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357/checks); they are a separate execution environment, not implied by these local results.

## Combined local gate

| Item | Observed result |
|---|---|
| Source | c6234ed9cf0b70b21d685bc0166fddfa766e8d3a |
| Build | All configured targets built successfully in 378.27 seconds; no compiler warning or error diagnostics in the completed log. |
| CTest | 82 entries; 82 passed; zero failures, disabled entries or CTest-level skips; exit 0. |
| Duration | 228.25 seconds for the wrapper process; 224 seconds recorded by JUnit for CTest. |
| Follow-up persistence check | Separate invocation of aWatchedFractionalEpisodeKeepsItsClassificationBadge, reusing the full run's isolated XDG environment, passed with launcher exit 0 in 3.69 seconds. |
| Test policy | Per-suite registry, excluding only the duplicate mikai_tests_blob entry; sequential execution; the ten native-QPA suites retain real XCB windows. |

The 82 entries include the added NativeInstallRecovery suite, TestPlaybackControls, TestVideoScaling, TestPublicApiUi, TestSystemIntegration, translation/provenance/shader checks, launcher and packaging contracts, the hover canary, probe manifest enumeration and scaling-persistence checks. The JSON contains the exact registry reached by this run.

**A CTest entry is usually a suite, not one individual assertion or Qt test case.** Platform-specific and opt-in live cases can skip inside a passing suite. Passing-suite output does not expose a complete internal skip inventory, so the zero CTest-level skip count must not be read as zero internal Qt skips. In particular, offline live-oracle behavior and Linux execution of Windows-only cases retain their documented gates.

## Later bounded changes

| Source / delta | Build and execution | Result |
|---|---|---|
| 6b6751e: literal Windows updater launch plus reentrant media/title admission guard | Full configured build: 39.01 seconds, no compiler diagnostics. Full PublicApiUi, UpdateCheck and SystemIntegration suites under the same isolated native-QPA policy: 15.63 seconds. | 3/3 entries passed; process exit 0. |
| 460e523: queued setup/settings modal admission guards during destruction | Full configured build: 27.9 seconds, no compiler diagnostics. Full PublicApiUi suite: 13.92 seconds. | 1/1 entry passed; process exit 0. |

The latter guard closes an additional teardown entry: an already queued setup callback could otherwise enter a nested dialog event loop before the window's destroyed signal. Ordinary setup and settings behavior remains covered by the existing UI suite.

A later hosted run at 1b4a42a passed Linux 82/82 and Windows UpdateCheck, but Windows failed player path-representation assertions and download timeout classification (81/83 overall). The two narrow follow-ups are integrated at 145a2d3; the full configured build passed in 21.37 seconds with no compiler diagnostics, and full Downloads/PlaybackControls passed 2/2 locally in 22.47 seconds. [Cause, strict assertions and source scope](windows-ci-followup.md). The next hosted matrix verifies Windows independently.

The complete 82-entry run and later affected-suite runs establish different claims. The final source delta was inspected to select the affected suites; they do not retroactively change the revision of the full run. The PR's hosted matrix independently rebuilds the pushed revision on Linux and Windows.

## Environment and isolation

The local integration build used Linux, GCC 16.2.1, Qt 6.12.0, Release configuration, Ninja, system libmpv.so.2.6.0, enabled probes and native-QPA test selection. Software OpenGL was selected for reproducible renderer checks. Test processes had private config, data, cache, state, runtime and temporary directories on an audit-owned SSD location; the strict project test launcher staged its own runtime and supervised descendants. Public API tests used fixture responses, and MIKAI_LIVE was disabled for the full gate. Native-root/cache overrides and inherited application or Qt plugin selection were removed from child environments.

The initial installed kwin_x11 could not start because its ScreenLocker ABI did not match the installed library. That failure is recorded; it does not explain away individual baseline test failures. A temporary Openbox 3.6.1-14 package from the official Arch repository was verified against its package digest and signing key, extracted only into the audit directory, and run on a private authenticated Xvfb display. Readiness was checked through real EWMH properties. A separate smoke test exercised focus changes and fullscreen restoration before the native runs. Its scoped libraries were not injected into the application. No installed desktop package or user desktop configuration was changed.

The full gate's environment default was offscreen, with ten explicitly registered native-QPA suites using XCB under that verified display. The Qt per-function deadline was 120 seconds. The ordinary CTest command was:

```sh
ctest --test-dir build/audit-linux --output-on-failure --no-tests=error \
  --label-exclude mikai_tests_blob -j1 --output-junit combined-ctest.xml
```

It ran inside the private display wrapper and a private D-Bus session, using the isolated environment described above. Calling the command in an unrelated inherited desktop environment is not an equivalent experiment.

## Earlier failures retained and resolved

| Snapshot / attempt | Observed result | Resolution or interpretation |
|---|---|---|
| Baseline 811f997 | Build passed; 76/81 CTest entries passed. PlaybackControls, VideoScaling, FeedRender, PublicApiUi and WindowRaise failed. | Shared-XCB parallel execution and the failed initial WM startup make a direct timing or failure-count performance comparison invalid. The failures were investigated, not reclassified as passes. |
| Previous integrated local 0bbe34f | 79/82; PlaybackControls failed, PublicApiUi stalled during teardown, and SystemIntegration failed launcher descendant cleanup. | Deferred sidecar admission, title-page dependency order and the real GIO recorder's child lifetime received separate fixes. |
| First direct-window fixture at 4d64146 | Six Qt passes, but launcher exit 2 after a worker accessed the fixture client after its scope ended. | The fixture now performs the production main-loop worker drain before destroying its borrowed client. This run remains a failed process, not a successful regression test. |
| First sanitizer staging attempt | Failed before any Qt case because the tmpfs lacked room for staging the large instrumented binary. | A separate audit-owned SSD location was selected; successful reruns retain their own exact source identity. |
| First native scaling comparison | The two pixel failures were reproduced under the verified private WM. | A window suppressed by WA_DontShowOnScreen could not provide the fresh native presentation the assertions required; fixtures now demand exposure and a fresh frame for the current source. Pixel thresholds and production renderer code were not relaxed. |
| Debug sidecar work | An introduced short-buffer prefix assumption was detected during the Debug follow-up and fixed before the final validated gate. | Bounded QByteArray::left is used; 1, 1023, 1024 and 1025-byte inputs retain their exact bytes. The corrected native suite passed. |

### Teardown and descendant ownership

The #358 product defect was confirmed in the baseline child creation/deletion order and in a debugger at 0bbe34f: TitlePage destruction could call QualityCache::flushNow after MainWindow's cache child had already died. MainWindow now explicitly destroys its page stack while the borrowed runner and cache are alive, clears its page pointers, then flushes the cache. An early destruction flag rejects reentrant admissions while native stop processing can still drain queued callbacks.

The dedicated fixture observes title destruction, verifies that both borrowed dependencies remain alive at that moment, attempts a reentrant playback-link open, and checks that the title, runner and cache are gone after window reset. Its observer disconnect guard also protects assertion-failure unwinding. Production Runner destruction remains nonblocking; production main already drains borrowed-client work while the client is alive.

The Linux desktop integration test still uses the real gio launcher and checks exact expanded arguments. It temporarily enables child-subreaper behavior, records the fixture child's own PID, and waits/reaps only that child. The strict launcher was not weakened to conceal an unowned descendant or zombie.

## Focused evidence

| Verification | Recorded result | Source / limitation |
|---|---|---|
| ASan + UBSan | Five selected suites passed; no sanitizer diagnostics. Three critical FeedRender cases also explicitly passed with no skips. | Frozen 2d820ba; Linux/offscreen; leak detection disabled. [Full scope](sanitizer-validation.md). |
| Later ASan + UBSan at 1b4a42a | Full TestPublicApiUi: 46 Qt passes (44 functions plus init/cleanup), zero failures/skips; launcher exit 0, no sanitizer diagnostics. | Three required lifecycle cases explicitly ran; actual libasan/libubsan linkage verified. Leak detection disabled. [Complete proof](latest-ui-sanitizer-validation.md). |
| Native VideoScaling | 14 passed, zero failed/skipped; launcher exit 0. | Tested predicates match workstream 179921b; one diagnostic string changed after the run, as documented in the scaling report. Integrated as e3c11e4; private XCB/Openbox and software GL. [Report](native-scaling-validation.md). |
| Native Debug PlaybackControls | 28 passed, zero failed/skipped; launcher exit 0. | Tested file hashes match 7edcd64, integrated as 405ed32; actual mpv source/track assertions. [Report](player-native-followup.md). |
| Native FeedRender focus/layout | Two selected cases passed; four Qt passes including initialization and cleanup, zero skips; launcher exit 0. | 0bbe34f, private XCB/Openbox; not the full native FeedRender suite. |
| Native installation recovery | 17 isolated cases passed, zero failures/skips; launcher exit 0. | Checked rollback, ambiguity preservation, shared locks and validation; the new suite also passed in the combined gate. |
| Pinned model streaming | Native catalogue 17 passed; Downloads 30 passed plus one existing opt-in skip; both launchers exited 0. | 2539e7b integrated as 70d2e10. [Source hashes and proof](backend-model-streaming-proof.json). |
| Real model acquisition/publication | All four compiled Hugging Face upscalers and the smallest pinned spatial graph passed exact-size/digest verification and the recorded publication/cleanup assertions. | Five graphs, 9,311,483 bytes in total. No model inference or process-RSS claim. |
| Standalone portable updater | 23 passed; one Windows-only skip; launcher exit 0. | Linux helper and refusal/rollback behavior; native Windows execution remains a separate CI claim. |
| Release contracts | 16 passed. | Mocked API and process boundaries; no release/tag/assets were published or mutated. |
| Packaging Python contracts | 46 executed: 45 passed and one Windows SystemRoot skip; zero failures/errors. | An additional 47th collected case requires native PowerShell/Inno Setup and was excluded locally, not counted as a pass. Source 5875279. |
| PE import support | Three real cross-built PE checks and two parser-format checks passed. | Cross-compiled package contracts, not native installer execution. |
| Ukrainian catalogue | Final source extraction contained 2,769 active source texts with no unfinished translations; obsolete entries were refreshed. | Translation completeness also passed in the combined CTest gate. |

Native recovery additionally exercised the production AJI validator with a small exact manifest fixture and rejection of modified bytes, unexpected inventory and ambiguous backups. A sparse 47-graph RIFE fixture with only correct sizes failed full hash validation as required. This is not evidence that a complete real RIFE distribution was restored or executed.

## Hosted CI history and Windows confirmation

The two earlier hosted matrices compiled both platforms but failed tests. The failures are part of the evidence trail:

- [Run 46328328691](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46328328691), source 2d820ba: Linux 78/81 and Windows 79/82 entries passed.
- [Run 46331622383](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46331622383), source 0bbe34f: Linux 79/82 and Windows 81/83 entries passed.

The old Windows UpdateCheck artifacts exposed only process failure, without the exact Qt assertion. A new failure-report wrapper preserves that diagnostic while respecting an explicitly supplied output path. Independent Microsoft API documentation established that Start-Process's WorkingDirectory handling is unsuitable for valid literal bracketed paths; the helper now uses ProcessStartInfo's literal path properties. The bracketed/apostrophe fixture and invalid-executable rollback case remain. See [Windows updater analysis](windows-updater-paths.md). The old failures are not retroactively attributed to a particular assertion that was never captured. The later hosted run at 1b4a42a passed TestUpdateCheck in 5.49 seconds; its two other Windows failures are analyzed in [the follow-up report](windows-ci-followup.md).

The final hosted result belongs to the exact pushed PR revision and is reported on [the PR checks page](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357/checks). This local report was assembled before that matrix completed. The workflow's sanitizer and packaged-runtime-smoke jobs are intentionally manual workflow_dispatch lanes; their skip on a PR is not a passing sanitizer/smoke result. The earlier five-suite sanitizer result and the later full PublicApiUi sanitizer result at 1b4a42a are separate source-scoped runs.

## Remaining boundaries

The #340 allowlisted HTTPS/443 and redirect-hop guards are implemented, but DNS validation is not yet bound to the actual connection. The pinned-source analysis documents HTTP/2 authority, TLS name validation, relative redirects and proxy semantics that a correct connection-level implementation must preserve. See [the specific follow-up contract](subtitle-connection-policy.md). This was the boundary of the original integration. GitHub closed #340 as Not planned for that backlog pass. The later [subtitle follow-up](subtitle-connection-policy.md) records direct address pinning and its proxy policy.

This audit does not establish a real GPU/HDR performance matrix, all-device behavior, native AI inference, all graph variants, every historical issue's acceptance scenario, or a complete multi-player concurrency proof. The software-renderer results are useful functional evidence with those limits. Historical authentication/Teams product contracts retain their qualifications in the inventory. No nightly release, release tag, real updater installation, unrelated service, or real native component store was changed by the validation work.

## Repository security settings

GitHub API inspection found dependency alerts and security-update PRs disabled. Both were enabled and independently verified on 2026-11-30: alerts GET returned204; security updates returned enabled=true and paused=false. Existing secret scanning/push protection were already enabled. The immediately empty alert list is not an exhaustive vulnerability proof after graph activation. Code-scanning returned no analysis, and main had no protection/rulesets; those remain separate policy/analysis follow-ups. [Recorded operations](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357#issuecomment-7266641104).
