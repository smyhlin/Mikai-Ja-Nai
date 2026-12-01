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
| Apply AnimeJaNai / RIFE | After the first processed segments | A growing HLS stream with the selected supported native plan, including its inline Anime4K/RIFE stages, applied on the PC. Local and HTTP/HTTPS SDR sources are accepted. |

Compatible sharing needs FFmpeg on the PC’s PATH. Use a build with libx264 and AAC for video that needs conversion. This plain compatible stream is limited to 1920×1080 and 30 fps, with one audio track and no subtitles. Known HDR sources require zscale for SDR conversion. Shared HLS starts near the original playback position when launched from the desktop player. A copied video can start at the preceding keyframe. The event stream grows as it is prepared, so forward seeks become available as segments arrive.

AnimeJaNai/RIFE sharing uses the selected bundled native runtime and its installed, verified models and engine cache. It applies an immutable snapshot of the selected native plan, including supported mixed Anime4K/AI stages and RIFE settings. The first processed segments can play while source acquisition and processing continue. Cold model or engine preparation may delay startup; sustained playback speed depends on the selected chain, source and PC, so buffering can still occur. The native processed path preserves the plan’s output dimensions and frame rate instead of applying the compatible-mode 1080p/30 fps limits. Output is SDR H.264/AAC; HDR processing is explicitly refused. Subtitles and external audio tracks are not included. The desktop sharing dialog uses the current native plan; the separate optional finishing-Anime4K selector is available in Mikai Web.

## Browse and watch with Mikai Web

1. In the desktop app’s sidebar, open **Mikai Web**, choose your network, and select **Start Mikai Web**.
2. Open the generated link on the iPad or another browser on your local network. If the PC has `qrencode` on PATH, scan the QR code. **Copy link** works without it.
3. Browse **Popular now**, search by title, or paste a Mikai title link in the search field. Search results have pagination. **Back to catalogue** and the browser’s Back/Forward buttons preserve your place while you inspect a title’s synopsis and available releases.
4. Choose a release, episode and source quality, then select **Play episode**. The **All episodes** grid is useful for long releases. The requested source quality is used when available; a release with fewer source options can use another available height.
5. Watch in the page’s player. Use **Previous episode**, **Next episode**, playback speed, fullscreen, and picture in picture where the browser supports it. **Play next episode automatically** is optional and initially off. Browsing another title keeps the active player available above the catalogue.
6. Use **Stop** or **Cancel** in the browser to end that playback. Select **Stop Mikai Web** on the PC to revoke the entire session. Closing the small desktop control window leaves Mikai Web running; quitting Mikai cancels preparation and closes its links.

The layout adapts to phones, tablets and desktop browsers, with English and Ukrainian controls. Safari uses its native HLS player and can require a tap to begin playback. Its AirPlay button sends the video to Apple TV. Chrome and Firefox use the bundled `hls.js` player when Media Source Extensions are available, even if the browser advertises partial native HLS support. Native-only browsers use their own HLS player. H.264/AAC decoding must be available in the browser. No player script is loaded from a third-party CDN. Picture in picture, fullscreen and AirPlay controls appear according to browser capabilities. On a keyboard, **Space** or **K** toggles playback and **← / →** seeks ten seconds within available media, unless a form control or link has focus.

### Native processing while you watch

**Picture processing** reads the PC’s native selection catalogue. The first visit starts with the PC’s current selection; subsequent visits keep this browser’s choice. **Refresh from PC** picks up changes made in the desktop model and profile managers. The controls offer the processing family, its stable profile/model/recipe selection, the backend, and an optional final Anime4K shader.

| Control | Meaning |
|---|---|
| **Original · compatible stream** | Prepare browser-compatible media without picture enhancement. |
| **AnimeJaNai · profiles and models** | Use the Standard native manager’s built-in profiles, saved slots, registered custom models, installed upscalers or RIFE selections. |
| **Prepared Native · recipes** | Show the separate Prepared Native catalogue and each selection’s runtime/backend availability. It is not a synonym for Standard AnimeJaNai. |
| **Backend** | Use the selected native backend. A refresh does not silently substitute a different backend if the saved one disappears. |
| **Anime4K finish** | Apply the chosen native shader after the selected plan, or by itself when the processing family is Original. |
| **Anime4K output scale** | Explicitly multiply the incoming width and height by 1, 2 or 4 after the native plan. Inline Anime4K steps keep the scales stored in their profile. |

Unavailable choices remain visible and inspectable. The page explains their reason and disables Play for that combination. A shader-only Standard slot can be available without an installed AI backend. A conditional slot is checked again against the actual source: some resolution or frame-rate branches may require a backend or model that another branch does not. Prepared Native requires its separate supported runtime and a producer that can guarantee processed frames from the start; the web catalogue does not advertise playback before that guarantee is available.

The current DirectML runtime cannot pass Anime4K output into a later AI stage during web encoding. Use TensorRT for that order, or place Anime4K after the AI stages. Shader-only chains and an Anime4K finish remain available when their other requirements are met. A conditional profile stays requestable when at least one source branch is supported; if the actual video selects an unsupported branch, the PC reports its specific reason before producing media.

