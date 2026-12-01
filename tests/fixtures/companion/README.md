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
  --chrome /path/to/chrome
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
the episode grid, actual HLS playback before ENDLIST, playback speed, navigation
while playing, reload ownership (including a Play response lost after server acceptance),
visible retry of a failed Stop until the server confirms revocation,
rejection of a second tab attempting to replace
an active stream, next-episode revocation, rapid Stop → Play, direct-video Stop,
retry after a title request failure, empty/licensed results and desktop restart.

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

This fixture deliberately has no installed AnimeJaNai environment. NVIDIA
preparation requires a separately isolated, explicitly configured GPU run.
Physical Safari/AirPlay, VLC on Apple TV and Chromecast checks remain separate
from this Chromium fixture.
