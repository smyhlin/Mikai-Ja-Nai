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

AnimeJaNai and RIFE are separate preparation work. Mikai verifies the optional v0.33.0 encoder archive before use. The output is SDR H.264/AAC, up to 1080p and 60 fps. Linux uses the packaged encoder libraries and the PC’s FFmpeg converter. Windows acquires the pinned shared FFmpeg dependencies required by the encoder. Subtitles, external tracks and Anime4K shader compositing are outside these prepared modes.

## Browse and watch on iPad with Mikai Web

1. In the desktop app’s sidebar, open **Mikai Web**, choose your network, and select **Start Mikai Web**.
2. Open the generated link in Safari on the iPad. If the PC has `qrencode` on PATH, scan the QR code. **Copy link** works without it.
3. Search by title or paste a Mikai title link in the search field. Open a result to view its synopsis and select the release, episode and source quality.
4. Select **Play episode**. The player opens on the same page. Safari can require a tap on the video once it is ready. Use the AirPlay button in the player to send the video to Apple TV. The browser offers **Next episode** and remembers the last selection and playback point within the same browser origin.
5. Select **Stop Mikai Web** on the PC when finished. Closing the small control window leaves the companion running. Quitting Mikai closes the session.

**Upscaling** defaults to **Off**, which uses the progressive compatible stream. With TensorRT installed in the desktop app, you can select **AnimeJaNai · Quality**, **Balanced**, or **Performance** for a supported SDR episode. The PC fetches the source, applies the chosen profile, and opens the resulting video after processing. This mode needs FFmpeg and FFprobe. Direct video links entered under **Open a video link** play in the browser and use its codec and network permissions.

The catalogue uses the PC app’s configured Mikai API access. The web page receives display data and temporary media links, with no API key or provider URL in catalogue responses. Each session binds to the chosen local IPv4 address and uses an unguessable link. Anyone on that network with the link can access that session while it is active. Stopping it revokes the catalogue and its current media.

## Verification

- `CastContracts` exercises byte ranges, media revocation, the Safari receiver page, source request headers, and access to HLS segments while FFmpeg is still producing the episode. With Qt WebSockets, it also exercises the VLC exchange with a simulated receiver.
- `CompanionContracts` exercises search, title and release data, HLS delivery, API access controls, and session revocation with a local fixture.
- `ChromecastSenderContracts` exercises discovery messages and Cast HLS and MP4 load requests with a simulated receiver.
- Receiver discovery, the first frame, seeking and disconnect also need a run on the physical devices. Safari’s AirPlay route and VLC Remote Playback are separate device workflows.

[Google Cast media support](https://developers.google.com/cast/docs/media) · [Apple AirPlay instructions](https://support.apple.com/en-us/102661) · [VLC on the tvOS App Store](https://apps.apple.com/app/vlc-media-player/id650377962) · [VideoJaNai 2.14.3](https://github.com/the-database/VideoJaNai/releases/tag/2.14.3)
