#include "pages/CompanionSession.hpp"

#include <backend/MikaiClient.hpp>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

namespace {

struct Response {
    int status = 0;
    QByteArray body;

    QJsonObject object() const { return QJsonDocument::fromJson(body).object(); }
};

Response get(QNetworkAccessManager& manager, const QUrl& url, bool header = true,
             bool post = false, const QByteArray& origin = {}) {
    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    if (post) request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (header) request.setRawHeader("X-Mikai-Companion", "1");
    if (!origin.isEmpty()) request.setRawHeader("Origin", origin);
    std::unique_ptr<QNetworkReply> reply(post ? manager.post(request, QByteArray{}) : manager.get(request));
    QSignalSpy done(reply.get(), &QNetworkReply::finished);
    if (!reply->isFinished() && !done.wait(11000)) return {};
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll()};
}

} // namespace

class TestCompanion final : public QObject {
    Q_OBJECT
private slots:
    void cataloguePlaybackAndRevocation();
};

void TestCompanion::cataloguePlaybackAndRevocation() {
    QTcpServer upstream;
    QVERIFY(upstream.listen(QHostAddress::LocalHost));
    const auto base = QStringLiteral("http://127.0.0.1:%1").arg(upstream.serverPort());
    QByteArray clip;
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!ffmpeg.isEmpty()) {
        QTemporaryDir files;
        QVERIFY(files.isValid());
        const auto path = files.filePath(QStringLiteral("source.mp4"));
        QProcess makeClip;
        makeClip.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
            QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=size=160x96:rate=24"),
            QStringLiteral("-t"), QStringLiteral("7"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-g"), QStringLiteral("48"), QStringLiteral("-movflags"), QStringLiteral("+faststart"), path});
        QVERIFY(makeClip.waitForFinished(10000));
        QFile video(path);
        if (makeClip.exitCode() == 0 && video.open(QIODevice::ReadOnly)) clip = video.readAll();
    }

    QString receivedQuery;
    connect(&upstream, &QTcpServer::newConnection, this, [&] {
        while (upstream.hasPendingConnections()) {
            auto* socket = upstream.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->peek(8192).contains("\r\n\r\n")) return;
                const auto parts = socket->readAll().split('\n').first().split(' ');
                const QUrl target = QUrl::fromEncoded(parts.value(1));
                const auto path = target.path();
                QByteArray body;
                QByteArray type = "application/json";
                if (path == QLatin1String("/anime")) {
                    const QUrlQuery query(target);
                    receivedQuery = query.queryItemValue(QStringLiteral("search"), QUrl::FullyDecoded);
                    body = R"({"ok":true,"page":1,"pages":2,"result":[{"ids":{"mikai":"sample"},"titles":{"ua":"Випробування"},"year":2026}]})";
                } else if (path == QLatin1String("/anime/sample")) {
                    body = R"({"ok":true,"result":{"ids":{"mikai":"sample"},"titles":{"ua":"Випробування"},"description":"Sample synopsis","licensed":false}})";
                } else if (path == QLatin1String("/anime/sample/player")) {
                    body = R"({"ok":true,"result":{"licensed":false,"releases":[{"id":"release-1","isCollab":false,"teams":[{"name":"Fixture dub"}],"episodes":[{"number":1,"sources":[{"provider":"direct","embedUrl":")"
                        + base.toUtf8() + R"(/fixture.mp4"}]}]}]}})";
                } else if (path == QLatin1String("/fixture.mp4")) {
                    type = "video/mp4";
                    body = clip;
                }
                socket->write(QByteArray("HTTP/1.1 ") + (body.isEmpty() ? "404 Not Found" : "200 OK")
                    + "\r\nConnection: close\r\nContent-Type: " + type + "\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        }
    });

    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"), base);
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    QVERIFY(toggle);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the hosted companion fixture.");
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(link);
    toggle->click();
    const QUrl first(link->text());
    QVERIFY(first.isValid() && !first.isEmpty());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);
    const auto page = get(browser, first, false);
    QCOMPARE(page.status, 200);
    QVERIFY(page.body.contains("playsinline"));
    QVERIFY(page.body.contains("builtin1002"));
    QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("app.js"))), false).status, 200);

    const auto search = first.resolved(QUrl(QStringLiteral("api/search?q=%D0%B4%D0%B2%D0%B0%20%D1%81%D0%BB%D0%BE%D0%B2%D0%B0")));
    QCOMPARE(get(browser, search, false).status, 403);
    QCOMPARE(get(browser, search, true, false, "http://example.invalid").status, 403);
    const auto found = get(browser, search);
    QCOMPARE(found.status, 200);
    QCOMPARE(receivedQuery, QStringLiteral("два слова"));
    QVERIFY(found.body.contains("sample"));
    QCOMPARE(found.object().value(QStringLiteral("pages")).toInt(), 2);
    const auto title = get(browser, first.resolved(QUrl(QStringLiteral("api/title?ref=sample"))));
    QCOMPARE(title.status, 200);
    QVERIFY(title.body.contains("Fixture dub"));
    QVERIFY(!title.body.contains(base.toUtf8()));
    QVERIFY(!title.body.contains("fixture-private-key"));
    QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/play?ref=sample&release=release-1&episode=1&height=1080&model=invalid"))),
                true, true).status, 400);

    if (!clip.isEmpty()) {
        const auto started = get(browser, first.resolved(QUrl(QStringLiteral("api/play?ref=sample&release=release-1&episode=1&height=1080"))), true, true);
        QCOMPARE(started.status, 202);
        const auto id = started.object().value(QStringLiteral("id")).toString();
        QVERIFY(!id.isEmpty());
        const auto state = first.resolved(QUrl(QStringLiteral("api/state?id=") + id));
        QJsonObject progress;
        QTRY_VERIFY_WITH_TIMEOUT(
            ((progress = get(browser, state).object()).value(QStringLiteral("ready")).toBool() ||
             !progress.value(QStringLiteral("error")).toString().isEmpty()), 14000);
        QVERIFY2(progress.value(QStringLiteral("ready")).toBool(),
                 qPrintable(progress.value(QStringLiteral("error")).toString()));
        const QUrl playlist(progress.value(QStringLiteral("url")).toString());
        QVERIFY(get(browser, playlist, false).body.startsWith("#EXTM3U"));
        QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true).status, 200);
        QCOMPARE(get(browser, state).status, 404);
        QVERIFY(get(browser, playlist, false).status != 200);
    }

    toggle->click();
    QVERIFY(link->text().isEmpty());
    toggle->click();
    QUrl stale(link->text());
    stale.setPath(first.path());
    QCOMPARE(get(browser, stale, false).status, 404);
}

QTEST_MAIN(TestCompanion)
#include "TestCompanion.moc"
