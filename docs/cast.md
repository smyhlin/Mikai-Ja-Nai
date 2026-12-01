# Watch on another device

Mikai offers three ways to watch away from the PC. Use the player’s picture menu to share the current video, or open **Mikai Web** on the desktop sidebar to browse and choose episodes from another device.

| Where you want to watch | What to open |
|---|---|
| Chromecast or a TV with Google Cast | **Play on another device… → Chromecast** in the player |
| Apple TV directly from the PC | **Play on another device… → Apple TV** in the player, with **Remote Playback** open in VLC on Apple TV |
| iPad in Safari | **Play on another device… → iPad** for the current video, or **Mikai Web** for the catalogue |
| Apple TV using AirPlay from an iPad | Open either iPad link in Safari and use the AirPlay button in the video |

Keep the devices on a network that lets them reach one another. Under **Sharing settings**, select the PC’s address on that network if it has multiple interfaces. A desktop firewall may ask you to allow Mikai to accept local connections. Guest Wi-Fi can isolate devices even when they share an access point.

## Chromecast

1. Select **Set up Chromecast** the first time. On the PC, this requires Python 3.11 or newer with pip. Mikai installs its pinned PyChromecast release in a private environment.
2. Choose the receiver. Select **Find devices** to refresh discovery.
3. Select **Play on TV**. Compatible video begins once the opening segments are ready and the TV accepts the stream. Mikai pauses local playback after confirmation.
4. Use the sharing dialog for pause, resume and seek. With compatible video, the seek bar tracks the shared stream and can seek through what the PC has produced. Use **Stop sharing** to revoke the link.

Setup requires prebuilt Python wheels for every dependency and fails if matching wheels are unavailable for the installed Python version and platform. It does not compile packages. Closing the dialog cancels setup and removes the incomplete private environment.

## Apple TV directly from the PC

1. Install VLC on Apple TV from the tvOS App Store.
2. In VLC, enable **Remote Playback**. Leave that screen open and note the HTTP address shown there.
3. In Mikai, select **Apple TV**, enter that address, and click **Play on Apple TV**. Mikai sends the media URL directly to VLC on the local network and waits for confirmation before pausing the PC player.
4. Use the Apple TV remote for playback controls. Keep the Mikai sharing session open while watching.

This direct route uses VLC Remote Playback. If your build offers **Open VLC on PC**, click it and paste the link copied by Mikai into VLC’s **Open URL** box in the desktop browser. The video still plays on Apple TV. Builds that use Qt WebSockets can send the link automatically.

## Choose the video format

| Setting | Startup | Receiver gets |
|---|---|---|
| Original MP4 | Immediately | The local file, including its existing tracks and encoding. The receiver decides which tracks it supports. |
| Compatible video | After the first segments | An HLS event stream with H.264 and optional AAC. Mikai copies compatible tracks when FFprobe can identify them and converts the rest as playback proceeds. |
| Apply AnimeJaNai / RIFE | After the full file is prepared | An MP4 with the active supported single-stage NVIDIA AnimeJaNai plan baked in. Use a local SDR source in the desktop player. |

Compatible sharing needs FFmpeg on the PC’s PATH. Use a build with libx264 and AAC for video that needs conversion. The stream is limited to 1920×1080 and 30 fps, with one audio track and no subtitles. Known HDR sources require zscale for SDR conversion. Shared HLS starts near the original playback position when launched from the desktop player. A copied video can start at the preceding keyframe. The event stream grows as it is prepared, so forward seeks become available as segments arrive.

AnimeJaNai and RIFE are separate preparation work. Mikai caches the optional v0.33.0 encoder archive after its first download and verifies its size and SHA-256 before every reuse. The pinned Windows FFmpeg dependency archive uses the same cache. Extracted tools and processed media remain private to each playback job. The output is SDR H.264/AAC, up to 1080p and 60 fps. Linux uses the packaged encoder libraries and the PC’s FFmpeg converter. Windows acquires the pinned shared FFmpeg dependencies required by the encoder. Subtitles, external tracks and Anime4K shader compositing are outside these prepared modes.

## Browse and watch with Mikai Web

1. In the desktop app’s sidebar, open **Mikai Web**, choose your network, and select **Start Mikai Web**.
2. Open the generated link on the iPad or another browser on your local network. If the PC has `qrencode` on PATH, scan the QR code. **Copy link** works without it.
3. Browse **Popular now**, search by title, or paste a Mikai title link in the search field. Search results have pagination. **Back to catalogue** and the browser’s Back/Forward buttons preserve your place while you inspect a title’s synopsis and available releases.
4. Choose a release, episode and source quality, then select **Play episode**. The **All episodes** grid is useful for long releases. The requested source quality is used when available; a release with fewer source options can use another available height.
5. Watch in the page’s player. Use **Previous episode**, **Next episode**, playback speed, fullscreen, and picture in picture where the browser supports it. **Play next episode automatically** is optional and initially off. Browsing another title keeps the active player available above the catalogue.
6. Use **Stop** or **Cancel** in the browser to end that playback. Select **Stop Mikai Web** on the PC to revoke the entire session. Closing the small desktop control window leaves Mikai Web running; quitting Mikai cancels preparation and closes its links.

