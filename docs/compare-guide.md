# Compare two processing results

[Documentation](README.md) · [Player guide](player-guide.md) · [Video processing](processing-guide.md)

Use Compare to inspect two renders of one source frame. Start with a difference you can describe, such as ringing around an outline, texture in a flat area, or legibility of small text. For playback speed, dropped frames or RIFE, use the [processing benchmark](processing-guide.md#benchmarking).

## Capture and set up A/B

1. Play a seekable source in the full player. A local file gives the most repeatable capture. Pause on the shot you want to inspect, then right-click the picture and choose **Compare quality**.
2. In **Quality Comparison**, choose **Original** in one pane and a candidate in the other. Each pane's selector is directly below its picture. Begin in **Side-by-side**, then switch to **Split H** or **Split V** to inspect the same edge.
3. Use the same zoom and viewing filter throughout a comparison. Try **Nearest Neighbor** when examining individual pixels and **Bilinear** when judging a scaled presentation. Hold **Space** to peek at **Original** (works in **Split H**, **Split V**, **Side-by-side**, **Flicker**, and **Difference** modes). Swap A and B with **S** when you want to check a difference without relying on which side you expect to look better.
4. Repeat on a second frame before drawing a conclusion. Use **R** to recapture the current player frame, or close Compare and seek to another shot. Compare holds the player paused and restores playback on close if it was originally playing and you have not requested a pause in the meantime.

Available spatial candidates depend on shaders, compatible backends, and installed models. An AnimeJaNai candidate may have to build an engine for the source geometry before its pane can render. Wait for that candidate's status or select a different one. [Processing and components](processing-guide.md)

![Quality Comparison showing Original and Anime4K A Fast on the same fixture frame](images/gallery-2026-12-11/compare.png)

Captured on `0.2.5` using a synthetic local H.264 fixture. A is Original (`Disabled`) and B is Anime4K A (Fast). [Capture notes](images/README.md)

## Choose a view

| Mode | Use it for |
| --- | --- |
| **Side-by-side** | Compare the overall composition and spot changes worth inspecting at higher zoom. |
| **Split H** / **Split V** | Drag a shared seam across edges or texture. Double-click the divider to center it. |
| **Flicker** | Alternate the two renders at the selected **Flicker, Hz** rate to see changes in the same area. |
| **Difference** | Locate the pixels that changed. Increase **Gain** to make small differences visible. The difference view measures pixel change. Judge picture quality against the detail you set out to inspect. |

Scroll to zoom around the pointer and drag to pan. Double-click away from the split divider, or press **F**, to fit the picture. The toolbar reads the pixel position and color under the pointer. **P** toggles always-on-top, **F11** toggles fullscreen, and **Esc** leaves fullscreen before closing Compare.

## Export a Flicker comparison

Choose **Flicker** and wait until both currently selected renders are ready. **Export…** opens a dialog for the folder, filename and format. The file alternates the captured pair at the selected rate.

| Format | Output |
| --- | --- |
| **GIF animation** | Looping animation with a shared 256-color palette across both frames (timing rounds to 10 ms GIF centiseconds, e.g., 28 Hz → 40 ms/frame, 29 Hz → 30 ms/frame). |
| **Animated WebP** | Looping animation using the same rendered pair. |
| **MP4 video (silent)** | Motion JPEG video, up to ten seconds. Playback and upload support depend on the destination. |

On completion, choose **Open file**, **Open folder**, or **Copy file**. An interrupted or failed export leaves no partial file at the destination. To save a section of the original video with audio, use [Cut a moment](player-guide.md#cut-a-moment).

## When Compare cannot obtain a frame

- **Compare quality is missing.** Restore the full player from PiP. Let the video load a frame, then open the picture context menu.
- **Original works but an enhanced pane does not.** Read that pane's message. Check the model's installation and compatible backend, or let its first engine build complete. Compare rejects invalid results detected by its frame checks. [Native replay details](animejanai.md#6a-the-compare-panes-native-replay)
- **A provider stream cannot be captured.** Some stream URLs cannot be opened by the second decoder. Compare can use a frozen Original from the playing surface where that path is available. Retest with a local file to isolate the source.
- **Export is disabled.** Select **Flicker** and wait for both current renders. After a failure, check the reported destination or permission error.
