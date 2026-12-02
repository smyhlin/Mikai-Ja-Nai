#pragma once

namespace mplayer::playbackHttp {

// The CDN used by MoonAnime requires Accept-Language on playlists and
// segments. Apply the same identity to each component that opens playback URLs.
inline constexpr char kUserAgent[] =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/142.0.0.0 Safari/537.36";
inline constexpr char kAcceptLanguage[] = "Accept-Language: uk-UA";

} // namespace mplayer::playbackHttp
