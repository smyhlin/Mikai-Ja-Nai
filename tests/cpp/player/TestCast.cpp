#include "cast/CastPreparation.hpp"
#include "cast/LanMediaSession.hpp"

#include <QDir>
#include <QFile>
#include <QTcpSocket>
#include <QThread>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestCast : public QObject {
    Q_OBJECT

private slots:
    void onlyTheSelectedFileIsShared();
    void browserReceivesAnAirPlayPlayer();
    void stoppedSessionsCannotBeReopened();
    void originalModeAcceptsLocalMp4Only();
    void compatibleModeProducesH264AndAac();
    void compatibleHlsUsesPlaybackHeaders();
};

namespace {

struct Result {
    int status;
    QByteArray body;
    QByteArray length;
    QByteArray range;
};

Result request(QNetworkAccessManager& manager, const QUrl& url,
               QByteArray range = {}, bool head = false) {
    QNetworkRequest req(url);
    if (!range.isEmpty()) req.setRawHeader("Range", range);
    std::unique_ptr<QNetworkReply> reply(head ? manager.head(req) : manager.get(req));
    QSignalSpy finished(reply.get(), &QNetworkReply::finished);
    if (!reply->isFinished() && !finished.wait(5000)) return {};
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll(),
            reply->rawHeader("Content-Length"), reply->rawHeader("Content-Range")};
}

QString mediaFixture(const QString& directory, const QByteArray& bytes) {
    QFile file(directory + QStringLiteral("/clip.mp4"));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return {};
    return file.fileName();
}

} // namespace

void TestCast::onlyTheSelectedFileIsShared() {
    QTemporaryDir directory;
    QByteArray bytes(260001, 'x');
    bytes.replace(85000, 6, "mikai!");
    const QString path = mediaFixture(directory.path(), bytes);
    QVERIFY(!path.isEmpty());
    mplayer::cast::LanMediaSession origin;
    QString error;
    QVERIFY2(origin.start(QHostAddress::LocalHost, path, &error), qPrintable(error));
    QNetworkAccessManager manager;
    const auto video = origin.mediaUrl();
    QCOMPARE(request(manager, video).body, bytes);
    const auto partial = request(manager, video, "bytes=85000-85005");
    QCOMPARE(partial.status, 206);
    QCOMPARE(partial.body, "mikai!");
    QCOMPARE(partial.range, "bytes 85000-85005/260001");
    QCOMPARE(request(manager, video, "bytes=-3").body, "xxx");
    QCOMPARE(request(manager, video, "bytes=260000-").body, "x");
    const auto head = request(manager, video, {}, true);
    QCOMPARE(head.status, 200);
    QCOMPARE(head.length, "260001");
    QVERIFY(head.body.isEmpty());
    QCOMPARE(request(manager, video, "bytes=260001-").status, 416);
    QCOMPARE(request(manager, video, "bytes=0-1,4-5").status, 416);
    auto unrelated = video;
    unrelated.setPath(video.path() + QStringLiteral("/unrelated.mp4"));
    QCOMPARE(request(manager, unrelated).status, 404);
}

void TestCast::browserReceivesAnAirPlayPlayer() {
    QTemporaryDir directory;
    const QString path = mediaFixture(directory.path(), "video");
    mplayer::cast::LanMediaSession origin;
    QVERIFY(origin.start(QHostAddress::LocalHost, path, nullptr));
    QNetworkAccessManager manager;
    const auto url = origin.pageUrl(12.75);
    QVERIFY(url.query().contains(QStringLiteral("t=12.75")));
    const auto page = request(manager, url);
    QCOMPARE(page.status, 200);
    QVERIFY(page.body.contains("webkitShowPlaybackTargetPicker"));
    QVERIFY(page.body.contains("src=\"media.mp4\""));
    QVERIFY(!page.body.contains(path.toUtf8()));
}

void TestCast::stoppedSessionsCannotBeReopened() {
    QTemporaryDir directory;
    const QString path = mediaFixture(directory.path(), "video");
    mplayer::cast::LanMediaSession origin;
    QVERIFY(origin.start(QHostAddress::LocalHost, path, nullptr));
    const auto first = origin.mediaUrl();
    origin.stop();
    QVERIFY(origin.mediaUrl().isEmpty());
    QVERIFY(origin.start(QHostAddress::LocalHost, path, nullptr));
    auto revoked = origin.mediaUrl();
    revoked.setPath(first.path());
    QNetworkAccessManager manager;
    QCOMPARE(request(manager, revoked).status, 404);
}

