# Player and UI audit — 2026-11-30

## Scope and evidence limits

Repository: smyhlin/Mikai-Ja-Nai. Base: `811f997b39642cc258a7d818a0c131c65d4fd023`. Agent checkout: `/mnt/EVO870/Projects/Mikai-Ja-Nai-audit-player-20261130`, branch `audit/2026-11-30-player`. Commits: `4f812cbe0a3e1df65d9a6b6dcbbbf135b6c920d1` and `d1723a3`.

The complete assigned inventory is in `player-coverage.json`: 333 tracked files, 146,097 lines, SHA-256 per file, owner, coverage tier, targeted region, and syntactic risk indicators. This includes originally assigned app files subsequently delegated to issue_audit/root. Counts describe inventory, not proof of correctness. Fifteen files contain targeted fixes/regression work; thirteen received additional focused semantic reads. The remaining files received an inventory/pattern scan or are assigned to another agent. No claim is made that all 146,097 lines were deeply reviewed. GUI/backend/native sources are audited by other agents and are not completely included in this manifest.

No native builds or tests were run from this checkout by this agent; root owns centralized isolated integration testing. `git diff --check` passed before both commits. Root reported a pre-change 81-suite baseline under isolated Xvfb + kwin_x11 + software OpenGL with failures in an existing PlaybackControls variant-transition assertion and two VideoScaling rendering assertions. Sequential post-change reruns are pending. These baseline failures are not represented as new regressions or dismissed as environmental without verification. Windows, hardware GPU paths, real CDN streaming, GPU performance, and signed installer execution remain unverified here.

## Changes ready for integration

### `4f812cbe0a3e1df65d9a6b6dcbbbf135b6c920d1` — playback intent and Quick input contracts

| Issue | Confirmed fault | Implemented behavior | Regression evidence to execute |
|---|---|---|---|
| #339 | Refreshed streams reopened with resume disabled; recovery discarded position/pause. | Refresh/retry carry the visible or pending-seek playhead and pause intent; same URL recovery still reopens after an engine failure. | Existing transport test now checks paused refresh and retry at 3 seconds. LoadTransitionProbe records restoration separately from first-output latency. |
| #341 | Audio sidecars fell through to main-media replacement; Quick rejected app playback links before routing; video+sidecar batches attached before load. | Recognized audio/subtitle files attach to existing media; mixed batches choose video before sidecars and attach only for the matching loaded source epoch; exact custom scheme emits playbackLinkRequested for the app parser. | Real external audio/SAMI track loading, unchanged source/epoch, video-first mixed batch, custom-link signal and unsupported URL feedback. |
| #343 | F11 was shown in help but only F reached fullscreen. | Both keys work in main Quick view and PiP controls. | Real QML key delivery and native window state assertion. |
| #344 | Skip/resume paths bypassed the shared optimistic seek gate and stale position events snapped the timeline backward. | Timeline, skip, explicit start, restore and Continue share a gated absolute seek helper, while exact paths retain exact seeking. | Continue and skip receive stale old-position reports and preserve target position. |
| #345 | Unknown duration clamped keyboard steps to absolute zero and hid a valid elapsed clock. | Positive elapsed positions remain visible with duration zero; relative seek goes to mpv until a finite duration exists. Nonfinite samples are ignored. | Indefinite lavfi media, elapsed clock, Right key and no invented zero playhead. |
| #346 | Speed slider offered 4× though controller clamped at 2×, user dragging broke the value binding, preset chips were missing from Tab order. | Slider uses controller's 0.25–2× domain, explicit non-drag binding restoration, and a complete forward/backward focus cycle through presets/list. | Actual Quick slider drag, preset click, programmatic speed update, forward and reverse Tab traversal. |
| #347 | Replacing the temporary subtitle directory for each download deleted files still attached to mpv. | A per-controller DownloadedSubtitleStore retains unique successful files until controller destruction and uses format-sensitive suffixes where known. | Two saves remain readable; failed empty save leaves prior files intact; destruction removes all files. |
| #348 | Entering PiP synchronously changed fullscreen and overwrote restore intent; Escape omitted PiP priority. | Mark PiP active before state changes; Escape closes PiP before fullscreen and restores the prior native window state. | Native fullscreen/windowed PiP entry and Escape round trips. |
| #349 | Increasing or setting positive volume while muted left playback silent. | Positive volume explicitly unmutes, including unchanged slider value; zero preserves mute; nonfinite inputs ignored. | Real mpv mute property with same positive value, zero, and adjust-volume actions. |
| #350 | Early short duration notifications consumed history resume intent before real HLS duration arrived. | Pending intent remains until duration reaches it; queued offer validates episode token and source epoch; offer is consumed only by the matching callback. | Inject 3-second, invalid, then 1,400-second durations for a 120-second saved point; offer only after valid duration. |
| #352 | Next/previous shortcuts were absent. | N/PageDown next; Shift+N/PageUp previous; endpoints remain no-ops. Help and reserved preset keys match. | Real QML key delivery across playlist and endpoints. |
| #330 companion | Explicit playback-link offset was indistinguishable from history resume and zero could not override history. | New setEpisodeStartPoint accepts finite values >= 0 for next episode; exact direct seek, no history sheet. App wiring is owned by issue_audit. | Actual starts at 0 and 1.5 seconds despite stored history at 8 seconds, no Continue sheet. |
| #338 companion | Startup samples before answering Continue could erase a valid saved offset when the app implements sub-30-second clearing. | No episodeProgress while intent is unresolved or sheet is visible; close follows the same guard and saves the pending seek target when applicable. | Partial-duration startup and close emit no progress. App-side WatchHistory clearing is owned by issue_audit. |