Expand **Stages and source conditions** to inspect the native ordered chain, model identities, resize/scale settings, temporal window, source limits, per-branch backend restrictions and RIFE factor/order/scene controls when present. Edit these definitions in the desktop manager, then refresh them in the browser. The web request carries the selected definition’s revision. If the PC definition changes before a new request is admitted, playback reports that change and asks you to refresh and review it instead of silently running a different chain.

For a supported processing selection, the PC sends a growing HLS event stream. Playback can start when the first processed segments are ready and the PC continues producing later segments. Cold model/engine preparation can delay that first segment. If processing runs more slowly than playback, the browser buffers; selecting a processing mode never silently falls back to unprocessed video. The running player shows the requested selection and the configured native stages. It marks native processing active only after the producer confirms processed output, and shows observed output dimensions and frame rate when available. A measured frame-rate value is displayed as measured, while configured RIFE factors retain their exact numerator and denominator. Configured model identities are a snapshot of the chosen plan; they are not presented as an independent per-model runtime attestation. An optional finishing shader uses the explicit scale above; source-quality preference is not an output-resolution cap.

The producer panel remains visible after playback begins. It shows the reported stage, elapsed time, measured stage progress when available, produced duration, known source duration and the browser’s actual seekable/buffered ranges. Unknown quantities stay unknown. The growing playlist’s current duration is not presented as the full episode length. Forward seeks and Resume are limited to the portion already available; the page explains when a saved position has not been produced yet. **Stop** pauses the browser immediately and retains ownership and a visible retry until the PC confirms cancellation.

**Have a video link?** accepts direct HTTP or HTTPS MP4 and HLS inputs and sends them through the same PC pipeline with the selected processing. **Play the original directly in this browser** is an explicit opt-in available only with picture processing off; that route uses the browser’s codec, cross-origin and network permissions. A pasted Mikai title link opens the title’s catalogue page instead.

### Resume, reload and multiple tabs

**Continue watching** stores recent selections and playback positions in this browser. An episode with a saved position offers **Resume at…** and **Start over**. For a growing compatible stream, a saved position ahead of the prepared portion becomes seekable as more segments arrive. The current prepared duration is not treated as the end of the episode. **Clear history** removes the listed recent entries and their saved positions.

The tab that starts PC playback stores the complete source, processing selection and request identity before contacting the PC. A reload can reconnect to that same preparation or video, including when the PC accepted the request but its response was lost, while Mikai Web remains running. A separate tab without that receipt can browse but receives a busy response instead of silently replacing another active playback. Closing a browser tab does not stop a job on the PC: use **Stop** before closing it, or **Stop Mikai Web** on the PC. If the PC does not confirm Stop, the player remains visibly paused with **Retry stop** until cancellation succeeds. The browser also exposes retry actions for catalogue and playback errors, and briefly retries interrupted status requests.

Selections, preferences and recent progress are local to the browser’s origin. Restarting the desktop share can change its port and therefore the origin, making earlier browser data unavailable at the new address. Browser progress is not synchronized with the desktop app’s watch history. PC playback requires browser session storage so that a reload or lost response can recover the exact request already sent to the PC. If that storage is blocked, the page explains the problem before starting a job; browsing and explicit browser-original direct links remain available. Local preferences and saved progress also depend on local storage.

The catalogue uses the PC app’s configured Mikai API access. The web page receives display data and temporary media links, with no API key or provider URL in catalogue responses. Each session binds to the chosen local IPv4 address and uses an unguessable link. Anyone on that network with the link can access that session while it is active. Stopping it revokes the catalogue and its current media.

## Verification

- `CastContracts` exercises byte ranges, media revocation, immediate file release after an interrupted transfer, the Safari receiver page, source request headers, and access to HLS segments while FFmpeg is still producing the episode. It closes the actual sharing dialog during progressive preparation and checks worker retirement. Hermetic setup fixtures cover closing during Chromecast environment creation or wheel installation and refusing a package target outside the owned environment. With Qt WebSockets, it exercises the VLC exchange with a simulated receiver.
- `CompanionContracts` exercises search, title and release data, HLS delivery, API access controls, ownership conflicts, and stop/restart/revocation with a local fixture. These contracts run through the isolated launcher, which also rejects surviving child processes after the test exits.
- `ChromecastSenderContracts` exercises discovery messages and Cast HLS and MP4 load requests with a simulated receiver.
- The optional [Mikai Web browser fixture](../tests/fixtures/companion/README.md) serves a generated local video and catalogue for browser-level testing without a live Mikai account or external media source. It complements the C++ contracts with actual DOM, navigation and media playback checks. Browser dependencies must be installed before an offline run.
- Receiver discovery, the first frame, audio, seeking and disconnect still need a run on the physical devices. Desktop Chromium and simulated VLC or Chromecast checks do not establish iPad Safari or receiver-firmware compatibility. Safari’s AirPlay route and VLC Remote Playback are separate device workflows.

[Google Cast media support](https://developers.google.com/cast/docs/media) · [Apple AirPlay instructions](https://support.apple.com/en-us/102661) · [VLC on the tvOS App Store](https://apps.apple.com/app/vlc-media-player/id650377962)
