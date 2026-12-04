# Mikai Web browser regression fixture

The base optional fixture drives the production companion server and web assets
against a synthetic Mikai catalogue and generated H.264/AAC video. It does not use
account credentials, real provider URLs, the desktop user's settings, or installed
models. A separate synthetic UI driver covers the catalogue/library/account
surfaces; an optional native GPU driver requires an explicitly selected isolated
proof store. These are distinct scopes, not interchangeable acceptance results.

## Run

Prerequisites: the configured C++ test build, Python 3.10 or newer, Node.js 18 or
newer, an installed Chrome/Chromium browser, and FFmpeg with libx264/AAC. A private
IPv4 interface must be available because the production sharing server intentionally
does not advertise loopback. The HTTP catalogue fixture itself stays on loopback.

From the repository root, using the same build directory as the desktop tests:

```bash
cmake --build build/linux-release --target companion_browser_fixture mikai_test_launcher --parallel 4
npm ci --ignore-scripts --prefix tests/fixtures/companion
python3 tests/fixtures/companion/run.py \
  --build-dir build/linux-release \
  --output build/companion-browser-check \
  --chrome /path/to/chrome \
  --processing-ui
```

On Windows, pass the configured MinGW build directory and the absolute path to
`chrome.exe` with the same Python command. The script reads the existing
`CompanionContracts` CTest command and substitutes only the fixture executable,
so Qt, MinGW, private mpv, temporary native-store and process-tree isolation remain
the configured launcher's responsibility.

An existing 45-second H.264/AAC clip may be supplied with `--media /path/to/fixture.mp4`.
Without that argument, the script creates a reproducible 640×480, 24 fps test pattern
and tone in the output directory. A shorter clip may complete before the
progressive-playback assertion, so retain the default duration.

## What the real-server run checks

The browser checks catalogue pagination and search history, responsive layouts at
390, 820 and 1440 pixels, release/episode selection through a language switch,
the episode grid, native capability identities, actual HLS playback before ENDLIST,
ongoing producer status after playback starts, playback speed, navigation while
playing, reload ownership (including the exact JSON request after a Play response
is lost following server acceptance), visible retry of a failed Stop until the
server confirms revocation, rejection of a second tab attempting to replace an
active stream, next-episode revocation, rapid Stop → Play, direct links through
the PC, explicit browser-original direct playback, retry after a title request
failure, empty/licensed results and desktop restart.

`browser.cjs` also imports `playback.cjs`; the normal command above runs these
real seek regressions without another option. `playback.cjs` is a helper, not a
standalone command. On the bounded 45-second source it seeks beyond the currently
produced HLS prefix, verifies new accepted playback generations and revoked old
URLs, coalesces rapid scrubs, and checks both playing and paused intent. It then
reloads a paused replacement, checks full-source history offsets and near-end
watched completion, and tests a backward restart. It imports local VTT/SRT
captions through the actual file control, checks timestamp adjustment after a
restart and clearing on another episode. Compact/full player DOM identity is
checked separately by the synthetic feature driver below. Delaying one accepted
control reply tests ownership recovery; no media or producer response is fabricated.

`browser.cjs` also runs `player.cjs` against the same real C++ server and media. It enters actual element fullscreen, accesses each integrated pane, retains the video element and media attachment, and applies an encoding change through the in-player controls. The check requires one new accepted request, preservation of absolute paused position and revocation of the previous stream. It also checks the pending replacement's visible Stop control, Escape focus restoration, outside-picture dismissal and Chrome touch-input reveal without pausing. Presentation-only actions must not create another playback request. Evidence is written to `integrated-player.json` and the `player-*.png` screenshots.

`browser.cjs` also runs `recovery.cjs` against the real server and HLS producer.
It closes the tab that owns a direct-link stream, opens a fresh tab, and requires
an explicit transfer before that tab can start playback. The checks retain the
ordinary second-tab ownership refusal, lose an accepted recovery Stop reply and
reload to retry its persisted token, and reject stale tokens after the active
generation changes. Phone, iPad-sized and actual element-fullscreen layouts must
keep the recovery decision and cancel controls usable. No recovery request is
sent merely by opening another tab, and no media response is mocked. Evidence is
written to `playback-recovery.json` and the recovery screenshots.