void TestCast::originalModeAcceptsLocalMp4Only() {
    QTemporaryDir directory;
    const QString path = mediaFixture(directory.path(), "video");
    const auto url = QUrl::fromLocalFile(path).toString();
    QCOMPARE(mplayer::cast::localMp4(url), path);
    QVERIFY(mplayer::cast::localMp4(QStringLiteral("https://example.test/fake.mp4")).isEmpty());
    const std::atomic_bool cancelled = false;
    const auto media = mplayer::cast::prepareMedia({url}, mplayer::cast::VideoMode::OriginalMp4,
        directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QCOMPARE(media.path, path);
    QVERIFY(media.error.isEmpty());
}

void TestCast::compatibleModeProducesH264AndAac() {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("External FFmpeg tools are unavailable.");

    QTemporaryDir directory;
    const QString input = directory.filePath(QStringLiteral("source.mkv"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc2=size=322x242:rate=48"), QStringLiteral("-f"), QStringLiteral("lavfi"),
        QStringLiteral("-i"), QStringLiteral("sine=frequency=440:sample_rate=48000"),
        QStringLiteral("-t"), QStringLiteral("1"), QStringLiteral("-c:v"), QStringLiteral("ffv1"),
        QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), input});
    QVERIFY(generate.waitForFinished(10000));
    QCOMPARE(generate.exitCode(), 0);

    const std::atomic_bool cancelled = false;
    const auto media = mplayer::cast::prepareMedia({QUrl::fromLocalFile(input).toString()},
        mplayer::cast::VideoMode::Compatible, directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
    QProcess probe;
    probe.start(ffprobe, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
        QStringLiteral("stream=codec_name,r_frame_rate,pix_fmt"), QStringLiteral("-of"),
        QStringLiteral("default"), media.path});
    QVERIFY(probe.waitForFinished(5000));
    QCOMPARE(probe.exitCode(), 0);
    const auto observed = probe.readAllStandardOutput();
    QVERIFY(observed.contains("codec_name=h264"));
    QVERIFY(observed.contains("codec_name=aac"));
    QVERIFY(observed.contains("r_frame_rate=30/1"));
    QVERIFY(observed.contains("pix_fmt=yuv420p"));
}

void TestCast::compatibleHlsUsesPlaybackHeaders() {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");

    QTemporaryDir directory;
    const auto manifest = directory.filePath(QStringLiteral("master.m3u8"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc2=size=320x240:rate=24"), QStringLiteral("-t"), QStringLiteral("1"),
        QStringLiteral("-c:v"), QStringLiteral("mpeg2video"), QStringLiteral("-f"),
        QStringLiteral("hls"), manifest});
    QVERIFY(generate.waitForFinished(10000));
    QCOMPARE(generate.exitCode(), 0);

    QTcpServer origin;
    QVERIFY(origin.listen(QHostAddress::LocalHost));
    int rejected = 0;
    int playlists = 0;
    int segments = 0;
    connect(&origin, &QTcpServer::newConnection, &origin, [&] {
        auto* socket = origin.nextPendingConnection();
        auto header = std::make_shared<QByteArray>();
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, socket, [&, socket, header] {
            *header += socket->readAll();
            if (!header->contains("\r\n\r\n")) return;
            const auto path = header->split(' ').value(1);
            if (!header->toLower().contains("\r\naccept-language: uk-ua\r\n") ||
                !header->contains("User-Agent: Mozilla/5.0")) {
                ++rejected;
                socket->write("HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            } else if (path == "/master.m3u8" || path == "/master0.ts") {
                const bool isManifest = path.endsWith(".m3u8");
                isManifest ? ++playlists : ++segments;
                QFile file(directory.filePath(QString::fromLatin1(path.mid(1))));
                const auto opened = file.open(QIODevice::ReadOnly);
                const auto bytes = opened ? file.readAll() : QByteArray();
                const QByteArray type = isManifest ? "application/vnd.apple.mpegurl" : "video/mp2t";
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: " + type +
                              "\r\nContent-Length: " + QByteArray::number(bytes.size()) +
                              "\r\nConnection: close\r\n\r\n" + bytes);
            } else {
                socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            }
            socket->disconnectFromHost();
        });
    });
    const auto url = QStringLiteral("http://127.0.0.1:%1/master.m3u8").arg(origin.serverPort());
    const std::atomic_bool cancelled = false;
    mplayer::cast::PreparedMedia media;
    std::unique_ptr<QThread> worker(QThread::create([&] {
        media = mplayer::cast::prepareMedia({url, {}, 1.0}, mplayer::cast::VideoMode::Compatible,
            directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    }));
    QSignalSpy done(worker.get(), &QThread::finished);
    worker->start();
    QVERIFY(done.wait(10000));
    QVERIFY(worker->wait(5000));
    QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
    QCOMPARE(rejected, 0);
    QVERIFY(playlists > 0);
    QVERIFY(segments > 0);
}

QTEST_GUILESS_MAIN(TestCast)
#include "TestCast.moc"
