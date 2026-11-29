#pragma once

#include <QByteArray>
#include <QString>
#include <QTemporaryDir>
#include <QTemporaryFile>

namespace mplayer::quick {

/// mpv retains the external track's path and may reopen it after a seek or a
/// track switch. All attachments therefore live until their player is closed.
class DownloadedSubtitleStore final {
public:
    bool isValid() const { return directory_.isValid(); }

    QString save(const QByteArray& bytes) {
        if (!isValid() || bytes.isEmpty()) return {};
        QByteArray prefix = bytes.first(1024).trimmed();
        if (prefix.startsWith("\xEF\xBB\xBF")) prefix = prefix.mid(3).trimmed();
        const QString suffix = prefix.startsWith("WEBVTT") ? QStringLiteral(".vtt")
            : (prefix.contains("[Script Info]") || prefix.contains("[Events]"))
                ? QStringLiteral(".ass") : QString();
        // Unknown formats are content-probed by mpv. Never label an arbitrary
        // payload SRT or trust an upstream filename as a filesystem path.
        QTemporaryFile file(directory_.filePath(QStringLiteral("opensubtitles-XXXXXX") + suffix));
        if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) return {};
        const QString path = file.fileName();
        file.close();
        file.setAutoRemove(false);
        return path;
    }

private:
    QTemporaryDir directory_;
};

}  // namespace mplayer::quick
