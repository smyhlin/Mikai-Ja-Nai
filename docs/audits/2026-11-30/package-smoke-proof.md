# Exact current Linux package: scoped runtime proof

Recorded 2026-11-30T03:16:10.278870+00:00. This check used the current successful [CI run 46340974896](https://github.com/smyhlin/Mikai-Ja-Nai/actions/runs/46340974896), Linux job `141592303085`, and artifact `15343192450` (`mikai-linux-x86_64`). It ran the existing surface probe once against the extracted shipped package. **Packaged mpv rendering passed. The stricter assertion that every Qt library used by the helper came from the package remained false.** The original strict verdict and harness exit `1` are preserved.

## Three independent results

| Gate | Observed result | Scope |
| --- | --- | --- |
| Shipped main ELF dependencies with library overrides unset | **PASS**, loader exit `0`, no missing/version errors | Main `RUNPATH=$ORIGIN/../lib` selects packaged Qt. This is loader resolution on this host, not full app startup. |
| Exact packaged mpv and FFmpeg render | **PASS**, probe exit `0`, wrapper exit `0`, `RESULT: PASS` | Emitted and process-mapped module both equal the extracted package's `bin/mpv/libmpv.so.2`; all seven required FFmpeg libraries and the XCB platform plugin came from the package. |
| Entire helper Qt closure supplied by package | **FALSE**, retained | Seven mapped Qt libraries came from the package; `libQt6OpenGLWidgets.so.6.12.0` came from `/usr/lib`. |

The private mpv ELF also passed an independent loader `--list` check with `LD_LIBRARY_PATH`, `LD_PRELOAD`, and `LD_AUDIT` unset. Its `RUNPATH=$ORIGIN` resolved the FFmpeg libraries from `bin/mpv`. Both loader checks retained raw output. The package deliberately relies on host `libstdc++` and glibc; neither check claims a self-contained operating-system closure.

## Source and artifact identity

| Identity | Value |
| --- | --- |
| PR head | `c1a51366b0ba42d7698e261cbb4cb9783834d8ad` |
| Actual CI checkout / package verification commit | `b35cd7db5c71646f617a5fedd09a67129e040cdb` |
| Identical head and synthetic-merge Git tree | `e4a5b8a7b1ac55abda9c7f7662ba9a94e1b75bff` |
| Artifact ZIP size / SHA-256 | `257137475` bytes / `65393baa50bc7125f569555bb38869c567d0e4ce594146d2fe02dcf5fbc9c150` |
| Package | `mikai-0.2.4.2-linux-x86_64.tar.gz` |
| Package size / SHA-256 | `100433934` bytes / `aa7ac3b2e9bc481b7844a20791b2b953d6d5f0e6baa2af856bfb956bb2fabdb9` |
| Actual loaded packaged libmpv SHA-256 | `9059e12bbdcd398226d6d2689bb6c142dff2cfabe4e3323ae505d21bd1ee1693` |
| Locally built helper SHA-256 | `365b9ad6bdc1b519214351495b11e969034509d803e5c7ca03e4bbc01909406c` |

The artifact API digest, downloaded ZIP, package `SHA256SUMS`, and `evidence/verification.json` matched. Verification status is `passed` and records the synthetic merge commit, as expected for this pull-request checkout. Both completed CI checkout logs independently identify that merge, whose tracked tree equals the PR head. This does not imply binaries built in different environments are byte-identical. Preparation notes that predate this merge distinction are superseded by this proof and `current-ci-source-provenance.json`.

## Why the extra host Qt library is a helper limitation

The helper's ELF directly requires QtOpenGLWidgets. `cmake/MikaiProbes.cmake` links `mpv_surface_smoke` to `mikai_player`; that library links Qt6::OpenGLWidgets, and the helper exercises `VideoSurface`, a `QOpenGLWidget`. The shipped main's direct NEEDED entries and full unoverridden loader closure do not require QtOpenGLWidgets. Its absence therefore did not reveal a main-application startup dependency failure.

A read-only inventory of **224 shipped ELF files** found one additional declaration: `plugins/designer/libqquickwidget.so` also needs QtOpenGLWidgets (plus Designer and QuickWidgets). That optional Designer plugin was absent from the main closure and the observed smoke maps. No claim is made that every optional shipped plugin has a complete dependency closure. No library was injected and no shipped ELF was patched to turn the strict gate green.

## Actual rendering evidence

The probe ran on a fresh authenticated Xvfb display with the private Openbox wrapper and a private D-Bus session. HOME, XDG config/data/cache/state/runtime, and TMPDIR pointed to owned isolated SSD directories. `MIKAI_LIVE=0`; native inference and model-inspection support were compiled OFF. Inherited user display/session and runtime-store inputs were cleared.

The probe alone received `LD_LIBRARY_PATH=<stage>/bin/mpv:<stage>/lib`, packaged Qt plugin paths, `QT_QPA_PLATFORM=xcb`, `QT_OPENGL=software`, and `LIBGL_ALWAYS_SOFTWARE=1`. These overrides apply to the rendering result, not the separate unoverridden loader checks. `/proc/<pid>/maps` snapshots at module selection and render summary, plus loader tracing, record the actual selected libraries.

```text
hasVideo=1 playing=1 contextReady=1 video=640x360 position=1.560 earlierPosition=0.240 duration=2.600
hwdec-current=no
framebuffer=640x360 picture band=640x360 at 0,0 nonblack=230400/230400 motion=36472/230400 PNG=written
RESULT: PASS
```

The PNG is **640×360**, **138,306 bytes**, SHA-256 `b2bd18d3a7425efa5a09eb7cb78593a97985b8d5ee933acd0ea40e87f8a88596`. The existing probe measured **230,400/230,400 nonblack pixels** and **36,472/230,400 changed pixels** between frames, with media position advancing from `0.240` to `1.560`. Probe duration was **4.448 seconds**; wrapper duration was **7.899 seconds**. Neither watchdog fired. Software OpenGL was requested and this generated sample reported `hwdec-current=no`; the evidence does not establish a codec or physical-GPU matrix.

## Bounded helper build and preservation

The artifact did not contain its CI probe. The existing central helper was compiled for an absolute system mpv path, so copying it would not prove packaged module selection. One separate Release build of only the existing `mpv_surface_smoke` target used **two workers**, bundling ON, IPO OFF, native/model inspection OFF, and the unchanged PR-head source tree. Configure took **2.468 seconds**; the build exited `0` in **158.033 seconds**. Exact commands and source-file hashes are in `package-smoke-proof.json`.

The original CI runtime-input archive was not included. The supported configure archive/SHA options received a transparently recorded derived tar of unchanged package `bin/mpv/*.so*` files and their shipped mvtools notices (SHA-256 `7de816535f45dcd7a7c0a2fe2a18038926c1e07c990adba53a630adcc664bcea`). This is **not** claimed to be the original pinned/upstream archive. CMake could modify only its own extracted build copies; the actual run mapped the untouched verified package. No `bundle.json` was fabricated.

All **197 initially hashed regular files** under the shipped `bin/mpv`, `lib`, and `plugins` directories remained byte-identical. The original ZIP/tar remained unchanged; the disposable extracted stage only gained the helper and its output image. Probe source remained clean. Central and both frozen sanitizer trees were untouched.

All recorded download/build/observer/probe runner PIDs had exited when checked, with no matching owned package-smoke process remaining. No unrelated process was terminated. Private display/session teardown was performed by the finite wrapper.

## Retained evidence

All files are under `/mnt/EVO870/Projects/Mikai-audit-scratch-20261130/package-smoke-c1a5136`. The primary files are `package-smoke-proof.json`, `package-smoke-manifest.json`, `smoke-verdict.json`, `loader-preflight.json`, `helper-closure-classification.json`, `shipped-libraries-before.json`, `runtime-evidence/observer.json`, both process-map snapshots, dynamic-loader logs, and `runtime-evidence/mpv_surface_smoke.png`. Raw configure/build/probe/wrapper logs and package/source provenance are retained. The manifest hashes these evidence files without overwriting the original strict verdict.

This adds scoped **post-package rendering and path evidence**. Ordinary CI already exercises the validated private build-cache mpv closure; this extra run checks the exact shipped tarball. It does not replace full application, all-plugin/QML, distribution-compatibility, hardware-decoding, or native-inference validation.

## Published evidence mirror

The [publication index](evidence-publication.json) identifies the mirrored raw records under [package-evidence](package-evidence). Large downloaded archives and generated executables remain represented by their original hashes and acquisition/source records; they are not committed to Git. Raw text logs and process maps are losslessly gzip-compressed; the publication index preserves both their original and published byte identities. The original strict verdict is available in [smoke-verdict.json](package-evidence/smoke-verdict.json).

![Observed frame from the existing packaged-mpv surface probe](package-evidence/runtime-evidence/mpv_surface_smoke.png)
