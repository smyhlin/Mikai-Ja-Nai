# Player guide

[Documentation](README.md) · [User guide](user-guide.md) · [Casting & Mikai Web](cast.md) · [Compare](compare-guide.md) · [Processing](processing-guide.md)

This guide covers the player window, catalogue episodes, local videos and URLs. Catalogue playback is resolved through the selected provider; local playback is a separate file-player workflow. For processing and component setup, see the [processing guide](processing-guide.md).

The player window is a native Qt Quick scene: its video, transport controls, menus, timeline previews and shortcut/resume overlays share one scene and controller. Picture-in-picture changes that same window to a compact layout; it does not create a second player or decode session. The separate Compare and Clip tools remain auxiliary windows, as do Settings and its browsing pages.

## Start playback

### Catalogue episode

1. Browse or search the catalogue and open a title.
2. Select an episode from its release/episode list. Clicking an episode button selects it and opens the player directly; the title panel’s **Watch** button plays the episode that is already selected, and becomes **Continue** when a saved position exists. The provider supplies the stream; provider availability and extraction behavior can vary.
3. Use the player’s **Audio** and **Subtitles** controls (or **T** and **C**) to choose among the title’s available provider variants. These change the selected stream variant, not an embedded track in one local file.

The catalogue owns the episode list. Open it with **S**, choose an episode to switch, or use the previous/next episode controls when available. Those controls are shown only when another episode exists in the playlist. The title-page episode context menu can **Mark as watched** or **Unwatch** the episode, and **Watch all previous** or **Unwatch all previous** in the provider’s catalogue order.

On the title page, episode range buttons wrap in narrow layouts rather than pushing the page sideways. First/last navigation and direct page entry stay available.

### Local video or URL

From the main window, choose **Open video → Video file…** and select a file. The picker lists common video extensions and **All files**. **Open video → Video URL…** accepts a video or stream URL. You can also drag a video file with a recognised extension onto the main window to open a standalone player, or onto an existing player to replace its media.

The player does not move or delete a local source file. Local media can have embedded audio/subtitle tracks and exact-match sidecars; unrelated files in the containing folder are not indiscriminately loaded. Use **Audio** and **Subtitles** to choose available tracks; the local subtitle menu includes **Off**. Track rows may include title, language, codec, channels and flags such as external, forced or default. A menu may report that no alternate audio or no subtitles are available when the source has no choices.

![Player window with a paused local colour-pattern video, the dock, timeline and transport controls](images/gallery-2026-12-11/player.png)

*A local file paused mid-playback in the current Qt Quick/QML player (`mikai 0.2.5`, `gallery-2026-12-11`), original pipeline, no processing preset. The pictured clip is a synthetic project-generated 15-second 1920×1080 H.264/AAC `testsrc2` colour-pattern fixture, not a provider stream or anime footage.*

Catalogue variant selection and local track selection are different operations: a catalogue choice selects a provider variant, while a local-file choice selects a track in the active media.

## Transport and timeline

- **Space** toggles play/pause. The player dock also has a play/pause control.
- The timeline shows playback position and remaining time when duration is known. Drag/scrub it to seek; the final pointer position on left-button release selects the target, even if the last movement event was elsewhere.
- Hover over a seekable video’s timeline to preview a frame and timestamp without moving playback. Repeated movement over the same preview position keeps the pending decode; the last decoded picture can remain visible while the next one loads. The card belongs to the bar: moving the pointer off the timeline dismisses it immediately, so it never lingers over the picture. During a drag, the card shows the time without decoding a frame. Unseekable or unavailable sources show a reason instead.

![Timeline hover thumbnail preview card showing a decoded frame and timestamp](images/gallery-2026-12-11/player-hover-preview.png)