The same journey also runs `tv.cjs` against the production Companion server.
It checks automatic TV mode, HD/FHD/UHD geometry, directional focus, pointer
clicks, catalogue Back and focus restoration, URL entry, explicit select and
timeline edits, fullscreen drawer Back order and playback keys. The browser
intentionally rejects a native HLS open so the fixture can verify that fallback
decodes the actual PC stream without a second Play request. `tv-remote.json`
records the assertions. This covers a Chromium client with LG-style inputs.
Physical TV firmware and native TV HLS decoding need separate hardware checks.

Screenshots, `results.json`, `playback-restarts.json` (or failure diagnostics),
`runner.json`, and `fixture.log` remain in the selected output directory. Poster
images are synthesized in the browser test; no image service is contacted.
Phone, 12.9-inch-iPad-sized portrait/landscape and split-view cases are Chromium
viewport tests. They demonstrate layout and actual Chromium playback, not physical
iPad Safari, AirPlay, tvOS firmware or hardware-decoder behavior. The player helper uses Chromium DevTools touch emulation; it is not a physical touchscreen check.

Node and Chromium also run through their own isolated launcher invocation, with a
four-minute process-tree deadline. The Qt fixture has a five-minute deadline. The
fixture is shut down through a local control file and drains application
workers before the isolated launcher exits. A successful run requires both the
browser assertions and launcher exit status zero; QTest/browser success cannot
hide surviving FFmpeg or QR processes.

With `--processing-ui`, the runner also invokes `processing.cjs` through the
isolated Node launcher after the real-server fixture has shut down. These
additional browser contracts deliberately control API replies to cover
unavailable-mode explanations, a shader-only profile without an AI backend,
ordered native/RIFE stage details, explicit Anime4K scale, producer/seekable
status during playback, exact request recovery across a changed revision,
visible Stop retry, stale-selection failure, direct-source routing, and an
inventory refresh that must not silently substitute another backend. They use
the real web assets and a playable synthetic video, and write their own results
and screenshots to `processing-ui/`. They verify browser state and API
serialization; mocked responses do not prove execution of an AI model.

The base fixture deliberately has no installed AnimeJaNai environment. Actual
processing, output dimensions/frame rate, early processed frames and audio
synchronization require a separately isolated, explicitly configured GPU run.
Physical Safari/AirPlay, VLC on Apple TV and Chromecast checks remain separate
from this Chromium fixture.

## Synthetic catalogue, library and desktop UI contracts

`features.cjs` serves the current HTML/CSS/JavaScript on loopback and supplies
controlled API responses. It covers filters and navigation, raw public API data
shapes, related titles and credits, article sanitization, shared-history and
favourite actions, account list/subscription/collection/notification requests,
desktop source-token controls and handoffs, preferences, compact-player DOM
identity, focus retention, delayed subtitle imports and screen-wake lifecycle.
It records 20 combinations of viewport and page, plus the Ukrainian phone dialog. Integrated-player contracts additionally cover fullscreen pane containment, explicit settings/source Apply, active-source identity while browsing another title, late metadata rejection, exact desktop mute serialization, preference reset/reload and a forced-unavailable element-fullscreen fallback. Their preparation-only API fixture does not claim decoded media. The fullscreen layout captures remain Chromium geometry checks.

Run it separately from the repository root with an installed Chrome/Chromium:

```bash
npm install --ignore-scripts --no-audit --no-fund --save-exact \
  --prefix build/browser-driver playwright-core@1.61.1
node tests/fixtures/companion/features.cjs \
  --chrome /absolute/path/to/chrome \
  --output build/companion-features-check
```

The current driver resolves Playwright from `build/browser-driver/node_modules`;
the explicit pinned install above supplies that dependency and does not download
a browser. `run.py --processing-ui` invokes `processing.cjs`, not this feature
driver. An offline feature run therefore needs its dependency and browser prepared
first. On Windows, use Node and an absolute `chrome.exe` path with the same flags.

