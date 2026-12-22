#include "cast/CastPreparation.hpp"
#include "cast/ProgressiveEncoder.hpp"
#include <chrono>
#include <future>
#include <QCryptographicHash>
#include "native/bundle/NativePaths.hpp"
#include "cast/CastDialog.hpp"
#include "cast/LanMediaSession.hpp"

#ifdef MIKAI_CAST_VLC_WEBSOCKETS
#include "cast/VlcReceiver.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QWebSocketServer>
#endif

#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QTcpSocket>
#include <QTimer>
#include <QUuid>
#include <QThread>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QtTest>

class TestCast : public QObject {
    Q_OBJECT

private slots:
    void onlyTheSelectedFileIsShared();
    void unapprovedSegmentsCannotBeGuessed();
    void browserReceivesAnAirPlayPlayer();
    void stoppedSessionsCannotBeReopened();
    void stopReleasesActiveTransferFiles();
    void closingDialogCancelsProgressivePreparation();
    void castSetupRemainsOwned_data();
    void castSetupRemainsOwned();
    void originalModeAcceptsLocalMp4Only();
    void compatibleModeProducesH264AndAac();
    void compatibleDeliveryProfiles_data();
    void compatibleDeliveryProfiles();
    void compatibleSeekStartsAtRequestedContent();
    void compatibleHlsUsesPlaybackHeaders();
    void cachedArchivesAreVerifiedReusableAndCancellable();
    void progressiveUploadPreservesStageBoundaries();
    void decoderRetirementRequiresObservedCleanEof();
    void processedPublicationRequiresConfirmedH264();
    void unsupportedProcessingRefusesBeforeSourceAccess();
    void compatibleVideoCanStartBeforeFfmpegFinishes();
    void compatibleModeHonorsSelectedAudioTrackAndAudioOff();
    void compatibleModePreservesPortraitRotation();
#ifdef MIKAI_CAST_VLC_WEBSOCKETS
    void vlcConfirmsOurVideoBeforeStarting();
    void vlcLeavesUnrelatedPlaybackAlone();
#endif
};

namespace {

struct Result {
    int status;
    QByteArray body;
    QByteArray length;
    QByteArray range;
    QByteArray type;
};

Result request(QNetworkAccessManager& manager, const QUrl& url,
               QByteArray range = {}, bool head = false) {
    QNetworkRequest req(url);
    if (!range.isEmpty()) req.setRawHeader("Range", range);
    std::unique_ptr<QNetworkReply> reply(head ? manager.head(req) : manager.get(req));
    QSignalSpy finished(reply.get(), &QNetworkReply::finished);
    if (!reply->isFinished() && !finished.wait(5000)) return {};
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll(),
            reply->rawHeader("Content-Length"), reply->rawHeader("Content-Range"),
            reply->rawHeader("Content-Type")};
}

QString mediaFixture(const QString& directory, const QByteArray& bytes) {
    QFile file(directory + QStringLiteral("/clip.mp4"));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return {};
    return file.fileName();
}

// The test executable doubles as a deterministic Python stand-in. It holds a
// live-process lock during either setup stage so the dialog's teardown must
// actually reap its child before rollback, without using the network or pip.
int castSetupFixture() {
    const QDir fixture(qEnvironmentVariable("MIKAI_CAST_SETUP_FIXTURE"));
    const QString stage = qEnvironmentVariable("MIKAI_CAST_SETUP_STAGE");
    const QStringList arguments = QCoreApplication::arguments();
    QString root;
    const bool creating = arguments.size() == 5 && arguments.at(2) == QLatin1String("-c");
    if (creating) {
        root = arguments.last();
        const QString packages = stage == QLatin1String("external")
            ? fixture.filePath(QStringLiteral("external"))
            : QDir(root).filePath(QStringLiteral("lib/site-packages"));
        if (!QDir().mkpath(packages)) return 20;
        QFile location(QDir(root).filePath(QStringLiteral("mikai-purelib")));
        if (!location.open(QIODevice::WriteOnly) || location.write(packages.toUtf8()) < 0) return 21;
        location.close();
        if (stage == QLatin1String("install")) return 0;
    } else {
        const int target = arguments.indexOf(QStringLiteral("--target"));
        if (target < 0 || target + 1 >= arguments.size()) return 22;
        root = QFileInfo(QFileInfo(arguments.at(target + 1)).absolutePath()).absolutePath();
        if (stage == QLatin1String("external")) {
            QFile invoked(fixture.filePath(QStringLiteral("unexpected-install")));
            if (invoked.open(QIODevice::WriteOnly)) invoked.write("outside target");
            return 23;
        }
    }
    QLockFile lock(fixture.filePath(QStringLiteral("worker.lock")));
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return 24;
    QFile marker(fixture.filePath(QStringLiteral("started")));
    if (!marker.open(QIODevice::WriteOnly) || marker.write(root.toUtf8()) < 0) return 25;
    marker.close();
    if (stage == QLatin1String("external")) return 0;
    QTimer::singleShot(15000, QCoreApplication::instance(), [] { QCoreApplication::exit(26); });
    return QCoreApplication::exec();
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

void TestCast::unapprovedSegmentsCannotBeGuessed() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto write = [](const QString& path, const QByteArray& data) {
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    };
    const auto playlist = directory.filePath(QStringLiteral("receiver.m3u8"));
    const QByteArray first = "#EXTM3U\n#EXT-X-PLAYLIST-TYPE:EVENT\n#EXTINF:2,\nsegment-00000000.ts\n";
    QVERIFY(write(playlist, first));
    QVERIFY(write(directory.filePath(QStringLiteral("segment-00000000.ts")), "approved video"));
    QVERIFY(write(directory.filePath(QStringLiteral("segment-00000001.ts")), "private unapproved video"));
    QVERIFY(write(directory.filePath(QStringLiteral("encoder.m3u8")), first));
    QVERIFY(write(directory.filePath(QStringLiteral("approved.m3u8")), first));
    mplayer::cast::LanMediaSession origin;
    QString error;
    QVERIFY2(origin.start(QHostAddress::LocalHost, playlist, &error), qPrintable(error));
    QNetworkAccessManager manager;
    const auto media = origin.mediaUrl();
    const auto firstSegment = media.resolved(QUrl(QStringLiteral("segment-00000000.ts")));
    const auto pendingSegment = media.resolved(QUrl(QStringLiteral("segment-00000001.ts")));
    QCOMPARE(request(manager, firstSegment).body, "approved video");
    QCOMPARE(request(manager, pendingSegment).status, 404);
    QCOMPARE(request(manager, pendingSegment, "bytes=0-4").status, 404);
    QCOMPARE(request(manager, pendingSegment, {}, true).status, 404);
    QCOMPARE(request(manager, media.resolved(QUrl(QStringLiteral("encoder.m3u8")))).status, 404);
    QCOMPARE(request(manager, media.resolved(QUrl(QStringLiteral("approved.m3u8")))).status, 404);
    QVERIFY(write(playlist, first + "#EXTINF:2,\nsegment-00000001.ts\n"));
    QCOMPARE(request(manager, pendingSegment).body, "private unapproved video");
    QVERIFY(QFile::remove(playlist));
    QCOMPARE(request(manager, firstSegment).status, 404);
    QCOMPARE(request(manager, pendingSegment).status, 404);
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

void TestCast::stopReleasesActiveTransferFiles() {
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("large.mp4"));
    QFile media(path);
    QVERIFY(media.open(QIODevice::WriteOnly));
    QVERIFY(media.resize(32 * 1024 * 1024));
    media.close();
    mplayer::cast::LanMediaSession origin;
    QVERIFY(origin.start(QHostAddress::LocalHost, path, nullptr));

    QTcpSocket socket;
    socket.setReadBufferSize(1024);
    socket.connectToHost(QHostAddress::LocalHost, origin.mediaUrl().port());
    QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);
    const QByteArray query = "GET " + origin.mediaUrl().path().toLatin1() +
        " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
    QCOMPARE(socket.write(query), qint64(query.size()));
    QTRY_VERIFY(socket.bytesAvailable() > 0);
    QVERIFY(socket.peek(1024).startsWith("HTTP/1.1 200 OK"));

    // The client deliberately stops reading while the origin owns an open
    // transfer. Windows must permit immediate temporary-media removal on Stop.
    origin.stop();
    QVERIFY2(QFile::remove(path), "Revoked media is still held open by a client transfer.");
    socket.abort();
}