The layout adapts to phones, tablets and desktop browsers, with English and Ukrainian controls. Safari uses its native HLS player and can require a tap to begin playback. Its AirPlay button sends the video to Apple TV. Chrome and Firefox use the bundled `hls.js` player when Media Source Extensions are available, even if the browser advertises partial native HLS support. Native-only browsers use their own HLS player. H.264/AAC decoding must be available in the browser. No player script is loaded from a third-party CDN. Picture in picture, fullscreen and AirPlay controls appear according to browser capabilities. On a keyboard, **Space** or **K** toggles playback and **← / →** seeks ten seconds within available media, unless a form control or link has focus.

### Quick playback and optional upscaling

**Upscaling** defaults to **Off · quick start**, which uses the progressive compatible stream. The PC prepares the opening segments and continues while you watch. The page shows the current preparation phase, elapsed time, and progress when the encoder provides it. Forward seeking is limited to the portion already prepared.

With TensorRT installed in the desktop app, you can select **AnimeJaNai · Quality**, **Balanced**, or **Performance** for a supported SDR episode. The PC fetches the source, applies the selected profile, and opens the resulting MP4 after the complete episode has been processed. These modes need FFmpeg and FFprobe and can take substantially longer than quick playback; the page explains the wait before you start. Cancelling a preparation revokes its link and allows the worker to reap its child tools without keeping the UI blocked.

**Have a video link?** accepts direct HTTP or HTTPS MP4 and HLS links. Those links play in the browser using its codec, cross-origin and network permissions; the PC does not convert or upscale them. A pasted Mikai title link opens the title’s catalogue page instead.

### Resume, reload and multiple tabs

**Continue watching** stores recent selections and playback positions in this browser. An episode with a saved position offers **Resume at…** and **Start over**. For a growing compatible stream, a saved position ahead of the prepared portion becomes seekable as more segments arrive. The current prepared duration is not treated as the end of the episode. **Clear history** removes the listed recent entries and their saved positions.

The tab that starts catalogue playback stores its request identity before contacting the PC. A reload can reconnect to that same preparation or video, including when the PC accepted the request but its response was lost, while Mikai Web remains running. A separate tab without that receipt can browse but receives a busy response instead of silently replacing another active playback. Closing a browser tab does not stop a job on the PC: use **Stop** before closing it, or **Stop Mikai Web** on the PC. If the PC does not confirm Stop, the player remains visibly paused with **Retry stop** until cancellation succeeds. The browser also exposes retry actions for catalogue and playback errors, and briefly retries interrupted status requests.

Selections, preferences and recent progress are local to the browser’s origin. Restarting the desktop share can change its port and therefore the origin, making earlier browser data unavailable at the new address. Browser progress is not synchronized with the desktop app’s watch history. Catalogue playback requires browser session storage so that a reload or lost response can recover the request already sent to the PC. If that storage is blocked, the page explains the problem before starting a job; browsing and direct video links remain available. Local preferences and saved progress also depend on local storage.

The catalogue uses the PC app’s configured Mikai API access. The web page receives display data and temporary media links, with no API key or provider URL in catalogue responses. Each session binds to the chosen local IPv4 address and uses an unguessable link. Anyone on that network with the link can access that session while it is active. Stopping it revokes the catalogue and its current media.

## Verification

- `CastContracts` exercises byte ranges, media revocation, immediate file release after an interrupted transfer, the Safari receiver page, source request headers, and access to HLS segments while FFmpeg is still producing the episode. It closes the actual sharing dialog during progressive preparation and checks worker retirement. Hermetic setup fixtures cover closing during Chromecast environment creation or wheel installation and refusing a package target outside the owned environment. With Qt WebSockets, it exercises the VLC exchange with a simulated receiver.
- `CompanionContracts` exercises search, title and release data, HLS delivery, API access controls, ownership conflicts, and stop/restart/revocation with a local fixture. These contracts run through the isolated launcher, which also rejects surviving child processes after the test exits.
- `ChromecastSenderContracts` exercises discovery messages and Cast HLS and MP4 load requests with a simulated receiver.
- The optional [Mikai Web browser fixture](../tests/fixtures/companion/README.md) serves a generated local video and catalogue for browser-level testing without a live Mikai account or external media source. It complements the C++ contracts with actual DOM, navigation and media playback checks. Browser dependencies must be installed before an offline run.
- Receiver discovery, the first frame, audio, seeking and disconnect still need a run on the physical devices. Desktop Chromium and simulated VLC or Chromecast checks do not establish iPad Safari or receiver-firmware compatibility. Safari’s AirPlay route and VLC Remote Playback are separate device workflows.

[Google Cast media support](https://developers.google.com/cast/docs/media) · [Apple AirPlay instructions](https://support.apple.com/en-us/102661) · [VLC on the tvOS App Store](https://apps.apple.com/app/vlc-media-player/id650377962) · [VideoJaNai 2.14.3](https://github.com/the-database/VideoJaNai/releases/tag/2.14.3)
