# Play on Chromecast or iPad

Open a video in Mikai, open the player’s picture menu, and choose **Play on another device…**. Choose **Chromecast** or **iPad / AirPlay**. If the PC has more than one active network, choose the address that can reach your screen under **Sharing settings**. The sharing window controls this session. Closing it, replacing the source, or choosing **Stop sharing** revokes the link and closes its connections.

## Choose the video

| Option | Receiver gets | When to use it |
|---|---|---|
| Original MP4 | A byte-range HTTP view of the selected local MP4 | Start quickly with a file whose video and audio codecs the receiver supports. |
| Compatible video | A prepared MP4 with H.264 video, stereo AAC, and a fast-start index | Use for a container or codecs the receiver cannot play directly, or for an accessible episode URL. Install an FFmpeg build with libx264 and AAC on the PC and make it available on PATH. |
| Apply active AnimeJaNai / RIFE | A completed MP4 based on the active single-stage standard AnimeJaNai plan | Choose for a local video with an available NVIDIA TensorRT plan and an SDR source. The app downloads and verifies the optional v0.33.0 encoder and prepares the entire file before sharing it. Linux uses the packaged encoder FFmpeg libraries plus the PC’s FFmpeg converter. Windows acquires the pinned shared FFmpeg build required by the encoder. |

The prepared modes currently use the first source audio track and omit subtitles. The compatible output is SDR 8-bit 4:2:0 with a 1920×1080 size limit. Compatible mode caps the frame rate at 30 fps. AnimeJaNai allows up to 60 fps for interpolation. Compatible mode converts PQ or HLG to SDR when FFmpeg includes zscale. Original MP4 preserves the file’s own tracks and encoding, which the receiver decides how to play. ASS styling, external tracks, and Anime4K need a separate compositing path. Live or unseekable sources are outside this player action.

## Chromecast

1. Select **Set up Chromecast** once. It needs Python 3.11 or later and pip on the PC. Mikai creates a private environment for the pinned PyChromecast version.
2. Choose a Chromecast or Google Cast TV from the list. Use **Find devices** to refresh discovery.
3. Select **Play on TV**. Mikai prepares the video if needed and starts the receiver automatically.
4. Use pause, resume, seek and stop from the sharing window. Chromecast begins near the playback position captured when the sharing window opened. Mikai pauses local playback after the TV accepts the media.

The Chromecast opens the PC’s local media URL itself. The PC’s firewall must permit the local connection. If the device appears but cannot play, check that it can reach the selected PC address and that the Wi-Fi network allows clients to talk to each other. Try **Compatible video** if the receiver rejects the original file.

## iPad and AirPlay

Choose **Create iPad link**, then open the link in Safari on the iPad. If the PC has `qrencode` on PATH, scan the displayed QR code with the iPad. **Copy link** also works without QR support. Safari can play the video on the iPad. To play on an Apple TV or an AirPlay-compatible television, use the video’s AirPlay button and pick the receiver.

The iPad keeps Safari’s own playback controls, including AirPlay device selection. The PC’s sharing window still owns the video. Keep the link within the local session. Any device that can reach the PC and has that link can fetch the selected file while sharing is active.

## Implementation and verification

- The local HTTP origin binds to the selected IPv4 address, serves a random per-session route and a single media file, and implements HEAD and single byte ranges. The provider credentials stay on the PC.
- The sender uses PyChromecast’s Default Media Receiver protocol. The iPad page uses WebKit’s native video playback target picker. Both read the same prepared MP4.
- Temporary conversion files are removed when their session or cancelled worker ends. The optional encoder archives are hash-checked and are never bundled in the base package.
- Upstream `aji_encode` can emit HLS segments while encoding, but its default playlist retains only its trailing five segments. This integration uses a complete seekable MP4. Serving a whole episode as it encodes would require an event or VOD playlist, correct timeline handling across seeks and guarded cleanup of segments.
- `CastContracts` covers the receiver page, ranges, unavailable paths, revocation, original-file admission, and compatible HLS conversion against a server that requires the playback HTTP headers. A physical TV and iPad are needed to verify receiver discovery, the first playback frame, seeking, disconnect and AirPlay route selection.

Protocol and decoder details are available in the [Google Cast media guide](https://developers.google.com/cast/docs/media), [Apple’s AirPlay media guide](https://developer.apple.com/library/archive/documentation/AudioVideo/Conceptual/AirPlayGuide/PreparingYourMediaforAirPlay/PreparingYourMediaforAirPlay.html) and [VideoJaNai 2.14.3](https://github.com/the-database/VideoJaNai/releases/tag/2.14.3).
