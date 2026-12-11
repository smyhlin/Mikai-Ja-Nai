#pragma once

#include <QFileInfo>
#include <QUrl>

#include <filesystem>

namespace mplayer::shell {

inline bool exportDestinationIsSource(const QString& source, const QString& destination) {
    const QString local = source.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)
        ? QUrl(source).toLocalFile() : source;
    if (local.isEmpty() || destination.isEmpty()) return false;
    const QFileInfo input(local), output(destination);
    const QString canonical = input.canonicalFilePath();
    if (canonical.isEmpty()) return false;
    if (canonical == output.canonicalFilePath()) return true;
    if (!output.exists()) return false;
    std::error_code error;
    return std::filesystem::equivalent(input.filesystemAbsoluteFilePath(),
                                       output.filesystemAbsoluteFilePath(), error);
}

} // namespace mplayer::shell