The feature driver writes `result.json`, `layouts.json`, screenshots and, on
failure, `failure.txt`/`failure.png`. It closes its local server and browser on
completion. This direct Node command does not provide the isolated C++ launcher's
process-tree teardown evidence; use the real-server runner for that gate.

All account replies and accepted writes here are synthetic. They check editor
behavior, exact fields, numeric collection/anime identities, denied-read handling,
missing entries, and explicit user actions without authenticating or mutating a
real account. The typed notification cases test tolerant rendering; the public
OpenAPI describes their discriminants but does not supply exact inner-payload
examples. Desktop controls are also simulated in this driver. Real shared-store
mutation and fixed upstream method/path/body checks belong to `CompanionContracts`
and `ApiClient` tests; GPU execution and media correctness belong to the separate
real-server/native fixtures. A screenshot or successful synthetic request is not
proof of those other layers.

### Responsive layouts

The UI fixture checks 15 CSS viewports from a 280-pixel foldable to a 3440-pixel
ultrawide display. It covers phone rotation, narrow and wide split view,
4:3, 16:10 and 16:9 layouts, and a shortened visual viewport. The player
checks inline, compact and viewport-fullscreen controls, drawer scrolling,
touch target hit testing and focus during resize. Results are written to
`responsive-layouts.json`. To run these checks alone, add `--responsive-only` to
the `features.cjs` command. Add `--engine webkit` when the pinned Playwright
WebKit browser and its runtime libraries are available.

The real-server fixture also resizes during HLS playback. It checks that the
same video element and accepted PC stream remain active. Browser viewport
tests cover layout and controls. Physical phone keyboards, iPadOS system
fullscreen and real display cutouts require device verification.

## Optional native GPU matrix (Linux)

The GPU proof uses a separately staged, explicitly selected native store. It does
not discover or reuse the desktop user's settings or model-store paths. The
chosen directory must be an owned, nonredirected directory containing:

- A regular `.mikai-processing-proof` marker with
  `mikai.companion.processing-proof/1`.
- `native/` and `shared/` stores containing the exact pinned Standard TensorRT
  runtime packs and verified model graphs.
- The verified RIFE 4.14 Lite and RIFE 4.25 Full graphs in that isolated store, and the
  `2xHFA2kCompact-fp32-opset17.onnx` model in `incoming/` unless already registered
  there.

The fixture writes its test slots/model registration only inside that marked
store and refuses missing setup instead of downloading a replacement. Preparing
the store is a separate explicit step; do not point it at a production runtime
or model directory.

After the same C++ fixture target has been built, run:

```bash
python3 tests/fixtures/companion/run.py \
  --build-dir build/linux-release \
  --output build/companion-gpu-check \
  --chrome /path/to/chrome \
  --gpu-store /absolute/path/to/isolated-proof-store \
  --processing-ui
```

This runs the ordinary browser journeys first, then drives the 15 native
selections published by the fixture through the actual web controls. The matrix
includes all three built-in profiles, a registered custom spatial model, RIFE
4.14 Lite and RIFE 4.25 Full, spatial/RIFE combinations, fractional 5:2 RIFE, both Anime4K/AI orders,
a shader-only slot, standalone Anime4K, a finishing shader, and refusal of a
missing graph. One built-in case reads a generated HLS input; other prefix cases
read the generated 45-second MP4.

The upstream fixture throttles delivery and withholds a middle/suffix portion
until it is released. Opening metadata and a small timing tail remain readable.
Every successful prefix case must render processed frames with processing still
active, no output ENDLIST, a live native helper, and independently measured
unique source bytes still below the full input size. HTTP Range overlap is
merged; HLS segment bytes are mapped into one aggregate source coverage space.
These observations are recorded independently of the producer's nullable source
fetch status. A whole-file staging implementation cannot satisfy this gate.

