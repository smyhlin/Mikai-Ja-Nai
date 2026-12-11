# Changelog

Published changes are recorded with their downloads on the [GitHub releases page](https://github.com/smyhlin/Mikai-Ja-Nai/releases). Artifact checksums live with each release, not in the documentation.

## Unreleased (0.2.5)

- **PR #505 backlog & follow-up fixes:** Resolved 22 tracked dev issues covering unknown-duration HLS completion gating, shared upscaler download cancellation, Browse filter retention, custom install prefix layout, stale history-page races, and build-time pinned runtime hashes.
- **Casting & Mikai Web:**
  - Discover third-party Google Cast receivers (such as LG webOS TVs) whose mDNS TXT records report an unknown `cast_type`, and wait up to 30 seconds for cold receivers to launch and buffer while failing fast on receiver `ERROR`/`IDLE`.
  - Fixed a progressive HLS helper `MpvHandle` teardown deadlock (`idle=once`) when an encoder attempt fails early, and skip `h264_nvenc` in `Auto` mode when target delivery dimensions exceed `4096×4096` so `libx264` runs directly without reopening streams.
- **Player & Compare:**
  - Hide the mouse cursor alongside fullscreen chrome auto-hide.
  - Refresh the paused static frame immediately after changing AnimeJaNai models, profiles, or slots.
  - Changed **Space** peek in Compare to show **Original** (rather than Side A) consistently across **Split H**, **Split V**, **Side-by-side**, **Flicker**, and **Difference** views, including after mode switches.
- **Documentation & screenshots (`gallery-2026-12-11`):** Unified navigation headers across all user-facing guides and refreshed the 28-image desktop + Mikai Web browser screenshot gallery under [`docs/images/gallery-2026-12-11/`](docs/images/README.md).

## 0.2.4.2 — 2026-11-25

- Fixed Windows startup by packaging the matching MinGW runtime. The previous package could fail with `pthread_cond_timedwait64` missing from `libwinpthread-1.dll`.
- Added per-title favourite teams and playback links that can carry a provider, team, episode and start time.
- Added live debanding controls, Non-linear stretch, and temporary 2× playback by holding the picture.

[Release assets](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.2.4.2) · [Verification and included changes](docs/release-status.md#v0242-hotfix--windows-runtime-dll-fix--playbacksettings-hardening-261306--2026-11-25)

## 0.2.4.1 — 2026-11-24

- Aligned catalogue and team queries with the live Mikai Public API v1.5.
- Hardened playback and update worker lifetimes, watch-history persistence, and shared TensorRT runtime discovery.
- Captured the updated [catalogue and player gallery](docs/images/README.md).

[Release assets](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.2.4.1)

## 0.2.4 — 2026-11-22

- **Categories Overhaul (#94–#113, 20 issues):**
  - Replaced duplicated Include/Exclude Genre and Tag lists with unified tri-state chips (Neutral → `+ Include` → `− Exclude`) inside `FlowScrollHost` containers.
  - Added Quick Categories chip bar on the Home discovery view, decade/year preset pills, License Holders section backed by Mikai Public API v1.5 (`getLicenseHolders()`), saveable custom filter presets persisted in `QSettings`, debounced live result-count preview on the Apply button, in-dialog Clear draft action, whole-row keyboard toggling, and `Ctrl+Enter` apply.
- **Search Overhaul (#114–#133, 20 issues):**
  - Added `TitleCard` Grid/List view toggle (`360×140` cards in `FlowScrollHost`), Active Filter chip strip with per-chip `×` removal and compact `Clear all`, dedicated full-width Format pill bar, Sort & Asc/Desc toolbar, compact `RangePager` with page-size selector (`20 / 36 / 50 / page`), search autocomplete/history suggestions, skeleton loading cards, and themed empty/error states.
  - Cleaned up the top search bar keycap to `Ctrl+K` (removed stray return arrow) and fixed `Filters (N)` sidebar badge to count only active filter criteria.
- **Teams Overhaul (#134–#153, 20 issues):**
  - Elevated the Teams picker into a spacious `settingsCard`-styled Teams Directory with debounced search, Voice (`haveVoice`) and Subtitles (`haveSubs`) toggles, Sort & Asc/Desc controls, persistent Selected teams chip strip with `Clear selected`, infinite-scroll auto-loading, and keyboard shortcuts / `QAccessible` announcements.
  - Redesigned the Team Profile header as a structured hero card with monogram badge, `Teams › Team Name` breadcrumb, horizontal social/website/donate links, locale-aware view/anime counts, in-team search/sort/format filtering, localized Ukrainian Posters gallery (`getUaPosters()`), and clickable `Teams:` profile pills on `TitlePage`.
- **UI/UX Polish, Scrolling & Bug Fixes:**
  - Fixed `TitleCard` grid squashing (`sizeHint`/`minimumSizeHint` now return `360×140`), `TitlePage` episode-grid overlap when pagination is hidden (`fitEpisodeSection()` accounts for `episodeJump`, `subpageHost`, `grid`, and `filters`), `Provider` tab height (`32px`), sidebar bottom button parity (`Check for updates` + centered `Open video` menu indicator), and `RangePager` control alignment.
  - Removed duplicate bottom fullscreen buttons from `PlayerControls.qml` (which referenced a missing `"compress"` icon); fullscreen remains in the top window controls (`PlayerView.qml`).
  - Improved vertical wheel scrolling across Home (`discoveryScroll_`), Search Grid (`resultsGridScroll_`), and `TitlePage` (`singleStep = 48`, crisp `120px/notch` wheel forwarding over carousels and feed rows).
  - Replaced remaining literal `(s)` plural strings across `SearchPage`, `TitlePage`, `TitleCard`, and Settings/Components panels with proper singular/plural forms.
  - Refreshed `0.2.4` captures under `docs/images/gallery-2026-11-22/` and updated documentation and Linux AppStream metainfo.

## 0.2.3.2 — 2026-11-21

- Overhaul hover preview & Clip Cut Window preload pipeline (#43–#48):
  - `FramePreviewService` becomes event-driven through `MpvApi`'s `mpv_set_wakeup_callback`/`mpv_wakeup` instead of polling; lowest-resolution HLS variant routing via `previewSourceUrl` + `hls-bitrate=min`, `start=<t>` cold open, `FastKeyframe` scrubbing with post-arrival exact refinement, `vd-lavc-skipframe=nonref`.
  - `HoverPreviewImageProvider` 4-frame ring buffer with sync lookup plus a 450 ms post-first-frame `prewarm()`.
  - `ClipController` shared cache with sequential forward filmstrip, off-GUI 228×128 scaling, single-pass tile retry, zero-seek `ClipSizeEstimate`, and a process-wide `ClipEncodingProfile` cache.
- Documentation gallery refreshed under `docs/images/gallery-2026-11-21/` (catalogue, filters, title page, player, hover preview, settings, PiP, clip, compare, media info).

## 0.2.3.1 — 2026-11-21

- SHA-256 verified in-app auto-updater (#15) and Stable/Nightly update channel switch (#16).
- Mikai Public API v1.5 Tier 1 & Tier 3 endpoints (#37); open video by URL persistent history (#41).
- Redesigned compact PiP (`PipControls.qml`: auto-hide on focus/mouse leave, full-surface drag, minimal overlay).
- Player presentation is a native Qt Quick/QML window (`PlayerWindow`/`PlayerController`/`ClipWindow`) retaining the C++ playback engine; Clip opens in its own Quick window. Compare, Media Information, Settings and Components use Widgets.
- Security/stability fixes (#27–#42).
- Qt Quick/QML hover preview & clip preload pipeline foundations; `MpvApi` wakeup callbacks.

## 0.2.3

This release introduces the player-only Qt Quick/QML frontend while retaining the C++ playback engine and Widgets application pages.

- Notify about newer stable GitHub releases at startup or on demand, with an option to disable startup checks or suppress a particular version. Updates are not downloaded or installed automatically.

- Fix a fatal QML lifetime error when closing an episode player: the player is disposed after the close-button handler returns, leaving the title page open.
- Update the pinned Windows and Linux mpv forks to the November 11/12 releases, deploy the enhanced-scene companion and its notices, and retain HTTPS support through the Linux FFmpeg TLS rebuild.
- Restore Quick probe/test compilation and derive QML tooling imports from the player module target without replacing deployment-owned `qt.conf`.

- Adopt AnimeJaNai 3.11.0 models and v0.27.0 ABI-9 shims on Windows and Linux, with pinned runtime-2 dependencies and explicit refusal of unsupported pre-SM-7.5 classic TensorRT GPUs.
- Use aji-runtime v0.2.1 for shared TensorRT packs, live application references, bounded downloads and unchanged-file reuse after archive repacking. Add Components storage relocation without moving models or engine caches; normal shutdown waits for an active relink.
- Add experimental enhanced RIFE scene detection per chain, off by default, preserving edits through slot changes and language switches.
- Replace the Widgets clip editor with a native Qt Quick window: GPU-presented independent preview, QML filmstrip and short-selection move grip, live theme tokens, asynchronous save/overwrite dialogs and the existing source-bound atomic MP4 exporter.
- Add a Cut moment editor for selecting, previewing and exporting a short MP4:
  - Rebuilt as a token-driven filmstrip sheet bounded to ±2 minutes around the current playback anchor.
  - Preview playhead moves independently of selection boundaries and can be scrubbed before, on top of, and after the clip; preview playback loops within the selection.
  - Preview audio is enabled by default with a dedicated mute button (`M`).
  - Estimate MP4 size in C++ from decoded clip samples, source frame rate, exact output geometry and the actual H.264/MPEG-4 export profile. Show an uncalibrated range with MP4/audio overhead instead of scaling the source bitrate; no Python, ffprobe or trial encoding.
  - Transport discs follow the global corner radius, preset chips share a uniform 52 px width with tabular numerals (`tnum`), and preset chips hide responsively below 700 px width.
- Overhaul Compare quality workstation for native AnimeJaNai models:
  - Replay models from the real source through an isolated core using the player's decoder (`nvdec`/`d3d11`) and filter string verbatim without format normalisers or loop filters.
  - Frame-step to the held timestamp rather than reloading the source, preserving configured stage instances and ring depth.
  - Render offscreen strictly on `MPV_RENDER_UPDATE_FRAME` without advanced control to eliminate timer-driven stale frame presentation.
  - Enforce delivery evidence: `video-out-params` must match the stage's configured output geometry and a frame must be presented post-reconfiguration.
  - Add `PictureMetrics` with scale-normalized reference detail (measured on copies normalized to ≤1024 px) to prevent 4× models from false flat-frame refusal, plus low-contrast and blank model refusals.
  - Write comparison stills off the GUI thread on worker pools, and verify read-backs against presented frames via `screenshot-raw` (`bgr0`) oracle.
- Modernize Settings and Components management:
  - Settings Save button commits preferences immediately without closing the dialog, providing an inline "Saved" acknowledgement.
  - Components tab features a compact top toolbar under the backend dropdown with a tri-state "Select all" checkbox, live selection counter, ghost "Verify", and "Install selected" (demoted from primary save-like styling, disabled when 0 items selected).
  - Obsolete "Refresh" and "Install local runtime..." buttons and manual import paths removed; acquisition "Cancel" appears only while active.
  - Components backend dropdown immediately stores the global engine (`player/animejanai/backend`), which the Benchmark tab toolbar reflects and follows; release inventory scanning latch on executor rebinding.
- Fix player startup by removing an unsupported Qt Quick accessibility property from the speed slider.
- Player and discovery enhancements:
  - Replace the player presentation with a native Qt Quick window and QML scene backed by a C++ `PlayerController` and the existing `VideoSession`; PiP changes the presentation of that same window/session rather than reopening media or creating another decoder. Playback and renderer lifetime remain in the player core, while Clip opens in its own Quick window. Compare, Media Information, Settings and Components use Widgets.
  - Keep frame composition tied to the live session and its current render target across window changes; stale media/session work is rejected rather than applied to a replacement source.
  - Replace stock `QMessageBox` resume playback prompt with a custom themed dialog matching app design tokens.
  - Remove vertical scrollbar from discovery feed for clean full-width display; vertical scrolling supported via mouse wheel and explicit Alt + mouse wheel.
  - Group processing controls into Restore, Upscale and Interpolation; improve Anime4K shader selection.
  - Remove the duplicate fullscreen button from the bottom player controls and place the top-right window buttons on a themed surface for visibility over video.
  - Separate the episode-list control from the video information chip and make its list compact, opaque and focused on the current episode.
  - Anchor timeline frame previews above the hovered position, keeping them inside the player and preserving the frame's aspect ratio.
  - Give picture-menu actions consistent, descriptive icons, including local-file actions and video scaling.
  - Keep scaling selection indicators synchronized between the picture menu and player settings, with a distinct checkmark for the active choice.
  - Capture comparisons from the Qt Quick player's visible video frame without requiring an unrelated retained transition image.
  - Distinguish TensorRT engine compilation from cached-engine warm-up, display the elapsed time correctly, and wait for background preparation to finish before reporting a configured stage; never infer processing dimensions from an unobserved plan.
  - Fix keyboard activation in track selectors, picture-in-picture timeline previews and their dismissal, local file drops, icon alignment, and the completed preparation progress indicator.
  - Refresh the player speed, quality and scaling flyout with live appearance colors and corner radii.
  - Restore right-click access to the picture menu and enable the clip control when video becomes available.
  - Refine antialias settings controls, make episode buttons more compact and remove the redundant Episodes button from the title hero.
  - An earlier focused Windows production-player smoke passed 87 checks covering fullscreen auto-hide/wake, nested hover menus, click containment, fixture playback and close/reopen. The later QML-audit probe passed 157 requirements; its black-frame instrumentation was unavailable. Linux and broad workflow verification remain open.

### Safety, lifetime and playback correctness

- Contain archive extraction: both the `tar` and 7-Zip paths list entries before extracting and refuse `..`, absolute and drive-letter entries and symlink entries, instead of trusting the archive. Digest and size verification of the downloaded archive is unchanged.
- Allow only `http`, `https`, `file` and local paths for `--open-video`; other schemes are a usage error. `--frame-timing-log` validates that its parent directory exists and is writable before timing logging is enabled.
- Move the OpenSubtitles key out of plaintext settings into a store in the app-data folder — Windows DPAPI, a user-only-readable file elsewhere — with a one-time migration that deletes the legacy value. A `.env` file in the current working directory is no longer read.
- Redact credential-bearing URLs from every embed exception in the streams layer, and wait interruptibly during retry backoff instead of sleeping, so cancellation unwinds promptly.
- Range-check JSON numbers before conversion in the client, the models and native playback assembly; validate and percent-encode external-link identifiers. Out-of-range values are refused with one warning instead of being truncated by a cast.
- Guard watch history and the quality cache with one mutex per store, keep load+mutate+save a single critical section, warn once on a corrupt cache blob instead of discarding it silently, and trim deterministically oldest-first with millisecond timestamps.
- Own player sessions by value and look them up by stable id; observe dialogs weakly. Subtitle search and download workers now capture their shared slot and cancellation flag, removing a use-after-free and a compile-time capture defect.
- Cancel the Compare still writer through an atomic only, guard the native provisioner slot with a mutex, bound the runner's shutdown drain with a per-pool timeout instead of blocking forever, and drop GUI callbacks once `QCoreApplication` is gone rather than running them off the GUI thread.
- Degrade instead of aborting when an OpenGL context is lost during render-context release; delete the duplicate context resolvers and sixteen dead GL entry points; refuse `advancedControl` without an update callback instead of silently downgrading.
- Windows: inhibit display and system sleep while a surface is playing, and bound DXGI adapter enumeration with per-adapter failure reporting. Guessed shader-model inference is removed — an unmeasured SM stays unknown instead of being reported as a device capability.
- Drive end-of-file auto-advance from the player host.

### Interface

- Keep open player menus above the playback controls and switch enhancement submenus immediately on hover.
- Show the player's centre spinner while a source opens, so the wait for the first frame is a visible state instead of a bare black window.
- Keep the player's chrome on screen while the viewer reads a tooltip or rests the pointer on it, instead of auto-hiding the chip underneath its own explanation.
- Keep backend remarks out of the player's status chip: the "RTX builds the engine in-process, so `--skipInference` is not used" detail now lives in the chip's and the engine row's tooltip instead of widening a line read over the picture.
- Split the Components action bar into a selection row and an action row so the page fits the minimum dialog width in both languages.
- Promote the backend display for an RTX GPU only when nothing is stored; the stored explicit choice is never overwritten by the promotion.
- Fit Compare selector badges against the laid-out slot instead of the pre-layout button width, which had elided `A (Fast)` to `B · A (…` before the canvas was shown.
- Build the settings stylesheet from named `%{…}` markers instead of a positional 52-call `.arg()` chain, so adding or removing a value cannot shift every later one.
- Render the native cache from the snapshot delivered by the worker; enumeration and hashing no longer run on the GUI thread during refresh.

### Internal cleanup

- Delete the dead `MpvApi::module()` accessor, the unused `MpvHandle` synchronous setters, the unwired ClipSheet widget and its probe, and five render-only status reasons.
- Share one implementation of the mpv number helper, frame fitting, `theme::repolish`, `native::hashFile`, JSON reading, the MSVC native tool helpers and the Compare layout helpers; move the stylesheet into `SettingsUi.cpp` and the settings keys into `SettingsKeys.hpp`.
- Make the idle-inhibitor owner list unbounded, and add `TestWin32Support`, `TestCrashLog` and `TestJson` suites covering the registry and secret-store helpers, the crash-log contract, and the range-checked JSON accessors.

### Build and CI

- Fix the Linux lane's TLS gate: it now checks `libavformat`'s real `NEEDED` TLS dependency instead of the warning string every FFmpeg build contains, which had rejected every correct rebuild.
- Stage the toolchain MinGW runtime next to the Windows test child and prepend its bin directory to the child `PATH`, so tests and their grandchildren stop dying with `0xc0000139` against Git's runtime.
- Install the pinned Vulkan Runtime during Windows provisioning; `libmpv-2.dll` imports the loader, and the app refuses a module whose system driver is missing.
- Refuse the hover canary before the first paint when the context cannot be created or is older than mpv requires, instead of crashing in `QOpenGLWidget`'s first paint.
- Fix the base CI regressions: benchmark filter selection loss, settings page overflow, the stale `Save` probe contract, the component progress bar against a real closure record, and `IN_LIST` in `cmake -P` script mode.

The historical verification for these audit changes is recorded in [release status](docs/release-status.md#audit-remediation-consolidated--2026-11-11): `022c98c` compiled on Windows and produced review artifacts, but its individual audit changes were not exercised by the QtTest suites. Later focused checks and current blockers are recorded separately in the [application state](docs/release-status.md#application-state--2026-11-13).

## 0.2.1 — 2026-11-07

- Keep test fixtures in their disposable native store even when `MIKAI_NATIVE_ROOT` is set; direct test runs refuse a different or populated store.
- Reject component records and files redirected through symlinks or reparse points, and refuse RIFE graphs whose size changes during inspection.
- Interrupt stream-retry backoff promptly when work is cancelled; preserve an open player's pending quality request when changing releases.
- Keep AnimeJaNai preset data alive during preparation, propagate native stage-validation failures, validate unknown presets before inspecting the runtime, and restore the previous hardware decoder after an attached filter fails.
- Make the recursive mpv reply type compile with Clang and libstdc++ without changing its owned-copy semantics.
- Preserve media-information selections across normalized line breaks, re-fit Compare selector labels on resize, and translate previously unextracted native diagnostics.

- Make title details interactive: open the cover, copy titles, jump to episodes, and browse matching formats, statuses, studios, genres or tags.

- Highlight title-page external links with the selected accent glow on hover.

- Keep the engine-build window above competing topmost windows even when the application is inactive, without activating it.

- Default video scaling to native aspect ratio, including fullscreen; reset older scaling-mode preferences once so existing installations also start in Native.

- Rework title and episode selection: provider/release controls, bounded episode ranges and pages, protected scrolling, non-clipping actions, and provider-reported episode classifications shown with a color key.
- Bring title, release, provider, genre and player controls into line with shared app sizing, antialiasing and corner-radius rules; refine the title hero hierarchy.
- Add OpenSubtitles API-key settings and a registration link. Local subtitle files can be selected or dropped onto network streams; the drag overlay identifies subtitle, audio and video actions correctly. External audio remains local-video-only.
- Make the sidebar brand open the project’s GitHub page.
- Add pinned Anime4K shader assets and optional upscaler models to the component workflow and player processing choices; improve Compare frame handling for sources that reject a second decode.

## 0.2.0 — Rendering, RTX and MoonAnime update

- Update Standard AnimeJaNai to v0.22.2 and add opt-in TensorRT for RTX on Windows: verified dispatcher/runtime acquisition, in-process engine builds, separate engine/JIT caches, NVDEC, player/Compare/Benchmark selection and explicit refusal of backend substitution. Keep the classic Linux runtime; upstream publishes no Linux RTX binary.
- Show the Windows setup Welcome page and offer an explicit update or repair for registered installations, including builds sharing the same version number.
- Repair Linux AppImage staging: pass `DESTDIR` through CMake's environment launcher and accept both supported Qt platform-plugin layouts.

- Correct disabled-state detection for retained Linux desktop entries, and safely refresh or remove stale owned entries.
- Add opt-in presentation profiling and a cross-process focus/composition probe.
- Retire Runner work and dispatch references without destroying thread pools on their own workers.
- Preserve PQ/BT.2020 and BT.709 frame metadata in generated acceptance media.
- Show the installed component inventory as soon as Settings opens instead of waiting for a manual Refresh.

- Offer MoonAnime opening, ending and recap skips, with accent-tinted timeline ranges.
- Show frame previews and segment labels on timeline hover.
- Keep identical hover requests in flight instead of restarting their decode; ignore late replies after the current request finishes or is refused.
- Initialize video-scaling captions on the first Settings display and retain native combo-box arrows.
- Synchronize player chrome with native fullscreen/windowed state changes.
- Resize and right-anchor PiP clock labels when their text changes so the remaining time is not clipped.
- Update advertised API quota estimates to 299 requests/minute without a key and 599 with an API key; server quota headers remain authoritative.
- Add a responsive Home/Filters/Teams sidebar with matching Open video, Shortcuts and Settings rows at the bottom and an icon rail at compact widths; keep search and RPM in a single toolbar.
- Let Home headings scroll with the feeds, reserve a scrollbar gutter and page carousels by the visible card count without diverting vertical scrolling.
- Play MoonAnime again after the provider replaced its HLS master with a labelled list of direct per-quality media URLs: resolve those entries as the quality ladder, keep the legacy playlist shape working, and stop reporting a playable episode as having no source.
- Prefer MoonAnime when that provider is present; an explicit choice still wins, and a title without it keeps its first provider.
- Keep a presented picture across source changes and ordinary chrome repaints instead of clearing to black. A chrome-only repaint no longer consumes an armed presentation slot.
- Keep cached controls pixel-stable when neighboring controls hide at fractional display scales. Remove the experimental shared chrome sheets and retain the 8 MiB per-list cache budget.
- Render the interface at the display's own pixel grid: theme and player glyphs are painted vectors rasterised at the painter's device ratio instead of font characters or preloaded 1×/2×/3× bitmaps, the search field's **Enter** keycap paints its frame and return arrow in one antialiased pass and fills the caption as glyph outlines so it cannot pick up coloured subpixel fringes, artwork corners follow each surface's own radius with an antialiased alpha ramp, cached player chrome blits one texel per pixel within its 8 MiB budget, and rounded video and picture-in-picture corners are alpha coverage patches instead of a one-bit window mask. No global FXAA/TAA/MSAA and no change to raw frame capture, Compare's Nearest Neighbor filter or exported frames.
- Show "Preparing enhancement — playback paused" while an engine build holds playback, and "Finishing enhancement…" if closing that player takes more than a third of a second. The close wait is bounded at two seconds; if the native stop has not acknowledged by then, the close continues and the abandonment is logged.
- Add **Video scaling** after HDR playback: Fit, Fill, Stretch, 16:9, 4:3, original size, zoom, upscaler and downscaler. The first five modes are quick switches in the player settings flyout. PiP follows the display policy; Compare forces Fit while it owns the picture. Paused changes redraw after the asynchronous option writes complete. Windows framebuffer geometry and real Settings, live Fill/Fit, hover-preview and PiP screenshots are recorded; Linux pixel verification remains deferred.

## 0.1.0 — Player and usability update

The [update release](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.1.0-update-20261101) covers the title-page redesign, player volume and seeking fixes, Compare exports, appearance settings, packaging and benchmark fixes, and AnimeJaNai diagnostics.

## 0.1.0 — First public build

The [first release](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.1.0) introduced the Qt desktop client, libmpv player, optional processing, Compare workstation and Windows/Linux packages.

For implementation details, see the [architecture](docs/architecture.md), [player guide](docs/player-guide.md), [processing guide](docs/processing-guide.md) and [AnimeJaNai troubleshooting](docs/animejanai.md). Historical verification and open limitations are recorded in [release status](docs/release-status.md) and [redistribution evidence](docs/redistribution.md).
