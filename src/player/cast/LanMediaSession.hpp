#pragma once

#include <QHostAddress>
#include <QTcpServer>
#include <QUrl>

namespace mplayer::cast {

inline constexpr char kStreamPlaylist[] = "receiver.m3u8";
inline constexpr char kStreamSegmentPattern[] = "segment-%08d.ts";
bool eligibleLanAddress(const QHostAddress& address);
bool streamHasInitialBuffer(const QString& playlist);
/// A short-lived HTTP origin for one selected file or generated HLS stream.
class LanMediaSession final : public QObject {
public:
    explicit LanMediaSession(QObject* parent = nullptr);
    bool start(const QHostAddress& address, const QString& mediaPath, QString* error, const QString& title = {});
    void stop();
    QUrl pageUrl(double startSeconds) const;
    QUrl mediaUrl() const;
    bool isStreaming() const;

private:
    QTcpServer server_;
    QString mediaPath_;
    QString title_;
    QByteArray route_;
};

} // namespace mplayer::cast
