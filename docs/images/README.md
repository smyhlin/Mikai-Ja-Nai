# Screenshot provenance

[Documentation](../README.md) · [Project overview](../../readme.md) · [Release status](../release-status.md)

**Current gallery (`gallery-2026-12-11/`):**
- **Desktop application (22 non-duplicate PNGs + `gallery-evidence.json`):** Captured on 2026-12-11 by `release_gallery_probe --full-docs-gallery` from the running Linux x86_64 application (`mikai 0.2.5`, Qt 6.12.0, xcb/Xvfb + Openbox, bundled private `libmpv`) against the live anonymous Mikai public API (`https://api.mikai.me/public/v1`) and a 15-second 1080p24 H.264/AAC `testsrc2` synthetic fixture. Includes the new **Play on another device** (`cast-dialog.png`), **Mikai Web** (`mikai-web-dialog.png`), and **Settings → Playback → Upscalers** (`settings-upscalers.png`) surfaces alongside refreshed captures of the catalogue, search, filters, title page, player, PiP, clip editor, Compare, media info, and settings. The omitted `appearance-reset.png` matches `appearance-before.png` bit-for-bit (`2c14677f81d1...`).
- **Mikai Web browser UI (6 PNGs):** Captured on 2026-12-11 against the running `companion_browser_fixture` (`mikai 0.2.5`) in headless Google Chrome via Playwright (`1280×800` for desktop/tablet views and `1280×720` for Smart TV mode `?tv=1`) using the offline synthetic catalogue and a 20-second 720p24 `testsrc2` fixture.

**Historical records:** `gallery-2026-11-24/` (`0.2.4.1` probe run), `gallery-2026-11-22/` (offscreen `0.2.4` widget renders), `gallery-2026-11-21/` (`0.2.3.2` probe run), `gallery-2026-11-05/` (manual Windows captures), `gallery-2026-11-01/`, `screenshots/` (2026-10-30), and `gallery-release-0.1.0/` (2026-10-24) are retained untouched as historical run evidence, not as pictures of the current interface.

Neither the current gallery nor the historical records are release QA, rights clearance, or approval for further distribution; see [release status](../release-status.md).

## Current gallery (2026-12-11, `0.2.5`)

### Desktop application (`release_gallery_probe --full-docs-gallery`)