Important event-order finding: VideoSession publishes duration and FILE_LOADED before video geometry establishes hasVideo. Internal history/explicit/sidecar application therefore validates source/session state rather than requiring the later public geometry flag. Public user seeks still require loaded video. A single new helper preserves this distinction.

The existing public TestPlaybackControls suite registers eight new cases; no separate test target or build registration is required. New header DownloadedSubtitleStore.hpp is header-only.

### `d1723a3` — truthful settings persistence feedback

Confirmed by the former Save flow: `saveOpenSubtitlesApiKey()` could return false, but SettingsDialog merely logged it, continued committing previews/preferences, emitted settingsSaved and displayed Saved. The typed key survived in the edit field, but the UI claimed a successful Save.

The credential write now happens before the final integration/preferences commit. Failure presents an accessible visible error, discloses that independent stores saved earlier remain saved, retains the editable draft and dialog, and permits a normal retry. Old error feedback is cleared at the next Save attempt. The low-level `saveOpenSubtitlesApiKey(empty)` path separately ignored QFile::remove failure; backend_native_audit owns that companion fix and failure test.

The added `TestPublicApiUi::openSubtitlesSaveFailureKeepsDialogEditable` redirects XDG data/config into a temporary directory before constructing Settings, checks the resolved credential path stays inside it, and uses a directory at the credential filename to force an atomic-write failure even with elevated permissions. It verifies no success signal, visible nonsecret error, retained draft, enabled Save, and successful retry after removing the directory. This fixture explicitly skips Windows because XDG redirection does not isolate Windows credential storage.

New translation sources sent to root: Next episode; Previous episode; Picture in picture; Drop a local video, subtitle or audio file, or a Mikai playback link.; The audio track could not be loaded.; Audio track attached; The OpenSubtitles API key could not be saved: %1. Existing contexts and tr() are used.

## Additional focused review without speculative code churn

- Runner: inspected pool admission, cancellation state, GUI completion and captured callback destruction. No confirmed new lifetime violation was found in the reviewed paths. NativeAssetsPanel's QPointer appears in the GUI completion, not copied by the worker body.
- Clip export: temporary output is created beside the destination; cancellation checked before publish; existing destination must be regular/non-symlink; MP4 stream validation precedes atomic rename. Reviewed both replace and no-overwrite paths. No confirmed new publish defect found.
- Compare GIF/clip: reviewed size validation, cancellation checks and QSaveFile completion. CompareWindow capture/timestamp paths guard object lifetime and source epoch across nested event loops. No additional confirmed defect found. The whole renderer/native candidate system was not fully revalidated.
- Preview service: bounded dimensions/stride, source generation invalidation, cancellation of stale captures, nonblocking mid-session shutdown and bounded exit joining were inspected. The complete decoder state machine and every host-runtime behavior were not exercised.
- mpv core: inspected source token semantics, load/geometry ordering, per-request identity structures, initial node conversion code, and async unfiltered capture state. Native/GPU portions and every call in MpvHandle are not fully audited by this agent.
- Settings: inspected language/appearance preview commit/Cancel, partial-save wording, credentials and system-integration fallible ordering. No global transaction is claimed across the independent stores.

## Independent review of root change c7a70bb

Read installer registry install/uninstall rules, XDG generated/legacy exact matching, SystemDefaultPlayer ownership/rollback path and CLI URL parsing. No new blocker found in the reviewed changes. Uninstall operations for handlers require both owner marker and exact installation command; only empty registration scaffolding is pruned; recursive removal is restricted to the precise application QSettings namespace. XDG legacy acceptance retains full-file equality and current/missing executable checks. CLI consumes one literal URL argument and invokes strict app playback-link parsing. Root's gio test exercises actual Desktop Entry expansion with spaces and Ukrainian names. Native Windows installer execution remains a validation gap; static contract checks are not a substitute for it.

## Follow-up boundaries

The strongest remaining work is validation, not more optional features: execute the modified Quick cases sequentially with native windows/real mpv, resolve any reproducible failure, test the combined TitlePage history/explicit-time/playlist wiring, and run Windows CI for newly registered URI handlers and credential behavior. Preserve the per-file tiers when describing exhaustive scope to the user. A file being listed or searched does not mean every behavior was proven correct.
