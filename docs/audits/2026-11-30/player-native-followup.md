# Player native follow-up validation

## Result

The complete `TestPlaybackControls` suite passed in the isolated follow-up Debug
build: **28 passed, 0 failed, 0 skipped**, 17.284 seconds in QtTest, launcher exit 0.
This includes both native-context sidecar rows, both pending-source retirement
rows, downloaded subtitle lifetime/boundary checks, variant transition, unknown
duration, keyboard controls, PiP, seek/resume, and the existing transport cases.

The run used the real `mikai_test_launcher`, staged system mpv
`/usr/lib/libmpv.so.2.6.0`, Qt 6.12, GCC 16.2.1, a private authenticated Xvfb/Openbox
display, `QT_QPA_PLATFORM=xcb`, software OpenGL, and `MIKAI_LIVE=0`. The launcher,
XDG paths and temporary files were isolated on the audit-owned SSD scratch.
This is Linux native-window/real-runtime evidence. It is not a Windows, audio
output-device, hardware-renderer, inference, or sanitizer validation claim.

## Dropped tracks during deferred opening (#341)

The integrated source at `0bbe34f` still lost audio/subtitle drops while the
Quick player's render context was being created. Instrumented reproduction
recorded drops at core epoch 1, the initial deferred load at epoch 2, a valid
`mediaLoaded(0)`, and a ready but empty track snapshot. Clearing the pending
queue on every core epoch transition discarded drops belonging to the same
logical opening.

The controller now retires pending tracks synchronously when it admits an
explicit new source, including reopening the identical URL. Pending tracks own
the exact source URL they were dropped onto and can rebind across a deferred
core admission only while that nonempty source still matches. Changed/empty
sources clear the binding. Attachment still requires the matching loaded epoch;
consuming the queue retires its paths and binding.

The native regression covers drops before any native context exists and drops
with an already-created context, requires both real external track types and
filenames, verifies the engine's primary path, and preserves the custom-link
routing and multi-file replacement checks. Separate same-URL and different-URL
replacement cases prove that pending tracks are retired, then deliberately
attach the same file after loading to prove attachment still works.

## Short downloaded subtitle payloads (#347)

The full Debug run exposed `QByteArray::first(1024)` being called on shorter
payloads in `DownloadedSubtitleStore`. Qt's bounds assertion stopped the process;
this must not be inferred safe from an earlier release-mode pass. Prefix
inspection now uses the bounded `left(1024)`. Regression inputs of 1, 1023, 1024
and 1025 bytes are retained exactly, alongside the existing SRT/WebVTT checks,
multiple-attachment lifetime check, and empty-input rejection.

## Variant notification precondition

A paused variant swap can preserve the controller's playhead exactly and thus
produce no redundant `positionChanged` notification. The regression now verifies
the cached paused playhead directly, keeps recording across the whole transition,
and requires a notification once its existing resume step advances real playback.
The original first-report lower bound, session playhead, pause, rate, and continued
playback assertions remain enforced. No production change was made for this
fixture precondition.

## Evidence

Local artifacts are under `/tmp/mikai-audit-20261130/`. `sidecar-final.txt` contains
all case-level PASS results, `sidecar-final-metadata.json` records all six tested
source hashes, source parent `179921b`, exact launcher command and runtime, and
`sidecar-final.patch` records the tested change. Earlier `sidecar-diagnostic`,
`sidecar-candidate`, and `sidecar-corrected` artifacts preserve the original queue
failure, Debug bounds failure, and notification-precondition failure; they were
not overwritten by the passing run. The final build used two workers and exited
successfully before the test process was started.
