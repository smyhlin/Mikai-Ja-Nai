<p align="center">
  <img src="resources/app/mikai.png" width="96" alt="Mikai Ja Nai app icon">
</p>

<h1 align="center">Mikai Ja Nai</h1>

<p align="center">An unofficial Mikai catalogue client and libmpv video player for Windows and Linux.</p>

<p align="center">
  <a href="https://github.com/smyhlin/Mikai-Ja-Nai/releases/latest"><strong>Download stable</strong></a> ·
  <a href="docs/installing.md">Install and verify</a> ·
  <a href="docs/README.md">Documentation</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

Browse and search the [Mikai](https://mikai.me) anime catalogue, choose a release and episode, or open a local video without a catalogue connection. Mikai Ja Nai is independently maintained. The Mikai service and its providers determine which catalogue titles and streams are available.

## Get started

| Platform | Choose a package |
| --- | --- |
| **Windows x64** | Run the per-user setup for a Start Menu entry, or extract the portable ZIP and run `mikai.exe` from the extracted folder. |
| **Linux x86_64** | Use the AppImage or extract the release tarball and run `bin/mikai`. The packages still need a compatible Linux host, graphics driver and audio stack. |

Download `SHA256SUMS` from the same release as your package. Follow the [platform-specific install steps](docs/installing.md) to verify the download and start the app. The published builds are unsigned.

- **Watch a file.** Choose **Open video → Video file…** or drop a video onto the app. Local playback works without an API key or optional AI components.
- **Find a series.** Press **Ctrl+K**, search by title, then choose a release, provider and episode. Catalogue browsing works anonymously within the service's quota.
- **Watch on another device.** Share the current video to Chromecast or Apple TV, or open Mikai Web on an iPad to browse the catalogue and play episodes with optional AnimeJaNai processing on the PC. See [Casting and Mikai Web](docs/cast.md).
- **Compare a picture.** Right-click the video and select **Compare quality**. Inspect two renders at the same source position or export a Flicker comparison.

## What you can do

| Workflow | Guide |
| --- | --- |
| Search by title, filter by genre or team, share playback links, and keep episode progress on this machine. | [Catalogue and episodes](docs/user-guide.md) |
| Use timeline previews, picture-in-picture, audio and subtitle tracks, or save a short original-media MP4. | [Player and clip export](docs/player-guide.md) |
| Cast to Chromecast or Apple TV, or browse and watch on an iPad, phone, or Smart TV with Mikai Web. | [Casting and Mikai Web](docs/cast.md) |
| Inspect Original, Anime4K and available AnimeJaNai or Native spatial candidates with split, flicker and difference views. | [Compare and export](docs/compare-guide.md) |
| Apply Anime4K shaders, acquire compatible AnimeJaNai components, configure models or benchmark a processing chain. | [Processing and benchmarks](docs/processing-guide.md) |
| Configure the English or Ukrainian interface, display scaling, tone mapping, credentials and updates. | [Settings and local data](docs/settings-guide.md) |

<table>
  <tr>
    <td width="50%"><img src="docs/images/gallery-2026-12-11/player.png" alt="Mikai Ja Nai player showing a paused test video with transport and track controls"></td>
    <td width="50%"><img src="docs/images/gallery-2026-12-11/compare.png" alt="Mikai Ja Nai Compare window showing Original and Anime4K on the same source frame"></td>
  </tr>
  <tr>
    <td align="center">Player</td>
    <td align="center">Original and Anime4K in Compare</td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/images/gallery-2026-12-11/cast-dialog.png" alt="Play on another device dialog with Chromecast, Apple TV, and iPad options"></td>
    <td width="50%"><img src="docs/images/gallery-2026-12-11/webui-player.png" alt="Mikai Web browser player streaming an episode over the local network"></td>
  </tr>
  <tr>
    <td align="center">Play on another device (Cast)</td>
    <td align="center">Mikai Web browser player</td>
  </tr>
</table>

The images show `0.2.5` playing a synthetic fixture (desktop captures via `release_gallery_probe`, Mikai Web via `companion_browser_fixture`). Browse the [full screenshot gallery](docs/images/README.md) for all 28 captures, SHA-256 digests, and capture scope.

## Help and development

Use [Troubleshooting](docs/troubleshooting.md) for startup, streams, optional runtimes and updates. Check the [release status](docs/release-status.md) to distinguish published packages from newer source and CI evidence.

Mikai Ja Nai uses C++20, Qt 6.12, Qt Quick and libmpv. See [Building](docs/building.md), [Architecture](docs/architecture.md), [Packaging](docs/releasing.md), [Contributing](CONTRIBUTING.md), and [Security](SECURITY.md).

The application source is available under the [Unlicense](LICENSE). Qt, [mpv](https://mpv.io/), [Anime4K](https://github.com/bloc97/Anime4K), [mpv-AnimeJaNai](https://github.com/the-database/mpv-AnimeJaNai), runtimes and models retain their own terms. Review the [third-party notices](native/manifest/THIRD_PARTY_NOTICES.md) and [redistribution evidence](docs/redistribution.md) before shipping a build.