| File | Size | SHA-256 | Shows |
|---|---|---|---|
| `catalogue.png` | 1280×800 | `54b5efd36f2580574665112d0e162eac35356f6f3661e9ec7133a36ecf8b19ee` | Catalogue home (`0.2.5`): sidebar with **Mikai Web**, `Ctrl+K` search toolbar, Quick Categories chips, request-quota badge, live Mikai feeds & posters |
| `search-results-grid.png` | 1280×800 | `f6e43e1d76ba5bb9edf361b28aeac0cd5bda725df85d63b4e7b3a6e055a26d54` | Filtered Search Results Grid (`0.2.5`): live `Action` genre query with active filter chip, format pills, loaded `TitleCard` posters, `RangePager` |
| `filters.png` | 760×780 | `6aad3c00814bdbcfe35130b206215d3990601b2e6bdd5a4f4af58239976f71b6` | Catalogue filters dialog (tri-state genres/tags, years, format, status, season, studio, sort) |
| `title-page.png` | 1280×800 | `027b60498600ce475675d6319fd49bd034fff5b4aed3e3254d488e8c1129948b` | Live Title Page with poster, synopsis, metadata, provider tabs, clickable team pills, and episode list |
| `player.png` | 1280×800 | `9c6e2e36469534d8f33e7401d97abb29b205a6a6de418d9e953c3eb1602c9b14` | Qt Quick/QML player paused on 1080p fixture with timeline, transport controls, and codec badges |
| `player-hover-preview.png` | 1280×800 | `d58336c40b5e0bcf76d6cdc5e36514a9bf896038b8ff78f6bafe0ea713757626` | Timeline hover thumbnail preview card with decoded frame |
| `player-settings-menu.png` | 1280×800 | `b16848d6490a905dcb67af082a3b35275c102fcabce18486865a2379b72f2794` | Player Settings popover menu (quality, speed, audio, subtitles, scaling) |
| `player-processing-menu.png` | 1280×800 | `14d427c113f11d3ec06467912658ae83140c49fac56b694a15493e24f4ff08d5` | Player Enhancements popover menu (Original, Anime4K presets, AnimeJaNai, Interpolation, Backend) |
| `player-pip.png` | 480×270 | `3f689f31160d3871a49b9bc2d4b5483b7d4abd7b799b3988fdc6a5cecf54ced2` | Compact Picture-in-Picture window with minimal overlay |
| `clip.png` | 1060×820 | `3a49cf653637064af6ca0c75bfd779c0900e9421e26d25086e0b9ac302b94cb4` | Cut Moment / Clip editor window with sequential filmstrip, trim handles, quality selector, and size estimate |
| `compare.png` | 1280×800 | `e91cb95ed5cd361bae890ecd0a3a19eadd03fd5a4703133390f62b271316c6ba` | Side-by-side Compare window (Original vs Anime4K A Fast) |
| `media-info.png` | 1280×800 | `b124112b49b59c401f52552be113438d2c8028fe1dc02702adb0d63ac1e54706` | Media Information overview dialog |
| `cast-dialog.png` | 525×340 | `c4a957bf535a102ee3213d09dea7e177749c78aeedec66a7d18be8b9f172ef3b` | **Play on another device** dialog (Chromecast, Apple TV, and iPad tabs, sharing settings, receiver actions) |
| `mikai-web-dialog.png` | 460×474 | `1d038420e3d7d2c1c5b2fa050c72189d58be5baa4f0154aea061f4ceac2c2149` | **Mikai Web** desktop control dialog with LAN interface selector, session link, QR code, and Stop control |
| `settings.png` | 1280×800 | `7f8abb686699b229bdafd6b707261c626fd20bb2970d8404efbbb38f7a49802e` | Settings → Customization → Appearance (accent, corner radius, background gradient) |
| `settings-customization.png` | 1280×800 | `42373d47604b59b3bf57850fe6e789af841c669eb040294673bd82849b1bb08d` | Settings → Customization → General (Dark/Light theme, title & name language) |
| `settings-general.png` | 1280×800 | `f9734bb662500e9ce4c725803b91fefa382b50f75d0eae57e1250e0d8d0fc039` | Settings → Application → Access (interface language, HDR policy, update channel, scaling, API key) |
| `settings-shortcuts.png` | 1280×800 | `5564a9cdd706392b58ab2688da61649ccaaf4ebc4d7091cca3797572d7c39b76` | Settings → Application → Keyboard shortcuts (Anime4K preset hotkeys) |
| `settings-processing.png` | 1280×800 | `a88edb0f28bbbc32d8e234bd4e7a7175589f096734c70d183ae514961f288015` | Settings → Playback → Processing (Standard vs Native runtime, backend, profiles/recipes) |
| `settings-upscalers.png` | 1280×800 | `0563474f395fb6af35bbf6632f974b6b0c936b1ef99b288f6d027532d5170cd8` | Settings → Playback → Upscalers (optional downloadable ONNX spatial upscaler graphs) |
| `appearance-before.png` | 1280×800 | `2c14677f81d11d37652d1a4af31b81946e8d1062f5846a23fa9b2488ac506147` | Catalogue baseline before live appearance preview |
| `appearance-preview.png` | 1280×800 | `5e8ee9f0e902d208853cfe9d18e4bb1275e24e404e4e1089083182ee0ac842ac` | Catalogue live preview after accent/gradient/radius changes |

### Mikai Web browser UI (`companion_browser_fixture` + Chromium)

