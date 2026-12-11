# Watch on another device

[Documentation](README.md) · [Player guide](player-guide.md) · [Video processing](processing-guide.md)

Mikai offers three ways to watch away from the PC. Use the player’s picture menu to share the current video, or open **Mikai Web** on the desktop sidebar to browse and choose episodes from another device.

| Where you want to watch | What to open |
|---|---|
| Chromecast or a TV with Google Cast | **Play on another device… → Chromecast** in the player |
| Apple TV directly from the PC | **Play on another device… → Apple TV** in the player, with **Remote Playback** open in VLC on Apple TV |
| iPad in Safari | **Play on another device… → iPad** for the current video, or **Mikai Web** for the catalogue |
| Smart TV with a compatible browser | Open the **Mikai Web** sharing link in the TV browser and use its remote |
| Apple TV using AirPlay from an iPad | Open either iPad link in Safari and use the AirPlay button in the video |

Keep the devices on a network that lets them reach one another. Under **Sharing settings**, select the PC’s address on that network if it has multiple interfaces. A desktop firewall may ask you to allow Mikai to accept local connections. Guest Wi-Fi can isolate devices even when they share an access point.

## Chromecast

1. Select **Set up Chromecast** the first time. On the PC, this requires Python 3.11 or newer with pip. Mikai installs its pinned PyChromecast release in a private environment.
2. Choose the receiver. Select **Find devices** to refresh discovery (covers Google Cast speakers/displays as well as third-party Cast TVs such as LG webOS TVs that report an unknown `cast_type`).
3. Select **Play on TV**. Compatible video begins once the opening segments are ready and the TV accepts the stream (allowing cold receivers up to 30 seconds to launch and buffer the default media app while failing fast on receiver errors). Mikai pauses local playback after confirmation.
4. Use the sharing dialog for pause, resume and seek. With compatible video, the seek bar tracks the shared stream and can seek through what the PC has produced. Use **Stop sharing** to revoke the link.

![Play on another device dialog showing Chromecast, Apple TV, and iPad tabs](images/gallery-2026-12-11/cast-dialog.png)

*The **Play on another device** dialog (`gallery-2026-12-11`, `0.2.5`). Capture notes: [images/README.md](images/README.md).*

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

Compatible sharing needs FFmpeg on the PC’s PATH. Use a build with libx264 and AAC for video that needs conversion. The plain compatible stream defaults to a 1920×1080/30 fps ceiling, with one audio track and no subtitles; Mikai Web can request an explicit delivery budget as described below. Known HDR sources require zscale for SDR conversion. Shared HLS starts near the original playback position when launched from the desktop player. A copied video can start at the preceding keyframe. The event stream grows as it is prepared, so forward seeks become available as segments arrive.

AnimeJaNai/RIFE sharing uses the selected bundled native runtime and its installed, verified models and engine cache. It applies an immutable snapshot of the selected native plan, including supported mixed Anime4K/AI stages and RIFE settings. The first processed segments can play while source acquisition and processing continue. Cold model or engine preparation may delay startup; sustained playback speed depends on the selected chain, source and PC, so buffering can still occur. The native processed path preserves the plan’s output dimensions and frame rate by default instead of applying the compatible-mode 1080p/30 fps limits; an explicit web delivery budget can limit the encoded output afterward. Output is SDR H.264/AAC; HDR processing is explicitly refused. Subtitles and external audio tracks are not included. The desktop sharing dialog uses the current native plan; the separate optional finishing-Anime4K selector is available in Mikai Web.

## Browse and watch with Mikai Web

1. In the desktop app’s sidebar, open **Mikai Web**, choose your network, and select **Start Mikai Web**.
2. Open the generated link on the iPad or another browser on your local network. If the PC has `qrencode` on PATH, scan the QR code. **Copy link** works without it.

![Mikai Web desktop dialog with LAN interface, sharing link, QR code, and Stop control](images/gallery-2026-12-11/mikai-web-dialog.png)

*Desktop **Mikai Web** session dialog (`gallery-2026-12-11`, `0.2.5`) showing the chosen LAN address, unguessable link, and generated QR code.*

