#pragma once

#include "../native/components/AnimeJanaiRuntime.hpp"
#include <QString>
#include <atomic>
#include <functional>

class QUrl;

namespace mplayer::cast {

enum class VideoMode { OriginalMp4, Compatible, AnimeJanai };

struct Source {
    QString url;
    QString title{};
    double duration = 0;
    double position = 0;
    native::AnimeJanaiPlan animeJanai{};
    bool hdr = false;
    QString cataloguePreset{}; // Built-in AnimeJaNai profile for a resolved catalogue source.
};

struct PreparedMedia {
    QString path;
    QString error;
};

enum class PreparationPhase { Starting, Downloading, ApplyingAnimeJanai, Converting, Buffering };

using Progress = std::function<void(PreparationPhase, int percent)>;

QString localMp4(const QString& source);
bool supportsOfflineAnimeJanai(const native::AnimeJanaiPlan& plan);
PreparedMedia prepareMedia(const Source& source, VideoMode mode, const QString& directory,
                           const std::atomic_bool& cancelled, const Progress& progress);

namespace detail {

// Blocking worker-only operation. The app-owned archive is size/SHA-256 checked
// on every reuse; a cancellation-aware cross-process lock remains held while
// consume reads/extracts it. Extracted media and tools stay in the caller's job
// directory. Exposed here so contracts can use a tiny local pinned fixture.
bool withCachedArchive(const QUrl& url, const QString& name, qint64 expectedBytes,
                       const QString& sha256, const std::atomic_bool& cancelled,
                       const std::function<bool(const QString&)>& consume,
                       QString* error = nullptr);

} // namespace detail

} // namespace mplayer::cast
