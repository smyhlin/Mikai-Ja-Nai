# Mikai Ja Nai documentation

[Project overview](../readme.md) · [Stable downloads](https://github.com/smyhlin/Mikai-Ja-Nai/releases/latest) · [Release status](release-status.md)

## Use the application

| I want to… | Open |
| --- | --- |
| Pick a package, check its SHA-256, and run the app | [Install and update](installing.md) |
| Search the catalogue, choose a translation team, open a shared link, or continue an episode | [User guide: catalogue and episodes](user-guide.md) |
| Play a file, seek, use PiP, attach tracks, or cut an MP4 | [Player guide](player-guide.md) |
| Send video to Chromecast or Apple TV, or browse and play on an iPad, phone, or Smart TV | [Watch on another device (Cast & Mikai Web)](cast.md) |
| Compare the same frame across processing choices and save a flicker export | [Compare two processing results](compare-guide.md) |
| Select Anime4K, install an AnimeJaNai backend, register models, or run a benchmark | [Video processing guide](processing-guide.md) |
| Change appearance, quotas, credentials, scaling, system integrations, and updates | [Settings guide](settings-guide.md) |
| Diagnose a launch, source, display, processing or updater problem | [Troubleshooting](troubleshooting.md) |

The guides describe the source tree they accompany. Where behavior differs from the stable release, follow the version notes in [Install and update](installing.md#stable-builds-and-source-builds). Use `mikai --version` to identify the binary when matching a guide or reporting a problem.

## Build, verify or distribute

| Task | Reference |
| --- | --- |
| Configure the Qt 6.12 toolchain and run the build, CTest suites, or probes | [Building from source](building.md) |
| Understand catalogue, playback, processing and lifetime boundaries | [Architecture](architecture.md) |
| Trace Linux AnimeJaNai loader/admission errors | [AnimeJaNai on Linux](animejanai.md) |
| Prepare Windows or Linux artifacts, checksums and evidence | [Packaging and release](releasing.md) |
| Read the native engine, component store, and model contracts | [Native runtime documentation](../native/README.md) |
| Review rights and source obligations | [Redistribution evidence](redistribution.md) and [Third-party notices](../native/manifest/THIRD_PARTY_NOTICES.md) |
| Find recordings, fixtures and scope of previous checks | [Screenshots](images/README.md), [Verification fixtures](../tests/fixtures/README.md), and [Benchmarks](../bench_results.md) |
| Check published changes and recent source validation | [Changelog](../CHANGELOG.md) and [Release status](release-status.md) |

The [Mikai Public API documentation](https://api.mikai.me/public/docs) describes the upstream service. Use [Contributing](../CONTRIBUTING.md) for project conventions and [Security](../SECURITY.md) for vulnerability reporting.
