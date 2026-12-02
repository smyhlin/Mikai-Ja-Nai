#include "LanMediaSession.hpp"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTcpSocket>
#include <QTimer>
#include <QUuid>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <optional>

static void initCastResources() { Q_INIT_RESOURCE(mikai_cast); }

namespace mplayer::cast {
namespace {

constexpr qint64 kHeaderLimit = 16 * 1024;
constexpr qint64 kChunk = 64 * 1024;
constexpr int kClientLimit = 24;
constexpr int kSocketIdleMs = 30000;

bool segmentName(const QByteArray& name) {
    return name.size() == 19 && name.startsWith("segment-") && name.endsWith(".ts") &&
           std::all_of(name.begin() + 8, name.begin() + 16,
                       [](char c) { return c >= '0' && c <= '9'; });
}

bool hlsPath(const QString& path) {
    return path.endsWith(QLatin1String(".m3u8"));
}

struct ByteSpan {
    qint64 first;
    qint64 last;
};

std::optional<ByteSpan> parseRange(const QByteArray& value, qint64 size) {
    if (size <= 0 || !value.startsWith("bytes=") || value.contains(',')) return {};
    const QByteArray bound = value.mid(6);
    const auto dash = bound.indexOf('-');
    if (dash < 0) return {};
    const QByteArray start = bound.left(dash);
    const QByteArray end = bound.mid(dash + 1);
    auto number = [](const QByteArray& digits) -> std::optional<qint64> {
        if (digits.isEmpty() || std::any_of(digits.begin(), digits.end(),
                [](char c) { return c < '0' || c > '9'; })) return {};
        bool ok = false;
        const auto parsed = digits.toLongLong(&ok);
        if (!ok) return {};
        return parsed;
    };
    if (start.isEmpty()) {
        const auto suffix = number(end);
        if (!suffix || *suffix == 0) return {};
        return ByteSpan{std::max(qint64(0), size - *suffix), size - 1};
    }
    const auto first = number(start);
    if (!first || *first >= size) return {};
    const auto last = end.isEmpty() ? std::optional<qint64>(size - 1) : number(end);
    if (!last || *last < *first) return {};
    return ByteSpan{*first, std::min(*last, size - 1)};
}

class Connection final : public QObject {
public:
    Connection(QTcpSocket* socket, const QString& mediaPath, const QString& title, const QByteArray& route)
        : QObject(socket), socket_(socket), mediaPath_(mediaPath), title_(title), route_(route) {
        socket_->setReadBufferSize(kHeaderLimit);
        timer_.setInterval(kSocketIdleMs);
        timer_.setSingleShot(true);
        connect(&timer_, &QTimer::timeout, socket_, &QTcpSocket::abort);
        connect(socket_, &QTcpSocket::readyRead, this, [this] { readRequest(); });
        connect(socket_, &QTcpSocket::bytesWritten, this, [this] { timer_.start(); pump(); });
        // Revocation must release Windows file handles before the owner removes
        // temporary media; deleteLater alone keeps them alive until the next turn.
        connect(socket_, &QTcpSocket::disconnected, this, [this] { media_.close(); });
        connect(socket_, &QTcpSocket::disconnected, socket_, &QObject::deleteLater);
        timer_.start();
        readRequest();
    }

private:
    void reply(const QByteArray& status, const QByteArray& headers = {}, qint64 bytes = 0) {
        answered_ = true;
        socket_->write("HTTP/1.1 " + status + "\r\nConnection: close\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Access-Control-Allow-Methods: GET, HEAD, OPTIONS\r\n"
                      "Access-Control-Allow-Headers: Range\r\n"
                      "Access-Control-Allow-Private-Network: true\r\n"
                      "Access-Control-Expose-Headers: Content-Range, Accept-Ranges\r\n"
                      "Referrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\n"
                      "Cache-Control: no-store\r\nContent-Length: " +
                      QByteArray::number(bytes) + "\r\n" + headers + "\r\n");
    }

    void fail(const QByteArray& status, const QByteArray& headers = {}) {
        reply(status, headers);
        socket_->disconnectFromHost();
    }