| File | Size | SHA-256 | Shows |
|---|---|---|---|
| `webui-home.png` | 1280×800 | `495c01efdaaf2567a6f2edb217267ea5f733d6133ebc0a97a1f5d4f0289b89fb` | Mikai Web Home view with search bar, discovery sections, and PC connection status |
| `webui-browse.png` | 1280×800 | `3ee6f9ac3c9667998b3e6ae2fa41bf6950ba81605bb2e216ec8dd767df15367f` | Mikai Web Browse view with active format filter and catalogue grid |
| `webui-player.png` | 1280×800 | `fb68605e231b561d375cf0b315c0c795e2a0029e40169e0f69112d157a07faac` | Mikai Web Title & Player playing a live progressive HLS stream with timeline, transport controls, and episode grid |
| `webui-processing.png` | 1280×800 | `99fdde8a678d8ef89b32c98c55a501a39cd1b7169a8e0f9a090cd2eff34eef2d` | Mikai Web in-player **Picture & stream** drawer (Source, Picture, Audio, Info, and PC tabs with **Apply from this position**) |
| `webui-library.png` | 1280×800 | `9afd1febf0c5baaea40fddf43e782fd2d7d8c689029ea4667b81f1331946ed5a` | Mikai Web Library view with shared watch history, recent titles, and video links |
| `webui-tv.png` | 1280×720 | `4b40e16916fae25fa8f62b2211d8020c82de8e83f9ec5a9a638ca267b28d7e22` | Mikai Web Smart TV mode (`?tv=1`) with remote-navigation guide and large focus indicators |

Capture conditions:

- Platform: Linux x86_64, Qt 6.12.0, xcb/Xvfb + Openbox (`mikai 0.2.5`, `QT_ENABLE_HIGHDPI_SCALING=0`), bundled private `libmpv`, Google Chrome + Playwright for `webui-*.png`.
- Desktop method: `release_gallery_probe --full-docs-gallery` captured real widgets and wrote `gallery-evidence.json` (`success: true`, `errors: []`, `workersDrained: true`).
- Mikai Web method: `companion_browser_fixture` served the real embedded Mikai Web frontend over local IPv4 against a synthetic offline catalogue and 20s 720p24 H.264/AAC `testsrc2` stream.
- Privacy: no API key, user account credentials, or personal watch history were used or exposed.

## Historical gallery (`gallery-2026-11-24/`, `0.2.4.1`)

