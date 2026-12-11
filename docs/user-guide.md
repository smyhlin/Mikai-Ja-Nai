# User guide

[Documentation](README.md) · [Player guide](player-guide.md) · [Casting & Mikai Web](cast.md) · [Settings](settings-guide.md)

Mikai Ja Nai is an unofficial desktop client for the read-only Mikai Public API, with a separate local video player. You can browse the catalogue without downloading processing components, and you can play local files without catalogue access. Mikai is the service and API; **Mikai Ja Nai** is this application.

The player uses a native Qt Quick scene for its video and controls. Picture-in-picture is a compact presentation of that same player session; it does not open a second decoder. Settings and catalogue browsing remain in their existing application windows.

This guide gets you from opening the app to finding a title and choosing an episode. For focused instructions, see the [player guide](player-guide.md), [processing and components guide](processing-guide.md), and [settings and privacy guide](settings-guide.md).

## Install and first launch

Use the [installation guide](installing.md) to choose and verify a Windows or Linux package. You can decline optional processing components. To confirm the player starts without a catalogue connection, choose **Open video → Video file…** and use **Original**.

## Open a shared playback link

A `mikai-janai://play?…` link can carry a title, provider, team, episode and timecode. If clicking it does not reach Mikai Ja Nai, paste it into **Open video → Video URL…**. An explicit timecode, including zero, chooses that start position in the current source build.

Windows setup registers the scheme for the current user. Linux packages advertise it in their desktop entry. For portable registration, use the app's [system integration controls](settings-guide.md#windows-and-linux-system-integrations). The operating system has the final say about handlers and video defaults.

## Start here

| To… | Choose |
| --- | --- |
| Search by title | **Ctrl+K**, type the title, then press **Enter**. |
| Browse recent or airing titles | **Home**, then **Currently airing**, **Latest updates**, or **Release schedule**. |
| Explore by genre or team | A **Quick Categories** chip, **Filters**, or **Teams**. |
| Return to a title you opened | **Home → Recently opened**. |
| Browse and play on iPad / TV | Sidebar **Mikai Web**, then open the session link or QR code. See [Casting & Mikai Web](cast.md). |
| Start independent playback | **Open video → Video file…** or **Video URL…**. |

The four server-backed Home blocks can be disabled under **Settings → Application → Access → Home page sections**. **Recently opened** is local. In a narrow window, hover the sidebar icons to see their names. **Shortcuts** opens the catalogue keyboard guide.

