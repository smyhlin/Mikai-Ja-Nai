# Player and UI audit — 2026-11-30

## Scope and evidence limits

This report preserves its workstream snapshots. Current combined local results and separate hosted status are owned by [validation.md](validation.md).

Repository: smyhlin/Mikai-Ja-Nai. Base: `811f997b39642cc258a7d818a0c131c65d4fd023`. Commits: `1e9ddae` and `a97bc68`.

The complete assigned inventory is in `player-coverage.json`: 333 tracked files, 146,097 lines, SHA-256 per file, owner, coverage tier, targeted region, and syntactic risk indicators. This includes originally assigned app files subsequently delegated to issue_audit/root. Counts describe inventory, not proof of correctness. Fifteen files contain targeted fixes/regression work; thirteen received additional focused semantic reads. The remaining files received an inventory/pattern scan or are assigned to another agent. No claim is made that all 146,097 lines were deeply reviewed. GUI/backend/native sources are audited by other agents and are not completely included in this manifest.

The initial two implementation commits were source-reviewed and passed `git diff --check`; they were handed to root without an execution claim. Later isolated builds and native reruns are now recorded below and in [player-native-followup.md](player-native-followup.md). They do not alter the original coverage manifest or prove every file at the final integrated head.

The 81-suite baseline had PlaybackControls and VideoScaling failures. Its intended kwin_x11 window manager could not start because of an installed-library ABI mismatch, but that fact alone did not explain product behavior. Targeted reruns under verified private Openbox reproduced the scaling fixture defects and the deferred-sidecar defect, leading to specific fixes. Windows, audio output devices, hardware rendering/inference, GPU performance and signed installer execution remain outside this workstream's executed proof.

## Integrated changes

### `1e9ddae` — playback intent and Quick input contracts

| Issue | Confirmed fault | Implemented behavior | Regression coverage |
|---|---|---|---|
| #339 | Refreshed streams reopened with resume disabled; recovery discarded position/pause. | Refresh/retry carry the visible or pending-seek playhead and pause intent; same URL recovery still reopens after an engine failure. | Existing transport test now checks paused refresh and retry at 3 seconds. LoadTransitionProbe records restoration separately from first-output latency. |
| #341 | Audio sidecars fell through to main-media replacement; Quick rejected app playback links before routing; video+sidecar batches attached before load. | Recognized audio/subtitle files attach to existing media. Follow-up source binding preserves pending tracks across deferred native admission, retires them on every explicit reopen, and still requires the matching loaded epoch. Exact custom schemes route to the app parser. | Real external audio/SAMI loading; immediate drops preserve source/epoch, and attachments match the admitted source after deferred initialization. Audio-before-video mixed batches, source-reopen retirement, custom links and unsupported URLs are covered. |
| #343 | F11 was shown in help but only F reached fullscreen. | Both keys work in main Quick view and PiP controls. | Real QML key delivery and native window state assertion. |
| #344 | Skip/resume paths bypassed the shared optimistic seek gate and stale position events snapped the timeline backward. | Timeline, skip, explicit start, restore and Continue share a gated absolute seek helper, while exact paths retain exact seeking. | Continue and skip receive stale old-position reports and preserve target position. |
| #345 | Unknown duration clamped keyboard steps to absolute zero and hid a valid elapsed clock. | Positive elapsed positions remain visible with duration zero; relative seek goes to mpv until a finite duration exists. Nonfinite samples are ignored. | Committed raw H.264 fixture `unknown_duration_32x32_24fps.h264`, elapsed clock, Right key and no invented zero playhead. The earlier lavfi attempt exposed an estimated duration and was replaced. |
| #346 | Speed slider offered 4× though controller clamped at 2×, user dragging broke the value binding, preset chips were missing from Tab order. | Slider uses controller's 0.25–2× domain, explicit non-drag binding restoration, and a complete forward/backward focus cycle through presets/list. | Actual Quick slider drag, preset click, programmatic speed update, forward and reverse Tab traversal. |
| #347 | Replacing the temporary subtitle directory for each download deleted files still attached to mpv. | A per-controller DownloadedSubtitleStore retains unique successful files until destruction. Prefix detection uses bounded left(1024), including short files exposed by Debug bounds checking. | Two saves remain readable; 1/1023/1024/1025-byte payloads are preserved; empty failure leaves prior files intact; destruction removes owned files. |
| #348 | Entering PiP synchronously changed fullscreen and overwrote restore intent; Escape omitted PiP priority. | Mark PiP active before state changes; Escape closes PiP before fullscreen and restores the prior native window state. | Native fullscreen/windowed PiP entry and Escape round trips. |
| #349 | Increasing or setting positive volume while muted left playback silent. | Positive volume explicitly unmutes, including unchanged slider value; zero preserves mute; nonfinite inputs ignored. | Real mpv mute property with same positive value, zero, and adjust-volume actions. |
| #350 | Early short duration notifications consumed history resume intent before real HLS duration arrived. | Pending intent remains until duration reaches it; queued offer validates episode token and source epoch; offer is consumed only by the matching callback. | Inject 3-second, invalid, then 1,400-second durations for a 120-second saved point; offer only after valid duration. |
| #352 | Next/previous shortcuts were absent. | N/PageDown next; Shift+N/PageUp previous; endpoints remain no-ops. Help and reserved preset keys match. | Real QML key delivery across playlist and endpoints. |
| #330 companion | Explicit playback-link offset was indistinguishable from history resume and zero could not override history. | New setEpisodeStartPoint accepts finite values >= 0 for next episode; exact direct seek, no history sheet. App wiring is integrated in the catalogue change. | Actual starts at 0 and 1.5 seconds despite stored history at 8 seconds, no Continue sheet. |
| #338 companion | Startup samples before answering Continue could erase a valid saved offset when the app implements sub-30-second clearing. | No episodeProgress while intent is unresolved or sheet is visible; close follows the same guard and saves the pending seek target when applicable. | Partial-duration startup and close emit no progress. App-side WatchHistory clearing is integrated in the catalogue change. |