*Hover preview uses a fast keyframe-first decode with the lowest-resolution HLS variant (`previewSourceUrl` + `hls-bitrate=min`), `start=<t>` cold open, `FastKeyframe` scrubbing with post-arrival exact refinement, `vd-lavc-skipframe=nonref`, and a 4-frame `HoverPreviewImageProvider` ring buffer with sync lookup (#43–#48).*
- MoonAnime **Opening**, **Ending**, **Mixed opening**, **Mixed ending** and **Recap** ranges are tinted with the app accent; the hover card names each range under the pointer.
- When MoonAnime supplies skip markers, **Skip Opening**, **Skip Ending** and the other segment offers appear above the right side of the player dock while that range is playing. Select one to seek to its end; overlapping segments remain separate offers. Markers depend on the selected episode and provider.
- The skip-forward control uses the saved skip interval (85 seconds by default). The skip-back control seeks back 10 seconds.
- **← / →** seeks backward or forward by 5 seconds on seekable media. Hold **Shift** for 10 seconds in the full player. Relative steps use the playback core's current position and can work on seekable media with unknown duration.
- **↑ / ↓** changes volume by 10 percentage points; **M** toggles mute. Scroll over the volume slider or speaker to change volume by 5 percentage points per wheel notch; this also works in PiP.
- **T / C / Q** open Audio, Subtitles, and Quality and speed, respectively. Menus can be navigated with **↑ / ↓** (or **← / →**), confirmed with **Enter**, and closed with **Esc**.

In fullscreen, the dock, overlays, and mouse cursor hide after about 2.5 seconds without pointer movement. That idle hide is deferred while the pointer rests on the timeline, the volume control or the dock, while an overlay is open, or during a drag. The next movement brings the chrome and cursor back. In windowed mode the dock and cursor stay visible.

The **Q** control opens the in-scene **Settings** menu. It lists the speed presets (**0.5x Slow**, **1.0x Normal**, **1.2x Slightly faster**, **1.5x Fast**, **1.7x Very fast**, **2.0x Double speed**), quick **SCALING** modes, and **Make mikai the default video player**. The speed slider spans **0.25× to 2×**. Speed and scaling choices can be adjusted without closing the menu.

For temporary **2×** playback, press and hold the left mouse button over the picture in the full player. Release it to return to the previous rate. Use the speed slider for a lasting change in the current player. Default-player registration adds Mikai as a candidate and opens the platform's default-applications settings; it does not change your default automatically.

![Player Settings popover menu with quality, speed, audio, subtitles and scaling controls](images/gallery-2026-12-11/player-settings-menu.png)

## Keyboard, mouse and window navigation

The player’s **?** or **/** shortcut overlay lists the available keys:

| Key | Action |
|---|---|
| `Space` or `K` | Play / pause |
| `P` | Picture-in-picture |
| `F` or `F11` | Fullscreen / windowed |
| `M` | Mute / unmute |
| `S` | Open the episode list when present |
| `N` or `Page Down` | Next episode |
| `Shift+N` or `Page Up` | Previous episode |
| `T` | Choose audio track/variant |
| `C` | Choose subtitle track/variant |
| `Q` | Quality and speed |
| `←` / `→` | Seek ±5 seconds on seekable media. Hold `Shift` in the full player for ±10 seconds. |
| `↑` / `↓` | Volume ±10% |
| `Esc` | Dismiss an overlay, restore the full player from PiP, leave fullscreen, or close the window, as applicable. |

A left-button double-click on the player picture also toggles fullscreen/windowed. **Esc** is a sequence, not an immediate close: open panels are dismissed first. Right-click the picture for an in-scene menu with **Copy frame**, **Compare quality**, **Copy link**, **Open containing folder** and **Media information** when applicable, **Cut moment…**, **Subtitles ›**, **Keyboard shortcuts (?)**, and **Exit (Esc)**. **Copy frame** captures the currently presented picture to the clipboard. Menus are scene overlays rather than separate popup windows; keyboard focus stays in the player.

## Episode resume and watch state

Catalogue episode progress is saved locally, not synchronized to the Mikai service. Playback starts at the beginning; when a saved position is available, the duration is known and that position is more than five seconds before the end, the player offers **Continue** or **Start over**. Continue seeks to the saved point, clamped to five seconds before the end. Start over clears the saved offset. Dismissing the prompt leaves the offset available for a later attempt.

Progress updates below 30 seconds do not create or replace a resume point. At 90% of a known episode duration, the episode is marked watched; an episode that finishes also becomes watched. Finishing clears its saved offset. On the title page, an unfinished saved position can appear as a progress bar and elapsed/total text, and the action changes to **Continue**. The title-page **Watched** control can manually mark that episode watched or unwatched. These thresholds describe catalogue episode history, not a local-file resume promise.

## Window controls

In a windowed or fullscreen frameless player the top-right corner holds **Minimize** and **Exit** controls in a shared pill matching the height of the player’s information chips. Both use restrained hover feedback; the Exit control has no solid red fill. Dragging the title bar moves the window; **Esc** still exits.

## Picture-in-picture

Choose the player’s **Picture in picture** control to compact the same player window and session; playback does not restart, switch surfaces or create a second decode. **Restore full player** returns to the full layout, and **Close player** closes the player. PiP keeps the timeline, position/remaining-time readout, play/pause, skip controls, volume, audio/subtitle menus and player settings menu available in its compact controls. Compare and the other picture-context actions are not shown in the compact layout.

![Redesigned compact Picture-in-Picture window with minimal overlay](images/gallery-2026-12-11/player-pip.png)

*Redesigned compact PiP: auto-hide on focus/mouse leave, full-surface drag, minimal overlay (480×270).*

The window manager controls movement, resizing and stacking. On Wayland, the compositor may not honor movement, resize or always-on-top requests. Restoring returns to the full player; closing PiP closes the player session.

## HDR and media badges

In **Settings → Application → Access → HDR playback**, choose **Auto (recommended)**, **Stable - no per-frame adaptation**, or **Vivid - Mobius curve**. Saved tone-mapping changes reach a running player shortly afterward. This controls how HDR is mapped to the display; it is separate from Native enhancement.

The title details sidebar links its format, status, studio, genres and tags to catalogue filters. Its poster opens the cover viewer, its titles can be copied, and **Episodes** jumps to the episode list. Other metadata remains selectable text.

**Video scaling**, on the card below, offers **Native (fit to window)**, **Fill (crop edges)**, **Stretch**, **16:9**, **4:3** and **Original size (1:1)** and **Non-linear stretch (NLS)**, followed by a zoom percentage and upscaler/downscaler choices. The **SCALING** section of the player's **Q** Settings menu includes these modes as quick switches. On the Settings card, **Stretch** and **Non-linear stretch** disable the zoom field. A running player adopts a saved change without a restart, and a paused picture redraws once the writes complete. PiP follows the same policy; Compare holds Fit with no zoom while it owns the picture. The individual display scalers are available on the Settings card.

While an engine build holds playback, the player shows **Preparing enhancement — playback paused** instead of an unexplained frozen picture. The preparation progress appears in a separate non-activating status window; closing the player during that build shows **Finishing enhancement…** if the stop takes more than a third of a second, and does not keep the window up for the old eleven-second settle. A source change keeps the last presented picture until the new source produces a frame; that is a visual hold, not proof that playback is still advancing.

The separate **Native enhancement for HDR** checkbox permits processing that is normally skipped on HDR sources. The required stages use 8-bit NV12; enabling the override does not convert the source to SDR and may reduce HDR image quality. Unknown transfer metadata is not proof that a source is SDR, so this override should not be described as enabling processing for unknown sources.
During an episode resume, the themed **Continue** / **Start over** offer is presented in the player scene after media duration is known, rather than as a nested window during loading. The offer is shown at most once for that media load. **Continue** seeks to the saved position; changing processing or entering PiP does not create another resume offer.

Player badges such as **HDR**, **DV**, **ATMOS**, and the codec name reflect metadata reported by the source. A missing badge means the container did not report that metadata; a badge does not verify the display’s output. Processing chains are not guaranteed to preserve HDR; see the [processing guide](processing-guide.md) for processing limitations.

## Enhancement controls and preset shortcuts

The spark control on the player dock (**Open enhancements**) opens the **ENHANCEMENTS** menu. Processing choices are organized by effect: **Restore** for restoration, **Upscale** for spatial enlargement, and **Interpolation** for frame-rate conversion. Anime4K presets are in **Restore**; spatial Anime4K/AnimeJaNai choices, built-in AnimeJaNai profiles and optional downloaded upscaler graphs are in **Upscale**. RIFE models belong to **Interpolation**, not to a general AnimeJaNai effect group. AJI names the execution/filter path, not an effect category: choose the effect/model separately, then choose its available execution backend. A choice applies to the running picture without a separate confirm step, and refreshes the shown static frame immediately even when playback is paused so you can inspect models without unpausing. The player footer reports the selected effect/model and execution details when available.

![Player Enhancements popover menu](images/gallery-2026-12-11/player-processing-menu.png)

An installed optional upscaler graph applies as a spatial upscale step using its own factor (4× for the Real-ESRGAN pair, 2× for HFA2kCompact); a graph that is not installed opens **Settings → Playback → Upscalers**. AJI execution details and the selected backend are reported separately from the effect choice. Selecting a graph that needs an engine build pauses the picture while it builds.

**Backend** offers **TensorRT**, **TensorRT for RTX** and **DirectML**. On Windows all three are listed; TensorRT for RTX is a separate runtime that builds its engines in-process. On Linux, TensorRT for RTX is listed but unavailable by name, because no Linux RTX runtime is published, and the request is never redirected to another backend. Choosing a backend installs nothing and verifies nothing.

When playback fails, the status strip names the reason and offers **Retry**. When an enhancement fails, the strip keeps its remedies up until you act: **Prepare** and **Providers** for a Native failure, **Settings** for an AnimeJaNai failure, and **Original** or **Turn off AnimeJaNai** to return to the unprocessed picture. Component installation, verification and benchmarks stay in Settings; see the [processing guide](processing-guide.md).

Anime4K presets can also be bound to single keys under **Settings → Application → Keyboard shortcuts**. A bound preset key applies that preset while the player window is active; the player reads its bindings when the window opens, so a new binding applies to the next player window. The player's own keys are reserved, and one combination can belong to only one preset, so a refused binding is explained on the settings page; see the [settings guide](settings-guide.md).

## Subtitle timing

The subtitle selector ends with a **Subtitle delay** group: **0.1 s earlier**, **0.1 s later** and **Reset delay**, with the current value in the group heading. It drives mpv's `sub-delay`, so it moves whatever track is showing — embedded, from disk, or downloaded — and the value lasts for the rest of the player session. Reset is disabled while the delay is already zero.

## Subtitles from OpenSubtitles

Right-click the picture → **Subtitles ›** offers **From disk…** for local or network video and **OpenSubtitles…**. The second opens a search dialog seeded with the current caption and system language, with the language list selectable. Enter a free API key from opensubtitles.com — it is stored in the app-data folder, protected with Windows DPAPI on Windows and in a file only your user account can read elsewhere, never in the application's settings, and reused — then **Search**, pick a result and **Download and attach**. The file is written to a temporary folder that lives as long as the player and attached with the same `sub-add` path as a disk file, so it appears in the subtitle selector immediately.

OpenSubtitles search needs network access and its own key. The request includes the search terms and selected language. Review those fields before searching, particularly when a local filename filled in the initial query. The file download uses a direct HTTPS connection to one of the service’s download hosts. If your network requires a proxy for that host, download the subtitle separately and attach it with **From disk…**.

## External subtitles and audio tracks

Subtitle files can be selected from disk or dropped onto either a local video or a network stream. Audio files from disk remain limited to local videos.

- **Right-click the picture** → **Subtitles → From disk…** works with local and network video. For local video, **Select audio from disk…** is in the audio-track menu.
- **The subtitles selector** on the dock ends with **Select subtitles from disk…**. The audio selector's disk action remains local-only.
- **Drop the file on the picture**: `.srt`, `.ass`, `.ssa`, `.vtt`, `.sub` and `.sup` attach as subtitles; `.m4a`, `.aac`, `.mp3`, `.opus`, `.flac`, `.wav`, `.ac3`, `.eac3`, `.dts` and `.ogg` attach as audio on local videos. Dropping a video file still opens it as a new source.

The file is added to mpv and selected, so it appears in the same selectors as an embedded track and can be switched like one. A refusal names its reason in the status toast instead of failing silently.

## Media information for local files

For a local file, open the picture context menu and choose **Media information**. The inspector has **Overview**, **Tree**, and **Plain text** views, based on the active playback session. It reports metadata such as filename/path, container, duration, file size, bitrate, dimensions, frame rate and video codec, plus available audio/subtitle track information. Information is gathered asynchronously; unavailable fields/errors are shown rather than guessed, and the dialog is non-modal so it can stay beside the picture until you close it. This menu action is offered for local media, not as a general catalogue-stream inspector.

![Media information Overview dialog showing the local fixture's path, container, duration, dimensions, frame rate and H.264 codec](images/gallery-2026-12-11/media-info.png)

*The **Overview** view for the same 15-second 1920×1080 H.264/AAC synthetic fixture (`gallery-2026-12-11`, opened from the probe's isolated scratch copy). It is not a provider stream and involves no AI processing.*

## Compare two processing results

In the full player, right-click a loaded video frame and choose **Compare quality**. Use [Compare two processing results](compare-guide.md) to choose A/B candidates, inspect a split or difference view, and export a Flicker comparison. Restore the full player first if you are in PiP.

## Cut a moment

Choose **Cut moment…** from the picture context menu or the player dock to save a short MP4 from an eligible seekable video with a known duration. Unknown-duration or non-seekable sources cannot provide the range timeline. This exports the original source media, not the enhanced picture shown in the player; subtitles are not burned into the clip. It does not require an external FFmpeg installation.

![Cut moment window with sequential filmstrip, trim handles, and size estimate](images/gallery-2026-12-11/clip.png)

1. The timeline is the **two minutes before and after** the moment you opened **Cut moment…**, not the whole episode: a long source cannot be dragged to the frame on one rail. The header names the available window, and nothing can be dragged outside it.
2. The editor is a separate native QML window. Drag either bracket handle to trim, or drag the highlighted span to move it whole. The grip below the selection also moves the whole interval, including very short selections whose handle hit areas overlap. The timestamp buttons capture **In** and **Out** at the preview playhead; `[` and `]` do the same. Presets (`5s` … `60s`) set the length, and the counter shows the selection against the 60-second limit. The editor keeps the interval between 0.1 and 60 seconds.
3. The filmstrip is decoded by a separate preview core, so the frames never move the playhead and the visible preview keeps its position while the strip fills. Frames are cached by half-second buckets and requested nearest-first, so resizing the window re-uses what is already decoded instead of starting over.
4. The white pip belongs to the preview, not the export interval: drag along the ruler to seek before, inside or after the selection without changing its boundaries. `Left`/`Right` step one second; hold `Shift` for 0.1 seconds. The play button (`Space`) loops the selected interval in its own video session and never moves or unpauses the main player. Choose **1080p**, **720p** or **480p**; output preserves aspect ratio and never exceeds the source dimensions. The size label gives a content-based estimate and an approximate low/high range; hover for the encoder and assumptions.

   Estimation runs in C++ using a few decoded source frames, the original frame rate, selected duration and exact export dimensions. It follows the actual H.264 CRF 23/veryfast or MPEG-4 QP 4 profile, includes MP4 overhead and the selected export audio, and needs no Python, ffprobe or trial encode. Analysis bypasses the half-second thumbnail cache so even short clips use frames from their selected interval. The model is uncalibrated, so the range is not a size guarantee. Nonconsecutive samples use a motion prior; AAC assumes 192 kb/s with a rough 64–320 kb/s allowance. Unknown metadata or failed sampling produces an explicit unavailable state, not a source-bitrate fallback.
5. Choose **Export MP4** and select an `.mp4` destination in the asynchronous file picker. Existing destinations require a separate replacement confirmation; opening either dialog does not run a nested C++ modal loop. Export uses the selected embedded or external audio track. **Audio Off** produces a silent clip; the main player's mute toggle does not change the exported track. Preview sound starts enabled and its mute button (`M`) affects only the preview, never export audio.
6. Watch the meter along the sheet's bottom edge. **Cancel** stops an active export. The encode is written to a temporary file beside the destination and published atomically only after it completes; cancellation or failure removes the temporary output and leaves the destination unpublished. An existing file is replaced only after you confirm, and only when the new clip is ready. If the source changes or the player closes, the dialog invalidates the operation and cancels an active export; close it and reopen **Cut moment…** for the new source.
7. On success, choose **Show in folder** or **Copy path** to find or share the saved file. Choose **Export another** to start another clip.

The encoder is selected from capabilities in the bundled playback runtime. The Windows runtime includes H.264 (`libx264`) video with AAC audio; the pinned Linux runtime lacks `libx264` and uses MPEG-4 Part 2 video with AAC audio. The dialog reports the selected codec when encoding starts. H.264 is broadly supported by browsers and social services, but upload/transcoding support varies; Linux’s MPEG-4 output may not be accepted or preview consistently by those services. Check the destination’s codec requirements before sharing.

## Practical troubleshooting

- **No alternate audio/subtitle choice:** check whether the source actually has multiple audio tracks or any subtitles. For a catalogue stream, provider variants are the choices; they are not necessarily embedded tracks.
- **A local sidecar is missing:** confirm its name matches the media under exact-match discovery; files elsewhere in the folder are not loaded just because they are nearby.
- **No resume prompt:** catalogue history ignores positions below 30 seconds, and watched episodes do not resume. Local media is not covered by the catalogue’s watch-history thresholds. When eligible, the player displays a custom themed prompt offering **Continue** or **Start over**.
- **HDR badge or output does not match expectations:** badges reflect source metadata, not display behavior. Check the HDR playback policy; remember that Native HDR override may reduce image quality.
- **PiP cannot be moved/resized or stay above other windows:** compositor/window-manager policy can constrain it, especially on Wayland; use the **Return to the window** control to go back to the player.
- **Playback failed.** The status strip shows the reason and offers **Retry**. Retry reopens the source and restores the previous playhead and pause state when the replacement is seekable. Catalogue playback can request one fresh link per attempt. A processing failure offers actions such as **Original**.
- **Compare will not open:** Picture-in-picture must be closed; when the shaders folder is missing or fewer than two variants exist, the player names that reason. Otherwise check that the picture has a loaded frame to capture.
- **Compare does not offer Export:** **Export…** is Flicker-only and disabled until both selected renders are ready. If it fails, read the displayed error and choose a writable destination.
- **A bound preset key does nothing:** the player's own keys cannot be bound, one combination can serve only one preset, and a binding is written only when Settings is saved.
