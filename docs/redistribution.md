# Redistribution evidence and source fulfillment

> SHA-256 values in prose are 12-character prefixes; resolve each against the full-digest ledger below. Full digests also live in `corresponding-source/SHA256SUMS`, `corresponding-source/source-materials.json` and `packaging/provenance/*.json` where present — never trust a prefix alone.

This document records the source/artifact evidence required to accompany release binaries. It is not legal advice, a legal-approval statement, or a determination that a particular binary is cleared for redistribution. The platform manifests deliberately keep `publicReleaseReady` false where evidence is incomplete:

- `../packaging/third-party.json` — common rights/readiness record (including Windows and Linux blockers).
- `../packaging/provenance/linux-runtime.json` — observed Linux release tree, pinned input, recipe, hashes, notices, and unresolved mappings.
- `../packaging/licenses/linux/notices.json` — notice files observed in the staged Linux product and their limits.

## 4 December audit candidate

The [candidate record](release-status.md#development-and-audit-verification) identifies the exact AppImage, CI tarball, Windows installer and Windows portable ZIP. The AppImage runtime and CI tarball runtime have separate input digests. Use the recorded input for each package when matching binaries to sources.

The Windows Actions artifact includes the per-file inventory and the installer test receipt. On Linux, the AppImage inventory was checked against its pinned runtime build IDs and deployed Qt files. Both profiles still require a complete source and patch mapping, delivery materials and platform approval.

## Linux profile evidence

| Artifact | Size | SHA-256 pin | Full-digest location |
|---|---:|---|---|
| `release-artifacts/corresponding-source/qt-everywhere-src-6.12.0.tar.xz` | 443.4 MB (443,394,020 B) | `98ff4f44bac6` | Full digest ledger below; `corresponding-source/SHA256SUMS` |

- A reviewed Linux staging tree included the updated legal notices and a checksum sidecar.
- That profile used Ubuntu 24.04 / glibc 2.39; its `VERSION` identified Release, GNU 13.3.0, deployed Qt 6.12.0, and bundled mpv.
- Its `SHA256SUMS` covered the staged regular payload files. This is build/package identity and inventory evidence, not a runtime-QA result or complete redistribution clearance.

- The staged Qt 6.12.0 runtime consists of deployed Qt shared modules, plugins, translations and ICU 73.2; module attributions and Qt license texts are included under `share/licenses/mikai/third-party/`.
- The native Quick player requires Qt Declarative runtime components in addition to Qt base: Qml/Quick/QuickControls2 and the imported Qt Quick QML modules, including Controls Basic, plus their QML assets and plugin dependencies. The Windows payload uses a reviewed named QML import manifest; Linux deployment scans imports from the executable's `Mikai.App` module, which imports the shared `Mikai.Player` module. This changes the deployed Qt component inventory, not the Qt version.
- The Qt Declarative attribution file (`licenses/Qt-6.12.0-qtdeclarative-attributions.txt`) is generated from the official SDK SBOM and includes attributions for bundled third-party components. It is an SDK superset, not a per-artifact mapping: exact deployed modules/plugins, applicable license elections, corresponding sources, modifications and replacement/relinking fulfillment still need to be matched to each final package. The retained official Qt source archive and attribution do not by themselves close that obligation.
- The official source archive matches the official upstream checksum.
- Its acquisition is recorded in `source-materials.json`, whose `completeCorrespondingSource` field is `false`.
- This retained archive is evidence of that source material only, not a complete corresponding-source claim.
- Exact SDK build inputs, external ICU source/build correspondence, modifications, deployment scripts and component-specific source/relinking fulfillment still require evidence.

### Current Linux mpv input

The active archive is built by `packaging/mpv/build-tls-archive.sh` from the November upstream runtime at commit `41868e1757bea768b07b0e020aa11b9654772c22`.

| Archive | Bytes | SHA-256 |
|---|---:|---|
| mpv-linux-x64-2026-11-15-41868e1-tls-streaming.tar.zst | 43,506,313 | ffd16f82b8464a30dca08a66423d9929cdf8f666d78ac867cbf9379a5b1dbb92 |
| mpv-linux-x64-2026-11-15-41868e1.tar.zst | 42,312,923 | 361f4340546bedc302ceeb7dbef33807e3e903d8c8b10df99ab1a7f22c6ed58c |

The shipped rebuild uses FFmpeg n9.0.2 with OpenSSL, libplacebo filters and libx264. OpenSSL 3.0 and libx264.so.163 come from the Ubuntu 22.04 baseline. The original libmpv, libplacebo, shaderc, libass and Vulkan loader members are retained before packaging postprocessing. MVTools includes `licenses/mvtools/LICENSE` and `licenses/mvtools/UPSTREAM.md`. The transitive dependency sources, full notices and fulfillment remain open in [linux-runtime.json](../packaging/provenance/linux-runtime.json).

### Superseded Linux mpv evidence

- The October 24 Linux `c493f1c` inputs in the historical digest ledger predate the current TLS/streaming build.

- Release 2026-10-09, not current: the former archive `mpv-linux-x64-2026-10-09-19c0fcf.tar.zst` (SHA-256 `55af9ddbd694`; full digest: full digest ledger below) used source commit `19c0fcf89595` (full commit: full digest ledger below).
- The previously documented upstream workflow and `ci/build-linux-portable.sh` belong only to that superseded commit.
- The script selected Ubuntu 22.04 baseline container `ghcr.io/the-database/animejanai-linux-build:ubuntu2204`; Wayland 1.23.1; wayland-protocols 1.41; nv-codec-headers n13.0.19.0; FFmpeg n9.0.2 configured with GPL and version3; shaderc v2024.0; Vulkan SDK 1.3.296.0; libplacebo v7.360.1 with a source edit; a mutable libass `master`; and an mpv meson build enabling libmpv, CUDA, Vulkan and Lua.
- These values and recipe are not evidence for current assets. Do not identify a final object by SONAME alone.

- The project Linux packaging recipe verifies the original archive digest, removes excluded aliases/host libraries, copies only owned shared objects, checks ELF magic and sets each retained private object's RUNPATH to `$ORIGIN` with `patchelf`.
- Final hashes in staged `SHA256SUMS` are postprocessed-object hashes; the archive digest identifies the original bundle.
- `patchelf` version/hash and final-object-to-original-member build-ID/hash crosswalk were not retained.
- Keep original-asset hashes separate from final packaged hashes, and do not substitute a same-SONAME host library as source/build evidence.

- The product does not ship glibc or the ELF loader, and the release recipe excludes host graphics/display/driver-coupled libraries (including GL/EGL/DRM/GBM and CUDA/NVIDIA driver files).
- One graphics component is not excluded: `packaging/provenance/linux-runtime.json` records that the pinned archive bundles a Vulkan loader (1.4.363) because the runtime links it and an older host loader would disable mpv's Vulkan path. That loader's own source, version pin and notice mapping are not separately retained, and whether its licence text is among the staged third-party notices is not established — treat it as part of the outstanding Linux source/notice closure.
- The host graphics/GPU and session/audio services remain dependencies.
- The build host's glibc 2.39 is recorded but is not a minimum runtime guarantee.
- These distinctions do not establish compatibility with a particular host.

## Windows runtime license evidence

### Current Windows mpv input

The DEV archive selected by [windows-runtime.json](../packaging/provenance/windows-runtime.json) comes from commit `41868e1757bea768b07b0e020aa11b9654772c22` and [build run 43698509897](https://github.com/the-database/mpv-winbuild/actions/runs/43698509897). It contains the import data, `libmpv-2.dll`, `ajn-mvtools.dll`, and the MVTools notices. The CLI sibling does not contain the development input or libmpv DLL.

| Archive | Bytes | SHA-256 |
|---|---:|---|
| mpv-dev-x86_64-20261115-git-41868e1757.7z | 33,296,381 | 790ec5b0371f7d720c868abd8fe45331cef753991ca6ef1dc02d0efd3764332b |
| mpv-x86_64-20261115-git-41868e1757.7z | 34,102,233 | fa06b7c3f58181be098216e1bdfa20ad45d44c29b419e8c61f76d706d8309487 |

The selected DLL is `mpv/libmpv-2.dll` (123,084,288 bytes, SHA-256 `e4cecd94750a9eb23a8686fdd9e4a8dfcc8b63fbdcd6cfdcb03698193e9c9c58`). The verified addon sidecar declares GPL and static FFmpeg. The live FFmpeg version property reports `N-128820-g72f8c3376`. Transitive source and fulfillment remain open.

### Superseded Windows evidence

- The October 24 Windows `b4f9f5b` DEV, DLL and CLI entries in the historical digest ledger predate build run 43698509897.

- Release 2026-10-09, not current: the earlier Windows mpv-winbuild run 37965200722 and the 19c0fcf895 DEV asset are not evidence for the current pin.
- All subsequent configuration, FFmpeg, dependency and source-material claims in this subsection refer only to that superseded build.
- The matching `mpv-winbuild` run `37965200722` configuration logs, retained under `.probe-out/release-tools/windows-run-37965200722-logs` and `.probe-out/release-tools/mpv19c0-source-logs`, identify the selected `19c0fcf895` libmpv build as GPL-enabled, not the LGPL variant. Its static FFmpeg configuration reports GPL version 3 or later.
- A startup/version probe of the exact deployed DLL (SHA-256 `f7913c65750a`; full digest: full digest ledger below) reports FFmpeg `N-127263-g3fe6c8dee`; GitHub's primary commit API resolves this to `3fe6c8dee248` (full commit: full digest ledger below).
- The matching FFmpeg source archive and upstream license files are retained under `release-artifacts/corresponding-source/` (SHA-256 `29a6a1e99859`; full digest: full digest ledger below).
- This establishes the runtime-reported FFmpeg revision, not absence of downstream patches or the full static dependency/license/source closure.
- The selected runtime must not be presented as LGPL-only.
- `packaging/provenance/windows-runtime.json` and the shared rights manifest retain this evidence; release readiness remains false.

## Source acquisition since the prior review (superseded mpv build materials)

- The mpv, FFmpeg, Windows workflow and Linux recipe materials enumerated below relate to the superseded 19c0fcf895 / run 37965200722 build only.
- They do not correspond to the current Windows or Linux asset pins.
- Current Windows/Linux workflow logs, dependency versions, patch bytes, FFmpeg source and mpv source snapshots are not retained here; current source/license closure and corresponding-source delivery remain outstanding.

The following primary-upstream materials have been retained under `release-artifacts/corresponding-source/`; mpv-related entries are superseded-build materials only:

| Material | Status | Evidence |
|---|---|---|
| Official Qt 6.12.0 source archive | Retained | Remains retained and matches Qt's published SHA-256. |
| GitHub codeload source snapshot of `the-database/mpv` at commit `19c0fcf89595`, with upstream copyright/license files in the source tree | Superseded | SHA-256 `8b09edc8e410` (full digest: full digest ledger below); not a current pinned source snapshot. |
| Linux portable build recipe from that commit, including its inline libplacebo source edit, dependency selection, and collection procedure | Superseded | SHA-256 `f7c36af3bd1e` (full digest: full digest ledger below); not the current Linux recipe. |
| `mpv-winbuild` workflow YAML at run head `597bab33931c` | Superseded | SHA-256 `cd90a2562022` (full digest: full digest ledger below); documents only the superseded run recipe entry point, not the current build. |
| FFmpeg source archive at commit `3fe6c8dee248`, including upstream licensing files | Superseded | SHA-256 `29a6a1e99859` (full digest: full digest ledger below); relates only to the superseded binary's runtime-reported version, not the current FFmpeg string. |

- The files and digests are listed in `corresponding-source/source-materials.json` and `corresponding-source/SHA256SUMS`.
- The mpv snapshot is source for the superseded 19c0fcf895 repository commit only, not either current pin; it does not include separate dependency trees/submodules or establish that superseded binaries were built from that exact snapshot and dependency closure.
- The superseded Linux recipe has a mutable libass `master` input, unpinned submodule/dependency state, and uses a mutable image tag; the superseded Windows run's source cache and matching source trees are not retained.
- These materials do not establish corresponding-source completion or a valid source offer for the current binaries.

- The exact Linux inline libplacebo edit described here belongs only to the superseded 19c0fcf895 recipe (the replacement of `pool->idx_queues` with `0` in `src/vulkan/swapchain.c`); it is not evidence of a patch in the current build.
- The exact source tree on which that superseded edit ran is not retained.
- Do not label that recipe line as a standalone, matching patch artifact or infer an original-to-patched binary member mapping from the recipe.
- For Linux final files modified by `patchelf`, only identify a source member when an actual archive-member-to-final-file mapping is recorded; SONAME similarity is insufficient.

## Optional native AnimeJaNai components

These components are outside both platform profiles, and this section records only that boundary — not rights.

- `../packaging/third-party.json` (`optionalNative`) sets `includedInProfiles: false`, excludes the paths `native/components`, `native/assets`, `native/models`, `native/records`, `native/runtime` and the user's native component/model stores, and defers to `../native/manifest/components.json` as the separate authority for them.
- The current official **v0.22.2 / ABI 9** runtime and the historical private **ABI-8** build cohort are distinct: v0.22.2 is downloaded as a release asset into the user's per-machine component store, while the ABI-8 shim is a local MSVC build from the historical v0.9.0 baseline (`../native/manifest/sources.json`). Earlier v0.17.1 records left on disk are separate again. Neither cohort is cleared for public redistribution, and ABI 9 must not be paired with an ABI-8 mpv filter.
- The inference source declares no licence (`license: null` from the GitHub API; no `LICENSE`/`COPYING` or per-file headers for its own code). `ci/windows/TensorRT-RTX-NOTICE.txt` in the v0.22.2 source ZIP is NVIDIA's notice for the optional TensorRT-for-RTX overlay, not an upstream grant for that source.
- The opt-in Windows TensorRT-for-RTX 1.7 overlay (`aji_trtrtx.dll`, `tensorrt_rtx_1_7.dll`, `tensorrt_onnxparser_rtx_1_7.dll`) is NVIDIA proprietary under the NVIDIA TensorRT for RTX Software License Agreement, with NVIDIA's own required `TensorRT-RTX-NOTICE.txt` and `TensorRT-RTX-Acknowledgements.txt`. It is acquired only after an explicit user install action and is never part of the base installer or any distribution; there is no Linux RTX asset and a Linux RTX request fails by name. No clearance is claimed for it here.
- The separate Linux `aji-encode` asset is an optional offline CLI, not a playback dependency; it is not acquired or shipped automatically, and its FFmpeg dependency and rights need their own assessment.
- `../packaging/third-party.json` records these as open escalations (`ESC-1`, `ESC-2`, `ESC-3`, `ESC-5`, `ESC-6`) and states that the profile exclusion is not clearance. Nothing in this document does either.

## LGPL replacement and delivery scope

- The LGPL-3.0 text requires corresponding source for the LGPL-covered library, including modifications and the scripts needed to control compilation and installation, but it does not make exact toolchain/container image digests, byte-for-byte reproducibility, or reproducible-build certification a general legal prerequisite. Those details can be valuable technical evidence and may be necessary to explain or reproduce a particular build; they must not be conflated with the LGPL's source and replacement conditions.
- For an LGPL-covered library used through a suitable shared-library mechanism, the distributor must allow replacement with a modified compatible library and not impose restrictions that prevent exercising that right; the applicable LGPL terms also address reverse engineering for debugging modifications.
- Installation information is relevant when the work is conveyed in or for a User Product within GPLv3's definition and the conditions there apply; it is not a blanket requirement for every ordinary desktop distribution.
- Assess the actual product/distribution and the selected LGPL version rather than asserting either automatic applicability or automatic exemption. In particular, the shipped Windows Qt DLLs and Linux Qt shared libraries are dynamically loaded, but package evidence alone does not establish all replacement, source, notice, or installation-information conditions.

- A practical distributor-controlled route for a future release is a versioned companion corresponding-source archive offered alongside each exact binary release, with immutable digests and a retained copy for the required term.
- That archive can include the exact source, modifications, applicable license/notice texts, and required scripts; a release URL must remain under distributor control and actually serve the bundle.
- The retained Qt and mpv files are not yet that complete bundle, and nothing here claims a source offer has been published.
- Do not use external upstream links or binary SDKs as substitutes for a distributor-controlled offer.

## Combined practical source fulfillment

Prepare one release-specific source bundle for the exact Windows and Linux artifacts. Keep each binary's hash and package path associated with the corresponding component record; keep both source trees separate where they differ. Include, as applicable:

1. Exact corresponding upstream sources (including generated or vendored sources and submodules), version/revision, and the source archive's own digest.
2. Every patch, modification, configuration option, compiler/linker command, dependency source and build/install script used to produce or postprocess the shipped binary. Include the Qt deployment steps and the Linux `$ORIGIN` RUNPATH/patchelf step.
3. The applicable upstream copyright and license notices for every shipped component, preserved in the product and the fulfillment bundle. For Qt, map every deployed module/plugin to its own source package, attributions and license election; do not apply one blanket Qt license label.
4. The complete corresponding source required by each applicable license, including modifications and scripts needed to control compilation and installation where required. Build instructions/toolchain details help establish technical provenance and support rebuilding, but exact toolchain/container digests and bit-for-bit reproducibility are not blanket legal prerequisites. For libraries subject to relinking/replacement terms, demonstrate the actual permitted replacement mechanism and assess whether installation information applies to the conveyed product.
5. A source delivery path that remains available for the distribution's required period and is bound to the specific binary release by immutable digests. Check source-availability obligations and delivery terms against the actual selected license text; do not treat a general link to upstream or a binary SDK as corresponding source.

- The retained Qt and mpv source archives, recipe files, and final payload inventories do not complete the corresponding-source bundle for either platform.
- Windows still needs the exact linked FFmpeg/dependency sources, patches, linked license closure, and matching Qt/MinGW source/build and replacement fulfillment.
- Linux still needs the exact private-library source trees and per-component notices, matching asset-to-source evidence for its mutable dependency inputs, Qt/ICU source/build correspondence, and the final-to-original member crosswalk.
- Do not clear either platform's readiness blocker until the specific artifact and fulfillment evidence is retained and reviewed.

- The distributor-controlled mechanism identified here is a release-specific companion source archive attached to the same versioned release as each binary package, with an immutable digest and retention under distributor control.
- It is supported by actual retained Qt/mpv source and recipe materials, but cannot yet contain the complete corresponding source and notices for the supplied runtimes, so it is not an active compliant source offer.
- The conservative alternative is to withhold these binary packages until the missing runtime source/license materials are recovered or the runtime is rebuilt with a complete, controlled source and notice closure while preserving the intended portable playback feature set.
- Do not silently substitute host libraries, disable bundled playback, or claim readiness.

## Full digest ledger

Full digests and commit IDs corresponding to the pins above. SHA-256 values are also in `corresponding-source/SHA256SUMS` and the applicable provenance/source-material records.

| Artifact / identifier | Full SHA-256 digest or commit ID |
|---|---|
| Qt 6.12.0 source archive | `98ff4f44bac6ec3e1e62ee2a4316ae0e3d15badb015d753cc0268a20db52f165` |
| Current Linux mpv source commit | `c493f1c7e10a6b2301653596e7deeb91295d3148` |
| Current Linux shipped archive | `6796d922cfd3ffb9bcd8948f77c609a4055ac343a9898f2433d2aa4b0eb6a17d` |
| Current Linux published archive | `b6281a2c924157a01f4a66f49dda3029b11378ffd982a974cdcbdb474c0befc7` |
| Superseded Linux archive | `55af9ddbd694366ba016b9e421a6abae78f8559887b7591f7820eca8d5b2bf37` |
| Superseded Linux mpv source commit | `19c0fcf89595e6ab33908299207c555b67e81558` |
| Current Windows DEV asset mpv commit | `b4f9f5bfed18d5ce610af28024986410dd9bdaae` |
| Current Windows DEV asset archive | `2efe77b9e3028c32cd74c9d871c5d2cd8315758d0da3f59bf64c867c8e7e6d0c` |
| Current Windows extracted `libmpv-2.dll` | `d22a8a765abe26ac94614b0f09d1d78b3ceafb4f2d70fd904909232e0784c4a3` |
| Current Windows CLI sibling archive | `3ba568335b83fa19f2b3c2a63b5264ffd57406e173e0401faebb1ac2f59b3154` |
| Superseded Windows DLL | `f7913c65750a53365a67ac0296baab5f8dcc1d406c697fa9249e83ed8391e090` |
| Superseded FFmpeg source commit | `3fe6c8dee248df6732c400bced46d8d0557d3444` |
| Superseded FFmpeg source archive | `29a6a1e9985937f9c5b48e04784fb223eec5872f71fc6feae2c97403821b75cb` |
| Superseded mpv source snapshot | `8b09edc8e4107595c2ed27ae57d30a18e65d19f5c64910856633f0f992bf1ecf` |
| Superseded Linux build recipe | `f7c36af3bd1e02fb1e0a027cd758a132cbad0baed35ac01a552e44831226067a` |
| Superseded mpv-winbuild workflow head | `597bab33931cbd2ec29abe9d44a29e6363da7499` |
| Superseded mpv-winbuild workflow YAML | `cd90a256202223e5eaeb176a541fda24f860ed65414cff7199bc0e5d5973b2f9` |

## Anime4K shaders and optional upscalers

**Anime4K shaders.** The 49 GLSL files are not stored in this repository. `packaging/shaders/anime4k-manifest.json` pins one `bloc97/Anime4K` commit with a SHA-256 per file, `cmake/FetchAnime4K.cmake` materialises that pin at build time, and every staged file is digest-checked. Released packages contain the files with their upstream copyright and licence headers intact; the source archive contains the pin, not the bytes. The project makes no licence claim of its own over them.

**Optional upscalers.** The four ONNX graphs the Upscalers page offers are not bundled and are not redistributed by this project. A viewer downloads a graph from the publisher's own endpoint at their own request; the published model cards declare no licence, and the app states that position on the page and in the catalogue. Packaging, the release artifacts and the source archive contain no upscaler bytes — only the pinned download identities (URL, length, SHA-256) used to verify a download.