Important event-order finding: VideoSession publishes duration and FILE_LOADED before video geometry establishes hasVideo. Internal history/explicit/sidecar application therefore validates source/session state rather than requiring the later public geometry flag. Public user seeks still require loaded video. A single new helper preserves this distinction.

The existing public TestPlaybackControls suite registers eight new cases; no separate test target or build registration is required. New header DownloadedSubtitleStore.hpp is header-only.

### `a97bc68` — truthful settings persistence feedback

Confirmed by the former Save flow: `saveOpenSubtitlesApiKey()` could return false, but SettingsDialog merely logged it, continued committing previews/preferences, emitted settingsSaved and displayed Saved. The typed key survived in the edit field, but the UI claimed a successful Save.

The credential write now happens before the final integration/preferences commit. Failure presents an accessible visible error, discloses that independent stores saved earlier remain saved, retains the editable draft and dialog, and permits a normal retry. Old error feedback is cleared at the next Save attempt. The low-level `saveOpenSubtitlesApiKey(empty)` path separately ignored QFile::remove failure; the backend companion fix now propagates that failure and has an isolated failure test.

The added `TestPublicApiUi::openSubtitlesSaveFailureKeepsDialogEditable` redirects XDG data/config into a temporary directory before constructing Settings, checks the resolved credential path stays inside it, and uses a directory at the credential filename to force an atomic-write failure even with elevated permissions. It verifies no success signal, visible nonsecret error, retained draft, enabled Save, and successful retry after removing the directory. This fixture explicitly skips Windows because XDG redirection does not isolate Windows credential storage.

Translation sources integrated by root: Next episode; Previous episode; Picture in picture; Drop a local video, subtitle or audio file, or a Mikai playback link.; The audio track could not be loaded.; Audio track attached; The OpenSubtitles API key could not be saved: %1. Existing contexts and tr() are used.

## Additional focused review without speculative code churn

- Runner: inspected pool admission, cancellation state, GUI completion and captured callback destruction. No confirmed new lifetime violation was found in the reviewed paths. NativeAssetsPanel's QPointer appears in the GUI completion, not copied by the worker body.
- Clip export: temporary output is created beside the destination; cancellation checked before publish; existing destination must be regular/non-symlink; MP4 stream validation precedes atomic rename. Reviewed both replace and no-overwrite paths. No confirmed new publish defect found.
- Compare GIF/clip: reviewed size validation, cancellation checks and QSaveFile completion. CompareWindow capture/timestamp paths guard object lifetime and source epoch across nested event loops. No additional confirmed defect found. The whole renderer/native candidate system was not fully revalidated.
- Preview service: bounded dimensions/stride, source generation invalidation, cancellation of stale captures, nonblocking mid-session shutdown and bounded exit joining were inspected. The complete decoder state machine and every host-runtime behavior were not exercised.
- mpv core: inspected source token semantics, load/geometry ordering, per-request identity structures, initial node conversion code, and async unfiltered capture state. Native/GPU portions and every call in MpvHandle are not fully audited by this agent.
- Settings: inspected language/appearance preview commit/Cancel, partial-save wording, credentials and system-integration fallible ordering. No global transaction is claimed across the independent stores.

