# Native scaling validation

## Scope and reproduced failures

The initial audit baseline and the integrated source at
`0bbe34ffdf45a1e9eb6cd26ef4442e6220235ec9` both failed the two native framebuffer
rows in `TestVideoScaling`. A fresh private Xvfb display with a verified Openbox
window manager reproduced the failures: the playing row could not obtain its
required fresh fitted frame, and the paused row measured the retained outgoing
landscape picture after opening the portrait source (960 lit pixels out of 960).
This was a real failing native test, not a successful offscreen validation.
The native baseline run reported 12 passed, 2 failed, 0 skipped.

## Fixture corrections

The framebuffer test set `WA_DontShowOnScreen`, although its playing checks
required new frames to be presented. `VideoSurface::canPresentNow()` deliberately
rejects an unexposed native window after its first paint, and the render-update
path acknowledges/skips frames while presentation is unavailable. The fixture
now maps its existing nonactivating Tool window and explicitly checks exposure
and presentation readiness.

The portrait check previously accepted new stream dimensions together with any
bright framebuffer. Metadata can arrive before the first new picture, while the
renderer retains the previous picture during a source transition. The check now
also requires a rendered output frame after `VideoSession::open()` resets its
diagnostics. The counter advances only for a fresh current-epoch presentation;
stale epoch callbacks and the retained outgoing picture do not satisfy it.

No production renderer behavior or pixel threshold was changed. Fit, Fill,
Stretch, Original, aspect overrides, zoom, Compare Fit lock/release, source
switching, and paused/playing assertions remain in place. The test writes its
initial and portrait frames alongside the existing optional PNG artifacts.
An independent source review by the catalogue audit agent found no blocker in
these presentation and epoch preconditions.

## Native result

The candidate test was built in a separate Debug worktree based on the source
above, with GCC 16.2.1, Qt 6.12, the system mpv runtime staged by the real
`mikai_test_launcher`, native/inference support disabled, and two build workers.
It ran on its own authenticated Xvfb display with private Openbox, `xcb`, software
OpenGL, `MIKAI_LIVE=0`, and owned XDG/TMPDIR/launcher scratch on the SSD.

`TestVideoScaling`: **14 passed, 0 failed, 0 skipped**, QTest 5.345 seconds,
launcher exit 0. Both `hiddenPlaybackChangesThePicturePerMode(playing)` and
`hiddenPlaybackChangesThePicturePerMode(paused)` executed and passed.

Both rows recorded a presentable 960 x 400 surface and these lit horizontal
spans: Fit 711, Fill 960, Original 320, 4:3 533, 16:9 711, 150% zoom 960, Compare
Fit lock 711. The portrait transition recorded source epoch 3, one fresh output
frame, and a 225-pixel span in the 960-pixel framebuffer. These are framebuffer
measurements; they do not claim visible desktop composition, hardware GPU,
Windows, HDR, inference, or long-run pacing coverage.

Local run artifacts are under `/tmp/mikai-audit-20261130/`:
`native-baseline-scaling.txt`, `native-baseline-scaling-metadata.json`,
`native-scaling-candidate.txt`, `native-scaling-candidate-metadata.json`,
`native-scaling-candidate-launcher.log`, and `native-scaling-candidate.patch`.
The candidate metadata records the exact test source hash, launcher command,
runtime, owned scratch, and PNG output directory. The committed change also
corrects one failure-message label and the fixture documentation after that run;
those wording-only edits do not change its tested predicates.
