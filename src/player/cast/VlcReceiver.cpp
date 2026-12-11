#include "VlcReceiver.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace mplayer::cast {

VlcReceiver::VlcReceiver(QObject* parent) : QObject(parent) {
    socket_.setMaxAllowedIncomingMessageSize(32768);
    deadline_.setSingleShot(true);
    poll_.setInterval(400);
    connect(&deadline_, &QTimer::timeout, this, &VlcReceiver::fail);
    connect(&poll_, &QTimer::timeout, this, [this] { send(QStringLiteral("playing")); });
    start_.setSingleShot(true);
    connect(&socket_, &QWebSocket::connected, this, [this] {
        send(QStringLiteral("playing"));
        start_.start(450);
    });
    connect(&start_, &QTimer::timeout, this, [this] {
        // Existing media gets an opportunity to report itself before adding ours.
        if (media_.isEmpty() || !socket_.isValid()) return;
        opened_ = true;
        send(QStringLiteral("openURL"), media_.toString());
        poll_.start();
    });
    connect(&socket_, &QWebSocket::textMessageReceived, this,
            [this](const QString& text) { receive(text.toUtf8()); });
    connect(&socket_, &QWebSocket::binaryMessageReceived, this, &VlcReceiver::receive);
    connect(&socket_, &QWebSocket::errorOccurred, this, [this] { fail(); });
    connect(&socket_, &QWebSocket::disconnected, this, [this] { fail(); });
}

void VlcReceiver::receive(const QByteArray& payload) {
    if (media_.isEmpty()) return;
    const auto message = QJsonDocument::fromJson(payload).object();
    const auto kind = message.value(QStringLiteral("type")).toString();
    if (kind == QLatin1String("playing")) {
        const auto media = message.value(QStringLiteral("media")).toObject();
        const auto id = media.value(QStringLiteral("id")).toString();
        if (!opened_ && !id.isEmpty()) { fail(); return; }
        if (opened_ && !playing_ && QUrl(id) == media_) {
            deadline_.stop();
            playing_ = true;
            if (position_ > 0 && position_ * 1000 < media.value(QStringLiteral("duration")).toDouble()) {
                const QJsonObject seek{{QStringLiteral("type"), QStringLiteral("seekTo")},
                                       {QStringLiteral("currentTime"), position_ * 1000}};
                socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(seek).toJson(QJsonDocument::Compact)));
            }
            emit playbackStarted();
        } else if (playing_ && !id.isEmpty() && QUrl(id) != media_) {
            disconnectReceiver();
            emit playbackEnded();
        }
    } else if (kind == QLatin1String("ended") && playing_) {
        disconnectReceiver();
        emit playbackEnded();
    }
}

void VlcReceiver::play(const QUrl& remote, const QUrl& media, double position) {
    disconnectReceiver();
    media_ = media;
    position_ = std::isfinite(position) ? position : 0;
    auto endpoint = remote;
    endpoint.setScheme(QStringLiteral("ws"));
    endpoint.setPath(QStringLiteral("/"));
    deadline_.start(20000);
    socket_.open(endpoint);
}

void VlcReceiver::disconnectReceiver() {
    media_.clear();
    opened_ = false;
    playing_ = false;
    start_.stop();
    poll_.stop();
    deadline_.stop();
    socket_.abort();
}

void VlcReceiver::send(const QString& type, const QString& url) {
    QJsonObject payload{{QStringLiteral("type"), type}};
    if (!url.isEmpty()) payload.insert(QStringLiteral("url"), url);
    socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
}

void VlcReceiver::fail() {
    if (media_.isEmpty()) return;
    disconnectReceiver();
    emit failed();
}

} // namespace mplayer::cast