## Independent review of root change fe597ab

Read installer registry install/uninstall rules, XDG generated/legacy exact matching, SystemDefaultPlayer ownership/rollback path and CLI URL parsing. No new blocker found in the reviewed changes. Uninstall operations for handlers require both owner marker and exact installation command; only empty registration scaffolding is pruned; recursive removal is restricted to the precise application QSettings namespace. XDG legacy acceptance retains full-file equality and current/missing executable checks. CLI consumes one literal URL argument and invokes strict app playback-link parsing. Root's gio test exercises actual Desktop Entry expansion with spaces and Ukrainian names. Native Windows installer execution remains a validation gap; static contract checks are not a substitute for it.

## Subsequent executed evidence

| Source snapshot | Result | Scope and limits |
|---|---|---|
| Frozen `2d820ba` | Five selected ASan/UBSan suites passed; three critical episode-ownership cases explicitly ran without skips | [Sanitizer report](sanitizer-validation.md): Linux/offscreen, leak detection disabled; later player changes are outside this snapshot. |
| `0bbe34f` | Two targeted native FeedRender focus/layout cases passed; four Qt passes including initialization/cleanup, zero failures/skips | Private XCB/Openbox/software OpenGL; not the full native FeedRender suite. |
| [Workstream `179921b`, integrated as `e3c11e4`](native-scaling-validation.md) | TestVideoScaling: 14 passed, zero failed/skipped, 5.345 seconds | Mapped tool window, real presentation and fresh current-source frames; Linux software OpenGL. |
| Workstream `7edcd64`, integrated as `405ed32` | TestPlaybackControls: 28 passed, zero failed/skipped, 17.284 seconds; launcher exit 0 | Real staged mpv, Qt 6.12/GCC 16.2.1, private XCB/Openbox, Debug, `MIKAI_LIVE=0`; tested source hashes match the committed follow-up. |
| Subsequent combined/platform runs | Completed local integration and separate hosted status are recorded in [validation.md](validation.md). | A focused passing process does not establish final-head or all-platform success. |

The VideoScaling fixture originally hid its window while requiring fresh rendered frames. VideoSurface intentionally suppresses subsequent presentation for an unexposed window. The corrected fixture proves exposure/presentability, keeps the existing scaling/zoom/fit assertions, and waits for a current-source rendered frame before judging portrait output. The two original failures reproduced with a working window manager, so they were not dismissed as a missing-WM effect.

The player follow-up also reproduced and fixed #341's deferred opening: a core epoch change during initial native-context creation erased queued sidecars for the same logical source. Queue ownership now follows the admitted source URL, while explicit same-URL reopen retires old intent. Both initialization modes and both source-retirement rows passed. Debug execution separately exposed an invalid `QByteArray::first(1024)` call on short downloaded subtitles; bounded prefix inspection and four boundary sizes now pass.

A paused variant swap can retain the exact cached playhead without emitting a redundant positionChanged signal. Its fixture now checks that cached paused value and requires a notification when real playback advances, preserving the original position, pause, rate and continued-playback assertions. Production behavior was not changed to satisfy an artificial signal expectation. [The follow-up report](player-native-followup.md) preserves these intermediate failures and exact proof boundaries.

The settings failure regression still belongs to the combined PublicApiUi result. Its status-label lookup was narrowed to the General page's direct child because multiple dialog descendants use the same object name. The visible error, retry and absence-of-success assertions were retained; no broad PublicApiUi pass is inferred from the native player run.

## Follow-up boundaries

The modified Quick cases have now passed a complete isolated native Debug run. Combined local execution is recorded in [validation.md](validation.md). Broader concurrent-player/EOF/source-gap behavior, actual Windows URI/credential/update execution, and hardware-specific rendering/inference remain separate acceptance requirements. Preserve the manifest's original per-file tiers; later focused proof does not upgrade every inventory-only file to semantic or runtime coverage. [validation.md](validation.md) owns the final integrated result.