void TestCast::closingDialogCancelsProgressivePreparation() {
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");
    QTemporaryDir directory;
    const auto input = directory.filePath(QStringLiteral("source.mp4"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc2=size=320x240:rate=24"), QStringLiteral("-t"),
        QStringLiteral("20"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-g"), QStringLiteral("48"), QStringLiteral("-pix_fmt"),
        QStringLiteral("yuv420p"), input});
    QVERIFY(generate.waitForFinished(12000));
    QCOMPARE(generate.exitCode(), 0);

    // The compatible local-copy fast path can finish before the GUI polls its
    // link. This lifecycle contract needs an actively encoding worker.
    mplayer::cast::Source source{QUrl::fromLocalFile(input).toString(), {}, 20.0};
    source.videoEncoder = mplayer::cast::VideoEncoder::Cpu;
    auto dialog = std::make_unique<mplayer::cast::CastDialog>(source, nullptr);
    const auto cleanup = qScopeGuard([&] {
        dialog.reset();
        mplayer::cast::CastDialog::cancelPendingPreparations();
        QElapsedTimer clock;
        clock.start();
        while (mplayer::cast::CastDialog::hasPendingPreparations() && clock.elapsed() < 5000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    });
    auto* network = dialog->findChild<QComboBox*>(QStringLiteral("castNetwork"));
    QVERIFY(network);
    if (!network->count()) QSKIP("No eligible private IPv4 interface is available.");
    QPushButton* ipad = nullptr;
    for (auto* button : dialog->findChildren<QPushButton*>()) {
        if (button->accessibleName() == QLatin1String("iPad")) ipad = button;
    }
    QVERIFY(ipad);
    ipad->click();
    auto* mode = dialog->findChild<QComboBox*>(QStringLiteral("castVideoMode"));
    QVERIFY(mode);
    const int compatible = mode->findData(int(mplayer::cast::VideoMode::Compatible));
    QVERIFY(compatible >= 0);
    mode->setCurrentIndex(compatible);
    auto* start = dialog->findChild<QPushButton*>(QStringLiteral("castPrimary"));
    auto* link = dialog->findChild<QLineEdit*>(QStringLiteral("castPlaybackLink"));
    QVERIFY(start && link);
    QVERIFY(start->isEnabled());
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(!link->text().isEmpty(), 9000);
    QVERIFY(mplayer::cast::CastDialog::hasPendingPreparations());
    const auto previous = QUrl(link->text());
    dialog.reset();
    mplayer::cast::CastDialog::cancelPendingPreparations();
    QTRY_VERIFY_WITH_TIMEOUT(!mplayer::cast::CastDialog::hasPendingPreparations(), 5000);
    QNetworkAccessManager manager;
    QCOMPARE(request(manager, previous).status, 0);
}

void TestCast::castSetupRemainsOwned_data() {
    QTest::addColumn<QString>("stage");
    QTest::newRow("close-during-create") << QStringLiteral("create");
    QTest::newRow("close-during-wheel-install") << QStringLiteral("install");
    QTest::newRow("reject-external-package-target") << QStringLiteral("external");
}

void TestCast::castSetupRemainsOwned() {
    QFETCH(QString, stage);
    QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
#ifdef Q_OS_WIN
    const auto fakePython = fixture.filePath(QStringLiteral("python3.exe"));
#else
    const auto fakePython = fixture.filePath(QStringLiteral("python3"));
#endif
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), fakePython));
    QVERIFY(QFile::setPermissions(fakePython, QFileInfo(QCoreApplication::applicationFilePath()).permissions()));

    const QByteArray oldPath = qgetenv("PATH");
    const QString oldName = QCoreApplication::applicationName();
    const bool oldTestMode = QStandardPaths::isTestModeEnabled();
    QCoreApplication::setApplicationName(QStringLiteral("mikai-cast-setup-%1")
        .arg(QUuid::createUuid().toString(QUuid::Id128)));
    QStandardPaths::setTestModeEnabled(true);
    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    bool ownsData = false;
    const auto restore = qScopeGuard([&] {
        qputenv("PATH", oldPath);
        qunsetenv("MIKAI_CAST_SETUP_FIXTURE");
        qunsetenv("MIKAI_CAST_SETUP_STAGE");
        if (ownsData) QDir(data).removeRecursively();
        QCoreApplication::setApplicationName(oldName);
        QStandardPaths::setTestModeEnabled(oldTestMode);
    });
    QVERIFY(!QFileInfo::exists(data));
    ownsData = true;
    qputenv("PATH", fixture.path().toUtf8() + QDir::listSeparator().toLatin1() + oldPath);
    qputenv("MIKAI_CAST_SETUP_FIXTURE", fixture.path().toUtf8());
    qputenv("MIKAI_CAST_SETUP_STAGE", stage.toUtf8());
    QCOMPARE(QStandardPaths::findExecutable(QStringLiteral("python3")), fakePython);
    auto dialog = std::make_unique<mplayer::cast::CastDialog>(mplayer::cast::Source{}, nullptr);
    auto* install = dialog->findChild<QPushButton*>(QStringLiteral("castInstallSupport"));
    QVERIFY(install);
    QVERIFY(install->isEnabled());
    install->click();
    const QString markerPath = fixture.filePath(QStringLiteral("started"));
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(markerPath).size() > 0, 5000);
    QFile marker(markerPath);
    QVERIFY(marker.open(QIODevice::ReadOnly));
    const QString partial = QString::fromUtf8(marker.readAll());
    QVERIFY(!partial.isEmpty());
    marker.close();
    if (stage == QLatin1String("external")) {
        QTRY_VERIFY_WITH_TIMEOUT(install->isEnabled(), 5000);
        QVERIFY(!QFileInfo::exists(fixture.filePath(QStringLiteral("unexpected-install"))));
        QVERIFY(QFileInfo(fixture.filePath(QStringLiteral("external"))).isDir());
    } else {
        QLockFile live(fixture.filePath(QStringLiteral("worker.lock")));
        live.setStaleLockTime(0);
        QVERIFY2(!live.tryLock(), "Fixture must still be running when the dialog closes.");
        QVERIFY(QFileInfo::exists(partial));
    }
    dialog.reset();
    QLockFile reaped(fixture.filePath(QStringLiteral("worker.lock")));
    reaped.setStaleLockTime(0);
    QVERIFY2(reaped.tryLock(), "Closing the dialog left its bootstrap process running.");
    QVERIFY(!QFileInfo::exists(partial));
    QVERIFY(!QFileInfo::exists(QDir(data).filePath(QStringLiteral("cast/chromecast-14.1.1/ready"))));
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