    void readRequest() {
        if (answered_) { socket_->readAll(); return; }
        request_ += socket_->readAll();
        const auto finish = request_.indexOf("\r\n\r\n");
        if (request_.size() >= kHeaderLimit) { fail("431 Request Header Fields Too Large"); return; }
        if (finish < 0) return;
        const auto lines = request_.first(finish).split('\n');
        const auto first = lines.first().trimmed().split(' ');
        if (first.size() != 3 || (first[2] != "HTTP/1.1" && first[2] != "HTTP/1.0")) {
            fail("400 Bad Request"); return;
        }
        const auto method = first[0];
        if (method != "GET" && method != "HEAD" && method != "OPTIONS") {
            fail("405 Method Not Allowed", "Allow: GET, HEAD, OPTIONS\r\n"); return;
        }
        const QByteArray path = first[1].split('?').first();
        if (!path.startsWith(route_)) { fail("404 Not Found"); return; }
        const QByteArray name = path.mid(route_.size());
        const bool hls = hlsPath(mediaPath_);
        const QByteArray mediaName = hls ? "media.m3u8" : "media.mp4";
        const bool segment = hls && segmentName(name);
        if (!name.isEmpty() && name != mediaName && !segment) { fail("404 Not Found"); return; }
        if (method == "OPTIONS") { fail("204 No Content"); return; }

        if (name.isEmpty()) {
            QFile page(QStringLiteral(":/mikai/cast/receiver.html"));
            if (!page.open(QIODevice::ReadOnly)) { fail("500 Internal Server Error"); return; }
            QByteArray data = page.readAll();
            if (hls) data.replace("media.mp4", "media.m3u8");
            data.replace("__MIKAI_SHARED_TITLE__", title_.toHtmlEscaped().toUtf8());
            reply("200 OK", "Content-Type: text/html; charset=utf-8\r\n"
                            "Content-Security-Policy: default-src 'none'; media-src 'self' http: https:; form-action 'none'; "
                            "style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
                            "frame-ancestors 'none'; base-uri 'none'\r\n", data.size());
            if (method == "GET") socket_->write(data);
            socket_->disconnectFromHost();
            return;
        }

        if (segment) {
            // The encoder may already have closed later segments that have not
            // passed the processing approval gate. Only the committed public
            // playlist grants access; guessing the next filename cannot bypass it.
            QFile committed(mediaPath_);
            if (!committed.open(QIODevice::ReadOnly)) { fail("404 Not Found"); return; }
            const QByteArray published = committed.read(1024 * 1024 + 1);
            if (published.size() > 1024 * 1024 || !published.startsWith("#EXTM3U\n") ||
                !published.split('\n').contains(name)) {
                fail("404 Not Found"); return;
            }
        }

        media_.setFileName(segment ? QFileInfo(mediaPath_).absoluteDir().filePath(QString::fromLatin1(name))
                                   : mediaPath_);
        if (!media_.open(QIODevice::ReadOnly) || media_.size() <= 0) {
            fail("404 Not Found"); return;
        }
        QByteArray playlist;
        if (hls && !segment) {
            // FFmpeg publishes an EVENT playlist atomically. Start this episode
            // at the beginning even if the client opens it after the live edge moved.
            playlist = media_.read(1024 * 1024 + 1);
            if (playlist.size() > 1024 * 1024 || !playlist.startsWith("#EXTM3U\n")) {
                fail("500 Internal Server Error");
                return;
            }
            playlist.insert(qsizetype(8), "#EXT-X-START:TIME-OFFSET=0,PRECISE=YES\n");
        }
        const auto size = playlist.isEmpty() ? media_.size() : playlist.size();
        QByteArray range;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const QByteArray& line = lines[i];
            if (line.left(6).toLower() != "range:") continue;
            if (!range.isNull()) { fail("400 Bad Request"); return; }
            range = line.mid(6).trimmed();
            if (range.isEmpty()) { fail("400 Bad Request"); return; }
        }
        const QByteArray type = segment ? "video/mp2t" : hls ? "application/vnd.apple.mpegurl" : "video/mp4";
        QByteArray headers = "Content-Type: " + type + "\r\nAccept-Ranges: bytes\r\n";
        const auto span = range.isNull() ? std::optional<ByteSpan>(ByteSpan{0, size - 1})
                                        : parseRange(range, size);
        if (!span) {
            fail("416 Range Not Satisfiable",
                 headers + "Content-Range: bytes */" + QByteArray::number(size) + "\r\n");
            return;
        }
        if (playlist.isEmpty() && !media_.seek(span->first)) {
            fail("500 Internal Server Error"); return;
        }
        if (!range.isNull()) {
            headers += "Content-Range: bytes " + QByteArray::number(span->first) + '-' +
                       QByteArray::number(span->last) + '/' + QByteArray::number(size) + "\r\n";
        }
        const auto length = span->last - span->first + 1;
        reply(range.isNull() ? "200 OK" : "206 Partial Content", headers, length);
        if (!playlist.isEmpty()) {
            if (method == "GET") socket_->write(playlist.mid(span->first, length));
            socket_->disconnectFromHost();
            return;
        }
        remaining_ = method == "GET" ? length : 0;
        pump();
    }

