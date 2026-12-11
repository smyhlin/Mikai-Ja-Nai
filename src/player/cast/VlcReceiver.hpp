#pragma once

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

namespace mplayer::cast {

/// Starts a stream using VLC for tvOS's Remote Playback WebSocket.
class VlcReceiver final : public QObject {
    Q_OBJECT
public:
    explicit VlcReceiver(QObject* parent = nullptr);
    void play(const QUrl& remote, const QUrl& media, double position);
    void disconnectReceiver();

signals:
    void playbackStarted();
    void playbackEnded();
    void failed();

private:
    void send(const QString& type, const QString& url = {});
    void fail();
    void receive(const QByteArray& payload);

    QWebSocket socket_;
    QTimer poll_;
    QTimer deadline_;
    QTimer start_;
    QUrl media_;
    double position_ = 0;
    bool opened_ = false;
    bool playing_ = false;
};

} // namespace mplayer::cast
