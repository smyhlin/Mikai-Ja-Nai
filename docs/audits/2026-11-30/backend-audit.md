# Backend, native runtime and shared GUI audit

Review date: **2026-11-30**. Repository: [smyhlin/Mikai-Ja-Nai](https://github.com/smyhlin/Mikai-Ja-Nai).

This report covers the backend/native workstream of the repository audit. It records implemented changes, the evidence used to assess them, and the boundaries that remain open. The consolidated [audit overview](README.md) owns repository-wide issue status and final integration results.

## Scope and evidence level

The workstream started at `811f997b39642cc258a7d818a0c131c65d4fd023`. The coverage snapshot ends at workstream commit `9500aa3e7d10d96416d2981ad1a7c0694bd2d1b6`, before this documentation commit. It includes `src/backend/**`, `src/gui/**`, `src/player/native/**`, `native/**`, the corresponding backend/native C++ tests, and explicitly coordinated subtitle, model-download and public-UI call sites.

[backend-coverage.json](backend-coverage.json) records **235 files, 112,041 lines and 5,153,681 bytes**. Each entry contains its path, SHA-256 fingerprint, size, line count, review depth, issue associations, and line anchors for network, filesystem, subprocess, concurrency, ABI, parsing, cancellation and integrity operations.

| Review depth | Files | What the label establishes |
|---|---:|---|
| Targeted changes and regression review | 37 | Changed logic and adjacent ownership/call boundaries were inspected and supported by focused regressions. |
| Targeted risk review | 10 | A specific trust, lifecycle, cache or publication boundary was manually traced. |
| Inventory and pattern scan | 182 | The file was enumerated, fingerprinted and scanned; this does not establish that every line was manually reviewed. |
| Delegated OS integration review | 6 | Inventory is present here; the root workstream owns implementation and deeper review. |

The later #342 follow-up starts from integration commit `0bbe34f` and ends at workstream commit `2539e7b`. The coverage file preserves the original snapshot and adds a separate 16-file hash delta, including the two new `NativeModelFiles` paths; it does not retroactively label unrelated integration edits as manually reviewed.

The inventory includes substantial native patches and tests. Counting them as covered inventory must not be confused with proving GPU behavior, binary ABI compatibility on every platform, or every line of third-party patch code. Fingerprints describe this workstream's snapshot; the consolidated repository inventory describes every original path at its explicitly recorded integration snapshot.

## Findings and delivered behavior

| Issue | Finding | Result in this audit |
|---|---|---|
| [#322](https://github.com/smyhlin/Mikai-Ja-Nai/issues/322) | Artwork downloads and compressed image expansion could consume excessive memory. | A default encoded-response ceiling and independent decoded-dimension/pixel limits are implemented. |
| [#342](https://github.com/smyhlin/Mikai-Ja-Nai/issues/342) | Model call sites ignored catalogue byte counts and downloaded into unrestricted buffers. | Streaming file acquisition and bounded file publication now replace whole-graph buffers at all three model workers, with exact pins, owned temporary cleanup and publisher checks at every hop. |
| [#329](https://github.com/smyhlin/Mikai-Ja-Nai/issues/329) | AJI validation/extraction waits did not consistently observe cancellation. | Cancellation predicates reach shared work scopes and bounded subprocess waits; downloaded pinned files stop at their byte budget. |
| [#326](https://github.com/smyhlin/Mikai-Ja-Nai/issues/326) | Interrupted installation backups could be aged away or mishandled before a verified canonical installation existed. | Current-release AJI/RIFE recovery, publication and stage pruning share process locks. Unique verified backups can be restored; ambiguous/unverified copies survive with diagnostics. |
| [#327](https://github.com/smyhlin/Mikai-Ja-Nai/issues/327) | Application identity and native-root caching could strand legacy stores. | Safe legacy-root discovery is implemented here; application-identity ordering and asynchronous maintenance are integrated by the root workstream. |
| [#340](https://github.com/smyhlin/Mikai-Ja-Nai/issues/340) | OpenSubtitles redirects could bypass the initial download-URL policy. | Every hop is checked. Integration adds exact service hosts, port 443 and five redirects. **Partial:** DNS answer validation/connection pinning is not implemented. |
| [#354](https://github.com/smyhlin/Mikai-Ja-Nai/issues/354) | Portable updates could replace an installation incrementally, use the wrong archive level, or continue while the application remained alive. | Helpers stage complete replacements on the target filesystem, verify package shape and relaunch path, preserve the prior tree, and fail closed on a live PID or failed publication. |
| [#356](https://github.com/smyhlin/Mikai-Ja-Nai/issues/356) | Clearing an API key could report success after durable-file removal failed. | Secret-store clearing propagates removal/settings-sync errors. The player/UI workstream separately adds truthful Save feedback. |

### 1. Bounded network and image acquisition

The shared [HTTP transport](../../../src/backend/HttpTransport.cpp) enforces byte ceilings when headers become available, while receiving data, and when draining the final bytes. The final check also covers replies that are already finished when the caller receives them. Cancellation, timeout and over-limit failures return no partial successful body.

[MikaiClient](../../../src/backend/MikaiClient.cpp) gives ordinary artwork fetches a **16 MiB** default ceiling. An absent or nonpositive caller override cannot silently select unlimited artwork buffering. The initial model fix supplied each catalogue entry's expected byte count. The follow-up now routes all three model workers in `UpscalersPanel` and `ComponentStoreTabAcquisition` through the existing `downloadToFile` path, which rejects an oversized response during transfer.

The [image decoder](../../../src/gui/ImageDecode.cpp) independently rejects unknown/invalid dimensions, either dimension above **32,768**, or an image above **32 × 1024 × 1024 pixels**, including the requested scaled decode. This matters because a small compressed file can expand far beyond its encoded network size.

The model workers now own a `QTemporaryDir` for their entire operation. The downloader streams to a private sibling partial and only publishes the temporary download after its exact size and SHA-256 match. The new file overloads of `installUpscalerFile` and `publishSpatialAssetFile` use a shared **64 KiB** copy/verification primitive. They recheck the source before publication and while copying it, so a changed disk file cannot inherit the earlier network verdict. The existing byte APIs remain available for compatibility, but these workers no longer acquire a whole-graph `QByteArray`.

Owned-root and reparse checks remain in force. Upscaler catalogue installers take a per-target process lock, verify both existing graph bytes and the existing registration before treating a repeated install as a no-op, and refuse conflicting files or records. A private sibling stays owned by RAII through registration; failures discard this operation's new copy. Spatial staging is also RAII-owned, with open-file scopes ending before directory cleanup or publication, including the Windows path. The licence manifest and notice remain beside every published spatial graph.

The callers retain their existing **120-second** component-store and **300-second** upscaler-panel overall deadlines, alongside the downloader's 60-second idle limit. Existing progress callbacks and nested work cancellation scopes remain connected. A policy-controlled download permits at most five redirects. Raw GitHub spatial downloads remain on `raw.githubusercontent.com`; Hugging Face downloads allow only the explicit HTTPS/443 publisher and CDN/LFS names reviewed against its [download documentation](https://huggingface.co/docs/hub/en/models-downloading) and [machine-readable endpoint list](https://huggingface.co/.well-known/meta.json). No arbitrary `*.hf.co`, S3 or CloudFront host is admitted, and a remote response cannot expand the policy.

[backend-model-streaming-proof.json](backend-model-streaming-proof.json) records the exact source hashes and validation boundaries. A generated 128 MiB source was refused after reading its 1 MiB pin plus one byte; every requested read was at most 64 KiB. This establishes bounded reads and early refusal, not an exact process peak-RSS number for Qt/TLS internals. A separate live check acquired **all four upscaler graphs and one 740,318-byte spatial graph**, 9,311,483 bytes in total, using the compiled pins and actual publisher redirects. Registration, spatial licence retention, idempotence and cancelled spatial staging passed inside disposable storage. No model inference or GPU work ran. Exact hostname policy is also separate from DNS connection pinning, which remains open under #340.

### 2. Redirect policy and cancellation

[HttpFetchOptions](../../../src/backend/HttpTransport.hpp) now accepts a URL predicate that runs before the initial request and before each redirect destination is contacted. Credential-bearing requests continue to obey their original-origin restriction. The regression server records whether a rejected destination was contacted, so the redirect tests check an observable security boundary rather than only a returned error.

The subtitle client uses this policy. The integrated root follow-up restricts download hosts to `www.opensubtitles.com` and `dl.opensubtitles.com`, requires HTTPS on default port 443, and limits redirects to five. Hostname text validation is not a DNS-rebinding defence: a resolver answer is not pinned to the actual socket connection. That remaining requirement keeps #340 partial.

[WorkCancellationScope](../../../src/backend/Cancellation.hpp) can borrow an existing cancellation predicate, preserving outer scopes and preventing a dangling rvalue predicate. AJI import/acquisition propagates it through process validation and extraction. Process startup/completion have finite deadlines, and the cancellation path terminates owned tool processes. Tests exercise a deliberately hung process, nested cancellation scopes, and an oversized streamed response. No real runtime installation was cancelled or replaced during validation.

### 3. Verified native installation recovery

The first change stopped age-based deletion of `.previous` backups and checked rollback results. That mitigation alone did not complete #326. The follow-up introduced [NativeInstallTransaction](../../../src/player/native/components/NativeInstallRecovery.cpp), used by AJI and RIFE installers and by the new recovery worker.

AJI backends share a lock in their release directory; RIFE uses a lock beside its release target. `QLockFile` provides cross-process exclusion. Lock acquisition is nonblocking, and age alone cannot steal a live, long-running installer lock. The lock spans staging, recovery and publication. Pruning acquires the same lock before removing the relevant old stage.

Recovery recognizes the legacy fixed backup name and the installer's UUID backup names. It confines every target, stage, lock and candidate beneath the owned native root and rejects symlinks/reparse paths. The production validators check component identity, exact inventory, sizes and hashes:

- AJI reuses backend/version/ABI-record, architecture and closure checks, including shared-runtime references when present. Recovery does **not** load an interrupted backup merely to inspect exported ABI functions. Local imports were validated when recorded; recovery re-establishes their recorded byte identity.
- RIFE requires the compiled archive/release identity and the exact 47-graph inventory, then hashes the graph bytes against compiled pins. Matching names and sizes alone are insufficient.
- Recovery metadata reads have a 4 MiB bound. Hashes and directory enumeration observe cancellation.

The state transitions preserve evidence:

| Observed state | Recovery action |
|---|---|
| No recognized backup | Return without hashing the ordinary canonical installation. |
| Canonical installation verifies | Remove only backups that independently verify as the same supported component; preserve unknown or unreadable candidates. |
| Canonical missing/invalid; exactly one verified backup | Preserve an invalid existing canonical tree under a unique unusable name, then restore the verified backup. |
| No verified backup or several verified backups | Keep candidates and report the reason; do not guess which copy should become canonical. |
| Restore/publication rename fails | Attempt checked rollback; if rollback also fails, retain the surviving copies and name the failure. |
| Cancellation before mutation | Preserve candidates untouched. |
| Cancellation during the two-rename publication window | Complete publication or rollback before returning, avoiding a deliberately half-finished transition. |

The public `recoverNativeInstallations` API is explicitly blocking worker work. Root integration runs maintenance after the window appears on the transfer worker, keeps basic playback readiness independent of optional model hashing, and refreshes component inventory after recovery.

Automatic recovery knows the **compiled current AJI and RIFE releases**. Historical releases for which this binary lacks identity validators remain preserved. Multiple valid local variants require an explicit human choice. The tests establish process-interruption states and rename-failure behavior; they do not simulate storage-controller power loss or prove directory-fsync durability.

### 4. Portable updater transaction and genuine package layout

The updater finding was reproduced from [UpdateCheck](../../../src/backend/UpdateCheck.cpp) and the actual packaging contract. Linux tarballs contain one `mikai-<version>-linux-x86_64` directory, with `bin/mikai` pointing to a versioned executable. CMake's executable `VERSION` property means the launcher is normally a symlink, not a regular unversioned binary.

The [generated helpers](../../../src/backend/UpdateInstallerScripts.cpp) now validate the target, wait a bounded interval for the old process, stage extraction separately, and prepare a full replacement beside the destination. Linux tarball updates clone the existing tree before overlaying the new package so user-added files and native stores survive. Publication renames the old target into retained backup storage and moves the verified staged tree into place.

A separate review caught an initially overstrict launcher rule. The corrected helper supports the genuine `bin/mikai -> mikai-<new-version>` layout and contained relative shader links. It rejects absolute, escaping, dangling/cyclic payload links and linked executable ancestors. The staged launcher must resolve to the new package's contained executable, not the old versioned filename. A hostile tar member that attempted to write through an earlier symlink failed closed under GNU tar; the outside sentinel and original installation were unchanged.

AppImage updates copy to the target filesystem before either rename and preserve executable permissions. Windows portable helpers use a complete staged tree, reject reparse paths and unsafe ZIP members, retain rollback state, and restore the previous installation if the new executable cannot be started. Those Windows-specific execution paths require Windows CI; Linux proof is not substituted for it.

Keeping the prior tree is intentional and costs disk space. Linux uses reflinks when available and otherwise performs a full copy. Low disk/copy failure leaves the original installation in place. There is no new automatic deletion policy for the retained updater backup.

### 5. Durable credentials and legacy stores

[Win32Support](../../../src/gui/Win32Support.cpp) no longer ignores `QFile::remove` failure when clearing the durable OpenSubtitles key. A failed removal reports an error and preserves legacy settings, permitting a meaningful retry. Settings removal and persistence are synchronized and checked. The synthetic failure fixture puts a directory at the credential-file path; it never reads or removes a user's actual key.

[NativePaths](../../../src/player/native/bundle/NativePaths.cpp) selects an existing safe canonical native store first, then an existing safe organization-less legacy store when the canonical store is absent. Explicit overrides and portable-store precedence remain applicable. No silent merge or destructive migration occurs, and unsafe linked legacy roots are rejected.

Additional targeted reviews traced shared-runtime store ownership/relocation, runtime discovery and image checks, prepared-artifact publication, work-lease release behavior, model digest boundaries, catalogue watching, and idle-inhibitor lifetime. Those reviews did not establish additional reproducible defects in this workstream. They do not certify those entire subsystems.

## Verification and reproducibility

All destructive-looking operations below used newly created isolated fixtures. No live application installation, user native store, subtitle key, GPU runtime or third-party release was replaced.

| Evidence | Observed result | Boundary |
|---|---|---|
| Generated Linux updater script scenarios | 10 scenarios passed, including live PID refusal, copy failure, publication failure, failed rollback and AppImage staging. | Synthetic portable layouts, no live self-update. |
| Compiled `TestUpdateCheck` through the production isolated launcher | **23 passed, 0 failed, 1 Windows-only skip; launcher exit 0**. | Includes versioned launcher/shader links and hostile tar traversal. |
| Compiled `TestNativeInstallRecovery` through the production isolated launcher | **17 passed, 0 failed, 0 skipped; launcher exit 0**. | Deterministic validator tests state transitions, cancellation, symlinks, competing locks and pruning exclusion. |
| Production AJI/RIFE validator proof | Exit 0 for AJI restore/idempotence and rejection of changed bytes, unknown entries and ambiguous backups; RIFE size-only fixture rejected. | AJI fixture binaries are headers, not executed libraries; no genuine RIFE model payload downloaded. |
| Synthetic credential proof | Save/load/clear, failed removal, legacy retention and successful retry passed. | Private XDG configuration path asserted before file operations. |
| Streaming follow-up `TestUpscalerCatalog` through the production isolated launcher | **17 passed, 0 failed, 0 skipped; launcher exit 0**. | Includes bounded generated input, wrong pins, preserved existing records, cancellation and spatial refusal. |
| Streaming follow-up `TestDownloads` through the production isolated launcher | **30 passed, 0 failed, 1 opt-in network skip; launcher exit 0**. | Includes oversize, exact pins, trickle deadline, local-copy deadline, blocked redirect contact, redirect cap and allowed CDN handoff. |
| Compiled publisher live proof | **5 real pinned graph cases passed; launcher exit 0**. | All four upscalers plus one spatial graph; disposable publication only, no user store, inference or hardware benchmark. |
| Changed UI compilation and translation release | Both UI translation units pass configured compiler flags; 24 new messages translated, `lrelease` reports 2,776 finished and 0 unfinished. | Focused compilation is not a substitute for the consolidated full build. |
| Subsequent integrated CTest / platform evidence | Completed local integration and separate hosted/platform status are recorded in [validation.md](validation.md); the workstream results above retain their snapshots. | Not inferred from the standalone results above. |

The initial standalone updater run exposed a useful gap only when exercised through the real test launcher: the helper correctly detached the replacement, but the tiny synthetic replacement could outlive its test and violate the launcher's descendant contract. The fix appends a **fixture-only `wait`** so the helper reaps its finite synthetic child. Production relaunch behavior and the launcher's leak guard remain unchanged. The complete isolated updater suite then passed with no surviving descendants.

Evidence logs on the audit host are `/tmp/mikai-audit-20261130/backend-update-isolated.log`, `backend-native-recovery-isolated.log`, `backend-update-repro.json` and the generated validator/credential proof sources in that directory. Streaming logs and the standalone live-proof source are under `/tmp/mikai-audit-20261130/model-streaming/`; their durable summary is the linked JSON report. The lasting regression tests are in the repository; temporary logs are supporting session evidence, not the sole implementation record.

## Commit provenance

The implementation was prepared on an isolated worktree and cherry-picked into integration. These mappings distinguish workstream history from the final branch history.

| Workstream commit | Integrated commit | Change |
|---|---|---|
| `eed87e53` | `c5fdd34` | Byte budgets, redirect predicates, cancellation propagation, legacy-root selection and initial backup preservation. |
| `7a78873c` | `fc102af` | Transactional portable/AppImage updater helpers and regression fixtures. |
| `9a16ab97` | `5d3ed20` | Durable credential-removal failure propagation. |
| `b828028b` | `745187b` | Genuine versioned Linux launcher and contained-link support. |
| `85ed29c3` | `40941f9` | Reap finite updater fixture children under the real launcher. |
| `9500aa3e` | `c672e05` | Verified current-release native recovery and shared installation/pruning locks. |
| `2539e7b` | `70d2e10` | Streaming model acquisition/publication, exact publisher policy, deadlines, regressions and Ukrainian messages. |

The remaining material boundaries are explicit: **#340 still lacks DNS connection pinning; Windows and GPU behavior need their own execution evidence; recovery deliberately preserves historical or ambiguous candidates instead of inventing identity.**