3. Use **Home**, **Browse** and **Library** to discover titles, filter the catalogue, and return to saved progress. You can search by title or paste a Mikai title link. Results have pagination; browser Back/Forward preserves the route and filters while you inspect a title’s synopsis, credits and releases.

<table>
  <tr>
    <td width="50%"><img src="images/gallery-2026-12-11/webui-home.png" alt="Mikai Web Home page"></td>
    <td width="50%"><img src="images/gallery-2026-12-11/webui-browse.png" alt="Mikai Web Browse page with format filter and results grid"></td>
  </tr>
  <tr>
    <td align="center">Home view</td>
    <td align="center">Browse &amp; catalogue filters</td>
  </tr>
</table>

4. Choose a release, episode and source quality, then select **Play episode**. The **All episodes** grid is useful for long releases. The requested source quality is used when available; a release with fewer source options can use another available height.
5. Watch in the page’s player. Use the episode timeline, **Previous episode**, **Next episode**, playback speed, fullscreen, and picture in picture where the browser supports it. **Play next episode automatically** is optional and initially off. **Minimize player** keeps the same video playing in a compact dock while you browse; expanding it does not start another PC job.

![Mikai Web Title and Player view playing a progressive HLS stream](images/gallery-2026-12-11/webui-player.png)

*Mikai Web **Title & Player** (`gallery-2026-12-11`, `0.2.5`): live progressive HLS playback with produced-prefix indicator, timeline, release/episode selectors, and episode grid.*

6. Use **Stop** or **Cancel** in the browser to end that playback. Select **Stop Mikai Web** on the PC to revoke the entire session. Closing the small desktop control window leaves Mikai Web running; quitting Mikai cancels preparation and closes its links.

The layout adapts to phones, tablets and desktop browsers, with English and Ukrainian controls. Safari uses its native HLS player and can require a tap to begin playback. Its AirPlay button sends the video to Apple TV. Chrome and Firefox use the bundled `hls.js` player when Media Source Extensions are available, even if the browser advertises partial native HLS support. Native-only browsers use their own HLS player. H.264/AAC decoding must be available in the browser. No player script is loaded from a third-party CDN. Picture in picture and AirPlay controls appear according to browser capabilities. Fullscreen expands the complete player, including its controls and menus. If element fullscreen is unavailable or denied, a viewport-sized player keeps these controls available rather than entering a video-only system player. On a keyboard, **Space** or **K** toggles playback and **← / →** seeks ten seconds using the timeline behavior below, unless a form control or link has focus.

### Watch on a Smart TV

1. Start **Mikai Web** on the PC. Open the generated sharing link in the TV's browser on the same network.
2. Detected TV browsers start in TV mode and focus **Open video link**. If detection misses your TV, add `?tv=1` at the end of the sharing link. Use `?tv=0` to return to the ordinary layout.

![Mikai Web Smart TV mode layout with large remote focus indicator](images/gallery-2026-12-11/webui-tv.png)

*Mikai Web Smart TV layout (`?tv=1`, 1280×720, `gallery-2026-12-11`).*
3. Open a title or enter an MP4/HLS URL in **Open video link**. With an LG Magic Remote, point and click or use the arrow keys and **OK**. The wheel scrolls. In a selector or on the timeline, press **OK** to adjust, use the arrows, then press **OK** to apply or **Back** to cancel.
4. Use the on-screen controls for play/pause, seek, episodes, fullscreen and stop. The player also handles media keys when the TV browser forwards them. **Back** dismisses the current editor, drawer, fullscreen player or link panel before returning to a previous page.

A fresh TV session uses a **1080p · 30 FPS** delivery budget. You can change it under **Stream encoding**. The PC still applies your chosen picture processing. For HLS, TV mode tries the browser's native decoder if it advertises support and retries a failed initial open with the bundled MSE player when available. Playback needs a recent browser with H.264/AAC decoding. LG lists Chromium 87 for the webOS TV 22 app runtime. Browser functionality and forwarded keys can vary by model and firmware. [LG Magic Remote](https://webostv.developer.lge.com/develop/guides/magic-remote) · [LG web engine versions](https://webostv.developer.lge.com/develop/specifications/web-api-and-web-engine)

### Phone, tablet and ultrawide layouts

