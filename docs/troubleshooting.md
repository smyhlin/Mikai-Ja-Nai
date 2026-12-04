# Troubleshooting

Open **Open video → Video file…** and try a familiar local file in **Original**. Note the first failing step, then use the matching section below. Keeping the same file and changing one setting at a time makes it easier to isolate the fault.

## Installation and startup

| Symptom | Check |
| --- | --- |
| Setup or archive is incomplete | Recheck the chosen package against `SHA256SUMS` from its release. Extract the complete archive into a new writable folder. [Install steps](installing.md) |
| Windows reports `pthread_cond_timedwait64` missing from `libwinpthread-1.dll` | Use v0.2.4.2 or a later stable release. Keep the replacement package's DLLs together. [Windows hotfix](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.2.4.2) |
| An AppImage fails to mount | Check its execute bit and try `APPIMAGE_EXTRACT_AND_RUN=1` as shown in the [Linux instructions](installing.md#linux-x86_64). |
| Qt or OpenGL initialization fails | Record the exact loader or Qt platform error, the package type, session type (Wayland/X11) and graphics driver. Check the package's prerequisites. [Build and runtime notes](building.md#platforms-and-prerequisites) |
| I do not know which copy started | Run the exact installed executable or package entry point with `--version`. Compare the revision and build time as well as the version string. [Release status](release-status.md) |

## Catalogue and sources

| Symptom | Check |
| --- | --- |
| Search or Home fails but a local file plays | Check the **RPM** indicator and quota reset. Under **Settings → Application → Access**, use **Test** if you configured a Mikai key. Retry missing filter dictionaries in **Filters**. |
| A catalogue episode does not play | Check the title's licensing message, then try another provider or release that supplies the same episode. If the episode says there is no video for this player, click it again to retry. API-marked unavailable entries stay disabled. |
| A URL plays once, then cannot reopen | Try a fresh URL from the provider. Some addresses expire or require their original session. For catalogue playback, the player requests a fresh link once per open attempt. **Retry** starts another attempt. When reporting this, describe the provider and error without sending the actual stream URL. |
| A playback link opens a browser or another handler | Paste it into **Open video → Video URL…**. Check the [shared link instructions](user-guide.md#open-a-shared-playback-link) for OS registration. |

## Picture, audio and controls

| Symptom | Check |
| --- | --- |
| Black picture, stutter or excessive GPU use | Return to **Original** and play the same section. If it persists with a local file, record codec, source resolution, frame rate and GPU driver. If it follows a processing selection, use the next section. |
| HDR looks washed out or too dark | Check **HDR playback** tone mapping and the display's HDR setting. Record the source badge and output environment separately. [HDR controls](settings-guide.md#hdr-playback) |
| Wrong shape, cropping, or unexplained zoom | Set **Native (fit to window)** and inspect the saved zoom under **Application → Access → Video scaling**. [Scaling behavior](settings-guide.md#video-scaling) |
| Subtitle is missing or early/late | Select the track or attach it from disk, then adjust or reset **Subtitle delay**. External audio attachment is available for local videos. [Track controls](player-guide.md#external-subtitles-and-audio-tracks) |
| PiP will not move, resize or stay on top | Use **Restore full player**. PiP behavior depends on the compositor or window manager, especially on Wayland. [PiP controls](player-guide.md#picture-in-picture) |
| Clip or Compare export is unavailable | Clip needs a seekable source of known duration. Compare export needs two ready renders in **Flicker**. [Clip eligibility](player-guide.md#cut-a-moment) · [Compare export](compare-guide.md#export-a-flicker-comparison) |

## Mikai Web and casting

| Symptom | Check |
| --- | --- |
| The browser cannot open Mikai Web | Confirm sharing is running on the PC, the link is current and both devices can reach the selected PC network address. Check the local firewall and guest-network isolation. |
| Library sync fails | In the audit candidate, the last confirmed Library view remains visible. Check that Mikai Web is still running and press **Sync now** to retry. |
| A TV browser opens the standard layout | Add `?tv=1` to the sharing link if TV mode was missed. Check the browser and firmware version when reporting focus or playback behavior. |
| A Cast connection or load is pending | In the audit candidate, select **Stop sharing** or close the sharing dialog. Retry after it ends. If the first frame still fails, record the receiver firmware and whether the source used original MP4 or compatible HLS. |

[TV, browser and casting controls](cast.md)

## Optional processing

1. Confirm the source works in **Original**. Record the effect, model or profile, execution backend, and whether this is Standard or Prepared Native.
2. Open **Settings → Playback → Components** and inspect that backend's status. Run its verification where offered. Downloaded ONNX graphs are listed separately in **Upscalers**.
3. On the first run, look for **Preparing enhancement — playback paused**. Check the engine build log for backend or model failures. For a failed session, use the remedy shown in its status strip or go back to **Original**.

Standard TensorRT can use runtime libraries and GPU builder files from the shared AnimeJaNai store. **Install selected** verifies the active backend and its managed runtime. That layout works without copies in the private Prepared Native store. If verification fails, use the reported reference, mapping, or file error to identify what needs repair.

[Component verification and troubleshooting](processing-guide.md#troubleshooting-checklist) · [Linux loader and engine failure modes](animejanai.md#3-symptoms-in-the-order-they-appear)

## Updates

Check the channel and package type before retrying. An unavailable or unverifiable release asset should be downloaded and verified directly from [Releases](https://github.com/smyhlin/Mikai-Ja-Nai/releases) if updating manually. If an update reports a verification failure, obtain a fresh package from the selected release. The audit candidate checks the expected size and SHA-256 at installation handoff. If Linux AppImage replacement or restart fails, record the error and the image path, keep any recovery copy, and compare the version printed by each executable before removing files. [Installing and updating](installing.md#first-launch-and-updates)

## Report a reproducible problem

Include the full `--version` line, operating system, package type, source kind (local file, direct URL or provider), the steps that trigger the problem, and the expected and observed behavior. For video issues, include GPU/driver, codec, HDR/SDR, and the result in **Original**. For Compare or Clip, include the mode, format and the error displayed.

Attach a small, privately reviewed excerpt from `mikai.log` around the failure. Remove API keys, signed URLs, and personal file paths. Share an original or synthetic local fixture only if you have permission. [Find the log](settings-guide.md#settings-identity-files-and-logs) · [Open an issue](https://github.com/smyhlin/Mikai-Ja-Nai/issues)
