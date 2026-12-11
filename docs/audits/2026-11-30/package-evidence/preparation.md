# Exact packaged Linux runtime smoke — preparation

Status: **prepared, not executed**. Awaiting the exact Linux artifact ID from run **46340974896**, source **c1a51366b0ba42d7698e261cbb4cb9783834d8ad**, expected artifact **mikai-linux-x86_64** and package **mikai-0.2.4.2-linux-x86_64.tar.gz**. No archive has been acquired and no new build or smoke has started.

## Confirmed scope and compatibility

The ordinary CI renderer smoke already uses the validated bundled libmpv extraction closure. The extra check targets the actual delivered tarball after packaging, including its RUNPATHs, Qt libraries and plugins. It is not accurately described as merely replacing a system libmpv smoke.

The existing central Release build at145a2d3 is source-compatible with c1a5136: their delta is documentation only. However its probe was compiled with MIKAI_LINUX_BUNDLE_MPV=OFF and an absolute system module path. Copying it beside packaged mpv and changing LD_LIBRARY_PATH would not change that absolute selection. ProbeRuntime reads MIKAI_PROBE_BUNDLE only for a strictly valid manifest; the package's mpv directory is not automatically such a bundle. No manifest will be invented.

Use a matching bundled CI probe if the current artifact contains one. Otherwise root authorized one separate configure/build of the existing mpv_surface_smoke target with bundling ON. The source and build will be separate owned SSD paths; central and frozen ASan builds remain untouched. The runtime input must be tied to the current verified package. If the original CI input archive is absent, an owned transport archive may contain only unchanged verified bin/mpv libraries plus the shipped mvtools notices, recorded under its own SHA-256 and never represented as the upstream/pinned input.

The host probe requires Qt_6.12, GLIBCXX_3.4.31, CXXABI_1.3.15 and GLIBC_2.38. Before main execution, compare its required ELF versions with the first-selected packaged libraries and record a dynamic-loader --list result. An incompatibility introduced by the host-built probe is a host/probe ABI limitation, not evidence that the packaged application fails.

## Planned isolated execution

Owned root: /mnt/EVO870/Projects/Mikai-audit-scratch-20261130/package-smoke-c1a5136. Every run gets fresh config/data/cache/state/runtime/temp/home directories. Inherited display, Qt/plugin/runtime overrides and credential inputs are cleared. The existing private Openbox wrapper creates a fresh authenticated Xvfb display and verifies its WM. Package libraries are scoped only to the probe child, never to the WM or supervision tools.

Equivalent child command, after the artifact and probe are verified (stage/evidence are owned paths, not shell-global system variables):

```text
python3 /tmp/mikai-audit-20261130/portable-openbox/with-private-openbox.py --
  dbus-run-session -- env
  LD_LIBRARY_PATH=<stage>/bin/mpv:<stage>/lib
  QT_PLUGIN_PATH=<stage>/plugins
  QT_QPA_PLATFORM_PLUGIN_PATH=<stage>/plugins/platforms
  QT_QPA_PLATFORM=xcb QT_OPENGL=software LIBGL_ALWAYS_SOFTWARE=1 MIKAI_LIVE=0
  LD_DEBUG=libs,files,versions LD_DEBUG_OUTPUT=<evidence>/loader
  <stage>/bin/mpv_surface_smoke av://lavfi:testsrc2=size=640x360:rate=25
```

The working directory is the fresh extracted stage/bin, as in the workflow. Only the probe executable is added to this disposable extraction; the original archive and shipped library bytes remain intact. Source shaders may be copied only if the package lacks them, exactly as the existing workflow specifies, and that fact would be recorded. The existing probe's internal nine-second sampling deadline and an outer finite child deadline bound the run.

## Required evidence

1. GitHub artifact metadata identifies the exact run/source/artifact, and its ZIP digest is retained. The package's verification.json must say schema mikai.ci.verification/1, profile linux-x86_64, status passed, commit c1a5136; its exact package byte count and SHA-256 must agree.
2. The probe's emitted [probe-runtime] module path must equal <stage>/bin/mpv/libmpv.so.2 exactly. A host-module line fails this check even if frames render.
3. Require process exit0, existing RESULT: PASS and the framebuffer PNG. Exit77 or missing geometry/motion/native-filter evidence is not a pass.
4. Retain actual loaded Qt libraries, qxcb plugin and FFmpeg/libmpv dependency paths from loader traces and, where available, process maps. Require package-owned versions where shipped; separately identify allowed host libc/graphics dependencies.
5. Record source/probe/package/module/library hashes, untouched-library comparison, environment, command, time, process result, PNG hash and cleanup outcome. Preserve loader or ABI failures without converting them into package failures.

Preparation/source/binary fingerprints are in bundled-package-smoke-preparation.json. Artifact identity and runtime outcome remain empty until the current artifact is supplied and the authorized check executes.