void TestCast::compatibleDeliveryProfiles_data() {
    QTest::addColumn<QString>("delivery");
    QTest::addColumn<QSize>("inputSize");
    QTest::addColumn<QSize>("expectedSize");
    QTest::addColumn<int>("expectedFps");
    QTest::newRow("720p30-bounds") << QStringLiteral("720p30") << QSize(1600, 900) << QSize(1280, 720) << 30;
    QTest::newRow("1080p60-preserves-cadence") << QStringLiteral("1080p60") << QSize(320, 240) << QSize(320, 240) << 60;
    QTest::newRow("4k60-preserves-larger-input") << QStringLiteral("4k60") << QSize(2048, 1152) << QSize(2048, 1152) << 60;
}

void TestCast::compatibleDeliveryProfiles() {
    QFETCH(QString, delivery);
    QFETCH(QSize, inputSize);
    QFETCH(QSize, expectedSize);
    QFETCH(int, expectedFps);
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const auto ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("External FFmpeg tools are unavailable.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto input = directory.filePath(QStringLiteral("source.mkv"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("color=c=blue:size=%1x%2:rate=60").arg(inputSize.width()).arg(inputSize.height()),
        QStringLiteral("-t"), QStringLiteral("1"), QStringLiteral("-c:v"), QStringLiteral("ffv1"), input});
    QVERIFY(generate.waitForFinished(15000));
    QCOMPARE(generate.exitCode(), 0);
    mplayer::cast::Source source;
    source.url = QUrl::fromLocalFile(input).toString();
    source.videoEncoder = mplayer::cast::VideoEncoder::Cpu;
    source.streamEncoding.delivery = delivery;
    source.streamEncoding.preset = QStringLiteral("speed");
    source.streamEncoding.cpuThreads = 2;
    mplayer::cast::ProcessingProgress finalDetail;
    source.progressDetail = [&](const auto& detail) { finalDetail = detail; };
    const std::atomic_bool cancelled = false;
    const auto media = mplayer::cast::prepareMedia(source, mplayer::cast::VideoMode::Compatible,
        directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
    QProcess probe;
    probe.start(ffprobe, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
        QStringLiteral("stream=codec_type,codec_name,width,height,r_frame_rate"),
        QStringLiteral("-of"), QStringLiteral("json"), media.path});
    QVERIFY(probe.waitForFinished(5000));
    QCOMPARE(probe.exitCode(), 0);
    const auto streams = QJsonDocument::fromJson(probe.readAllStandardOutput()).object()
        .value(QStringLiteral("streams")).toArray();
    QVERIFY(!streams.isEmpty());
    const auto video = streams.first().toObject();
    QCOMPARE(video.value(QStringLiteral("codec_name")).toString(), QStringLiteral("h264"));
    QCOMPARE(video.value(QStringLiteral("width")).toInt(), expectedSize.width());
    QCOMPARE(video.value(QStringLiteral("height")).toInt(), expectedSize.height());
    QCOMPARE(video.value(QStringLiteral("r_frame_rate")).toString(), QString::number(expectedFps) + QStringLiteral("/1"));
    QVERIFY(finalDetail.endListCommitted);
    const auto effective = finalDetail.effectiveProcessing;
    QCOMPARE(effective.value(QStringLiteral("streamEncoding")).toObject().value(QStringLiteral("delivery")).toString(), delivery);
    QCOMPARE(effective.value(QStringLiteral("videoEncoder")).toString(), QStringLiteral("libx264"));
    const auto actual = effective.value(QStringLiteral("output")).toObject();
    QCOMPARE(actual.value(QStringLiteral("width")).toInt(), expectedSize.width());
    QCOMPARE(actual.value(QStringLiteral("height")).toInt(), expectedSize.height());
    QCOMPARE(actual.value(QStringLiteral("measuredFps")).toDouble(), double(expectedFps));
    QVERIFY(!effective.value(QStringLiteral("nativeProcessingConfirmed")).toBool());
}