Mikai Web adapts to the browser's available width and height. In a narrow phone or split view, the catalogue stacks and playback controls can wrap. Compact playback stays above bottom navigation. Landscape and widescreen tablets keep the same player and use a side-by-side title view when there is room. On ultrawide screens, fullscreen fills the viewport and preserves the video's proportions.

Rotating or resizing keeps the current video and playback position. On short screens, the Picture pane scrolls through its Apply action. Open Audio for volume and speed when they move out of the transport bar. The viewport fullscreen fallback and dialogs follow the available area when the browser's toolbar or keyboard changes it.

### Controls inside the player

The title, playback transport, previous/next episode, Stop/Cancel, resume prompt, preparation status and errors all belong to the player shell. The gear opens one in-player drawer; it works in the page, element fullscreen and the viewport fallback. Its sections are:

| Section | Controls |
|---|---|
| **Source** | The active video's release, source resolution, episode list, autoplay-next preference and another video link. This context remains attached to the video being watched while you browse another title. |
| **Picture** | The existing picture-processing choices and stream-encoding controls, with an explicit **Apply from this position** action. |
| **Audio** | Available audio/caption tracks, local VTT/SRT import/removal, playback speed, volume and supported AirPlay/PiP presentation controls. |
| **Info** | Actual output and encoder, detailed producer progress, configured stages, timeline legend and keyboard shortcuts. |
| **PC** | Source-token-bound desktop playback controls, continue-on-PC handoff and native settings/model/component tools. PC actions are labelled separately from browser playback. |

![Mikai Web in-player Picture & stream drawer](images/gallery-2026-12-11/webui-processing.png)

*In-player **Picture & stream** drawer (`gallery-2026-12-11`): Source, Picture, Audio, Info, and PC tabs with **Apply from this position**.*

Volume and speed use the same controls in the bottom transport on wide players and in Audio on narrow players. Phone and split-view drawers scroll within the player; tablet and desktop drawers sit beside the picture. Controls fade while video is playing and return on pointer movement, touch or keyboard focus. Touching the picture reveals the controls without unexpectedly pausing. Escape closes the drawer and restores focus to its opener; closing a drawer or changing fullscreen does not start a new media job. Picture settings scroll above a separate Apply footer, so the pending-state explanation and action remain visible without covering the last advanced control. Long model and backend choices use the drawer width; the Source panel keeps the active title visible while another title is browsed.

Editing picture or encoding controls does not mutate an accepted stream. **Apply from this position** submits a new owned request, retires the previous producer and preserves the absolute source position and playing/paused intent. The same media element stays in place. Applying source resolution preserves the position; another release keeps the matching episode position when that episode exists, otherwise it starts the first available episode. Choosing an episode explicitly starts that episode from the beginning with the active stream's processing selection. These operations retain normal processing admission and segment-publication checks.

### Catalogue, shared library and desktop controls

**Browse** exposes the service’s supported genre/tag inclusion and exclusion, year, season, format, status, studio, team and Ukrainian licence filters. Discovery sections include ongoing titles, recent episode updates, the schedule, teams, public collections, character search, person lookup, journal posts, licences and Ukrainian posters. Person lookup accepts an identifier; the service does not provide a people search catalogue. Title and entity pages link related/similar anime, staff and voice roles, artwork, public discussions and replies. Discussions are readable here; the web interface does not offer unsupported comment-posting actions.

**Library** reads the desktop app’s shared recent-title and watch-history stores, including progress older than the recent-title window. Mark an episode watched or unwatched, reset its saved position, or remove a title’s history without starting playback. A preferred release team is shared with the desktop title page. The video-link history uses the desktop store too; HTTP links in that history omit credentials, query strings and fragments. A signed link may need to be pasted again to play it. Local filesystem paths are not published as browser links.

![Mikai Web Library page showing shared watch history and recent entries](images/gallery-2026-12-11/webui-library.png)

Account sections use the API key already configured on the PC and the permissions that the service grants it. They offer list entries, viewing history, subscriptions, notifications, owned collections and saved public collections. Explicit editor actions can update status, episode count, score, notes, dates and rewatches; choose subscription formats/teams; mark notifications read; and create, edit, delete, populate or reorder an owned collection. Reordering loads the complete collection and is bounded to 500 titles in this web interface. An inaccessible saved collection remains visible as unavailable. Missing account access is reported rather than treated as an empty editable account. The browser does not receive the API key or provide an account-key editor.

