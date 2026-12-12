# Building from source

This guide describes the repository's current CMake paths. Build outputs belong under `build/`; do not place tests or probes in a populated deployment. The project uses C++20, Qt Widgets, a player-only Qt Quick scene and a native desktop-OpenGL playback bridge shared by the player presentations.

## Platforms and prerequisites

| Target | Toolchain | Qt | Playback runtime |
|---|---|---|---|
| Windows x64 | MinGW-w64, MinGW Makefiles. CI pins the Qt kit's GCC 13.1.0; a local build uses any MinGW matching the installed Qt kit | Qt 6.12.0 `win64_mingw` kit with Core, Gui, Widgets, OpenGL, OpenGLWidgets, Network, LinguistTools, Qml, Quick and QuickControls2 | Pinned mpv DEV archive provides headers, import library and `libmpv-2.dll`; the separate CLI/updater archive is not used |
| Linux x86_64 | GCC or Clang, Unix Makefiles | Qt 6.12+ (`Core`, `Gui`, `Widgets`, `OpenGL`, `OpenGLWidgets`, `Network`, `LinguistTools`, `Qml`, `Quick`, `QuickControls2`; `Test` when probes/tests enabled) | Developer builds need libmpv 0.35+ (client API 2) headers and a `libmpv.so.2` library. Runtime may use configured host `libmpv.so.2` or the opt-in pinned private bundle |

- The `project(mikai VERSION ...)` and `find_package(Qt6 6.12 REQUIRED ...)` declarations in `CMakeLists.txt` are the authority for the version and minimum Qt; `CMakePresets.json` is schema v6 with `cmake_minimum_required(VERSION 3.25)`.
- Match the Windows compiler to the Qt kit. CI provisions the Qt MinGW toolchain with `packaging/ci/provision.py`. The package prioritizes its explicit toolchain runtime DLL inputs. Keep the compiler, Qt kit and runtime DLL set together through configure and packaging.

Both targets need a desktop OpenGL-capable environment. The player-only Qt Quick scene uses Qt's scene graph and shares the native OpenGL playback bridge; it does not add a second decoder or CPU frame-copy path. Optional AI paths require separate GPU-specific components and do not define the baseline player's requirements.

On Debian/Ubuntu, install the compiler/build tools, desktop OpenGL development headers and mpv development headers/library. Install the distribution's Qt packages only if they satisfy Qt 6.12. Otherwise use a separate Qt 6.12 kit and point CMake to that kit when configuring. Even the bundled-runtime profile still needs development headers when compiling; add the distro mpv development package, for example:

```bash
sudo apt-get install build-essential cmake qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-tools-dev-tools libgl1-mesa-dev libmpv-dev p7zip-full
```

The opt-in `-DMIKAI_LINUX_BUNDLE_MPV=ON` profile needs build-only `patchelf` to set private-library `$ORIGIN` RUNPATHs. On Debian/Ubuntu, install it when enabling that profile:

```bash
sudo apt-get install patchelf
```

- The default Linux developer configuration uses system-lib-mpv mode: it needs development headers and an ABI 2 library at configure/build time, and selects the canonical configured host `libmpv.so.2` module at runtime.
- System mode validates that module itself, not its dependency closure; the host dynamic loader and runtime dependencies remain the host's responsibility.
- Set `-DMIKAI_LINUX_BUNDLE_MPV=ON` to build against the developer headers while selecting the pinned Linux archive for runtime; this stages `libmpv` and its private dependencies under `MIKAI_LINUX_MPV_INSTALL_SUBDIR` (`bin/mpv` by default) and applies `$ORIGIN` RUNPATH to owned copies using build-time `patchelf`.
- A packaged build sets the subdirectory to a path that cannot collide with the distribution's `/usr/bin/mpv`.
- A requested bundle fails rather than silently falling back to system `libmpv`.
- Neither runtime mode removes host glibc/loader, graphics-driver (including relevant EGL/Vulkan components) or audio requirements.
- The bundled profile is not a universal/standalone Linux package.
- Linux package identity is recorded in [packaging provenance](../packaging/provenance/linux-runtime.json) and [releasing](releasing.md); neither establishes runtime usability or broad distribution portability.

