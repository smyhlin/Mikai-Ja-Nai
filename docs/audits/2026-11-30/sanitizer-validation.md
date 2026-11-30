# Focused AddressSanitizer / UndefinedBehaviorSanitizer validation

Date: 2026-11-30. This report concerns the sparse episode ranges and shared episode-record ownership for issues #317 and #324.

## Frozen source and result

The source checkout stayed clean at `2d820ba6f5c5ea916e76a27e2caf7ff5b455301a` on `audit/2026-11-30-asan-episodes` throughout this validation. It includes the integrated sparse/shared-record change. Later player-sidecar and regression-fixture changes (`c8b2d14`, `0218ae9`) are **not** part of this sanitizer result; their native verification belongs to the subsequent integration run.

All five requested CTest suites completed successfully through `mikai_test_launcher`, sequentially. The completed run took **99.24 seconds**, returned **0**, and produced no AddressSanitizer or UndefinedBehaviorSanitizer diagnostic in the recorded process output.

| CTest entry | Result | Elapsed |
|---|---|---:|
| `mikai_tests_TestPagers` | PASS | 2.59 s |
| `mikai_tests_TestQualityCache` | PASS | 7.05 s |
| `mikai_tests_TestWatchHistory` | PASS | 53.00 s |
| `mikai_tests_TestPlaybackSelection` | PASS | 2.20 s |
| `mikai_tests_TestFeedRender` | PASS | 34.40 s |

The ordinary test driver suppresses successful per-case reports. A second, narrowly selected invocation therefore recorded the three critical Qt test cases explicitly:

| Qt test case | Result | Exercised condition |
|---|---|---|
| `TestFeedRender::aSparseMaximumEpisodeRangeBuildsOnlyVisibleSlots` | PASS | Declared `INT_MAX` total with only two actual source episodes, far jumps, final boundary, invalid overflow input, bounded visible/live placeholders. |
| `TestFeedRender::releaseSwitchesRetireTheirEpisodeRecords` | PASS | 48 release switches with deferred deletion; retained live record count returns to the actual episode count. |
| `TestFeedRender::switchingReleasePreservesAnOpenPlayerQualityRequest` | PASS | Release replacement during a delayed player lookup, followed by repeated previous/next transitions and bounded retained records. |

That explicit Qt report contains **5 passed, 0 failed, 0 skipped, 0 blacklisted**: three test cases plus initialization and cleanup. Qt execution took 4.819 seconds; the entire launcher invocation took 7.02 seconds. This confirms that the critical cases actually ran rather than passing only through a skipped suite.

## Configuration and isolation

The build used Ninja, Debug, GNU C++ 16.2.1, Qt/QtTest 6.12.0, and the system libmpv API 2 runtime (`/usr/lib/libmpv.so.2.6.0`). It built `mikai_tests` and `mikai_launcher_child` using two workers.

```sh
cmake -S . -B build/audit-asan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DMIKAI_DISABLE_IPO=ON \
  -DMIKAI_LINUX_BUNDLE_MPV=OFF \
  -DMIKAI_WITH_NATIVE=OFF \
  -DMIKAI_WITH_MODEL_INSPECTION=OFF \
  -DMIKAI_BUILD_PROBES=ON \
  -DMIKAI_TEST_NATIVE_QPA=ON \
  -DMIKAI_TEST_SCRATCH_ROOT=/mnt/EVO870/Projects/Mikai-Ja-Nai-audit-player-20261130/build/audit-asan/_isolated-runs \
  '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all'
cmake --build build/audit-asan --target mikai_tests mikai_launcher_child --parallel 2
```

Execution used `ASAN_OPTIONS=detect_leaks=0`, `UBSAN_OPTIONS=print_stacktrace=1`, `QT_QPA_PLATFORM=offscreen`, and `MIKAI_LIVE=0`. Each invocation had fresh private XDG configuration/data/cache/state/runtime directories and `TMPDIR` on the audit-owned native filesystem. A separate `dbus-run-session` was used; inherited display addresses were removed. Every executable ran through the launcher in its own staged executable directory, including its own native-store boundary. No user native store or credential directory was used.

```sh
ctest --test-dir build/audit-asan -j 1 -V --output-on-failure \
  --output-junit /tmp/mikai-audit-20261130/asan-focused-junit.xml \
  -R '^mikai_tests_(TestFeedRender|TestPagers|TestPlaybackSelection|TestQualityCache|TestWatchHistory)$'
```

The recorded metadata contains the full launcher argument list for the explicit three-case invocation, followed by `-v1 -o /tmp/mikai-audit-20261130/asan-critical-feedrender.txt,txt`.

## Initial environmental failure and correction

The first CTest attempt could not stage its executable: `/tmp` was a 24 GiB tmpfs at 100% usage, with approximately 198 MiB free, while the instrumented executable was 757,426,072 bytes. All five CTest entries failed before reaching Qt tests. This was recorded as a launcher/environment failure, not a product or sanitizer finding.

The original failure evidence was preserved. Only this audit's launcher scratch, XDG directories and temporary-file root moved to the native `/mnt/EVO870` filesystem, which had ample free space and supports the required filesystem behavior. No unrelated temporary files were deleted. The build source and sanitizer flags remained unchanged.

An earlier execution preflight also used the wrong fixture-executable location (`mikai_launcher_child` in the build root). The CMake target correctly produced `tests/fixtures/mikai_launcher_child`; correcting the harness path required no source or build change and happened before CTest execution.

Configuration also reported missing Vulkan headers and three generated HDR/frame-ID acceptance clips. These five selected suites did not require those optional acceptance assets, and the build completed successfully. This run makes no HDR acceptance or native inference claim.

## Evidence and limits

Raw evidence on the audit host is under `/tmp/mikai-audit-20261130/`:

- `asan-build.log` and `asan-build-barrier.json` — build and exact-process exit barrier.
- `asan-staging-failed.log`, `asan-staging-failed-metadata.json`, `asan-staging-failed-junit.xml` — preserved first attempt.
- `asan-focused.log`, `asan-focused-metadata.json`, `asan-focused-junit.xml` — successful five-suite run.
- `asan-critical-feedrender.txt`, `asan-critical-feedrender-launcher.log`, `asan-critical-feedrender-metadata.json` — explicit critical cases and their process result.
- `run-focused-asan.py` — isolated execution wrapper.

Leak detection was disabled to match the existing sanitizer gate. The record-count assertions exercise ownership retirement; they do not constitute a LeakSanitizer run or a proof that every possible lifecycle is leak-free. This is Linux/offscreen coverage of the specified suites, not Windows execution, native-input/fullscreen coverage, or an exhaustive sanitizer run over all application features.