**Open on PC** hands a title or HTTP video link to the existing desktop playback flow. The desktop player section can control the currently open source and open its information, subtitle, casting, comparison and clip-export dialogs on the PC. A command for a source the PC has since replaced is rejected. Settings links open the actual desktop sections for processing profiles, models, components and other preferences; model editing, installation, comparison and clip export remain desktop workflows. Opening a title on the PC uses the desktop’s processing defaults rather than replacing them with the browser’s selection.

The web preferences include English/Ukrainian, title language, theme and reduced motion. Native defaults and the build identity are visible, while a browser preference can override the corresponding web presentation without changing the desktop preference.

### Native processing while you watch

**Picture processing** reads the PC's native selection catalogue. A fresh Web session defaults to **AnimeJaNai · Balanced** (`builtin1002`), with **RIFE off** and **Anime4K off**, independently of the desktop player's current effects. Balanced contains spatial ONNX stages only; its source conditions and installed-backend requirements still apply. A missing runtime or model remains an explicit unavailable choice, without an automatic switch to Original.

Explicit choices saved in this browser remain selected on later visits. **Reset to Balanced** restores the new Web default, while **Use PC selection** deliberately copies the desktop selection. **Refresh from PC** updates the catalogue after model/profile edits without replacing the browser's selection. Resetting picture or encoding settings changes a draft; an active stream changes only after **Apply from this position**. The controls offer the processing family, its stable profile/model/recipe selection, backend and optional final Anime4K shader.

| Control | Meaning |
|---|---|
| **Original · compatible stream** | Prepare browser-compatible media without picture enhancement. |
| **AnimeJaNai · profiles and models** | Use the Standard native manager’s built-in profiles, saved slots, registered custom models, installed upscalers or RIFE selections. |
| **Prepared Native · recipes** | Show the separate Prepared Native catalogue and each selection’s runtime/backend availability. It is not a synonym for Standard AnimeJaNai. |
| **Backend** | Use the selected native backend. A refresh does not silently substitute a different backend if the saved one disappears. |
| **Anime4K finish** | Apply the chosen native shader after the selected plan, or by itself when the processing family is Original. |
| **Anime4K output scale** | Explicitly multiply the incoming width and height by 1, 2 or 4 after the native plan. Inline Anime4K steps keep the scales stored in their profile. |

Unavailable choices remain visible and inspectable. The page explains their reason and disables Play for that combination. A shader-only Standard slot can be available without an installed AI backend. A conditional slot is checked again against the actual source: some resolution or frame-rate branches may require a backend or model that another branch does not. Prepared Native requires its separate supported runtime and a producer that can guarantee processed frames from the start; the web catalogue does not advertise playback before that guarantee is available.

The pinned TensorRT-RTX runtime does not implement the required progressive streaming policy for AI stages. Those combinations remain unavailable with a specific reason; an independently valid shader-only chain does not inherit that AI requirement.

The current DirectML runtime cannot pass Anime4K output into a later AI stage during web encoding. Use TensorRT for that order, or place Anime4K after the AI stages. Shader-only chains and an Anime4K finish remain available when their other requirements are met. A conditional profile stays requestable when at least one source branch is supported; if the actual video selects an unsupported branch, the PC reports its specific reason before producing media.

Expand **Stages and source conditions** to inspect the native ordered chain, model identities, resize/scale settings, temporal window, source limits, per-branch backend restrictions and RIFE factor/order/scene controls when present. Edit these definitions in the desktop manager, then refresh them in the browser. The web request carries the selected definition’s revision. If the PC definition changes before a new request is admitted, playback reports that change and asks you to refresh and review it instead of silently running a different chain.

For a supported processing selection, the PC sends a growing HLS event stream. Playback can start when the first processed segments are ready and the PC continues producing later segments. Cold model/engine preparation can delay that first segment. If processing runs more slowly than playback, the browser buffers; selecting a processing mode never silently falls back to unprocessed video. The running player shows the requested selection and the configured native stages. It marks native processing active only after the producer confirms processed output, and shows observed output dimensions and frame rate when available. A measured frame-rate value is displayed as measured, while configured RIFE factors retain their exact numerator and denominator. Configured model identities are a snapshot of the chosen plan; they are not presented as an independent per-model runtime attestation. An optional finishing shader uses the explicit scale above; source-quality preference is not an output-resolution cap.