The driver measures actual browser dimensions and FFprobe output geometry/FPS
and checks the configured native stage order plus the native output-confirmation
gate. It preserves the distinction between configured identities and any
independent runtime receipt. After each Stop, it verifies both server/media
revocation and retirement of the actual Linux helper process group. Orphaned
zombies are recorded separately, as they own no running GPU work or open files.

The full native flow also runs `playback.cjs` against the built-in 1001 processed
stream. Its seek replacements must pass the native output-confirmation and
observed-output checks, not only resume an unprocessed video. The fixture records
replacement receipts, old URL revocation, paused reload, source-relative history
and subtitle behavior separately from the prefix matrix.

A separate six-second 5:2 RIFE case runs to browser completion. It requires output
ENDLIST, audible decoded browser audio, the expected 60 fps at 640×480, preserved
playback duration, and audio/video packet start/end drift within 150 ms. Per-case
manifests, measured streams, screenshots, source byte ranges and cleanup evidence
are saved under `gpu/`. These are correctness checks, not performance or image
quality comparisons. A successful GPU run requires the browser, native fixture
and supervised process trees to finish cleanly.

After the main matrix, the fixture can prepare a dedicated cold-cancellation
case by cloning its owned leading-Anime4K profile into a fresh, uniquely named
slot/cache namespace. This isolated phase disables native CUDA kernels through
the canonical manager setting so the selected graph actually requires a
TensorRT build. It checks the emitted stage model/RIFE directories and does not
delete an existing cache. The driver must
observe the exact verified TensorRT builder executable under the native helper
while media is still unready, stop it, verify that no live owned descendant
remains, and retry the same profile with a fresh request identity. The retry must
produce the expected processed stream. This evidence is recorded separately in
`cold-cancellation.json`; if the exact builder is not observed, the optional
proof is explicitly marked untested and the requested GPU run fails rather than
treating a warm-cache stop as cold-build cancellation.

For a bounded debugging rerun after the ordinary journeys are already green,
`--gpu-only` requires `--gpu-store` and skips those ordinary journeys explicitly.
The console and `runner.json` record that skip; it is never counted as a pass.
The final integrated proof should use the complete default flow.

For a single native producer smoke run, add `--gpu-case builtin1001` (or another
exact name from the fixture matrix) with `--gpu-store`. The selected case uses
the same playback, output, source-byte and Stop assertions as the full matrix.
`gpu/scope.json`, results and console output explicitly record the omitted
matrix cases, completion/audio-sync proof and cold-cancellation proof. This
partial smoke run is never presented as full-matrix acceptance. To isolate the
short completed-stream proof, use
`--gpu-case fractional-rife-5-to-2-completion`. It retains the full RIFE cadence,
browser-ended, decoded-audio, duration and packet-timing assertions, and records
the omitted prefix matrix and cold-cancellation proof explicitly.

To isolate the native seek-generation regression after the base browser journey
has passed, use:

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH python3 tests/fixtures/companion/run.py \
  --build-dir build/linux-release \
  --output build/companion-native-seek-check \
  --chrome /absolute/path/to/chrome \
  --gpu-store /absolute/path/to/isolated-proof-store \
  --gpu-only \
  --gpu-case seek-restart