The catalogue works without a key, subject to the anonymous quota. The **RPM** pill reflects the latest response with quota headers. Hover it for remaining requests, reset time and queue information. Click it or the usage line on a title page to open **Access**. To use an optional key, enter it, choose **Test**, then **Save**. [Mikai Public API](https://api.mikai.me/public/docs)

![Catalogue home with Mikai titles, a search field, category shortcuts and quota status](images/gallery-2026-12-11/catalogue.png)

*Catalogue home (`0.2.5`, `gallery-2026-12-11`, Linux x86_64). [Capture notes](images/README.md).*

## Find titles and filter the catalogue

1. Enter a title or search phrase in the top search field (or pick a suggestion from the dropdown), then press **Enter** or choose **Search**. The results header shows the active scope and formatted total (for example **Filtered catalogue · 1,341 titles**), active criteria appear as removable chips (`+ drama ×` with **Clear all**), and the results toolbar lets you switch between **Grid** (`360×140` `TitleCard` layout) and **List** views or change sort field and order. A compact **RangePager** below the results moves through pages and offers a page-size selector (**20 / 36 / 50 / page**). An empty search returns to Home when no catalogue filters are selected; when filters are selected it runs the filtered catalogue instead.
2. Open **Filters** (**Catalogue filters**) to narrow results. Its **Genres** and **Tags** sections use unified **tri-state chips** (click to cycle Neutral → `+ Include` → `− Exclude`); **Release** adds quick decade/year preset pills alongside year-from/year-to ranges, exact years, format, status, season and studio selections; **Licenses** lists official license holders from Mikai API v1.5; **Presets** saves and reloads reusable filter combinations locally; and **Sorting** sets the sort field and order.
3. For selected genres or tags, choose **Match all** or **Match any**. Include and exclude selections let you shape a result set—for example, include a genre and exclude a tag you do not want.
4. The **Apply** button shows a debounced live result-count preview as you edit filters. Choose **Apply** (or press **Ctrl+Enter**) to run the query, **Clear draft** to reset controls inside the dialog without closing it, **Reset** to clear and apply, or **Cancel** to discard edits.

![Catalogue filters dialog showing tri-state genres, tags, years, and sort options](images/gallery-2026-12-11/filters.png)

![Filtered Search Results Grid (0.2.5) with live Mikai Action titles, active filter chip, format pills, TitleCards and compact RangePager](images/gallery-2026-12-11/search-results-grid.png)

*Filtered Search Results Grid (`0.2.5`, live Action query, `gallery-2026-12-11`). Active filter chips, full-width format pill tabs, Grid/List toggle, and compact RangePager.*

Examples: to look for recent television releases, pick a year preset pill and choose the relevant format. Use the sort controls to order by name, year, recently updated, views or MAL rating, ascending or descending; text searches use relevance ranking, so the selected sort may be retained but overridden. When results mix formats, a full-width row of format pill tabs with counts appears below the toolbar (**All (1,341)**, **TV (920)**, **MOVIE (245)**); choosing one filters the whole result set, and **All** removes that filter. Right-click a card or row for **Open**, **Copy link**, **Copy ID** and **Open in browser**.

If filter choices are missing because the catalogue dictionaries did not load, **Filters** offers **Retry dictionaries**. A failed catalogue request is not a playback failure: local-file playback remains separate from the API.

## Browse translation teams

Choose **Teams** in the sidebar. The directory replaces the catalogue content while keeping the sidebar in view. Type in **Search teams** (debounced search), filter by **Voice** (`haveVoice`) or **Subtitles** (`haveSubs`), and sort ascending or descending. Scrolling to the bottom automatically loads additional pages. Checked teams appear in a persistent **Selected teams** chip strip with **Clear selected**; choose **Filter catalogue** to apply them as catalogue criteria.

Highlight a row and choose **Browse anime**, or press **Enter** on the row to open that team's **Team Profile**: a structured hero card with a monogram badge, **Teams › Team Name** breadcrumb navigation, horizontal social/website/donate links, locale-formatted view and anime totals, a **Ukrainian Posters** gallery, and in-team search, sort, and format filtering. Use **← Teams** to return to the directory with your search and selection intact, or **Home** to return to recommendations. You can also jump directly to any team's profile by clicking its pill in the **Teams:** row on a title page.

## Choose a title, release and episode

![Live Title Page (0.2.5) with poster, synopsis, Dubbed chips, Provider tabs, clickable Teams pills and episode grid](images/gallery-2026-12-11/title-page.png)

*Title Page (`0.2.5`, live Linux x86_64 capture, `gallery-2026-12-11`).*

Open a catalogue result to view its title page. The header has **Back** (returns to the previous title page or the catalogue view you came from), **Home**, the inline API-usage line and the API-token gear.

Click either displayed title name to copy that name to the clipboard. The alternate title line appears only when a distinct alternate name is available. You can also focus either name with **Tab** and press **Enter** or **Space** to copy it.

The hero offers **Watch**/**Continue** and **More details** (the button reads **Hide details** while the sheet is open). **Watch**/**Continue** plays the episode shown in the selected-episode panel and is disabled when that entry has no playable video. **More details** opens a dismissible sheet with the fact grid, synopsis and links, including the title's page on Mikai; close it with its close button, by clicking outside it, or with **Escape**. **Read more** expands the synopsis in place and then reads **Show less**. The numbered episode section remains below the release and provider selectors; the title details sidebar's **Episodes** link jumps to that section. Genre and tag links use compact, low-emphasis outlines below the primary actions. All retain the global corner-radius setting.

A title can have several releases. Release chips identify the translation team, available episode count and resolution once it has been probed. A provider tab selects the source for that release. Change the release when you want another team's version. Change the provider when you want another delivery source for the selected release.

To prefer a team on this title, open the release or episode context menu and choose **Set as favourite team**. The app stores that choice locally. Use **Remove favourite team** when you want the normal selection order again. A shared playback link can ask for a specific release or provider.

**Watch** or **Continue** uses the episode shown in the selected-episode panel. To choose a specific episode, select it below **Episodes**. Long lists have ranges, subpages and an episode-number field. If the provider supplies episode classifications, use the colored legend to filter them. A shared playback link or local history can affect the first selection, so check the displayed provider, release and episode before starting.

| What the episode shows | What you can do |
| --- | --- |
| **Unavailable** or an episode placeholder | Choose another provider or release that supplies the episode. |
| No video for this player | Click the entry to retry quality resolution, or try another provider. |
| Playback unavailable due to licensing | The title page reports the restriction when the API returns it. |
| Stream opens but fails to play | Use the player status strip's **Retry**, or run the [source checks](troubleshooting.md#catalogue-and-sources). |

Explicit content is allowed by default. With **Settings → Customization → General → 18+ content** turned off, a title rated 18+ asks **This title is rated 18+. Start playback?** before its first playback, and accepting covers the rest of that title.

The **More to explore** section groups **Related titles**, **Similar anime** and **Recommended on Mikai**, paged with **Previous page**/**Next page** controls; **Hide** collapses the section and **Show** reopens it. Opening a title there navigates to its title page, and **Back** returns.

## Keep track of episodes

Watched status and in-progress position are stored locally, not synchronized to the API. On the title page the legend and episode buttons mark the current and watched episodes, and the selected playable episode's panel shows its provider tab, any probed resolution, the saved position and a progress bar. Use the panel's **Mark as watched**/**Watched** toggle, or right-click a playable episode for **Copy to clipboard** (the page URL, then a direct link for each quality once loaded), **Mark as watched**, **Unwatch**, **Watch all previous**, **Unwatch all previous**, **Open in external player** (the best quality in mpv or VLC) and **Open in browser**. Unavailable entries are disabled. If an otherwise listed entry reports that there is no video for this player, you can click it to retry.

Playback opens a player that carries the current provider's episode list (**Episode list (S)**) with **Previous episode** and **Next episode** arrows. Changing episode inside the player updates the title page's current episode, and finishing an episode marks it watched. A saved position is recorded from 30 seconds onward. At 90% of a known duration the episode is marked watched, and finishing also marks it watched; watched episodes do not resume. When a position is saved the player presents a themed prompt offering **Continue** or **Start over**, and **Start over** clears that episode's saved offset. These are local catalogue-history rules, not a promise of resume for local video files; see the [playback guide](player-guide.md#episode-resume-and-watch-state) for the resume prompt and player controls.

## Local state and privacy

The Home **Recently opened** list, watch history and settings are local application data; they are not account-synced to Mikai. API requests go to the Mikai service, and an optional API key is sent with those requests. Do not share or commit your key. For the key controls, other settings, and local-data details, see [settings and privacy](settings-guide.md).

## Compare and export

For frame comparison and GIF, WebP or MP4 export, see the [Compare guide](compare-guide.md). The player’s **Copy frame** action copies the presented picture to the clipboard. To make a short clip from original source media, follow [Cut a moment](player-guide.md#cut-a-moment). Compare and Clip open as auxiliary windows; PiP remains in the same player window.

## Optional video processing and components

Optional processing, model/runtime components and their limitations are covered in the [processing guide](processing-guide.md#optional-video-processing-and-components). Ordinary catalogue browsing and Original playback do not require AI processing components.

## Benchmarking

Benchmark setup, required clips, report locations and interpretation are covered in the [processing guide](processing-guide.md#benchmarking).
