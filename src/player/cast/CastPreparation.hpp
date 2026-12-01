#pragma once

#include "../native/components/AnimeJanaiRuntime.hpp"
#include <QString>
#include <atomic>
#include <functional>

namespace mplayer::cast {

enum class VideoMode { OriginalMp4, Compatible, AnimeJanai };

struct Source {
    QString url;
    QString title;
    double duration = 0;
    double position = 0;
    native::AnimeJanaiPlan animeJanai;
    bool hdr = false;
};

struct PreparedMedia {
    QString path;
    QString error;
};

enum class PreparationPhase { Starting, Downloading, ApplyingAnimeJanai, Converting };

using Progress = std::function<void(PreparationPhase, int percent)>;

QString localMp4(const QString& source);
bool supportsOfflineAnimeJanai(const native::AnimeJanaiPlan& plan);
PreparedMedia prepareMedia(const Source& source, VideoMode mode, const QString& directory,
                           const std::atomic_bool& cancelled, const Progress& progress);

} // namespace mplayer::cast
