This additional result augments the earlier captured [integration validation](validation.md).

## Latest-source ASan/UBSan validation of the window lifecycle fixes (#358)

**PASS: the complete `TestPublicApiUi` suite ran at `1b4a42a173ad7c5c55159829940b009d061ad582` with 46 Qt PASS results, 0 failures and 0 skips.** This count comprises 44 test functions plus `initTestCase` and `cleanupTestCase`. The production test launcher returned 0. No AddressSanitizer or UndefinedBehaviorSanitizer diagnostics were observed in either the raw Qt report or launcher output.

This is a separate latest-source proof for the explicit page-stack destruction, reentrant playback admission guards, and modal admission guards. The earlier sanitizer worktree pinned to `2d820ba` and its binary were left untouched. No source changes, reruns, commits, or pushes were made for this validation.

### Required lifecycle cases actually executed

| Qt test function | Observed result |
| --- | --- |
| `nativeMaintenanceDefersAutomaticSetupUntilFreshInventory` | PASS, no skip |
| `filePlayerDefersOnlyAnExplicitSetupRequestDuringMaintenance` | PASS, no skip |
| `directWindowDestructionKeepsTitleDependenciesAlive` | PASS, no skip |

The direct-destruction fixture verifies that the title finishes destruction while its borrowed Runner and QualityCache remain alive; a valid playback-link attempt from the title's destruction callback is refused; the real Components action cannot open a settings dialog during that destruction; and the title, cache and Runner are ultimately destroyed. Its borrowed-client worker-drain and assertion-failure observer-disconnection guards remain active. The two maintenance fixtures exercise fresh-inventory ordering and explicit setup-request deferral through the application's public UI routes.

### Build and execution identity

- Source: `1b4a42a173ad7c5c55159829940b009d061ad582`, a documentation descendant of production code `460e5231198fce14da6ce7b10ce04bcf71bb7b25`.
- Build: `build/audit-asan-teardown`, Ninja Debug, 2 workers, targets `mikai_tests` and `mikai_launcher_child`.
- Build result: exit 0 in 640.219 seconds.
- Qt execution: 34.515 seconds; private-display/launcher wrapper: 40.946 seconds; process exit 0.
- QtTest and Qt runtime version: 6.12.0.
- Test binary: 763305688 bytes, SHA-256 `b0d7c61300f315c6fede1b3d5f0f1c3738d587c2214bfbf65e1c3f35589bd1dd`.
- Independent `readelf -d` check confirms the test binary requires **`libasan.so.8` and `libubsan.so.1`**.
- The worktree remained clean and the seven recorded source hashes remained identical before and after execution.

Compiler flags:

```text
-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all
```

CMake configuration: `MIKAI_DISABLE_IPO=ON`, `MIKAI_LINUX_BUNDLE_MPV=OFF`, `MIKAI_WITH_NATIVE=OFF`, `MIKAI_WITH_MODEL_INSPECTION=OFF`, `MIKAI_BUILD_PROBES=ON`, `MIKAI_TEST_NATIVE_QPA=ON`. The launcher command came directly from the configured CTest entry, with only the scratch location changed to the run's private SSD directory. It executed the entire `TestPublicApiUi` suite with explicit Qt text output.

The run used a private authenticated Xvfb display and verified Openbox window manager, `QT_QPA_PLATFORM=xcb`, `MIKAI_LIVE=0`, a private D-Bus session, and distinct owned XDG config/data/cache/state/runtime and temporary directories. Launcher staging stayed on the SSD. `LIBGL_ALWAYS_SOFTWARE=1` requested software OpenGL rendering. This does **not** mean software-only decoding: system mpv's automatic decoder selection tried CUDA/VAAPI and logged `vdpau-copy` in the two playback-resume cases.

### Recorded source SHA-256 values

| File | SHA-256 |
| --- | --- |
| `src/app/pages/MainWindow.cpp` | `d0d5e0dfdace50eb35aed73283e4391be6e27bc64951ffa1922a98c5952c6130` |
| `src/app/pages/MainWindow.hpp` | `4770212977e00ee66513e5113d77da82b97307e91e15a4c8a0bd17a554cbce9e` |
| `src/app/pages/TitlePage.cpp` | `50cdfe9b7b86434889351bcbc0970b3b29ee44d35f6562f412226c1ac3847bdc` |
| `src/app/pages/TitlePagePlayerSession.cpp` | `0d79842f71d0aa6f7694bfcfc033729f2e3900d6a11d55681a962c5af77330b4` |
| `src/app/workers/Runner.cpp` | `fed9ed93a6ca49e4e734922f22ca35a5f6dc4f160378cf5ddc967507607d291d` |
| `tests/cpp/app/TestPublicApiUi.cpp` | `44137250a274cbc88a6dd8fb1e89af33cfad77a6d098fdc75cc7047fed9d0bf1` |
| `tests/cpp/app/TestPublicApiUi.hpp` | `6ba74c67002b0d3bc4d06d2fc0cffdab143ea340b4f5dc8d44e13b5fb922d41d` |

### Scope and preserved evidence

`ASAN_OPTIONS=detect_leaks=0` disables leak detection; this is **not a LeakSanitizer result**. `UBSAN_OPTIONS=print_stacktrace=1` was set. The result covers the application's instrumented Linux UI test build and the cases it executed. It makes no Windows, native inference, GPU compatibility matrix, or exhaustive lifetime-safety claim. System Qt/mpv dependencies were provided by the host. Desktop-portal/service fallback messages, deliberate fixture API warnings, and mpv decoder-fallback warnings are preserved; a passing sanitizer result does not imply warning-free runtime logs.

The finite build-and-test runner completed once. Its completion was recovered from the recorded JSON after asynchronous notification delivery was missed. Raw evidence and exact commands/environment are preserved in:

- `asan-teardown-metadata.json`: commands, environment, source/binary hashes, timings, process results, all Qt results, explicit three-case checks.
- `asan-teardown-public-api-ui.txt`: raw Qt text report.
- `asan-teardown-launcher.log`: native display/WM, production launcher, and child process result.
- `asan-teardown-configure.log` and `asan-teardown-build.log`: configure/build output.
- `asan-teardown-verification.json`: independent raw-result/linkage checks and artifact hashes.
- `asan-teardown-manifest.json`: source, binary, and evidence SHA-256 manifest.


The named evidence files and manifests are retained in the audit-owned evidence directory. Private machine paths are omitted from this public comment.