The compact processing status beside the title opens **Info** while production continues. That section shows the reported stage, elapsed time, measured stage progress when available, produced duration, known source duration and the browser’s actual seekable/buffered ranges. Measured processing speed, frame rate and bitrate appear when the producer supplies them; unknown quantities stay unknown. The growing playlist’s current duration is not presented as the full episode length. **Stop** pauses the browser immediately and retains ownership and a visible retry until the PC confirms cancellation.

**Have a video link?** accepts direct HTTP or HTTPS MP4 and HLS inputs and sends them through the same PC pipeline with the selected processing. **Play the original directly in this browser** is an explicit opt-in available only with picture processing off; that route uses the browser’s codec, cross-origin and network permissions. A pasted Mikai title link opens the title’s catalogue page instead.

### Stream encoding

**Stream encoding** is separate from the selected neural backend. **Auto** may copy already compatible video; for processed streams it uses NVENC when the delivery dimensions fit within NVENC H.264's `4096×4096` limit and falls back cleanly to `libx264` above `4096×4096` (such as 4× native upscaling of 1080p to 8K `7680×4320`). Explicit **CPU · H.264 (x264)** and **NVIDIA GPU · H.264 (NVENC)** choices request that encoder and report failure if it cannot run. Choosing CPU encoding does not disable or replace the AI model. The running status distinguishes the requested encoder from the one actually reported by the producer.

The delivery budget can retain native processed dimensions/cadence or explicitly cap delivery at 720p/30, 1080p/30, 1080p/60 or 4K/60. These limits apply after picture processing and do not rewrite the selected neural graph. The plain compatibility path retains its 1080p/30 default when no explicit budget is selected. Speed, Balanced and Quality presets, CRF/CQ, maximum video bitrate, segment duration and CPU encoder threads are available under the encoding controls. They are encoding requests, not a promise that a particular PC, network or receiver can sustain playback.

### Seeking, compact playback and subtitles

When the source duration is known, the timeline represents the full episode. A seek inside the current HLS seekable range uses the existing stream. A seek beyond the produced prefix, or back before the current stream’s start, requests a new owned PC playback generation at that absolute source position. The old media URL is revoked, the previous producer retires, and the new generation publishes only when its opening segments satisfy the same processing gates. It keeps the selected processing request; it does not substitute unprocessed video to make the seek appear immediate. The source must support the requested seek, and starting a new generation can require preparation and buffering. Unknown source duration does not create an invented full-length timeline.

Rapid scrubs are coalesced while a replacement request is pending, and the browser preserves whether playback was playing or paused. Reload recovery retains that intent and the accepted absolute start position. Progress sent to the shared PC history remains relative to the whole episode, rather than the shorter replacement playlist. Browsing, compact/full player changes and seeks keep one media element; a source change replaces its media, not the surrounding player controls. Explicit browser-original playback uses the browser’s own seekable media instead of a PC generation.

The player’s options show audio and caption tracks only when the stream and browser expose them. **Open subtitle file** accepts WebVTT or SRT up to 5 MiB. This file stays in the browser and is not uploaded to the PC or burned into the shared stream. Its timestamps refer to the full source and are adjusted when a PC seek starts a new generation. Changing episode/source clears imported captions so they cannot appear on the wrong video; a page reload requires importing the file again. These local captions do not establish subtitle delivery through AirPlay or another receiver.

### Resume, reload and multiple tabs

**Continue watching** uses the PC’s shared history once it is available. An episode with a saved position offers **Resume at…** and **Start over**. Resume can request a new stream at that position instead of processing the entire preceding part first. The current prepared duration is not treated as the end of the episode. Library actions distinguish removing a recent-title entry from removing its watch progress; watched/unwatched and reset actions also work for inactive episodes.