- The build needs a Qt 6.12+ development kit matching the active compiler/toolchain.
- Linux package staging can optionally deploy Qt with `-DMIKAI_LINUX_DEPLOY_QT=ON`; configure fails without `patchelf`, which the Qt deployment script uses to give the copied plugins a relative RUNPATH. This option is independent of `MIKAI_LINUX_BUNDLE_MPV` and does not itself establish redistribution clearance or eliminate the host glibc, graphics and audio baseline.
- The Linux package contract resolves omitted `qt.conf` entries using Qt's documented defaults (`lib`, `plugins`, `qml`); Qt's deploy tool omits these default-valued keys. Nondefault layouts remain prefix-relative and must resolve inside the staged package.
- When Qt deployment is off, runtime Qt libraries/plugins must be provided by the host.
- Actual compatibility also depends on plugins, drivers and the selected mpv runtime.

- CMake generates `mikai-runtime-$<CONFIG>.json` with schema `mikai.runtime.bundle/1` and the selected module path, dependency root, `bundled` boolean and platform.
- CI uses this build receipt to check that its renderer smoke is pointed at the configured profile; for bundled Linux smoke, `mikai_test_launcher --mpv-runtime-dir <path>` stages the private mpv dependency closure.
- This test-launcher argument is not an application command-line option.
- The Linux CI recipe configures both `MIKAI_LINUX_BUNDLE_MPV=ON` and `MIKAI_LINUX_DEPLOY_QT=ON`; that configuration alone is not evidence of a completed build, runtime check or redistribution clearance.

- On Windows, the pinned DEV archive is `mpv-dev-x86_64-20261115-git-41868e1757.7z` (release `2026-11-15-41868e1757-addons-43698509897`, 33,296,381 bytes, SHA-256 prefix `790ec5b0371f`; full digest: `../packaging/provenance/windows-runtime.json`).
- It supplies headers, `libmpv.dll.a` and `libmpv-2.dll` (123,084,288 bytes, SHA-256 prefix `e4cecd94750a`).
- The live runtime reports `mpv v0.42.0-dev-g41868e175`; the sidecar identifies mpv source `41868e1757bea768b07b0e020aa11b9654772c22` and libass `896614fa263f9f64944f7b8650ff6806d5328c4d`.
- The same verified DEV archive supplies `ajn-mvtools.dll` and `licenses/mvtools/{LICENSE,UPSTREAM.md}`. Deploy the companion beside libmpv and preserve both notices; enhanced scene detection cannot start without it.

- CMake fetches the DEV archive or accepts a local copy through `MIKAI_DIST_MPV_ARCHIVE`, verifying the archive digest.

- The Anime4K shaders are third-party content and are not stored in this repository: `packaging/shaders/anime4k-manifest.json` pins one `bloc97/Anime4K` commit with a SHA-256 per file, and `cmake/FindOrFetchAnime4K.cmake` materialises them into `<build>/shaders` during configure through `cmake -P cmake/FetchAnime4K.cmake` (no interpreter beyond CMake). One tarball of the pinned commit is downloaded into `<build>/_dist-cache/anime4k/`; a staged tree whose pin already matches is reused with no network access, and `-DMIKAI_ANIME4K_ARCHIVE=<local tar.gz>` builds fully offline. Every staged file is digest-checked against the manifest, and the `mikai_anime4k_shaders` CTest entry re-checks the staged tree. A source checkout therefore contains no shader blobs at all; a pin bump is one `cmake -DMODE=pin -DCOMMIT=<sha> -P cmake/FetchAnime4K.cmake` run, documented in that README. See [`packaging/shaders/README.md`](../packaging/shaders/README.md).
- This is the build/runtime input; the separate CLI/updater archive is neither used nor bundled.
- The separate CLI archive, `mpv-x86_64-20261115-git-41868e1757.7z`, is 34,102,233 bytes with SHA-256 prefix `fa06b7c3f581`; its full digest is in `../packaging/provenance/windows-runtime.json`.
- It contains no libmpv DLL.