```

This selects `builtin1001` and the real seek/reload/history/subtitle checks. The
Linux command clears inherited loader overrides so the launcher and selected
private runtime determine the loaded libraries. It requires native processing
confirmation, observed CUDA-to-NVENC hardware frames, output geometry/cadence and
cleanup. `runner.json` and
`gpu/scope.json` identify `native-seek-restart-smoke` and explicitly list omitted
matrix cases, the fractional-RIFE completion/audio-sync proof and cold-builder
cancellation. Removing `--gpu-only` retains the ordinary browser journeys before
the targeted native case. Neither form substitutes for the complete native matrix.
Use a fresh output directory and run only one GPU matrix/smoke at a time against
a proof store so runtime preparation and teardown observations are attributable
to the selected run.

To isolate the real builder cancellation and retry after playback coverage is
already green, use `--gpu-case cold-cancellation-retry`. It records all omitted
matrix/completion checks and retains exact builder identity, live process
retirement, unchanged-selection retry and processed-prefix assertions. Both
the full matrix and this targeted smoke require the actual builder to be
observed, stopped and successfully retried; unavailable or unobserved evidence
is recorded and causes failure.

## Native desktop → direct sharing → Web transition (Linux)

`native_transition.py` checks the independent native playback contexts involved
when a desktop video is shared directly to an iPad route and Mikai Web starts
another stream. It uses the same explicitly selected, marked proof store described
above. It never launches the installed application or adopts the user's desktop
settings, history, account or model store. The test-only command file is enabled
only by the fixture's explicit `--gpu-store` mode; it is not a production HTTP
control endpoint.

In addition to the GPU prerequisites above, this driver needs Linux `/proc` and
pidfds, `xvfb-run`, `dbus-run-session`, Openbox, and a Chrome/Chromium executable.
Install the pinned Playwright dependency under `build/browser-driver` as shown in
the synthetic UI section. Build the optional fixture explicitly after changing
C++ or embedded web assets; it is excluded from the default build target.

```bash
cmake --build build/linux-release --target companion_browser_fixture mikai_test_launcher --parallel 4
env -u LD_PRELOAD -u LD_LIBRARY_PATH \
  python3 tests/fixtures/companion/native_transition.py \
  --build-dir build/linux-release \
  --output build/companion-native-transition-check \
  --gpu-store /absolute/path/to/isolated-proof-store \
  --chrome /absolute/path/to/chrome
```

The output directory must be new. `--media` can supply the same 45-second,
640×480, 24 fps H.264/AAC source used by other native checks; otherwise the driver
generates it. `--openbox` selects an Openbox executable outside `PATH`.
`--openbox-library-path` and `--openbox-data-path` are optional dependency paths
applied only to that window-manager process, never to Mikai or its native helpers.
Run one native proof at a time against a proof store.

The fixture opens an actual desktop `PlayerController`, waits for its observed
source and advancing clock, then selects Balanced (`builtin1002`) with the TensorRT backend.
It requires the desktop's actual backend observation, `nvdec` decoder and
1280×960 output. It opens the real `CastDialog`, chooses its iPad sharing route
and processed mode, and checks actual H.264/AAC segments before ENDLIST. It then
starts the fresh Web session's actual `capabilities.defaultSelection`, requiring
Balanced, the installed TensorRT backend and no finishing Anime4K shader. It does
not overwrite the UI's default to make the assertion pass. The actual request,
native runtime receipt, rendered Chromium frames and growing HLS must agree. At
that point all three contexts must be active while independent HTTP byte
accounting still shows incomplete source acquisition.

The test stops direct sharing while Web remains playable, restarts direct
sharing, stops Web while the direct producer remains live, and starts a fresh
Web generation. It records owned process identities and GPU memory at each
checkpoint. The final stop must retire every encoder before closing the desktop
and fixture. This checks lifecycle and resource ownership for this one native
selection and source; it does not replace the model matrix, cold-builder
cancellation, fractional-RIFE completion or high-resolution stress tests.

`steps.json`, measured segment probes, `source-trace.json`, `result.json` and the
fixture/driver logs preserve the media observations. `provenance.json` records the
fixture binary and relevant source hashes, and the browser independently compares
the three served web assets with the repository. `verification.json` records
process retirement and confirms the source files and fixture binary did not
change during the run. Success requires both the assertions and final wrapper
exit to be zero, with no surviving owned process. The wrapper may send SIGTERM
to an identity-verified private desktop-service daemon after application exit;
that action remains visible in the evidence. An application, browser or encoder
survivor, a required SIGKILL, or incomplete retirement fails the run.

The display, window manager, configuration and temporary media directories are
private to the proof. Only Chromium uses a fresh short temporary path under
`/tmp`, avoiding its Unix socket pathname limit; that directory is removed after
owned processes retire. Actual neural processing still requires the selected
GPU. The direct iPad route is checked through its actual produced media, while
Web playback is rendered in Chromium. Physical iPad Safari, AirPlay and receiver
behavior remain separate tests.