    void pump() {
        if (!answered_) return;
        if (remaining_ > 0 && socket_->bytesToWrite() < kChunk) {
            const auto bytes = media_.read(std::min(remaining_, kChunk));
            if (bytes.isEmpty() || socket_->write(bytes) != bytes.size()) {
                socket_->abort(); return;
            }
            remaining_ -= bytes.size();
        }
        if (remaining_ == 0) socket_->disconnectFromHost();
    }

    QTcpSocket* socket_;
    QString mediaPath_;
    QString title_;
    QFile media_;
    QByteArray route_;
    QByteArray request_;
    QTimer timer_;
    qint64 remaining_ = 0;
    bool answered_ = false;
};

} // namespace

bool eligibleLanAddress(const QHostAddress& address) {
    if (address.protocol() != QAbstractSocket::IPv4Protocol || address.isLoopback()) return false;
    const auto ip = address.toIPv4Address();
    return (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 ||
           (ip >> 16) == 0xA9FE || (ip >> 22) == 0x191;
}

bool streamHasInitialBuffer(const QString& playlist) {
    QFile file(playlist);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto lines = file.read(64 * 1024).split('\n');
    if (lines.isEmpty() || lines.first().trimmed() != "#EXTM3U") return false;
    const auto directory = QFileInfo(playlist).absoluteDir();
    int segments = 0;
    for (const auto& line : lines) {
        const auto name = line.trimmed();
        if (segmentName(name) && QFileInfo(directory.filePath(QString::fromLatin1(name))).size() > 0)
            ++segments;
        if (segments >= 3) return true;
    }
    return segments > 0 && lines.contains("#EXT-X-ENDLIST");
}

LanMediaSession::LanMediaSession(QObject* parent) : QObject(parent) {
    static const bool resources = [] { initCastResources(); return true; }();
    Q_UNUSED(resources);
    server_.setMaxPendingConnections(kClientLimit);
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        while (server_.hasPendingConnections()) {
            auto* socket = server_.nextPendingConnection();
            if (server_.findChildren<QTcpSocket*>(Qt::FindDirectChildrenOnly).size() > kClientLimit) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            new Connection(socket, mediaPath_, title_, route_);
        }
    });
}

bool LanMediaSession::start(const QHostAddress& address, const QString& mediaPath, QString* error, const QString& title) {
    stop();
    QFile media(mediaPath);
    if (!media.open(QIODevice::ReadOnly) || media.size() <= 0) {
        if (error) *error = media.errorString();
        return false;
    }
    if (!server_.listen(address)) {
        if (error) *error = server_.errorString();
        return false;
    }
    mediaPath_ = mediaPath;
    title_ = title;
    route_ = "/watch/" + QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1() + '/';
    return true;
}

void LanMediaSession::stop() {
    server_.close();
    for (auto* socket : server_.findChildren<QTcpSocket*>(Qt::FindDirectChildrenOnly))
        socket->abort();
    mediaPath_.clear();
    title_.clear();
    route_.clear();
}

QUrl LanMediaSession::pageUrl(double startSeconds) const {
    if (!server_.isListening()) return {};
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(server_.serverAddress().toString());
    url.setPort(server_.serverPort());
    url.setPath(QString::fromLatin1(route_));
    if (std::isfinite(startSeconds) && startSeconds > 0) {
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("t"), QString::number(startSeconds, 'f', 2));
        url.setQuery(query);
    }
    return url;
}

QUrl LanMediaSession::mediaUrl() const {
    QUrl url = pageUrl(0);
    if (!url.isEmpty())
        url.setPath(url.path() + (isStreaming() ? QStringLiteral("media.m3u8") : QStringLiteral("media.mp4")));
    return url;
}

bool LanMediaSession::isStreaming() const { return hlsPath(mediaPath_); }

} // namespace mplayer::cast