- The pinned DEV archive is not corresponding source, which remains a redistribution gate.
- The mpv DLL imports `vulkan-1.dll`, normally supplied by graphics drivers.
- Qt networking uses Schannel and the OS certificate store. libmpv's statically linked FFmpeg is a separate TLS implementation; the new DLL passed local and certificate-verified HTTPS HEVC playback. No separate OpenSSL/LibreSSL DLL is added to the Windows payload.
- A deployed Mikai Ja Nai app also needs Qt, image-format/TLS, MinGW and mpv runtime files; use the packaging path rather than copying the executable alone.

CI sets `MIKAI_TEST_NATIVE_QPA=ON`: widget-only suites stay on Qt's offscreen platform, while Quick player suites use native windows and software OpenGL. Windows uses `windows` with Qt's software renderer; Linux uses `xcb` under Xvfb with GLX and Openbox for window-state tests. The option defaults to OFF for other builds. The isolated launcher stages each test away from installed native stores.

The hover-preview integration test waits for the opening state to clear before sending timeline input, both initially and after reload. Duration metadata alone does not establish that the first frame and timeline layout are ready. `TestSkipSegments` requires presented video and a cleared opening state before exercising real seeks.

- For CI, `packaging/ci/provision.py` acquires Qt 6.12.0 for `win64_mingw` or `linux_gcc_64`.
- On Linux it uses `aqtinstall` 3.3.0. Qt Declarative and Qt Tools are part of the base kit, not optional module names; Image Formats is requested as an addon.
- On Windows it does not: aqt resolves `Updates.xml` one directory above where Qt now publishes it, so every `install-qt windows` call fails before downloading anything.
- The Windows path therefore fetches pinned Qt base, Declarative, SVG, Tools, translations, Image Formats and software OpenGL archives and the MinGW 13.1.0 toolchain, verifies each SHA-256 and size, and extracts them into the layout the installer produces; the verified list is written to `evidence/toolchain.json`. Its `softwareOpenGL` field records the renderer's directory as a JSON string. Software OpenGL is a CI runtime prerequisite, not a bundled application dependency.

Provisioning records resolved absolute SDK paths in `toolchain.json`; Windows 8.3 aliases such as `RUNNER~1` expand to their long names.

Re-derive a digest only from the same URL.

The Windows CI build also passes `-DMIKAI_DISABLE_IPO=ON`: GCC 13.1 MinGW's LTO rejects the duplicated weak destructor thunks this tree's multiple-inheritance widgets emit, and the link fails on `multiple definition` where a non-LTO link merges them. Pass the same flag by hand for a local MinGW GCC 13 build; it is the compiler version that matters, not whether the build is native or cross. `MIKAI_DISABLE_IPO=OFF` remains the default, so a newer MinGW keeps LTO.

