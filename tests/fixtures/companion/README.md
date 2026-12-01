# Mikai Web browser regression fixture

This optional fixture drives the production companion server and web assets against
a synthetic Mikai catalogue and generated H.264/AAC video. It does not use account
credentials, real provider URLs, the desktop user's settings, or installed models.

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

## What the run proves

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

Screenshots, `results.json` (or failure diagnostics), and `fixture.log` remain in the
selected output directory. Poster images are synthesized in the browser test;
no image service is contacted. Screenshots demonstrate layout, not real catalogue
artwork or rendering on physical iPad/tvOS hardware.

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

To isolate the real builder cancellation and retry after playback coverage is
already green, use `--gpu-case cold-cancellation-retry`. It records all omitted
matrix/completion checks and retains exact builder identity, live process
retirement, unchanged-selection retry and processed-prefix assertions. Both
the full matrix and this targeted smoke require the actual builder to be
observed, stopped and successfully retried; unavailable or unobserved evidence
is recorded and causes failure.