void TestCast::compatibleSeekStartsAtRequestedContent() {
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto input = directory.filePath(QStringLiteral("source.mp4"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("color=c=red:size=160x96:rate=24:duration=2"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("color=c=blue:size=160x96:rate=24:duration=2"),
        QStringLiteral("-filter_complex"), QStringLiteral("[0:v][1:v]concat=n=2:v=1:a=0[v]"),
        QStringLiteral("-map"), QStringLiteral("[v]"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-g"), QStringLiteral("96"), QStringLiteral("-sc_threshold"), QStringLiteral("0"),
        QStringLiteral("-movflags"), QStringLiteral("+faststart"), input});
    QVERIFY(generate.waitForFinished(10000));
    QCOMPARE(generate.exitCode(), 0);
    mplayer::cast::Source source;
    source.url = QUrl::fromLocalFile(input).toString();
    source.position = 2.25; // Deliberately inside the first GOP, after the colour change.
    mplayer::cast::ProcessingProgress finalDetail;
    source.progressDetail = [&](const auto& detail) { finalDetail = detail; };
    const std::atomic_bool cancelled = false;
    const auto media = mplayer::cast::prepareMedia(source, mplayer::cast::VideoMode::Compatible,
        directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
    QCOMPARE(finalDetail.effectiveProcessing.value(QStringLiteral("videoEncoder")).toString(), QStringLiteral("libx264"));
    QVERIFY(qAbs(finalDetail.sourceDurationSeconds - 1.75) < .05);
    QVERIFY(qAbs(finalDetail.producedUntilSeconds - 1.75) < .15);
    QProcess decode;
    decode.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), media.path,
        QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"), QStringLiteral("scale=1:1"),
        QStringLiteral("-pix_fmt"), QStringLiteral("rgb24"), QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("pipe:1")});
    QVERIFY(decode.waitForFinished(5000));
    QCOMPARE(decode.exitCode(), 0);
    const auto pixel = decode.readAllStandardOutput();
    QCOMPARE(pixel.size(), 3);
    QVERIFY(static_cast<unsigned char>(pixel[0]) < 40);
    QVERIFY(static_cast<unsigned char>(pixel[2]) > 180);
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

void TestCast::progressiveUploadPreservesStageBoundaries() {
    using mplayer::cast::detail::progressiveEncoderFilters;
    const QString shaderFilter = QStringLiteral("@shader:libplacebo=w=iw*2:h=ih*2:format=nv12");
    const QString firstFilter = QStringLiteral("@first:animejanai=slot=1");
    const QString secondFilter = QStringLiteral("@second:animejanai=slot=2");
    const QJsonObject shader{{QStringLiteral("filter"), shaderFilter},
                             {QStringLiteral("aji"), false}};
    const QJsonObject first{{QStringLiteral("filter"), firstFilter},
                            {QStringLiteral("aji"), true}};
    const QJsonObject second{{QStringLiteral("filter"), secondFilter},
                             {QStringLiteral("aji"), true}};

    // A shader-only chain or a final shader never needs a new inference device.
    for (const auto& stages : {QJsonArray{shader}, QJsonArray{first, shader},
                               QJsonArray{first, second}}) {
        const auto filters = progressiveEncoderFilters(stages);
        QVERIFY(!filters.contains(QStringLiteral("hwupload_cuda")));
        QVERIFY(filters.endsWith(QStringLiteral("format=fmt=yuv420p")));
    }

    // The exact leading-shader failure: preserve the shader output and upload
    // it before AJI, rather than changing either stage or adding a final upload.
    const auto leading = progressiveEncoderFilters({shader, first});
    QVERIFY(leading.startsWith(shaderFilter + QLatin1Char(',')));
    const auto upload = leading.indexOf(QStringLiteral("hwupload_cuda=device=0"));
    QVERIFY(upload > leading.indexOf(shaderFilter));
    QVERIFY(upload < leading.indexOf(firstFilter));
    QCOMPARE(leading.count(QStringLiteral("hwupload_cuda")), 1);
    QVERIFY(leading.contains(firstFilter + QStringLiteral(":stream-mode=required")));

    const QJsonArray interleaved{first, shader, second, shader};
    const auto complete = progressiveEncoderFilters(interleaved);
    QVERIFY(complete.startsWith(firstFilter + QStringLiteral(":stream-mode=required,")));
    QVERIFY(complete.endsWith(shaderFilter + QStringLiteral(",format=fmt=yuv420p")));
    QCOMPARE(complete.count(QStringLiteral("hwupload_cuda")), 1);
    QVERIFY(complete.indexOf(firstFilter) < complete.indexOf(shaderFilter));
    QVERIFY(complete.indexOf(shaderFilter) < complete.indexOf(QStringLiteral("hwupload_cuda")));
    QVERIFY(complete.indexOf(QStringLiteral("hwupload_cuda")) < complete.indexOf(secondFilter));
    QVERIFY(complete.indexOf(secondFilter) < complete.lastIndexOf(shaderFilter));

    // Preparing the later stage must use the same boundary, preserve the prior
    // required AI stage, and never run the following finishing shader.
    const auto preparing = progressiveEncoderFilters(interleaved, 2);
    QCOMPARE(preparing.count(QStringLiteral("hwupload_cuda")), 1);
    QCOMPARE(preparing.count(shaderFilter), 1);
    QVERIFY(preparing.contains(firstFilter + QStringLiteral(":stream-mode=required")));
    QVERIFY(preparing.endsWith(secondFilter + QStringLiteral(":stream-mode=prepare")));
    QVERIFY(!preparing.contains(QStringLiteral("format=fmt=yuv420p")));
}

void TestCast::decoderRetirementRequiresObservedCleanEof() {
    using mplayer::cast::detail::DecoderReadiness;
    using mplayer::cast::detail::ProgressiveDecoderObservation;
    using mplayer::native::Backend;

    // A requested backend or clean EOF cannot replace a real core observation.
    ProgressiveDecoderObservation unseen(Backend::TensorRT);
    QVERIFY(unseen.verifiedDecoder().isEmpty());
    QCOMPARE(unseen.readiness(false), DecoderReadiness::Pending);
    unseen.observe(std::nullopt);
    QCOMPARE(unseen.readiness(false), DecoderReadiness::Pending);
    QCOMPARE(unseen.readiness(true), DecoderReadiness::Failed);

    // Reproduce the six-second RIFE trace: actual nvdec output, then property
    // unavailable while output width remains valid, then a queued clean EOF.
    ProgressiveDecoderObservation observed(Backend::TensorRT);
    observed.observe(QStringLiteral("nvdec"));
    QCOMPARE(observed.readiness(false), DecoderReadiness::Ready);
    observed.observe(std::nullopt);
    QCOMPARE(observed.verifiedDecoder(), QStringLiteral("nvdec"));
    QCOMPARE(observed.readiness(false), DecoderReadiness::Pending);
    QCOMPARE(observed.readiness(true), DecoderReadiness::Ready);
    observed.observe(QStringLiteral("nvdec"));
    QCOMPARE(observed.readiness(false), DecoderReadiness::Ready);

    // Successful empty values, live software decoding, copied frames and
    // another backend must fail even after clean EOF or a later valid sample.
    for (const QString& invalid : {QString(), QStringLiteral("no"),
                                  QStringLiteral("nvdec-copy"), QStringLiteral("d3d11va")}) {
        ProgressiveDecoderObservation changed(Backend::TensorRT);
        changed.observe(QStringLiteral("nvdec"));
        changed.observe(invalid);
        QCOMPARE(changed.readiness(false), DecoderReadiness::Failed);
        changed.observe(std::nullopt);
        QCOMPARE(changed.readiness(true), DecoderReadiness::Failed);
        changed.observe(QStringLiteral("nvdec"));
        QCOMPARE(changed.readiness(true), DecoderReadiness::Failed);
    }

    // The same lifetime contract applies to the Windows hardware decoder.
    ProgressiveDecoderObservation directMl(Backend::DirectML);
    directMl.observe(QStringLiteral("d3d11va"));
    QCOMPARE(directMl.readiness(false), DecoderReadiness::Ready);
    directMl.observe(std::nullopt);
    QCOMPARE(directMl.readiness(false), DecoderReadiness::Pending);
    QCOMPARE(directMl.readiness(true), DecoderReadiness::Ready);
    directMl.observe(QStringLiteral("nvdec"));
    QCOMPARE(directMl.readiness(true), DecoderReadiness::Failed);
}

void TestCast::processedPublicationRequiresConfirmedH264() {
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto segment = directory.filePath(QStringLiteral("segment-00000000.ts"));
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("LD_PRELOAD"));
    environment.remove(QStringLiteral("LD_LIBRARY_PATH"));
    const auto generate = [&](bool video) {
        QProcess process;
        process.setProcessEnvironment(environment);
        QStringList arguments{QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
            video ? QStringLiteral("testsrc2=size=64x48:rate=24") : QStringLiteral("sine=frequency=440"),
            QStringLiteral("-t"), QStringLiteral("0.25")};
        arguments += video ? QStringList{QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-preset"), QStringLiteral("ultrafast"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p")}
            : QStringList{QStringLiteral("-c:a"), QStringLiteral("aac")};
        arguments << QStringLiteral("-f") << QStringLiteral("mpegts") << segment;
        process.start(ffmpeg, arguments);
        return process.waitForFinished(10000) && process.exitStatus() == QProcess::NormalExit &&
               process.exitCode() == 0;
    };
    const auto writeManifest = [&](const QByteArray& name) {
        QFile file(directory.filePath(QStringLiteral("encoder.m3u8")));
        if (!file.open(QIODevice::WriteOnly)) return false;
        const auto bytes = QByteArray("#EXTM3U\n#EXT-X-VERSION:6\n#EXT-X-PLAYLIST-TYPE:EVENT\n"
            "#EXT-X-TARGETDURATION:1\n#EXTINF:0.25,\n") + name + "\n#EXT-X-ENDLIST\n";
        return file.write(bytes) == bytes.size();
    };
    const auto published = directory.filePath(QString::fromLatin1(mplayer::cast::kStreamPlaylist));
    QString error;
    QVERIFY(generate(false));
    QVERIFY(writeManifest("segment-00000000.ts"));
    QVERIFY(!mplayer::cast::detail::segmentHasH264Video(segment));
    QVERIFY(!mplayer::cast::detail::publishEncoderPlaylist(directory.path(), false, &error));
    QVERIFY(error.isEmpty());
    QVERIFY(!QFileInfo::exists(published));
    QVERIFY(!mplayer::cast::detail::publishEncoderPlaylist(directory.path(), true, &error));
    QCOMPARE(error, QStringLiteral("output"));
    QVERIFY(!QFileInfo::exists(published));

    QVERIFY(generate(true));
    QVERIFY(mplayer::cast::detail::segmentHasH264Video(segment));
    const auto approved = directory.filePath(QStringLiteral("approved.m3u8"));
    QVERIFY(!mplayer::cast::detail::publishApprovedEncoderPlaylist(directory.path(),
        QByteArray(64, '0'), true, false, &error));
    QVERIFY(!QFileInfo::exists(published));
    QVERIFY(QFile::copy(directory.filePath(QStringLiteral("encoder.m3u8")), approved));
    QFile snapshot(approved);
    QVERIFY(snapshot.open(QIODevice::ReadOnly));
    const auto digest = QCryptographicHash::hash(snapshot.readAll(), QCryptographicHash::Sha256).toHex();
    snapshot.close();
    QVERIFY(!mplayer::cast::detail::publishApprovedEncoderPlaylist(directory.path(),
        QByteArray(64, '0'), true, false, &error));
    QVERIFY(!QFileInfo::exists(published));
    QVERIFY(!mplayer::cast::detail::publishApprovedEncoderPlaylist(directory.path(),
        digest, false, false, &error));
    QVERIFY(!QFileInfo::exists(published));
    QVERIFY(mplayer::cast::detail::publishApprovedEncoderPlaylist(directory.path(),
        digest, true, false, &error));
    QVERIFY2(mplayer::cast::detail::publishEncoderPlaylist(directory.path(), true, &error), qPrintable(error));
    QFile open(published);
    QVERIFY(open.open(QIODevice::ReadOnly));
    QVERIFY(!open.readAll().contains("#EXT-X-ENDLIST"));
    open.close();
    QVERIFY(!mplayer::cast::streamHasInitialBuffer(published));
    QVERIFY(mplayer::cast::detail::publishEncoderPlaylist(directory.path(), true, &error, true));
    QVERIFY(mplayer::cast::streamHasInitialBuffer(published));

    QVERIFY(writeManifest("../outside.ts"));
    QVERIFY(!mplayer::cast::detail::publishEncoderPlaylist(directory.path(), true, &error, true));
    QCOMPARE(error, QStringLiteral("output"));
    QVERIFY(open.open(QIODevice::ReadOnly));
    const auto previous = open.readAll();
    QVERIFY(previous.contains("segment-00000000.ts"));
    QVERIFY(!previous.contains("../outside.ts"));
    open.close();