| File | Size | SHA-256 | Shows |
|---|---|---|---|
| `catalogue.png` | 1280×800 | `42498bc41d7f7a3f9b4a08e5d9903abf80ae513dd77f54cb0dfaefb462dfb60a` | Catalogue home (0.2.4.1): sidebar, `Ctrl+K` search toolbar, Quick Categories chips, request-quota badge, 36 live Mikai feeds & posters |
| `search-results-grid.png` | 1280×800 | `422cf6dd5be975d2d3e0cb0e728a4c11d4f43ebc9533ef4800255bd1157c88ab` | Filtered Search Results Grid (0.2.4.1): live `Action` genre query with active filter chip, format pills, 50 loaded `TitleCard` posters, `RangePager` |
| `filters.png` | 760×780 | `bc91594c48aa3caa440b5e48b361480b8cff3c2428641bce40826157e188161b` | Catalogue filters dialog (genres, tags, years, format, status, season, studio, sort) |
| `title-page.png` | 1280×800 | `fccec10ff315425345a22ef647182233f5a28ffce35fadb48e05104b2afa3c35` | Live Title Page with poster, synopsis, metadata, provider tabs, clickable teams pills, episode list |
| `player.png` | 1280×800 | `fa8748dab414d103e5a95c6bb0e12f6ecd19e21126f73f8f3ff7f84ec60ca5e3` | Qt Quick/QML player paused on 1080p fixture with timeline, transport controls, codec badges |
| `player-hover-preview.png` | 1280×800 | `6216985e2d203f3c822b9879767adafa0ca13fcf6105ed9e7e0bca4306a0e9ea` | Timeline hover thumbnail preview card with decoded frame |
| `player-settings-menu.png` | 1280×800 | `16bf1df6baedf4773aa94b14c0448ef4704891de077424f7f45983f1e984c8b8` | Player Settings popover menu (quality, speed, audio, subtitles, scaling) |
| `player-processing-menu.png` | 1280×800 | `cdd319be1f0287283b6ab95deaa5cc0a9c9fb7fab0d4ca3352762e8b9e5de497` | Player Enhancements/Processing popover menu (Original, Anime4K presets, AnimeJaNai, Native) |
| `player-pip.png` | 480×270 | `194647b4382b4ec4da7c818442c04e82ab336ae50316bdfe2952c5651080ec1b` | Compact Picture-in-Picture window with minimal overlay |
| `clip.png` | 1060×820 | `bc672c668702eee12ae78b90dd5665bed01eb8cfa6157752bb2b5c1574e752f6` | Cut Moment / Clip editor window with sequential filmstrip, trim handles, quality selector, and size estimate |
| `compare.png` | 1280×800 | `9f0833dccc989d5181fb52d29a1d4c8d408af80caa87daa5a59f789accbb0b90` | Side-by-side Compare window (Original vs Anime4K A Fast) |
| `media-info.png` | 1280×800 | `e1c44878f1985621f7bde6d2c8750d01080d1ac41fef5e0e6db17b0d8335b0f2` | Media Information overview dialog |
| `settings.png` | 1280×800 | `7f8abb686699b229bdafd6b707261c626fd20bb2970d8404efbbb38f7a49802e` | Settings → Customization → Appearance (accent, corner radius, background gradient) |
| `settings-customization.png` | 1280×800 | `0ef12da1a2510ee3f9bec7849ddd33edb37e528f34c8293f10ac143ced8de9a2` | Settings → Customization → General (Dark/Light theme, title & name language) |
| `settings-general.png` | 1280×800 | `f4c6fe8a1efbc2c06a03a5c2be2c3fbc21d47df2a13c78f706b8c312eed05dbd` | Settings → Application → Access & General (interface language, HDR policy, Stable/Nightly update channel, auto-update, scaling, API key) |
| `settings-shortcuts.png` | 1280×800 | `5564a9cdd706392b58ab2688da61649ccaaf4ebc4d7091cca3797572d7c39b76` | Settings → Application → Shortcuts (Anime4K preset hotkeys) |
| `settings-processing.png` | 1280×800 | `a88edb0f28bbbc32d8e234bd4e7a7175589f096734c70d183ae514961f288015` | Settings → Playback → Processing (Standard vs Native runtime, backend, recipe) |
| `appearance-before.png` | 1280×800 | `72d70d8f6a5c4237c539ee6f3fbda1038a1601e24331d94242e31129740b5f29` | Catalogue baseline before live appearance preview |
| `appearance-preview.png` | 1280×800 | `020978f1d085a98e37acb1cf4b0ac496ddea8abb8275d3a33a50500d5b2a0168` | Catalogue live preview after accent/gradient/radius changes |

Capture conditions:

- Platform: Linux x86_64, Qt 6.12.0, xcb/Xvfb (`mikai 0.2.4.1`, `QT_ENABLE_HIGHDPI_SCALING=0`).
- Method: `release_gallery_probe --full-docs-gallery` captured real widgets at 1280×800 logical size and wrote `gallery-evidence.json` (`success: true`, `errors: []`, `workersDrained: true`).
- Fixture: 15s 1080p24 HEVC/AAC `testsrc2` synthetic fixture plus live anonymous Mikai catalogue (`https://api.mikai.me/public/v1`).
- Privacy: no API key or user credentials were used or exposed.

## Historical 0.2.4 captures (2026-11-22, offscreen widget render)

| File | Size | SHA-256 | Shows |
|---|---|---|---|
| `catalogue-home.png` | 1280×820 | `ad8c5b9649b24de58bedb4acfff56262baf281745684c822d9141402db7042fb` | Catalogue home (0.2.4): sidebar with aligned bottom actions, `Ctrl+K` search bar, Quick Categories chips, request-quota badge |
| `search-results-grid.png` | 1280×820 | `12c80c97b075716994444637387d7b2fdffb5ba74d074b2a4e763e3de5690d90` | Filtered Search Results Grid (0.2.4): `+ drama ×` chip, `Clear all`, full-width Format pills, `360×140` `TitleCard` grid, compact `RangePager` |
| `title-page.png` | 1280×900 | `9b441f4647a58c6802bb6c32918f263aa49c4cef353629086eae058583158a43` | Title Page (0.2.4): `Dubbed` release chips, 32 px `Provider` tabs, clickable `Teams:` pills, right-aligned `Episode number` jump input, 15-episode grid |