The tab that starts PC playback stores the complete source, processing selection and request identity before contacting the PC. A reload can reconnect to that same preparation or video, including when the PC accepted the request but its response was lost. A separate tab without that receipt cannot silently replace another active playback. Closing or backgrounding a browser tab does not cancel the PC job, because native HLS or AirPlay may still be playing on another screen.

If the owning tab has been closed, or you want to move playback to a new tab, choose Play as usual. When another Web stream is active, the player identifies it and offers **Stop it and play here**. This deliberate action revokes that stream and starts the selection already requested in the new tab. It does not require restarting Mikai Web. Merely opening a new page, discovering the active stream or pressing an unrelated tab's ordinary Stop does not cancel the current owner.

Recovery is bound to the displayed playback generation. If someone replaces that stream before the action arrives, the page requests a fresh review and leaves the replacement playing. A lost cancellation acknowledgement or reload retries only the generation already confirmed. Within Mikai Web, canceled producers finish retiring before a new decoder or native context is admitted; a temporary retirement response is retried without pretending another active owner exists.

If the PC does not confirm ordinary Stop, the player remains visibly paused with **Retry stop** until cancellation succeeds. Catalogue and playback failures also have retry actions, and temporary status-poll interruptions are retried briefly.

The PC’s shared history survives a change to the share’s address or port. Browser presentation preferences, recent-selection fallback and playback ownership are separate local browser data: restarting the share can change the origin and make those local values unavailable at the new address. PC playback requires browser session storage so a reload or lost response can recover the exact request already sent to the PC. If that storage is blocked, the page explains the problem before starting a job; browsing and explicit browser-original direct links remain available. Local preferences depend on local storage.

The catalogue and account adapters use the PC app’s configured Mikai API access. The web page receives the requested data and temporary media links, with no API key or provider URL in catalogue responses. Each session binds to the chosen local IPv4 address and uses an unguessable link. Anyone on that network with the link can use the exposed library, account and desktop controls while the session is active, subject to the configured account permissions. Mutations require explicit authorized requests to that listener; the web API is not an arbitrary upstream URL or local-file proxy. Stopping Mikai Web revokes its control routes and current media.

## Verification

- `CastContracts` exercises byte ranges, media revocation, immediate file release after an interrupted transfer, the Safari receiver page, source request headers, and access to HLS segments while FFmpeg is still producing the episode. It closes the actual sharing dialog during progressive preparation and checks worker retirement. Hermetic setup fixtures cover closing during Chromecast environment creation or wheel installation and refusing a package target outside the owned environment. With Qt WebSockets, it exercises the VLC exchange with a simulated receiver.
- `CompanionContracts` exercises search, title and release data, HLS delivery, API access controls, ownership conflicts, explicit generation-bound recovery, pending-retirement classification, independent direct-share/Web retirement, stop/restart/revocation, inactive episode history and bounded fixed-operation account adapters with local fixtures. `ApiClient` contracts check canonical query/body mappings and response identities. Account mutations in these tests go to a fixture server, not a live account. The C++ contracts run through the isolated launcher, which also rejects surviving child processes after the test exits.
- `ChromecastSenderContracts` exercises discovery messages and Cast HLS and MP4 load requests with a simulated receiver.
- The optional [Mikai Web browser fixtures](../tests/fixtures/companion/README.md) separate synthetic interface/account contracts (`features.cjs`), controlled processing-state contracts (`processing.cjs`), real C++ server/HLS journeys and seek replacements (`browser.cjs`/`playback.cjs`/`player.cjs`/`recovery.cjs`), and explicitly configured native GPU runs. The real seek checks include replacement ownership, paused/playing intent, subtitle timestamps, absolute shared-history progress and watched completion. Synthetic account fixtures verify UI requests without performing real account writes. Browser dependencies must be installed before an offline run; no previous run is evidence that a later revision passed.
- Receiver discovery, the first frame, audio, seeking and disconnect still need a run on the physical devices. Desktop Chromium and simulated VLC or Chromecast checks do not establish iPad Safari or receiver-firmware compatibility. Safari’s AirPlay route and VLC Remote Playback are separate device workflows.

[Google Cast media support](https://developers.google.com/cast/docs/media) · [Apple AirPlay instructions](https://support.apple.com/en-us/102661) · [VLC on the tvOS App Store](https://apps.apple.com/app/vlc-media-player/id650377962)