#ifdef Q_OS_UNIX
    const auto external = directory.filePath(QStringLiteral("external.ts"));
    QVERIFY(QFile::rename(segment, external));
    QVERIFY(QFile::link(external, segment));
    QVERIFY(writeManifest("segment-00000000.ts"));
    QVERIFY(!mplayer::cast::detail::publishEncoderPlaylist(directory.path(), true, &error, true));
    QCOMPARE(error, QStringLiteral("output"));
#endif
}

void TestCast::unsupportedProcessingRefusesBeforeSourceAccess() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::atomic_bool cancelled = false;
    mplayer::cast::Source source;
    source.url = QStringLiteral("https://example.invalid/private?token=must-not-be-opened");
    source.processing.family = mplayer::cast::ProcessingFamily::PreparedNative;
    const auto native = mplayer::cast::prepareMedia(source, mplayer::cast::VideoMode::AnimeJanai,
        directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QCOMPARE(native.errorKey, QStringLiteral("processing.preparedNative"));
    QVERIFY(native.path.isEmpty());
    QVERIFY(!native.error.contains(source.url));
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files).size(), 0);

    source.processing.family = mplayer::cast::ProcessingFamily::Standard;
    source.hdr = true;
    const auto hdr = mplayer::cast::prepareMedia(source, mplayer::cast::VideoMode::AnimeJanai,
        directory.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QCOMPARE(hdr.errorKey, QStringLiteral("processing.hdr"));
    QVERIFY(hdr.path.isEmpty());
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files).size(), 0);
}

