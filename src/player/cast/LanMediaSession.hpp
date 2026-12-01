#pragma once

#include <QHostAddress>
#include <QTcpServer>
#include <QUrl>

namespace mplayer::cast {

/// A short-lived HTTP origin for one selected file and its iPad player.
class LanMediaSession final : public QObject {
public:
    explicit LanMediaSession(QObject* parent = nullptr);
    bool start(const QHostAddress& address, const QString& mediaPath, QString* error);
    void stop();
    QUrl pageUrl(double startSeconds) const;
    QUrl mediaUrl() const;

private:
    QTcpServer server_;
    QString mediaPath_;
    QByteArray route_;
};

} // namespace mplayer::cast