Capture conditions: Linux x86_64, Qt 6.12.0, `QT_QPA_PLATFORM=offscreen`, default dark theme, synthetic/fixture titles and releases (no live API key or user data).

## Current gallery (2026-11-21, probe)

| File | Size | SHA-256 | Shows |
|---|---|---|---|
| `catalogue.png` | 1280×800 | `4bd2a4f7439986ec408aa21148cca41da0a809571a97ecfb4f61223bfcfec091` | Catalogue home: sidebar, search toolbar, request-quota badge, live feeds & posters |
| `filters.png` | 760×780 | `df6713ef81d099c2c876895aab93af28e856210e8ff832aba7e4656c72e2bdf8` | Catalogue filters dialog (genres, tags, years, format, status, season, studio, sort) |
| `title-page.png` | 1280×800 | `5dcae3aa7267b098d6079dd01c1ffb3c9340683b456ba1555f77856fac2d2e11` | Live Title Page with poster, synopsis, metadata, provider tabs, episode list |
| `player.png` | 1280×800 | `9dfa612f998e283bfc79a9c9c07474895225e20d75346a0ad88aad5d6d178ac7` | Qt Quick/QML player paused on 1080p fixture with timeline, transport controls, codec badges |
| `player-hover-preview.png` | 1280×800 | `4deb35b5ee32c07c58110809f09ec66582841cfe458e6c0e3598eacc9606d26c` | Timeline hover thumbnail preview card with decoded frame |
| `player-settings-menu.png` | 1280×800 | `5d5f0481a0dac39fb492d3ead91d5d96fd0c5ceb554949567117ff9202b89769` | Player Settings popover menu (quality, speed, audio, subtitles, scaling) |
| `player-processing-menu.png` | 1280×800 | `a3654ee77562e5e99342f2aedf17fd2de9cfb1c8d32a6e9e912dcef4950c1fef` | Player Enhancements/Processing popover menu (Original, Anime4K presets, AnimeJaNai, Native) |
| `player-pip.png` | 480×270 | `f8648eb789cc9f02c10c3d5b1e0cf91a1ad9d2bc4819525af237500d132e7033` | Redesigned compact Picture-in-Picture window (auto-hide on focus/mouse leave, full-surface drag, minimal overlay) |
| `clip.png` | 1060×820 | `33de0b67ec34ca27100d6db5424f3d65367a7b4822b3493ca0f16f9753d20d8c` | Cut Moment / Clip editor window with sequential filmstrip, trim handles, quality selector, and size estimate |
| `compare.png` | 1280×800 | `7c0f583ee9a553ea0a19a2423a53883a5d6d6ec20eb8f4a1dcffe7a69e0d323a` | Side-by-side Compare window (Original vs Anime4K A Fast) |
| `media-info.png` | 1280×800 | `73538bc70eeceba45a7c01c0509da059733615b40019dbecedb7dc47ddb887df` | Media Information overview dialog |
| `settings.png` | 1280×800 | `7f8abb686699b229bdafd6b707261c626fd20bb2970d8404efbbb38f7a49802e` | Settings → Customization → Appearance (accent, corner radius, background gradient) |
| `settings-customization.png` | 1280×800 | `2a116fea9ebbdb38e0333dce097f8952de894fff750e3fdf495bb3f9bcaea272` | Settings → Customization → General (Dark/Light theme, title & name language) |
| `settings-general.png` | 1280×800 | `39b4e2e28e78ba3aa8c6c9df3c2eb8f126c0952a7c27fb9bc3c885b3bc5575b1` | Settings → Application → Access & General (interface language, HDR policy, Stable/Nightly update channel, auto-update, scaling, API key) |
| `settings-shortcuts.png` | 1280×800 | `5564a9cdd706392b58ab2688da61649ccaaf4ebc4d7091cca3797572d7c39b76` | Settings → Application → Shortcuts (Anime4K preset hotkeys) |
| `settings-processing.png` | 1280×800 | `9ba353b3bbfd98b46715a0d0e7c93ae14ed6dfe07ed0881f07f6e3b544ec5182` | Settings → Playback → Processing (Standard vs Native runtime, backend, recipe) |
| `appearance-before.png` | 1280×800 | `0726f6cb55e789f4a78d18d6c190e5073ce01869aa5add4fe6412b2876d2f857` | Catalogue baseline before live appearance preview |
| `appearance-preview.png` | 1280×800 | `65b92d7f7ea9046391b96ea46b31d025714a3514d66dd74a2e6e6a2acdb0e9f1` | Catalogue live preview after accent/gradient/radius changes |

