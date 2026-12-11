# Repository & Engineering Guidelines (`AGENTS.md`)

## 1. Architecture & Layering Invariants

**Mikai Ja Nai** (internally `mikai`) is a single-process C++20 / Qt 6.12 desktop client and `libmpv` OpenGL video player supporting **Windows x64 (MinGW-w64)** and **Linux x64 (GCC / Clang)**. **Mikai** refers to the upstream service and public API, not the application.

Strict architectural layering is enforced by `TestLayering` (`tests/cpp/app/TestLayering.cpp`):

1. **`src/backend/` (`mikai::backend`) — Pure Domain & Network Layer:**
   - Contains `Models.hpp`, `Errors.hpp`, `Releases.hpp`, `MikaiClient.hpp`, `Json.hpp` (shared JSON accessors that range-check before converting), `Streams.hpp`, `Downloads.hpp`, `Runtime.hpp`, `Cancellation.hpp`, and `Diagnostics.hpp`.
   - **Hard Rule:** Must never `#include` any Qt GUI/Widgets headers (`QWidget`, `QImage`, `QPixmap`, `QColor`, etc.) and must never reference `src/app/`, `src/gui/`, or `src/player/`.
2. **`src/gui/` (`mikai::gui`) — Shared GUI Helpers:**
   - Lightweight Qt GUI utilities shared across `src/app/` and `src/player/`: `Clipboard.hpp`, `ImageDecode`, `XdgDesktopIntegration`, `Win32Support` (registry/`FormatMessage` helpers and the DPAPI-protected secret store the OpenSubtitles key lives in; the Unix counterpart is a 0600 file under `AppDataLocation`), `VideoDropTarget`, and `IdleInhibitor` (per-playing-surface session idle block through logind's `idle` lock, with the screen-saver interface as the fallback when logind is absent; on Windows a reference-counted `SetThreadExecutionState` block).
3. **`src/player/` (`mplayer`) — Video Surface, Shader/AI Pipelines & Compare Workstation:**
   - `src/player/core/` — Dynamic `libmpv` loader (`MpvApi`, including wakeup callbacks `mpv_set_wakeup_callback`/`mpv_wakeup`), async transport (`MpvHandle`), diagnostics (`PlaybackDiagnostics`), and OpenGL render bridge (`MpvRenderContext`, `VideoSurface`, `VideoSurfaceAnimeJanai`, `VideoSurfaceNative`). `MpvApi`, `MpvHandle`, and `PlaybackDiagnostics` are GUI-free and compiled in `mikai_native_support` so the static library graph is strictly acyclic (`mikai_backend` → `mikai_native_support` → `mikai_player` → `mikai_app`).
   - `src/player/shaders/` — `Anime4K` shader chain builder (`Anime4K.{hpp,cpp}`) and `PresetShortcuts.{hpp,cpp}`.
   - `src/player/shell/` — Player UI chrome. Presentation is now a native Qt Quick/QML window (`PlayerWindow` backed by `PlayerController` + `VideoSession`; `PipControls.qml` implements the redesigned compact PiP — auto-hide on focus/mouse leave, full-surface drag, minimal overlay — replacing legacy Widgets `PipFloat`; `ClipWindow`/`ClipController` is the native Qt Quick Clip Cut Window). Legacy Widgets chrome retained for media-information views (`MediaInformationDialog`, `MediaInformationPresentation`, `MediaInformationTree`, `MediaInformationOverview`), `PlayerDialogProcessing`, `PlayerShell`, `PlayerPopups`, `ShellWidgets`, `ShellSliders`, `ShellTheme`, `EpisodeNavButton`.
     - The player library must not include `src/app/` state. Accent and corner radius arrive as pushed tokens (`shell::setAccent`, `shell::setCornerRadius` from `ShellTheme.hpp`), seeded at startup and refreshed on appearance changes or save. `ShellTheme.cpp` holds the last pushed value.
     - Custom-painted chrome enables antialiasing, `SmoothPixmapTransform` and device-pixel-ratio scaling; icons are positioned on integer pixels.
   - `src/player/compare/` — Visual Compare Workstation (`CompareWindow`, `CompareCanvas`, `CompareGrid`, `ComparePane`, `CompareLayout`, `CompareRenderer`, `PictureMetrics`).
   - `src/player/native/` (`mplayer::native`) — Subdivided into:
     - `bundle/` (`NativeBundle`, `NativeManifest`, `NativePaths`, `NativePeImage`, `NativeRuntimeSelection`, `NativeCapabilities`, `NativePrefs`, `NativeDiagnostics`)
     - `components/` (`NativeComponentCatalog`, `NativeComponentStore`, `NativeComponentProvisioning`, `NativeComponentToolchain`, `NativeGpuProbe`, `NativePipelineSpec`, `AnimeJanaiConfig`, `AnimeJanaiRuntime`, `AnimeJanaiInstallation`, `AnimeJanaiRuntimeStore`). Private Prepared Native packs retain the `files` contract: `storedPack()` checks existence/size, `verifyPack()` re-hashes, and `trtexec` is not a declared runtime member. Standard AJI instead retains complete upstream shared packs, including `trtexec`, through `aji-runtime`; compiled `filePins` bind every shared member to the pinned index.
     - Store root resolution and cleanup live in `NativePaths`: `MIKAI_NATIVE_ROOT` → an executable-adjacent `native/` that accepts a real create → `AppLocalDataLocation/native`; trust is anchored at the store's parent. `pruneNativeStore()` runs at startup and removes only abandoned work (`scratch/` and `*.previous` older than a day, `aji-stage-*` and `*.partial` older than an hour), never an installed component, model or configuration.
     - `models/` (`NativeCatalog`, `NativeModelInventory`, `NativeModelInspect`, `NativeModelImport`, `NativeInspectedPlan`, `NativeProfiles`, `NativeRecipe`, `NativeRife`, `NativeSpatialAssets`, `NativeUserRecipes`)
     - `prepare/` (`NativeArtifactStore`, `NativeBuilder`, `NativeBuilderTools`, `NativeFrameFixture`, `NativeFrameReference`, `NativePreparationContext`, `NativePreparationPlan`, `NativePreparationReferences`, `NativePreparedPlan`, `NativeWorkLease`)
     - `status/` (`NativeFilterCommand`, `NativeMenu`, `NativePlaybackController`, `NativeStatus`, `NativeStatusConsumer`, `NativeTypes`)
4. **`src/app/` (`mikai::app`) — Application Pages, Settings, Support & Worker Dispatch:**
   - `src/app/support/` — `CrashLog`, `I18n`, `Labels`, `WindowRaisePolicy`.
   - `src/app/pages/` — `MainWindow`, `SearchPage`, `TitlePage`, `TitlePagePlayerSession`, `EpisodeGrid`.
   - `src/app/state/` — `AppearanceStore` (load/save, `currentAppearance()`, change notifier), `SettingsKeys.hpp` (the single registry of stored settings keys), `WatchHistory` (per-title `current`, `watched`, and `offsets`/`durations` keyed by episode; resume offsets below 30 s are not stored, 90 % of a known length marks the episode watched and drops its offset), `QualityCache`. QualityCache owns its own mutex. WatchHistory shares parsed state within a process, then applies pending edits to durable history under the profile lock at flush.
   - `src/app/dialogs/` — `SettingsDialog` (`settings/` tabs: General, Presets, Processing, Components, Benchmark; `settings/SettingsUi.cpp` holds the shared page stylesheet, built from named `%{…}` markers), `AnimeJanaiManagerPanel`, `ComponentStoreTab` (`ComponentStoreTabAcquisition`), `NativeAssetsPanel` (`NativeAssetsPanelWorkflow`), `NativeRifeControls`, `CoverViewer`.
   - `src/app/workers/` — `Runner` (`src/app/workers/Runner.hpp`) manages 5 dedicated `QThreadPool` queues (`shared`, `bulk`, `stream`, `image`, `transfer`) and `Runner::GuiDispatch` (`runner.post()`).

---

### Standard AJI Configuration & Model Ownership

- `AnimeJanaiConfig` and `AnimeJanaiRuntime` belong to GUI-free `mikai_native_support`; `AnimeJanaiManagerPanel` belongs to `mikai_app`. The Standard AJI manager is not the Prepared Native recipe/verification workflow and needs no optional MSVC shim build.
- Manager settings use schema v3 at `<nativeRoot>/animejanai/animejanai_manager.conf`. Custom profile IDs are `builtin_slot:<1..10>`; custom spatial model IDs are `spatial:custom:<id>`. Existing player, Compare and Benchmark consumers share `animeJanaiPresets()`.
- Standard v0.27.0 TensorRT shims and `aji-runtime.json` remain app-owned. NVIDIA dependencies live in `AJI_RUNTIME_STORE` or the upstream per-user `the-database/aji` store, retained by a live per-backend application ref. AppImage refs name the persistent image, not its transient mount. Only the upstream-managed relocation root may be a junction/symlink; pack-internal links remain forbidden. Never relax model/artifact ownership checks to accommodate this separate boundary.
- Enhanced RIFE scene detection is per-chain, experimental and off by default. Preserve it when committing editors, importing/exporting profiles and retranslating.
- Shared-store moves cannot be interrupted safely once copying starts. Normal shutdown waits for `animeJanaiRuntimeRelocationInProgress()`; Windows loaded DLLs may require a restart before moving. Runtime relocation must not move models or engines.
- Imported graphs and provenance are app-owned under `animejanai/models/custom/`; borrowed external graphs are pinned in `animejanai/models/external-models.json`. Never modify/delete the borrowed graph or require a user-made sidecar beside it.
- Enumeration reads bounded metadata, not whole-model hashes. Run import/registration/hash work on a Runner worker, honor cancellation, and validate the recorded digest before publishing SHA-named staged graphs/configuration. A missing/changed reference or missing RIFE ensemble is an explicit error, not permission to substitute another graph.
- Profile/config edits are deferred until Save; model import, registration and removal are immediate. Commit the current chain's editor values before changing slot/chain or retranslating. Failed config import must leave current edits intact.
- ONNX container validation is not tensor/operator inspection or inference proof. Architecture/scale fields are filename hints. TensorRT Static/Dynamic helpers emit the input name `input`; preserve the distinction between shape controls, raw flags and actual backend compatibility.
- **Fork loader contract (Unix):** the fork's `aji_trt` backend resolves `libnvinfer*.so` / `libcudart*.so` by bare soname when it creates its inference context, and the store is not on the process loader path. `prepareAnimeJanaiPlan` records the closure folder in `AnimeJanaiPlan::backendLibDirs` and `VideoSurfaceAnimeJanai` preloads every `.so` there with `RTLD_NOW | RTLD_GLOBAL` immediately before `vf add`. Adding an AJI stage that skips that preload fails only as the opaque `Failed to create inference context`.
- **Fork shell-safety contract (Unix):** managed v0.27.0 plans omit `trtexec-libdir`; the runtime resolves `aji-runtime.json` and emits a quoted `LD_LIBRARY_PATH` containing both runtime and builder-resource folders. Local flat imports still need `detail::shellSafeLibDir(installation.root)`: the fork composes an unquoted explicit prefix, so a raw path containing space/quote/tab fails before TensorRT starts. Engine `.build.log` files remain authoritative; see [`docs/animejanai.md`](docs/animejanai.md).
- All model/artifact writes remain subject to `NativePaths` ownership and ancestor checks. Volume roots must be recognized as ancestors without skipping filesystem-root or reparse-point checks.
- **Multi-backend store and version isolation:** each backend (`trt`, `trtrtx`, `dml`) has its own verified `install.json` under `<nativeRoot>/components/aji/<version>/<backend>/`. Managed TensorRT records also require matching shared packs, mapping and a live application ref; DirectML and local flat imports retain their local closures. Installing RTX never satisfies classic TRT. Update dispatcher/backend pins, shared indexes, graph pins and version paths together; never relabel old installations.
- **Backend selection & player fallback invariants:** Never override the user's explicit backend choice in `ComponentStoreTabAcquisition` during installation. The player's backend menu must mark uninstalled backends disabled with `"Not installed. Install it in Settings › Components."` instead of allowing the player to be switched into a broken state. On startup, `PlayerDialog` gracefully falls back to an installed backend if the stored backend is missing. See [`docs/animejanai.md`](docs/animejanai.md#7-version-upgrade-checklist--multi-backend-store-caveats).

---

### v0.2.3.1 / v0.2.3.2 player, update & API notes

- Player presentation is a native Qt Quick/QML window (`PlayerWindow`/`PlayerController`/`PipControls.qml`/`ClipWindow`); legacy Widgets `PlayerDialog`/`PipFloat` are retired from the presentation path.
- `FramePreviewService` runs an event-driven HLS/FastKeyframe preview pipeline driven by `MpvApi` wakeup callbacks (`mpv_set_wakeup_callback`/`mpv_wakeup`): lowest-resolution HLS variant routing (`previewSourceUrl` + `hls-bitrate=min`), `start=<t>` cold open, `FastKeyframe` scrubbing with post-arrival exact refinement, `vd-lavc-skipframe=nonref`, and a `HoverPreviewImageProvider` 4-frame ring buffer with sync lookup plus a 450 ms post-first-frame `prewarm()`.
- `ClipController` keeps a shared cache with sequential forward filmstrip, off-GUI 228×128 scaling, single-pass tile retry, zero-seek `ClipSizeEstimate`, and a process-wide `ClipEncodingProfile` cache.
- In-app auto-updater verifies SHA-256 (#15) with Stable/Nightly update channel switch (#16).
- Mikai Public API v1.5 Tier 1 & Tier 3 endpoints (#37); open video by URL persistent history (#41).

## 2. Cross-Platform Portability Rules (Windows MinGW64 + Linux GCC/Clang)

All user-facing features and fixes must provide equivalent behavior on **Windows and Linux**. Implement and verify both platform paths; do not silently ship a feature on only one platform. If an operating-system protocol, hardware, or unavailable dependency prevents exact parity, state the specific limitation and verification gap rather than claiming equivalence.

All application, player, native-support, and test targets must compile cleanly on both **Windows (MinGW-w64)** and **Linux (GCC/Clang)** with `-Wall -Wextra` and `QT_DISABLE_DEPRECATED_UP_TO=0x060C00`:

- **Header Case Sensitivity:** Always use lowercase `#include <windows.h>` (never `#include <Windows.h>`), guarded by `#ifdef _WIN32` or `#ifdef Q_OS_WIN`.
- **Dynamic Library Loading:**
  - `MpvApi` (`src/player/core/MpvApi.cpp`): Uses `AddDllDirectory` + `LoadLibraryExW` + `GetProcAddress` on Windows and `dlopen(RTLD_NOW | RTLD_LOCAL)` + `dlsym` on Linux.
  - `MpvRenderContext` (`src/player/core/MpvRenderContext.cpp`): Uses `wglGetProcAddress` + `opengl32.dll` on Windows and `QOpenGLContext::currentContext()->getProcAddress` + `libGL.so.1` (`dlopen`/`dlsym`) on Linux.
  - `NativeGpuProbe` (`src/player/native/components/NativeGpuProbe.cpp`): Loads `nvml.dll` from `System32` on Windows and `libnvidia-ml.so.1` / `libnvidia-ml.so` on Linux.
  - `AnimeJanaiInstallation` & `NativeBundle`: Validates x64 PE headers (`MZ` / `PE\0\0` / `0x8664`) for `.dll`/`.exe` binaries and 64-bit x86_64 ELF headers (`\x7fELF\x02\x01` / `EM_X86_64`) for `.so` / `trtexec` binaries — except that `NativeBundle::verifyInventory` PE-validates only `.dll` inventory files; `.exe`/`.so` inventory files are hash-pinned only (X-M14: the bundle module itself is PE/ELF-validated in `describeRuntime`).
- **Locale-Invariant Formatting for `libmpv`:**
  - `libmpv` requires `LC_NUMERIC` to be `"C"`. Never pass `std::to_string(double)` (which formats `,` under `uk_UA` locale) to `mpv` options or commands; always use `QString::number(value, 'f', 6).toStdString()`.

---

## 3. Threading, Cancellation & Lifetime Rules

- **Never block the GUI thread** with network I/O, archive extraction, SHA-256 hashing, or model preparation.
- **Never touch `QWidget` or construct/copy `QPointer<QWidget>` on a worker thread.** Capture `Runner::GuiDispatch post = runner_->post();` and an `std::shared_ptr<std::atomic<bool>> alive_` flag on the GUI thread before submitting work, and resolve widget pointers only inside the `post(...)` callback on the GUI thread.
- **Honor `WorkCancellationScope`:** Blocking network helpers (`MikaiClient`, `Streams::runBlocking`, `Downloads::fetchUrlBytes`, `Downloads::downloadToFile`) poll `WorkCancellationScope::cancellationRequested()` every 200 ms so `Runner::cancel()` and `Runner::shutdownAll()` unwind immediately.
- **Video Surface Painting (`src/player/core/VideoSurface.cpp`):** Must use `setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);`. `paintGL()` unconditionally invokes `render_->render(...)` to populate the backing FBO on every pass, eliminating black-frame strobing during UI repaints or focus changes. The auto-hide timer is armed on pause as well as playback.
- **Window Raise Policy & Menu Tracking (`src/app/support/WindowRaisePolicy.cpp`):** `WindowRaisePolicy::isExempt()` must exempt `Qt::Popup` and `Qt::ToolTip`. Win32 foreground activation must never be requested on popup menus, which would drop Windows mouse capture (`ReleaseCapture()`) and freeze menu interaction.
- **Engine Build Overlay (`src/player/shell/PlayerPopups.cpp`):** Keep the visible processing window above competing windows on Windows and X11 without activating it; stop stacking enforcement while hidden. Wayland compositors control stacking and cannot guarantee the same ordering.
- **Submenu Action Forwarding & Dismissal (`src/player/shell/PlayerPopups.cpp`, `src/player/compare/CompareWindow.cpp`):** `forwardChoiceLeaf` forwards nested `QAction::triggered` directly to the root menu, while receivers guard re-entrancy with `if (id.isEmpty() || id == current_) return;`. `dismissCandidateMenus()` closes all `QMenu` instances across the window tree and active popups.

---

## 4. Build, Test & Verification Commands

### Windows (MinGW64)

```bat
cmake --preset release
cmake --build --preset app --parallel 4
cmake --build --preset tests --parallel 4
ctest --test-dir build/release --output-on-failure --label-exclude mikai_tests_blob
```

The four-job examples bound peak compiler memory. Unbounded parallel test builds can exhaust compiler memory; increase the job count only when the machine has headroom.

CTest uses `mikai_test_launcher` to copy the test executable into an owned disposable directory with the required shaders, mpv library and Qt runtime/plugin paths. Merely changing CWD, application name or QSettings does **not** isolate `<applicationDir>/native`. Never run mutable probes/tests next to a populated native store or deploy test executables into the user's distribution to obtain DLLs.

Manifest-driven behaviour probes live in `probes/` and run through `probe_runner` (`probe_runner probes/` for a full run, `probe_runner --isolate --list probes/` to parse-and-list only; ctest entry `ProbeManifestsList`).

### Linux (GCC / Clang)

```bash
cmake --preset linux-release
cmake --build --preset app-linux --parallel
cmake --build --preset tests-linux --parallel
ctest --test-dir build/linux-release --output-on-failure --label-exclude mikai_tests_blob
```

A build names itself, which is how a replaced AppImage is told from an older running process: `./build/linux-release/mikai --version` prints `mikai <version> (<short-rev>[-dirty], built <UTC stamp>)` without a display, the same line is logged at startup, and `applicationVersion` carries it. A cross build that cannot read the checkout passes `-DMIKAI_BUILD_REVISION=<short-rev>`. A MinGW cross build with GCC 13 needs `-DMIKAI_DISABLE_IPO=ON`; LTO refuses this tree's duplicated weak destructor thunks, which a non-LTO link merges, and the default stays LTO elsewhere.

### Linux runtime and distribution packages

A Linux artifact never borrows the host's mpv. `MIKAI_LINUX_BUNDLE_MPV=ON` installs the pinned runtime and its private closure into `MIKAI_LINUX_MPV_INSTALL_SUBDIR` — `bin/mpv` by default, `lib/mikai/mpv` where `/usr/bin/mpv` is the distribution's file — and the compile-time module path is derived from that same directory, so the install rule and the lookup cannot drift.

The runtime must be the TLS rebuild (`packaging/mpv/build-tls-archive.sh` → `mpv-linux-x64-2026-11-15-41868e1-tls-streaming.tar.zst`): the upstream archive was configured without an FFmpeg TLS backend, so it cannot open any https URL. Configure checks `MIKAI_LINUX_MPV_TLS` from libavformat's dynamic requirements, not from the "recompile FFmpeg with openssl" text that every build contains. `libvulkan.so.1` stays in the bundle — the runtime links it, and the loader is the 1.4.363 SDK the bundle was built against. For a local rebuild, pass the digest printed by the script via `--mpv-expected-sha256` to the Arch/Debian drivers or `-DMIKAI_LINUX_MPV_EXPECTED_SHA256` to CMake directly; the default remains the published pin.

`MpvHandle` names the host CA bundle as `tls-ca-file` unless the caller set one; the bundled OpenSSL was compiled against the build distribution's paths, so Arch and Fedora would fail certificate verification without it. `MIKAI_TLS_CA_FILE` overrides the search.

Windows packaging cannot use `windeployqt.exe` (it needs Windows and crashes under wine), so the payload is assembled by name: `packaging/windows/assemble-payload.py` copies the executable, the Qt modules its import table asks for, a fixed plugin list, the MinGW runtime and the pinned `libmpv-2.dll`, then generates the Inno Setup `Source:` list from what it copied. Never replace it with a recursive glob or a deployed tree.

Distribution packages: `packaging/linux/arch-package.sh` exports `HEAD` and builds with `makepkg` (runtime archive as a `source`, `qt6-base`/`libglvnd` instead of `mpv`, runtime at `/usr/lib/mikai/mpv`).

`packaging/linux/deb-package.sh` builds inside Debian 13 with the Qt 6.12 SDK mounted at `/qt` and the runtime at `/mpv/runtime.tar.zst`; the package installs under `/usr`, ships ICU 73 beside Qt because the SDK links it, and derives `Depends` from what each shipped object can resolve through its own `$ORIGIN`/RUNPATH — a union of every shipped directory would drop a real dependency such as `libdbus-1-3`, whose copy exists only inside the mpv closure.

The Windows dev archive `mpv-dev-x86_64-*.7z` supplies `libmpv-2.dll`; the `mpv-x86_64-*.7z` CLI archive does not contain it.

### Out-of-Band CLI Tools & Manifest Verification

```bash
# Build manifest checker and bundle inspector
cmake --build build/release --target mikai_manifest_check mikai_bundle --parallel

# Without source roots this inspects metadata, not source-file integrity.
./build/release/mikai_manifest_check --sources native/manifest/sources.json --components native/manifest/components.json
```

The current rights manifest intentionally contains redistribution-blocked components, so this invocation returns **3**, not a clean approval. Without explicit `--source-root id=directory` arguments it also cannot recompute source-file digests. See the [manifest exit-code contract](native/README.md#manifest-checker-exit-codes); do not suppress these refusals or describe format-checked observation hashes as verified files.

### Running Individual Test Suites

`mikai_tests` runs its registered hermetic suites by default. The launcher accepts **one suite name per invocation**, followed by optional QTest flags. The configured CTest command is the safe default; use the launcher for a focused run rather than a test executable beside an existing native store.

Windows PowerShell example from the repository root, using the preset's Qt/MinGW paths:

```powershell
$qt = "C:/temp/qt6/6.12.0/mingw_64"
$env:PATH = "$qt/bin;C:/temp/w64dev/w64devkit/bin;$env:PATH"
.\build\release\mikai_test_launcher.exe `
    (Resolve-Path build/release/mikai_tests.exe).Path `
    (Resolve-Path shaders).Path `
    (Resolve-Path build/release/mpv/libmpv-2.dll).Path `
    "$qt/bin" "$qt/plugins" "$PWD/build/release/_test-runs" `
    TestAnimeJanaiRuntime -v2
```

Replace the final suite with `TestLayering`, `TestNativeManifest`, `TestI18n`, or another registered name as needed. Adjust the Qt/MinGW paths if the build uses a different installation. The launcher stages and removes only its own scratch tree; the test refuses a populated or unsafe executable-adjacent `native/`.

### AJI Manager UI Smoke

Build `native_settings_probe` and follow the [Windows manager smoke command](tests/fixtures/README.md#windows-manager-smoke). It exercises real Settings actions, config/profile persistence, player/Compare menus, Benchmark catalogue entries, Standard/Native visibility, and compact/wide English/Ukrainian layouts. Its JSON/screenshots are functional evidence, not native inference or throughput proof. The generated Identity ONNX and Windows test dispatcher are described in [`tests/fixtures/README.md`](tests/fixtures/README.md).

Do not launch new TensorRT builds or RIFE benchmarks merely to verify manager documentation. Native inference and performance require separate, explicitly recorded model/backend/GPU runs; see [`bench_results.md`](bench_results.md).

### Internationalization (`translations/mikai_uk.ts`)

All user-facing strings use `tr()` or `QCoreApplication::translate()`. After adding or modifying UI strings, refresh and compile the Ukrainian translation catalog:

```bash
cmake --build build/release --target update_translations release_translations
ctest --test-dir build/release --output-on-failure --label-exclude mikai_tests_blob
```
