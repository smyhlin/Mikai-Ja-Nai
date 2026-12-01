#include "pages/CompanionSession.hpp"

#include <backend/MikaiClient.hpp>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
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
             bool post = false, const QByteArray& origin = {}, const QByteArray& host = {}) {
    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    if (post) request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (header) request.setRawHeader("X-Mikai-Companion", "1");
    if (!origin.isEmpty()) request.setRawHeader("Origin", origin);
    if (!host.isEmpty()) request.setRawHeader("Host", host);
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
    // Destroy sharing first, then drain its retired Runner while both the
    // borrowed client and the upstream fixture still exist. Heap callback state
    // remains valid even if an unexpected drain timeout fails this assertion.
    const auto drain = qScopeGuard([] {
        const auto done = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([done] { *done = true; });
        QElapsedTimer deadline;
        deadline.start();
        while (!*done && deadline.elapsed() < 7000) QTest::qWait(5);
        QVERIFY2(*done, "Companion workers must drain before the fixture client is destroyed");
    });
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
    QCOMPARE(get(browser, search, true, false, {}, "example.invalid").status, 400);
    for (const auto& invalidPage : {QStringLiteral("0"), QStringLiteral("101"), QStringLiteral("abc")})
        QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/search?page=") + invalidPage))).status, 400);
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

    const auto play = first.resolved(QUrl(QStringLiteral("api/play?ref=sample&release=release-1&episode=1&height=1080")));
    for (const auto& invalidId : {QString(), QStringLiteral("short"), QString(32, QLatin1Char('g'))}) {
        auto invalid = play;
        auto invalidQuery = QUrlQuery(invalid);
        invalidQuery.addQueryItem(QStringLiteral("requestId"), invalidId);
        invalid.setQuery(invalidQuery);
        QCOMPARE(get(browser, invalid, true, true).status, 400);
    }

    // A Stop arriving before Play must prevent the delayed POST from starting
    // work, and repeated Stop is successful even though no job was allocated.
    const QString cancelledId = QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    const auto earlyStop = first.resolved(QUrl(QStringLiteral("api/stop?id=") + cancelledId));
    QCOMPARE(get(browser, earlyStop, true, true).status, 200);
    QCOMPARE(get(browser, earlyStop, true, true).status, 200);
    auto delayed = play;
    auto delayedQuery = QUrlQuery(delayed);
    delayedQuery.addQueryItem(QStringLiteral("requestId"), cancelledId);
    delayed.setQuery(delayedQuery);
    const auto rejectedLatePlay = get(browser, delayed, true, true);
    QCOMPARE(rejectedLatePlay.status, 410);
    QCOMPARE(rejectedLatePlay.object().value(QStringLiteral("error")).toString(), QStringLiteral("sessionEnded"));
    QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=old-legacy-id"))), true, true).status, 404);

    if (!clip.isEmpty()) {
        qInfo("Companion playback/cancellation fixture is enabled with FFmpeg");
        const QString requestId = QStringLiteral("0123456789abcdef0123456789abcdef");
        auto idempotentPlay = play;
        auto requested = QUrlQuery(idempotentPlay);
        requested.addQueryItem(QStringLiteral("requestId"), requestId);
        idempotentPlay.setQuery(requested);
        const auto started = get(browser, idempotentPlay, true, true);
        QCOMPARE(started.status, 202);
        const auto id = started.object().value(QStringLiteral("id")).toString();
        QCOMPARE(id, requestId);
        const auto replayed = get(browser, idempotentPlay, true, true);
        QCOMPARE(replayed.status, 202);
        QCOMPARE(replayed.object().value(QStringLiteral("id")).toString(), id);
        auto conflicting = idempotentPlay;
        auto changed = requested;
        changed.removeAllQueryItems(QStringLiteral("height"));
        changed.addQueryItem(QStringLiteral("height"), QStringLiteral("720"));
        conflicting.setQuery(changed);
        const auto conflict = get(browser, conflicting, true, true);
        QCOMPARE(conflict.status, 409);
        QCOMPARE(conflict.object().value(QStringLiteral("error")).toString(), QStringLiteral("requestConflict"));
        auto contender = idempotentPlay;
        changed = requested;
        changed.removeAllQueryItems(QStringLiteral("requestId"));
        changed.addQueryItem(QStringLiteral("requestId"), QStringLiteral("fedcba9876543210fedcba9876543210"));
        contender.setQuery(changed);
        QCOMPARE(get(browser, contender, true, true).status, 409);
        const auto state = first.resolved(QUrl(QStringLiteral("api/state?id=") + id));
        QJsonObject progress;
        QTRY_VERIFY_WITH_TIMEOUT(
            ((progress = get(browser, state).object()).value(QStringLiteral("ready")).toBool() ||
             !progress.value(QStringLiteral("error")).toString().isEmpty()), 14000);
        QVERIFY2(progress.value(QStringLiteral("ready")).toBool(),
                 qPrintable(progress.value(QStringLiteral("error")).toString()));
        const QUrl playlist(progress.value(QStringLiteral("url")).toString());
        QVERIFY(get(browser, playlist, false).body.startsWith("#EXTM3U"));
        QVERIFY(progress.contains(QStringLiteral("progress")));
        const auto percentage = progress.value(QStringLiteral("progress"));
        QVERIFY(percentage.isNull() || (percentage.toInt(-1) >= 0 && percentage.toInt(101) <= 100));
        // Replaying a prepared request keeps the exact live media URL instead
        // of restarting preparation under the same apparent receipt.
        QCOMPARE(get(browser, idempotentPlay, true, true).status, 202);
        QCOMPARE(get(browser, state).object().value(QStringLiteral("url")).toString(), playlist.toString());
        const auto contenderStop = first.resolved(QUrl(QStringLiteral("api/stop?id=fedcba9876543210fedcba9876543210")));
        QCOMPARE(get(browser, contenderStop, true, true).status, 200);
        QCOMPARE(get(browser, contender, true, true).status, 410);
        QCOMPARE(get(browser, state).object().value(QStringLiteral("url")).toString(), playlist.toString());
        QCOMPARE(get(browser, play, true, true).status, 409);
        QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true).status, 200);
        QCOMPARE(get(browser, state).status, 404);
        QVERIFY(get(browser, playlist, false).status != 200);

        // Encoding completion does not relinquish a browser's playing session.
        // Another browser must not replace it after the file finishes growing.
        QCOMPARE(get(browser, idempotentPlay, true, true).status, 410);
        QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true).status, 200);
        // An explicit retry uses a fresh request ID; canceled requests cannot
        // resurrect a stopped stream if an old POST arrives after its Stop.
        auto secondPlay = play;
        auto secondQuery = QUrlQuery(secondPlay);
        const QString secondRequest = QStringLiteral("11111111111111111111111111111111");
        secondQuery.addQueryItem(QStringLiteral("requestId"), secondRequest);
        secondPlay.setQuery(secondQuery);
        const auto second = get(browser, secondPlay, true, true);
        QCOMPARE(second.status, 202);
        const auto secondId = second.object().value(QStringLiteral("id")).toString();
        QCOMPARE(secondId, secondRequest);
        const auto secondState = first.resolved(QUrl(QStringLiteral("api/state?id=") + secondId));
        QTRY_VERIFY_WITH_TIMEOUT(
            ((progress = get(browser, secondState).object()).value(QStringLiteral("finished")).toBool()), 14000);
        QVERIFY2(progress.value(QStringLiteral("ready")).toBool(),
                 qPrintable(progress.value(QStringLiteral("error")).toString()));
        QCOMPARE(progress.value(QStringLiteral("progress")).toInt(), 100);
        QCOMPARE(get(browser, play, true, true).status, 409);
        auto replacement = play;
        auto replacementQuery = QUrlQuery(replacement);
        replacementQuery.addQueryItem(QStringLiteral("previous"), secondId);
        replacement.setQuery(replacementQuery);
        QCOMPARE(get(browser, replacement, true, true).status, 202);
        QCOMPARE(get(browser, secondState).status, 404);
        // Leave replacement work active so Stop/restart and the drain guard
        // exercise cancellation before the first playable segment is published.
    } else {
        qInfo("Companion media fixture unavailable: FFmpeg with libx264 is required");
    }

    if (!QStandardPaths::findExecutable(QStringLiteral("qrencode")).isEmpty()) {
        auto* qr = sharing.findChild<QLabel*>(QStringLiteral("companionQr"));
        QVERIFY(qr);
        QTRY_VERIFY_WITH_TIMEOUT(!qr->pixmap().isNull(), 5000);
        qInfo("Companion QR helper path is enabled");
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