void TestCast::cachedArchivesAreVerifiedReusableAndCancellable() {
    QTemporaryDir input;
    QVERIFY(input.isValid());
    const QString source = input.filePath(QStringLiteral("fixture.zip"));
    QByteArray bytes(256 * 1024, 'v');
    bytes.append(input.path().toUtf8()); // A distinct owned cache key for this fixture.
    const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    const auto cacheDirectory = QDir(mplayer::native::nativeSubdirectory(QStringLiteral("tools")))
        .filePath(QStringLiteral("cast-archives/") + digest);
    QVERIFY(!QFileInfo::exists(cacheDirectory));
    const auto cleanup = qScopeGuard([&] { QDir(cacheDirectory).removeRecursively(); });
    const auto write = [](const QString& path, const QByteArray& data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size() && file.flush();
    };
    QVERIFY(write(source, bytes));
    std::atomic_bool cancelled{false};
    QString cached, error;
    QByteArray received;
    const auto consume = [&](const QString& path) {
        cached = path;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return false;
        received = file.readAll();
        return received == bytes;
    };
    const auto acquire = [&] {
        received.clear();
        return mplayer::cast::detail::withCachedArchive(QUrl::fromLocalFile(source),
            QStringLiteral("fixture.zip"), bytes.size(), digest, cancelled, consume, &error);
    };
    QVERIFY2(acquire(), qPrintable(error)); // Miss publishes the verified source.
    QCOMPARE(received, bytes);
    QVERIFY(QFileInfo(cached).isFile());
    const auto orphan = cached + QStringLiteral(".part-ABC123");
    const auto neighbour = QDir(cacheDirectory).filePath(QStringLiteral("other.zip.part-ABC123"));
    const auto namedByUser = cached + QStringLiteral(".part-user-note");
    QVERIFY(write(orphan, "abandoned transfer"));
    QVERIFY(write(neighbour, "different archive"));
    QVERIFY(write(namedByUser, "not a generated partial"));
#ifndef Q_OS_WIN
    const auto partialLink = cached + QStringLiteral(".part-SYM123");
    const auto external = input.filePath(QStringLiteral("external-partial"));
    QVERIFY(write(external, bytes));
    QVERIFY(QFile::link(external, partialLink));
#endif
    QVERIFY(QFile::remove(source));
    QVERIFY2(acquire(), qPrintable(error)); // An offline hit must not read the deleted source.
    QCOMPARE(received, bytes);
    QVERIFY(!QFileInfo::exists(orphan));
    QVERIFY(QFileInfo::exists(neighbour));
    QVERIFY(QFileInfo::exists(namedByUser));
    QVERIFY(QFile::remove(neighbour));
    QVERIFY(QFile::remove(namedByUser));
#ifndef Q_OS_WIN
    QVERIFY(QFileInfo(partialLink).isSymLink());
    QCOMPARE(QFileInfo(external).size(), qint64(bytes.size()));
    QVERIFY(QFile::remove(partialLink));
#endif

    QVERIFY(write(cached, QByteArray(bytes.size(), 'x'))); // Same size, wrong digest.
    QVERIFY(write(source, bytes));
    QVERIFY2(acquire(), qPrintable(error));
    QCOMPARE(received, bytes);
    QVERIFY(write(cached, QByteArray(bytes.size(), 'x')));
    QVERIFY(write(source, QByteArray(bytes.size(), 'y'))); // Neither copy can satisfy the pin.
    QVERIFY(!acquire());
    QVERIFY(received.isEmpty());
    QVERIFY(!QFileInfo::exists(cached));
    QVERIFY(QDir(cacheDirectory).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    QVERIFY(write(source, bytes));
    QVERIFY2(acquire(), qPrintable(error));

    received.clear();
    QVERIFY(!mplayer::cast::detail::withCachedArchive(QUrl::fromLocalFile(source),
        QStringLiteral("../outside.zip"), bytes.size(), digest, cancelled, consume, &error));
    QVERIFY(received.isEmpty());
#ifndef Q_OS_WIN
    QVERIFY(QFile::remove(cached));
    QVERIFY(QFile::link(source, cached));
    QVERIFY(!acquire()); // A digest-correct external link is still not an owned cache file.
    QVERIFY(received.isEmpty());
    QVERIFY(QFileInfo(cached).isSymLink());
    QFile outside(source);
    QVERIFY(outside.open(QIODevice::ReadOnly));
    QCOMPARE(outside.readAll(), bytes);
    outside.close();
    QVERIFY(QFile::remove(cached));
    QVERIFY2(acquire(), qPrintable(error));
    const QString redirectedLock = cacheDirectory + QStringLiteral(".lock");
    QVERIFY(QFile::link(source, redirectedLock));
    QVERIFY(!acquire());
    QVERIFY(QFileInfo(redirectedLock).isSymLink());
    QVERIFY(QFile::remove(redirectedLock));
#endif
    // A second caller must wait for the same digest's owner, and cancellation
    // must release that waiter promptly without deleting the correct cache.
    QLockFile owner(cacheDirectory + QStringLiteral(".lock"));
    owner.setStaleLockTime(0);
    QVERIFY(owner.tryLock(0));
    std::atomic_bool entered{false}, consumed{false};
    auto waiting = std::async(std::launch::async, [&] {
        entered.store(true);
        return mplayer::cast::detail::withCachedArchive(QUrl::fromLocalFile(source),
            QStringLiteral("fixture.zip"), bytes.size(), digest, cancelled,
            [&](const QString&) { consumed.store(true); return true; });
    });
    const auto join = qScopeGuard([&] {
        cancelled.store(true);
        if (waiting.valid()) waiting.wait();
    });
    QTRY_VERIFY_WITH_TIMEOUT(entered.load(), 1000);
    QTest::qWait(80);
    QVERIFY(waiting.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready);
    cancelled.store(true);
    QTRY_VERIFY_WITH_TIMEOUT(waiting.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready, 2000);
    QVERIFY(!waiting.get());
    QVERIFY(!consumed.load());
    owner.unlock();
    cancelled.store(false);
    QVERIFY2(acquire(), qPrintable(error));
    QCOMPARE(received, bytes);
}

void TestCast::compatibleVideoCanStartBeforeFfmpegFinishes() {
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const auto ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("External FFmpeg tools are unavailable.");

    QTemporaryDir directory;
    const QString input = directory.filePath(QStringLiteral("source.mp4"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc2=size=320x240:rate=24"), QStringLiteral("-f"),
        QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("sine=frequency=440:sample_rate=48000"), QStringLiteral("-t"),
        QStringLiteral("16"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-profile:v"), QStringLiteral("baseline"), QStringLiteral("-g"),
        QStringLiteral("48"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        QStringLiteral("-c:a"), QStringLiteral("aac"), input});
    QVERIFY(generate.waitForFinished(12000));
    QCOMPARE(generate.exitCode(), 0);

    std::atomic_bool cancelled = false;
    mplayer::cast::Source source{QUrl::fromLocalFile(input).toString(), {}, 16.0};
    // Require actual paced encoding: an already-compatible local stream copy
    // may legitimately complete before any browser connects. The explicit
    // Speed profile keeps this low-latency Baseline/zero-B-frame contract.
    source.videoEncoder = mplayer::cast::VideoEncoder::Cpu;
    source.streamEncoding.preset = QStringLiteral("speed");
    std::unique_ptr<QThread> worker(QThread::create([&] {
        mplayer::cast::prepareMedia(source,
            mplayer::cast::VideoMode::Compatible, directory.path(), cancelled,
            [](mplayer::cast::PreparationPhase, int) {});
    }));
    const auto stopWorker = qScopeGuard([&] { cancelled.store(true); });
    worker->start();
    const QString playlist = directory.filePath(QString::fromLatin1(mplayer::cast::kStreamPlaylist));
    QTRY_VERIFY_WITH_TIMEOUT(mplayer::cast::streamHasInitialBuffer(playlist), 9000);
    QVERIFY(worker->isRunning());

    mplayer::cast::LanMediaSession origin;
    QVERIFY(origin.start(QHostAddress::LocalHost, playlist, nullptr));
    QVERIFY(origin.isStreaming());
    QNetworkAccessManager manager;
    const auto manifest = request(manager, origin.mediaUrl());
    QCOMPARE(manifest.status, 200);
    QCOMPARE(manifest.type, "application/vnd.apple.mpegurl");
    QVERIFY(manifest.body.contains("#EXT-X-PLAYLIST-TYPE:EVENT"));
    QVERIFY(!manifest.body.contains("#EXT-X-ENDLIST"));
    QVERIFY(manifest.body.contains("#EXT-X-START:TIME-OFFSET=0,PRECISE=YES"));
    QVERIFY(request(manager, origin.pageUrl(0)).body.contains("src=\"media.m3u8\""));
    auto segment = origin.mediaUrl().resolved(QUrl(QStringLiteral("segment-00000000.ts")));
    QCOMPARE(request(manager, segment, "bytes=0-187").status, 206);
    QCOMPARE(request(manager, segment, "bytes=0-187").type, "video/mp2t");
    segment.setPath(segment.path() + QStringLiteral(".tmp"));
    QCOMPARE(request(manager, segment).status, 404);

    QProcess probe;
    probe.start(ffprobe, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
        QStringLiteral("stream=profile"), QStringLiteral("-of"), QStringLiteral("default"),
        directory.filePath(QStringLiteral("segment-00000000.ts"))});
    QVERIFY(probe.waitForFinished(5000));
    QCOMPARE(probe.exitCode(), 0);
    QVERIFY(probe.readAllStandardOutput().contains("profile=Constrained Baseline"));
    cancelled.store(true);
    QVERIFY(worker->wait(3000));
}

#ifdef MIKAI_CAST_VLC_WEBSOCKETS
void TestCast::vlcConfirmsOurVideoBeforeStarting() {
    QWebSocketServer server(QStringLiteral("VLC fixture"), QWebSocketServer::NonSecureMode);
    QVERIFY(server.listen(QHostAddress::LocalHost));
    mplayer::cast::VlcReceiver receiver;
    QSignalSpy started(&receiver, &mplayer::cast::VlcReceiver::playbackStarted);
    QSignalSpy ended(&receiver, &mplayer::cast::VlcReceiver::playbackEnded);
    const QUrl media(QStringLiteral("http://127.0.0.1:8765/watch/session/media.mp4"));
    QUrl endpoint(QStringLiteral("http://127.0.0.1"));
    endpoint.setPort(server.serverPort());
    receiver.play(endpoint, media, 12.75);
    QTRY_VERIFY(server.hasPendingConnections());
    std::unique_ptr<QWebSocket> socket(server.nextPendingConnection());
    QSignalSpy frames(socket.get(), &QWebSocket::textMessageReceived);
    auto send = [&](const QByteArray& message) { socket->sendTextMessage(QString::fromUtf8(message)); };
    auto openedUrl = [&] {
        for (const auto& frame : frames) {
            const auto object = QJsonDocument::fromJson(frame.first().toString().toUtf8()).object();
            if (object.value(QStringLiteral("type")) == QLatin1String("openURL"))
                return object.value(QStringLiteral("url")).toString();
        }
        return QString();
    };
    QTRY_COMPARE(openedUrl(), media.toString());
    send(R"({"type":"playing","media":{"id":"http://127.0.0.1:8765/watch/another/media.mp4","duration":90000}})");
    QTest::qWait(50);
    QCOMPARE(started.count(), 0);
    send("{\"type\":\"playing\",\"media\":{\"id\":\"" + media.toEncoded() + "\",\"duration\":90000}}");
    QTRY_COMPARE(started.count(), 1);
    auto seek = [&] {
        for (const auto& frame : frames) {
            const auto object = QJsonDocument::fromJson(frame.first().toString().toUtf8()).object();
            if (object.value(QStringLiteral("type")) == QLatin1String("seekTo"))
                return object.value(QStringLiteral("currentTime")).toInt();
        }
        return 0;
    };
    QTRY_COMPARE(seek(), 12750);
    send(R"({"type":"ended"})");
    QTRY_COMPARE(ended.count(), 1);
}

void TestCast::vlcLeavesUnrelatedPlaybackAlone() {
    QWebSocketServer server(QStringLiteral("VLC fixture"), QWebSocketServer::NonSecureMode);
    QVERIFY(server.listen(QHostAddress::LocalHost));
    mplayer::cast::VlcReceiver receiver;
    QSignalSpy failed(&receiver, &mplayer::cast::VlcReceiver::failed);
    QUrl endpoint(QStringLiteral("http://127.0.0.1"));
    endpoint.setPort(server.serverPort());
    receiver.play(endpoint, QUrl(QStringLiteral("http://127.0.0.1/watch/new/media.m3u8")), 0);
    QTRY_VERIFY(server.hasPendingConnections());
    std::unique_ptr<QWebSocket> socket(server.nextPendingConnection());
    QSignalSpy frames(socket.get(), &QWebSocket::textMessageReceived);
    socket->sendBinaryMessage(R"({"type":"playing","media":{"id":"http://localhost/movie.mp4"}})");
    QTRY_COMPARE(failed.count(), 1);
    for (const auto& frame : frames) QVERIFY(!frame.first().toString().contains(QLatin1String("openURL")));
}
#endif

void TestCast::compatibleModeHonorsSelectedAudioTrackAndAudioOff() {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("External FFmpeg tools are unavailable.");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString input = directory.filePath(QStringLiteral("dual.mkv"));
    QProcess gen;
    gen.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=size=320x180:rate=24"),
                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=frequency=440:sample_rate=48000"),
                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=frequency=880:sample_rate=48000"),
                       QStringLiteral("-t"), QStringLiteral("2"),
                       QStringLiteral("-map"), QStringLiteral("0:v"), QStringLiteral("-map"), QStringLiteral("1:a"), QStringLiteral("-map"), QStringLiteral("2:a"),
                       QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                       QStringLiteral("-c:a"), QStringLiteral("aac"), input});
    QVERIFY(gen.waitForFinished(15000) && gen.exitCode() == 0);

    // Select second audio track (index 1 -> 880 Hz).
    {
        QTemporaryDir outDir;
        mplayer::cast::Source src;
        src.url = QUrl::fromLocalFile(input).toString();
        src.duration = 2.0;
        src.audioTrackIndex = 1;
        std::atomic_bool cancelled{false};
        const auto media = mplayer::cast::prepareMedia(src, mplayer::cast::VideoMode::Compatible,
            outDir.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
        QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
        QProcess decode;
        decode.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
                              QStringLiteral("-i"), media.path,
                              QStringLiteral("-ac"), QStringLiteral("1"), QStringLiteral("-ar"), QStringLiteral("16000"),
                              QStringLiteral("-f"), QStringLiteral("s16le"), QStringLiteral("-")});
        QVERIFY(decode.waitForFinished(10000) && decode.exitCode() == 0);
        const QByteArray pcm = decode.readAllStandardOutput();
        const int samples = pcm.size() / 2;
        QVERIFY(samples > 8000);
        const auto* data = reinterpret_cast<const qint16*>(pcm.constData());
        int crossings = 0;
        for (int i = 1; i < samples; ++i) {
            if ((data[i - 1] < 0 && data[i] >= 0) || (data[i - 1] >= 0 && data[i] < 0)) ++crossings;
        }
        const double hz = (double(crossings) / 2.0) / (double(samples) / 16000.0);
        QVERIFY2(hz > 750.0 && hz < 1000.0, qPrintable(QStringLiteral("expected ~880 Hz, got %1 Hz").arg(hz)));
    }

    // Audio Off (-2 -> no audio stream in HLS output).
    {
        QTemporaryDir outDir;
        mplayer::cast::Source src;
        src.url = QUrl::fromLocalFile(input).toString();
        src.duration = 2.0;
        src.audioTrackIndex = -2;
        std::atomic_bool cancelled{false};
        const auto media = mplayer::cast::prepareMedia(src, mplayer::cast::VideoMode::Compatible,
            outDir.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
        QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
        QProcess probe;
        probe.start(ffprobe, {QStringLiteral("-v"), QStringLiteral("error"),
                              QStringLiteral("-select_streams"), QStringLiteral("a"),
                              QStringLiteral("-show_entries"), QStringLiteral("stream=codec_name"),
                              QStringLiteral("-of"), QStringLiteral("json"), media.path});
        QVERIFY(probe.waitForFinished(10000) && probe.exitCode() == 0);
        QCOMPARE(QJsonDocument::fromJson(probe.readAllStandardOutput()).object().value(QStringLiteral("streams")).toArray().size(), 0);
    }
}

void TestCast::compatibleModePreservesPortraitRotation() {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (ffmpeg.isEmpty() || ffprobe.isEmpty()) QSKIP("External FFmpeg tools are unavailable.");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString base = directory.filePath(QStringLiteral("base.mp4"));
    const QString portrait = directory.filePath(QStringLiteral("portrait90.mp4"));
    QProcess gen;
    gen.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=size=640x360:rate=24"),
                       QStringLiteral("-t"), QStringLiteral("2"),
                       QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), base});
    QVERIFY(gen.waitForFinished(15000) && gen.exitCode() == 0);
    QProcess rot;
    rot.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
                       QStringLiteral("-display_rotation:v:0"), QStringLiteral("90"),
                       QStringLiteral("-i"), base, QStringLiteral("-c"), QStringLiteral("copy"), portrait});
    QVERIFY(rot.waitForFinished(10000) && rot.exitCode() == 0);

    QTemporaryDir outDir;
    mplayer::cast::Source src;
    src.url = QUrl::fromLocalFile(portrait).toString();
    src.duration = 2.0;
    std::atomic_bool cancelled{false};
    const auto media = mplayer::cast::prepareMedia(src, mplayer::cast::VideoMode::Compatible,
        outDir.path(), cancelled, [](mplayer::cast::PreparationPhase, int) {});
    QVERIFY2(!media.path.isEmpty(), qPrintable(media.error));
    QProcess probe;
    probe.start(ffprobe, {QStringLiteral("-v"), QStringLiteral("error"),
                          QStringLiteral("-select_streams"), QStringLiteral("v:0"),
                          QStringLiteral("-show_entries"), QStringLiteral("stream=width,height"),
                          QStringLiteral("-of"), QStringLiteral("json"), media.path});
    QVERIFY(probe.waitForFinished(10000) && probe.exitCode() == 0);
    const QJsonObject stream = QJsonDocument::fromJson(probe.readAllStandardOutput())
        .object().value(QStringLiteral("streams")).toArray().first().toObject();
    QVERIFY2(stream.value(QStringLiteral("height")).toInt() > stream.value(QStringLiteral("width")).toInt(),
             qPrintable(QStringLiteral("expected upright portrait HLS, got %1x%2")
                 .arg(stream.value(QStringLiteral("width")).toInt())
                 .arg(stream.value(QStringLiteral("height")).toInt())));
}

int main(int argc, char* argv[]) {
    if (argc == 2 && QByteArrayView(argv[1]) == mplayer::cast::kProgressiveEncoderFlag) {
        QCoreApplication app(argc, argv);
        return mplayer::cast::runProgressiveEncoderHelper();
    }
    if (qEnvironmentVariableIsSet("MIKAI_CAST_SETUP_FIXTURE")) {
        QCoreApplication app(argc, argv);
        return castSetupFixture();
    }
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    TestCast tests;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tests, argc, argv);
}
#include "TestCast.moc"