Capture conditions:

- Platform: Linux x86_64, Qt 6.12.0, xcb/Xvfb. The running binary logged `mikai 0.2.3.2` at startup.
- Method: opt-in `release_gallery_probe --full-docs-gallery` captured real widgets at a fixed 1280×800 logical size and wrote a `gallery-evidence.json` record beside the PNGs. No mockups, compositing, edited pixels or fabricated catalogue data.
- Fixture: 18s 1080p synthetic fixture plus live anonymous catalogue.
- Catalogue content: live catalogue and artwork from the configured Mikai service (anonymous).
- Privacy: no API token field is visible in any capture.

## Historical probe galleries

The probe-based galleries below were produced by the opt-in `release_gallery_probe` executable, which grabbed actual widgets at a requested 1280×800 logical size and wrote a `gallery-evidence.json` record beside the PNGs. Their files and JSON are untouched.

`gallery-2026-11-01/` is the 2026-11-01 Windows run: seven non-duplicate PNGs plus the raw evidence. The raw evidence records eight captures; the omitted `appearance-reset.png` has the same SHA-256 as `appearance-before.png` (prefix `75970cee89bf`). Its player capture shows a project-generated `testsrc2` fixture without a MoonAnime segment or hover preview. Like every record here it reflects the layout of its own run, which has since changed.

`screenshots/` preserves the 2026-10-30 run, whose omitted reset capture has the same SHA-256 as its `appearance-before.png` (prefix `c4da62985a25`); both records remain in `screenshots/gallery-evidence.json`. That run predates the redesigned Home/Search header and player timeline features.

`gallery-release-0.1.0/` is the distinct 2026-10-24 run. Its raw JSON is unchanged and retains the reset record, whose digest equals its `appearance-before.png` digest (prefix `b3b308e2ba43`; full digest in `gallery-release-0.1.0/gallery-evidence.json`); only the redundant historical reset PNG is omitted. The corresponding raw JSON filenames resolve to `appearance-before.png` through their identical recorded hashes, without editing or losing any capture record.

Those runs recorded their environment, widget identities, observed state and digests, and those records still describe what those runs observed. They do not describe the current interface, they are not the source of the current README gallery, and their player frames must not be presented as current playback evidence.

## Historical TitlePage capture (2026-10-31)

`docs/images/screenshots/title-page-current-20261031.png` (stored as `screenshots/title-page-current-20261031.png`) is a separate manually captured TitlePage image from the running application on 2026-10-31. It is **not** part of any gallery evidence set and does not alter or replace any historical gallery file or digest.

- Platform: Windows, Qt 6.12.0, MinGW build `build/release/mikai.exe`.
- API: live anonymous Mikai API; no API key used or recorded. Captured title is ref `7461` ("Мачуха та зведені сестри, які не цькують мене" / "My Stepmother and Stepsisters Aren't Wicked").
- Isolation: staged temporary home/config/data/cache under `build/release/_capture-root`; the app was launched normally, not through a probe, with no user data destroyed.
- Window: 1505×1085 client pixels captured; interface language Ukrainian (system default), default appearance, no playback started.
- MPV runtime was available in the build tree but no video was played; this is a static widget grab.
- Not a probe run: no `gallery-evidence.json`, no clean-shutdown or worker-drain attestation, and no evidence beyond the file digest `47d76554533b674c914abf6c705012c8392dba22ac216834ff9ae637f7b763ea`.