- The Windows kit's official repository metadata identifies MinGW 13.1.0; its matching compiler package is `qt.tools.win64_mingw1310` from tool group `tools_mingw1310`.
- The corresponding Qt repository is [Qt 6.12.0 MinGW](https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6120/qt6_6120_mingw/), and the compiler is published in [Qt's MinGW 13.1.0 tools repository](https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/tools_mingw1310/).
- The pinned acquisition client is documented at [aqtinstall](https://aqtinstall.readthedocs.io/en/latest/cli.html); it retrieves Qt archives from Qt's repositories and does not provide …

## Player-only Qt Quick integration

CMake builds the reusable `Mikai.Player` QML module as the static `mikai_player_quick` target. The production `mikai` executable carries the `Mikai.App` root QML module containing `PlayerEntry.qml` through `mikai_add_player_app_module(mikai)`; the helper imports the generated static player plugin and connects that root module to `Mikai.Player`. The player module links `mikai_player`, Qt Qml, Quick and QuickControls2. An additional executable hosting `PlayerWindow` must register its own root module with the same helper and retain its module/resource registration and QML deployment scan.

`PlayerWindow` presents the existing QObject `VideoSession` through the shared `VideoRenderBridge`; use the typed `PlayerController` API. Do not add arbitrary mpv command/property access, a QWidget playback owner, a second core/decoder, or a live-frame CPU copy. Quick PiP is a compact presentation in the same window/session. Widgets remain supported for auxiliary workflows such as Clip preview, Compare and Media Information.

Qt Quick player build notes: the Quick scene is built as the static `mikai_player_quick` target carrying the `Mikai.Player` QML module; production executables register their own root module via `mikai_add_player_app_module`. Qt Declarative/Quick/QuickControls2 and the scanned QML import closure (including the Basic Controls style) are required at both build and runtime; deploying Qt libraries alone is insufficient for the player scene. Linux packaging deploys the QML import tree and a relocatable `qt.conf`.

Both Windows x64 and Linux x86_64 Qt 6.12 CI lanes build the Qt Quick player and run the full automated CTest suite (87 entries per platform in the [v0.2.5 release CI run](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/48749116020), including `TestPlaybackControls`, `TestVideoScaling`, `TestComparePipeline`, and `HoverPlaybackCanary`; Linux runs under Xvfb and Openbox with `-DMIKAI_TEST_NATIVE_QPA=ON`). Physical-desktop runtime checks and live GPU inference verification remain separate acceptance procedures (see [Release status](release-status.md)).

## Configure and build

The Windows `release` preset fixes the generator (`MinGW Makefiles`), `CMAKE_BUILD_TYPE=Release`, `MIKAI_BUILD_PROBES=ON` and `MIKAI_WITH_MODEL_INSPECTION=OFF` under `build/release`, but it deliberately does not choose a compiler or Qt: its description requires the matching MinGW/Qt tools on `PATH` and `CMAKE_PREFIX_PATH` (or `Qt6_DIR`). Configure explicitly when a workstation needs exact tool paths. In PowerShell, substitute the actual locations:

```powershell
cmake -S . -B build/release -G "MinGW Makefiles" `
  -DCMAKE_BUILD_TYPE=Release `
  -DMIKAI_DISABLE_IPO=ON `
  -DCMAKE_CXX_COMPILER="C:/path/to/mingw64/bin/g++.exe" `
  -DCMAKE_MAKE_PROGRAM="C:/path/to/mingw64/bin/mingw32-make.exe" `
  -DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.12.x/mingw_64"
cmake --build build/release --target mikai --parallel 4
```

For Linux, configure with the Linux preset (or explicit Unix Makefiles configuration):

```bash
cmake --preset linux-release
cmake --build --preset app-linux --parallel
```

The preset builds under `build/linux-release`. If Qt is not in the system CMake search path, pass `-DCMAKE_PREFIX_PATH=/path/to/Qt/6.12+` at configure time, for example with an explicit `cmake -S . -B build/linux-release -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=...` invocation. Ensure the Qt installation matches the active compiler/toolchain.

`CMakePresets.json` provides: `release`/`debug` (Windows MinGW, model inspection off), `native` (model inspection on, needs `-DORT_INCLUDE_DIR=<onnxruntime>/include`, not a public package), `linux-release`/`linux-debug`, and `linux-tsan`/`linux-asan`/`linux-ubsan` (Debug with the sanitizer flags on `CMAKE_CXX_FLAGS`). Build presets are `app`, `tests`, `app-native`, `tests-native`, `app-linux`, `tests-linux` and the three sanitizer test presets.

To build in system-libmpv mode explicitly:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.12+/gcc_64 \
  -DCMAKE_CXX_COMPILER=/path/to/Qt/6.12+/gcc_64/bin/g++ \
  -DMIKAI_LINUX_BUNDLE_MPV=OFF
cmake --build build --parallel 2 --target mikai
```

To build in pinned private-bundle mode:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.12+/gcc_64 \
  -DCMAKE_CXX_COMPILER=/path/to/Qt/6.12+/gcc_64/bin/g++ \
  -DMIKAI_LINUX_BUNDLE_MPV=ON \
  -DMIKAI_LINUX_MPV_ARCHIVE=/path/to/mpv-linux-x64-2026-11-15-41868e1-tls-streaming.tar.zst
cmake --build build --parallel 2 --target mikai
```

The pinned Linux runtime is `mpv-linux-x64-2026-11-15-41868e1-tls-streaming.tar.zst`, 43,506,313 bytes, SHA-256 prefix `ffd16f82b846`; full digest: `../packaging/provenance/linux-runtime.json`. Its mpv source is `41868e1757bea768b07b0e020aa11b9654772c22`; the live runtime reports `v0.42.0-dev-g41868e175`.

- It is produced by `packaging/mpv/build-tls-archive.sh` from the archive published at that commit: the published archive was configured without an FFmpeg TLS backend, so every https URL failed with "No protocol handler found".
- The script rebuilds the pinned FFmpeg source with `--enable-openssl`, `--enable-libplacebo` and `--enable-libx264`, replaces that library family inside the archive, and adds OpenSSL 3.0 and libx264 from the Ubuntu 22.04 baseline. It uses the matching pinned libplacebo and Vulkan headers while retaining the verified upstream libplacebo binary. Encoded Anime4K requires the libavfilter filter; display-only shader support is insufficient. The software H.264 encoder keeps processed sharing available when NVENC cannot encode the selected output.
- Everything else — the mpv fork, `ajn-mvtools.so`, libplacebo, shaderc, libass and the Vulkan loader — retains the verified upstream archive's bytes before the normal RUNPATH postprocessing.
- The companion's GPL-2.0-or-later `LICENSE` and `UPSTREAM.md` install to `share/licenses/mikai/mpv/mvtools/`.

- `release-artifacts/` is the default search location; `-DMIKAI_LINUX_MPV_ARCHIVE=` overrides it, and configure fails rather than falling back to the TLS-less archive.
- CI builds the file on demand (`packaging/ci/build.py` runs the script when it is absent); it is not committed.
- The bundle installs to `MIKAI_LINUX_MPV_INSTALL_SUBDIR` (`bin/mpv` by default, `lib/mikai/mpv` where a distribution package owns `/usr/bin/mpv`).
- The mode requires `patchelf`; requested bundle failures are fatal and never fall back to system libmpv.
- Its developer build still uses system development headers; the archive is a runtime bundle, not a Linux development SDK.

- The archive carries OpenSSL 3.0, not a CA bundle. `MpvHandle` supplies a host CA file; `MIKAI_TLS_CA_FILE` overrides discovery. A missing host trust store still prevents certificate verification.
- The prior TLS rebuild passed local and certificate-verified HTTPS HEVC decoding and scene-detector ABI 1 initialization. The streaming rebuild additionally produced H.264/AAC HLS with encoded Anime4K on the GPU and with libx264 software encoding. End-to-end native processing and browser playback are checked separately by the isolated companion fixture; these checks do not establish physical receiver or Qt fullscreen/VRR behavior.
- A rebuild of the TLS runtime is not byte-reproducible. For a local rebuild, add `-DMIKAI_LINUX_MPV_EXPECTED_SHA256=SHA256` to the configure example, replacing `SHA256` with the digest printed by `packaging/mpv/build-tls-archive.sh`. Without it, configure requires the published digest. CI likewise passes its rebuild's digest explicitly and records it in `evidence/linux-mpv-runtime.json`.
- With no digest override, an incremental build follows changes to `packaging/mpv/linux-runtime.sha256`. An explicit digest stays in effect until changed or cleared. To return to the published digest, reconfigure with `-U MIKAI_LINUX_MPV_EXPECTED_SHA256` (also clears a digest cached by an older build).
- For a verified local rebuild, the runtime receipt reports `archivePinnedRelease: false`. Configure still refuses any archive that does not match the expected digest.

`MIKAI_DIST_MPV_ARCHIVE` is Windows-only. On Linux it is rejected by CMake; Linux developer builds use system headers/library selection or the separate `MIKAI_LINUX_MPV_ARCHIVE` override. The two archive variables and their SHA checks are intentionally separate.

- Both platforms have a local `dist` target; it writes into `MIKAI_DIST_DIR` (`-DMIKAI_DIST_DIR=...`, default `<source>/dist-mikai`) and refuses a populated path rather than refreshing one.
- On Windows `dist` runs `windeployqt`, copies the pinned `libmpv-2.dll` and assembles the self-contained folder. It is developer convenience output, not a shippable package: `packaging/windows/package.ps1` stages its own payload through the generated `build/mikai-package-Release.cmake`, which includes the same `cmake/dist.cmake` with `MIKAI_PUBLIC_RELEASE` set.
- On Linux `dist` only runs the install rules into that staging tree (`packaging/linux/Stage.cmake`); it produces no archive. Use `packaging/linux/package.sh` for the tarball.
- Linux public releases must use Release configuration; `linux-release` does this for the single-config Unix Makefiles generator.
- Public Linux staging and archive commands reject optional model inspection, Native support and native distribution because their redistribution status is not established.
- These packaging restrictions do not disable those features in developer builds; native inference still requires its supported platform, external source, rights and runtime prerequisites.

```sh
cmake --build build/release --target dist
# or
cmake --build build/linux-release --target dist
```

- The base Linux archive excludes acquired AI components, models and user state; AI acquisition is separate from packaging.
- Linux Qt deployment (`MIKAI_LINUX_DEPLOY_QT`) and pinned mpv bundling (`MIKAI_LINUX_BUNDLE_MPV`) are independent build options.
- Enabling Qt deployment does not imply mpv is bundled; enabling mpv bundling does not imply Qt is deployed.
- Neither profile is a claim of universal Linux portability or cleared redistribution rights.
- The target assembles a fresh staging directory and does not wipe an existing deployment; treat its configured output as generated output, not user data.
- Packaging commands require a fresh output directory: the CI builder only creates the build directory and ensures the output parent exists, while the Windows and Linux package scripts create and populate the final output directory themselves.
- Do not point packaging output at user data, a populated release directory, or an existing deployment.
- For release artifacts, follow [Releasing](releasing.md), which uses owned staging and names the output package.

The Windows distribution assembly checks the deployable dependency set. Prioritize the matching MinGW runtime through the packager's explicit runtime DLL arguments and let its symbol-closure gate compare PE imports with deployed DLL exports. That check detected the v0.2.4.1 Windows runtime mismatch addressed by v0.2.4.2. Installer startup and removal are separate checks. [Packaging](releasing.md#windows-x64) · [Release status](release-status.md)

## Tests and probes

Testing is enabled by default through `MIKAI_BUILD_PROBES=ON` and requires Qt Test. Build and run the CTest suite from the corresponding build directory:

```powershell
cmake --build build/release --target mikai_tests --parallel 4
ctest --test-dir build/release --output-on-failure --label-exclude mikai_tests_blob
```

```bash
cmake --build build/linux-release --target mikai mikai_tests --parallel
ctest --test-dir build/linux-release --output-on-failure --label-exclude mikai_tests_blob
```

- The build includes optional probes and the `mikai_tests` target when configured with probe support.
- Some probes require real local media, a desktop session, a disposable runtime store or optional installed components.
- Do not run mutable test/probe executables beside an existing deployment or native store.
- For the repository's focused-suite launcher rules, consult [AGENTS.md](../AGENTS.md#running-individual-test-suites) when available.
- A successful build/test is not inference-performance evidence.

`mikai_test_launcher` removes only its owned disposable run directory after the child and its descendants have exited. Windows cleanup allows a one-second retry budget for sharing/lock violations, pending deletion and retiring executable images with confirmed delete access. Permission errors, readonly/reparse entries and persistent locks remain failures with the leftover path and native error. `LauncherContracts` exercises temporary and persistent file locks with a separate guardian process, plus descendant teardown. Linux retains its normal unlink semantics.

`TestAnimeJanaiRuntime` exercises watched model replacement with `QSaveFile` and direct-write fallback disabled. Open and commit failures report Qt's original filesystem error; the regression does not retry or substitute an in-place write.

Every build stamps its own identity, so two builds of the same `0.1.0` can be told apart:

```bash
./build/linux-release/mikai --version
mikai 0.1.0 (9372c03, built 2026-10-28T21:55:18Z)
```

`--version`/`-V` is answered in `src/app/main.cpp` before `QApplication` exists, so it works over ssh and without a display.

The revision comes from `git rev-parse --short HEAD` with `-dirty` when tracked files are modified, and the stamp is UTC at configure time. A cross build whose container cannot read the checkout states it instead: `-DMIKAI_BUILD_REVISION=<short-rev>`; `packaging/arch/PKGBUILD` passes it that way. Startup logs the same three values as `mikai: build <version> (<revision>, <stamp>)`, and `applicationVersion` is the shorter `<version> (<revision>)` that benchmark reports and crash logs carry.

A MinGW GCC 13 build needs `-DMIKAI_DISABLE_IPO=ON`: LTO refuses the duplicated weak destructor thunks this tree produces for a `QObject` with two bases, which a non-LTO link merges. The default stays LTO for other toolchains.

- On Unix, a desktop locale with a decimal comma can conflict with `mpv_create`'s requirement for the C numeric locale.
- After `QApplication` initializes and before workers start, the player sets `LC_NUMERIC` to `C`; direct libmpv core creation also enforces it.
- Compare rendering workers no longer change the process locale themselves.
- This does not change Qt's UI locale and addresses only the numeric-locale startup conflict, not graphics or other playback failures.

To check this on Linux, build the player and tests as above, then run the focused suite and play a known-good local video in the normal player:
```bash
ctest --test-dir build/linux-release -R '^mikai_tests_TestMpvAsync$' -V
```
- The numeric-locale test needs a usable configured libmpv runtime and an installed decimal-comma locale (`uk_UA.UTF-8`, `de_DE.UTF-8`, or `fr_FR.UTF-8`); it skips when those prerequisites are unavailable.
- The suite's CTest output alone does not distinguish a skipped case from a pass.
- For individual QTest results, use `ctest --test-dir build/linux-release -N -V -R '^mikai_tests_TestMpvAsync$'` to print the launcher command, then run that command with `-o -,txt` appended and check for skips.

### Linux desktop acceptance

On the target Linux desktop, build as above and run the focused suites from a disposable build tree, not an existing deployment:

```bash
cmake --build build/linux-release --target mikai mikai_tests --parallel
ctest --test-dir build/linux-release --output-on-failure -R '^mikai_tests_(TestMpvAsync|TestCompareGif|TestSystemIntegration|TestAnimeJanaiRuntime|TestRuntimeSelection|TestBenchmarkReport|TestFeedRender)$'
./build/linux-release/mikai
```

- In the running app, open a known-good local video with Original/processing off; no component download is needed.
- Require actual visible, moving video frames, not just a successful build, test exit code or diagnostic counters.
- Open Compare, select Original and an available Anime4K candidate, switch modes, recapture and close it during capture; verify both rendered frames and continued player playback.
- In PiP, move/resize where the desktop permits, restore the player window, and check that a window-manager close matches the close button without leaving hidden playback.
- Repeat on the intended X11 or Wayland session; Wayland compositor policy may prevent moving, resizing or keeping PiP on top.

- In Settings → Customization → General → System integration, check Save/Cancel for launch at sign-in and Open With, then check the desktop's application list/default-app settings; defaults require the user's choice.
- Undo any integrations after testing.
- In Settings → Processing and Components, verify unsupported choices are reported; on supported NVIDIA hardware with compatible fork libmpv, CUDA 13 and TensorRT 11, acquire the current official AnimeJaNai v0.22.2 API/ABI-9 runtime/model, select it explicitly and verify real processed frames on the same video.
- The current Windows DEV archive's runtime exposes ABI-9 host entrypoint markers (`aji_ingest`, `aji_infer_seq`, `aji_temporal_radius`, and peers); those are string markers in the binary, not a behaviour guarantee.
- The optional legacy `mpv-fork` source entry still identifies ABI-8 commit `63d127174d8f70336c82a22408929e2bc301edcb`; it is not the current Standard runtime. The Windows and Linux runtime source commits are recorded separately above; complete transitive corresponding-source fulfillment remains unresolved.
- Archive identity does not establish hardware operation or inference.
- The old official v0.9.0 ABI-8 pair and separately patched private MSVC AJI ABI-8 build are historical, distinct builds, not substitutes.
- Manager temporal frame count, scene threshold, upscale enable/disable and temporal-fix controls are available in Processing; v0.22.2 source maps RIFE code 4262 to regular `rife_v4.26`, not heavy RIFE, which is not inference evidence.
- The separate ~80 MB Linux encoder archive is not needed for playback, is not automatically acquired/adopted, and has unresolved FFmpeg/redistribution requirements.
- The opt-in Windows `TensorRT for RTX` backend has no Linux asset or download path: a restored or imported RTX choice must fail by name (installation reports `TensorRT for RTX is available only on Windows.`, runtime preparation `TensorRT for RTX is not available on this platform.`) and must not clamp to TensorRT or DirectML. On Windows it is acquired only after explicit user action (standard dispatcher plus the five overlay files, ~96.25 MB of archives) and is absent from the base installer and distribution; it builds engines in-process without `trtexec`.
- The pinned classic component packs stay at TensorRT 11.3 (the Windows RTX overlay carries its own TRT-RTX 1.7 runtime); upstream's 11.4 build line is a source-build fact, not a statement of the deployed runtime.
- This AI check requires a writable executable-adjacent `native/` directory; use a user-owned portable/build deployment, not a read-only system binary directory.
- A skipped or unavailable hardware check is not a pass.
- For Benchmark asset/report requirements, see the [user guide](user-guide.md#benchmarking).
- These instructions are a test plan, not a claim that the current source has passed on Linux.

## Local API credentials and state

- The app can run without an API key.
- Never embed one in source or commit `.env`; use **Settings → Application → Access** or a private local `.env`.
- Settings keep the compatibility identity `Mikai` / `Mikai Wrapper`.
- Native/model data resolves to `MIKAI_NATIVE_ROOT`, else an executable-adjacent `native/` that accepts a write, else Qt's `AppLocalDataLocation/native` — so an AppImage or a root-owned prefix keeps its store in the user's data directory rather than failing.
- Logs and crash reports are written beside the executable when that location is writable; otherwise they use Qt's `AppLocalDataLocation`.
- Do not reuse or overwrite these user-state locations as build/test staging.

On start the application removes abandoned work from that store: `scratch/` entries and `*.previous` backups older than a day, and `aji-stage-*` trees and `*.partial` copies older than an hour. Installed components, imported models and configuration are untouched; the cleanup exists so an update does not need the folder deleted by hand.

## Further references

- [Quick start & catalogue](user-guide.md).
- [Player & Compare](player-guide.md).
- [Processing & benchmarks](processing-guide.md).
- [Settings & privacy](settings-guide.md).
- [Public API reference](https://api.mikai.me/public/docs).
- [Native bundle/build documentation](../native/README.md), [MSVC native build guide](../native/build-msvc.md), and [native component manifests](../native/manifest/).
- [Benchmark results](../bench_results.md), with explicit historical workload limitations.