## Capture procedure

### Manual capture (current gallery)

A manual capture is sufficient for documentation images. No probe run is required, and none is prescribed here; the historical probe galleries above remain valid evidence of the runs they recorded.

1. Build the revision you intend to document and launch the real application on a desktop session. Confirm the binary with `--version` or the startup log line (`mikai <version> (<commit>, built <timestamp>)`).
2. Confirm the window you are capturing belongs to that process, and that no privacy-sensitive control is visible: close or scroll away from API-token fields, and keep machine-specific catalogue history out of frame.
3. Capture the real window with an OS or desktop tool. Do not composite, mock up, or edit catalogue data, artwork or interface state.
4. Record what the image depends on: application revision, Qt/platform, interface language, accent and gradient, window size in pixels, whether anything was saved or applied, and whether any component was installed.
5. Compute and record a SHA-256 digest for each file, and list the images with their content in this file. Replace the previous gallery section rather than mixing old and new captures.
6. Recapture whenever the interface, the shown state or the capture inputs change; do not keep presenting an older image as current.

### Probe gallery (historical route)

The earlier galleries came from the opt-in probe with `MIKAI_BUILD_PROBES=ON`, run on an interactive desktop whose available work area is at least 1280×840, with working desktop OpenGL and the real desktop platform plugin (Windows or X11); offscreen/minimal platforms are refused. A run required a bright original local video of at least eight seconds with ready video-track metadata (audio optional), an installed Standard mpv runtime module, and network access to the catalogue API and artwork. It used only Original playback and non-AI comparison; it did not acquire models, runtimes or invoke AI inference.

From the build directory, for example:

```text
cmake -S . -B build -DMIKAI_BUILD_PROBES=ON
cmake --build build --target release_gallery_probe
set MIKAI_MPV_MODULE=C:\path\to\installed\standard\mpv\libmpv-2.dll
build\release_gallery_probe.exe --output-dir C:\path\to\new-gallery-output --video C:\path\to\original-demo.mp4 --video-credit "Creator; CC0 1.0" --video-source "Accurate source or creation details"
```

A run writes `gallery-evidence.json` with application/Qt/platform details, screenshot paths and SHA-256 digests, observed widget/playback state, the operator-declared video credit/source, repeated Appearance-control response and references to the real catalogue-window before/preview/reset captures, errors, and close/worker-drain evidence. The run succeeds only if all five real surfaces, all three supporting appearance captures, and a clean application shutdown are observed. Unavailable catalogue data or artwork is an error; there is no fixture or fabricated substitute. The probe records but cannot independently verify the supplied video attribution.

Use an absolute `MIKAI_MPV_MODULE` path to the installed Standard libmpv module DLL (not the mpv command-line executable); the probe does not search a user's install or download a runtime. If it cannot locate the Qt plugin tree, set `MIKAI_PROBE_QT_PLUGINS` to the Qt installation's `plugins` directory. It clears `MIKAI_API_KEY` and `MIKAI_PROBE_BUNDLE`, launches a verified copy in a fresh owned temporary root, and redirects app settings, home, cache, data, native store, `.env` lookup and working directory there. The temporary root is removed after the child exits; never point output into it or set isolation markers yourself. The application has a 180-second capture deadline and the isolation wrapper kills a child that exceeds 240 seconds.

The probe is developer/release tooling, not a product command or a CI screenshot generator. CI builds and exercises its own hermetic renderer smoke separately; it does not claim that this live-network gallery procedure was run.

## Using these images

Captures describe a single observation. Do not use any image here to imply sign-in, provider playback, AI inference, performance results or release QA. Catalogue content and appearance can change, and a fresh manual capture is required whenever the interface or shown state changes.
