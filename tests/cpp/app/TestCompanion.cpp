#include "pages/CompanionSession.hpp"

#include <backend/MikaiClient.hpp>
#include <player/cast/ProcessingSelection.hpp>
#include <player/native/components/AnimeJanaiConfig.hpp>
#include <player/native/components/AnimeJanaiRuntime.hpp>
#include <player/native/models/NativeProfiles.hpp>
#include <player/shaders/Anime4K.hpp>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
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
             bool post = false, const QByteArray& origin = {}, const QByteArray& host = {},
             const QByteArray& body = {}) {
    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    if (post) request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (header) request.setRawHeader("X-Mikai-Companion", "1");
    if (!origin.isEmpty()) request.setRawHeader("Origin", origin);
    if (!host.isEmpty()) request.setRawHeader("Host", host);
    std::unique_ptr<QNetworkReply> reply(post ? manager.post(request, body) : manager.get(request));
    QSignalSpy done(reply.get(), &QNetworkReply::finished);
    if (!reply->isFinished() && !done.wait(11000)) return {};
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll()};
}

} // namespace

class TestCompanion final : public QObject {
    Q_OBJECT
private slots:
    void processingSelectionsRetainNativeIdentity();
    void cataloguePlaybackAndRevocation();
};

void TestCompanion::processingSelectionsRetainNativeIdentity() {
    namespace cast = mplayer::cast;
    namespace native = mplayer::native;
    cast::ProcessingSelection parsed;
    const auto original = cast::processingSelectionToJson({});
    QVERIFY(cast::parseProcessingSelection(original, &parsed));
    QCOMPARE(parsed.family, cast::ProcessingFamily::None);
    QCOMPARE(parsed.anime4kScale, 1);
    for (const auto& key : original.keys()) {
        auto missing = original;
        missing.remove(key);
        QVERIFY(!cast::parseProcessingSelection(missing, &parsed));
    }
    auto invalid = original;
    invalid.insert(QStringLiteral("filter"), QStringLiteral("arbitrary-filter"));
    QVERIFY(!cast::parseProcessingSelection(invalid, &parsed));
    invalid = original;
    invalid.insert(QStringLiteral("anime4kScale"), 2);
    QVERIFY(!cast::parseProcessingSelection(invalid, &parsed));
    cast::ProcessingSelection selected;
    selected.family = cast::ProcessingFamily::Standard;
    selected.selectionId = QStringLiteral("builtin_slot:1");
    selected.selectionRevision = QString(64, QLatin1Char('a'));
    selected.backend = native::Backend::TensorRT;
    selected.anime4kId = QStringLiteral("fast_a");
    selected.anime4kScale = 4;
    QVERIFY(cast::parseProcessingSelection(cast::processingSelectionToJson(selected), &parsed));
    QVERIFY(parsed == selected);
    for (const QJsonValue& bad : {QJsonValue(0), QJsonValue(3), QJsonValue(2.5), QJsonValue(QStringLiteral("2"))}) {
        invalid = cast::processingSelectionToJson(selected);
        invalid.insert(QStringLiteral("anime4kScale"), bad);
        QVERIFY(!cast::parseProcessingSelection(invalid, &parsed));
    }
    invalid = cast::processingSelectionToJson(selected);
    invalid.insert(QStringLiteral("backend"), QStringLiteral("automatic"));
    QVERIFY(!cast::parseProcessingSelection(invalid, &parsed));
    invalid = cast::processingSelectionToJson(selected);
    invalid.insert(QStringLiteral("selectionRevision"), QString());
    QVERIFY(!cast::parseProcessingSelection(invalid, &parsed));

    // The launcher owns an empty native store. Never overwrite real manager
    // settings when someone invokes this contract outside the isolated launcher.
    const auto configRoot = QDir(native::nativeRoot()).filePath(QStringLiteral("animejanai"));
    QVERIFY2(!QFileInfo::exists(configRoot), "The Companion capability fixture requires an empty isolated native store");
    const auto cleanup = qScopeGuard([&] { QDir(configRoot).removeRecursively(); });
    native::AnimeJanaiConfig config;
    native::AnimeJanaiSlot slot;
    slot.number = 1;
    slot.profileName = QStringLiteral("Conditional native chain");
    native::AnimeJanaiChain aji;
    aji.number = 1;
    aji.maxResolution = QStringLiteral("1280x720");
    aji.steps.append({1, native::AnimeJanaiStepKind::OnnxModel, QStringLiteral("Exact_Custom_Model"), 480, 75, 2, 5, 0.375});
    aji.temporalFixModel = QStringLiteral("Exact_Temporal_Model");
    aji.temporalFixBeforeUpscale = true;
    aji.rifeEnabled = true;
    aji.rifeFactorNumerator = 5;
    aji.rifeFactorDenominator = 2;
    aji.rifeBeforeUpscale = false;
    native::AnimeJanaiChain shader;
    shader.number = 2;
    shader.minResolution = QStringLiteral("1281x721");
    shader.steps.append({1, native::AnimeJanaiStepKind::Anime4K, QStringLiteral("fast_a"), 0, 100, 4});
    slot.chains = {aji, shader};
    auto ajiOnly = slot;
    ajiOnly.number = 2;
    ajiOnly.profileName = QStringLiteral("Mandatory native inference");
    ajiOnly.chains = {aji};
    auto leadingShader = aji;
    leadingShader.temporalFixModel.clear();
    leadingShader.rifeEnabled = false;
    leadingShader.steps = {shader.steps.first(), aji.steps.first()};
    leadingShader.steps[1].number = 2;
    auto uploadOnly = slot;
    uploadOnly.number = 3;
    uploadOnly.profileName = QStringLiteral("Shader before native inference");
    uploadOnly.chains = {leadingShader};
    auto conditionalUpload = slot;
    conditionalUpload.number = 4;
    conditionalUpload.profileName = QStringLiteral("Conditional shader upload");
    conditionalUpload.chains = {leadingShader, shader};
    config.customSlots = {slot, ajiOnly, uploadOnly, conditionalUpload};
    QString error;
    QVERIFY2(native::AnimeJanaiConfigStore::save(config, &error), qPrintable(error));
    cast::ProcessingRuntime runtime;
    runtime.loaded = true;
    runtime.shaderFilterAvailable = true;
    const auto caps = cast::processingCapabilities(runtime);
    const auto revision = caps.value(QStringLiteral("revision")).toString();
    QVERIFY(native::isSha256Hex(revision));
    QCOMPARE(cast::processingCapabilities(runtime).value(QStringLiteral("revision")).toString(), revision);
    const auto rows = caps.value(QStringLiteral("selections")).toArray();
    const auto find = [&rows](const QString& family, const QString& id) {
        for (const auto& value : rows) {
            const auto row = value.toObject();
            if (row.value(QStringLiteral("family")).toString() == family && row.value(QStringLiteral("id")).toString() == id) return row;
        }
        return QJsonObject{};
    };
    for (const auto& preset : native::animeJanaiPresets()) QVERIFY(!find(QStringLiteral("standard"), preset.id).isEmpty());
    for (const auto& profile : native::profileTemplates()) QVERIFY(!find(QStringLiteral("prepared-native"), profile.id).isEmpty());
    const auto conditional = find(QStringLiteral("standard"), selected.selectionId);
    QCOMPARE(conditional.value(QStringLiteral("sourceDependent")).toBool(), true);
    QCOMPARE(conditional.value(QStringLiteral("requiresAji")).toBool(), false);
    const auto chains = conditional.value(QStringLiteral("chains")).toArray();
    QCOMPARE(chains.size(), 2);
    const auto stages = chains[0].toObject().value(QStringLiteral("stages")).toArray();
    QCOMPARE(stages[0].toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("temporal"));
    QCOMPARE(stages[1].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("Exact_Custom_Model"));
    QCOMPARE(stages[1].toObject().value(QStringLiteral("frames")).toInt(), 5);
    QCOMPARE(stages[1].toObject().value(QStringLiteral("sceneThreshold")).toDouble(), 0.375);
    QCOMPARE(chains[0].toObject().value(QStringLiteral("rife")).toObject().value(QStringLiteral("factorNumerator")).toInt(), 5);
    for (const auto& value : conditional.value(QStringLiteral("backends")).toArray()) {
        const auto row = value.toObject();
        if (row.value(QStringLiteral("id")).toString() != QLatin1String("tensorrt")) continue;
        QVERIFY(!row.value(QStringLiteral("installed")).toBool());
        QCOMPARE(row.value(QStringLiteral("status")).toString(), QStringLiteral("selectable"));
        QVERIFY(row.value(QStringLiteral("validationRequired")).toBool());
    }
    for (const auto& mode : mplayer::anime4k::availableModes()) {
        if (mode.mode == mplayer::anime4k::Mode::Off) continue;
        bool found = false;
        for (const auto& value : caps.value(QStringLiteral("anime4k")).toArray())
            found = found || value.toObject().value(QStringLiteral("id")).toString() == mode.id;
        QVERIFY(found);
    }
    // The pinned RTX dispatcher has no required-stream policy. Its installed
    // status cannot make an AI chain requestable, while shader-only alternatives
    // remain independently selectable on the backend's native platform.
    QString streamingKey, streamingReason;
    QVERIFY(cast::validateProcessingStreamBackend(native::Backend::TensorRT, true));
    QVERIFY(cast::validateProcessingStreamBackend(native::Backend::DirectML, true));
    QVERIFY(!cast::validateProcessingStreamBackend(native::Backend::TensorRTRTX, true,
                                                   &streamingKey, &streamingReason));
    QCOMPARE(streamingKey, QStringLiteral("processing.streamingBackendUnsupported"));
    QVERIFY(!streamingReason.isEmpty());
    QVERIFY(cast::validateProcessingStreamBackend(native::Backend::TensorRTRTX, false,
                                                  &streamingKey, &streamingReason));
    QVERIFY(streamingKey.isEmpty() && streamingReason.isEmpty());
    const auto mandatory = find(QStringLiteral("standard"), QStringLiteral("builtin_slot:2"));
    bool checkedRtx = false;
    for (const auto& value : mandatory.value(QStringLiteral("backends")).toArray()) {
        const auto row = value.toObject();
        if (row.value(QStringLiteral("id")) != QLatin1String("tensorrt-rtx")) continue;
        checkedRtx = true;
        QCOMPARE(row.value(QStringLiteral("status")).toString(), QStringLiteral("unavailable"));
        QCOMPARE(row.value(QStringLiteral("reasonKey")).toString(), QStringLiteral("processing.streamingBackendUnsupported"));
    }
    QVERIFY(checkedRtx);
    cast::ProcessingSelection blocked;
    blocked.family = cast::ProcessingFamily::Standard;
    blocked.selectionId = QStringLiteral("builtin_slot:2");
    blocked.selectionRevision = revision;
    blocked.backend = native::Backend::TensorRTRTX;
    QVERIFY(!cast::validateProcessingSelection(blocked, runtime, &streamingKey, &streamingReason));
    QCOMPARE(streamingKey, QStringLiteral("processing.streamingBackendUnsupported"));
#ifdef Q_OS_WIN
    blocked.selectionId = QStringLiteral("builtin_slot:1");
    QVERIFY2(cast::validateProcessingSelection(blocked, runtime, &streamingKey, &streamingReason),
             qPrintable(streamingReason));
#endif
    // Hardware-decoded DirectML and AI-then-shader remain valid. Only a
    // software shader followed by another AJI stage needs the missing headless
    // D3D11 upload bridge; actual source selection must enforce that boundary.
    native::AnimeJanaiPlan uploadPlan;
    uploadPlan.enabled = true;
    uploadPlan.available = true;
    uploadPlan.requiresAji = true;
    uploadPlan.backend = native::Backend::DirectML;
    native::AnimeJanaiPlanStage shaderStage, ajiStage;
    shaderStage.kind = native::AnimeJanaiPlanStage::Kind::Anime4K;
    ajiStage.kind = native::AnimeJanaiPlanStage::Kind::Aji;
    uploadPlan.stages = {shaderStage, ajiStage};
    QVERIFY(!cast::validateProcessingStreamPlan(uploadPlan, &streamingKey, &streamingReason));
    QCOMPARE(streamingKey, QStringLiteral("processing.shaderUploadUnavailable"));
    QVERIFY(!streamingReason.isEmpty());
    uploadPlan.backend = native::Backend::TensorRT;
    QVERIFY(cast::validateProcessingStreamPlan(uploadPlan, &streamingKey, &streamingReason));
    QVERIFY(streamingKey.isEmpty() && streamingReason.isEmpty());
    uploadPlan.backend = native::Backend::DirectML;
    uploadPlan.stages = {ajiStage, shaderStage};
    QVERIFY(cast::validateProcessingStreamPlan(uploadPlan));
    uploadPlan.stages.append(ajiStage);
    QVERIFY(!cast::validateProcessingStreamPlan(uploadPlan));
    uploadPlan.requiresAji = false;
    uploadPlan.stages = {shaderStage};
    QVERIFY(cast::validateProcessingStreamPlan(uploadPlan));
    const auto backendRow = [](const QJsonObject& entry, const QString& id) {
        for (const auto& item : entry.value(QStringLiteral("backends")).toArray()) {
            const auto row = item.toObject();
            if (row.value(QStringLiteral("id")).toString() == id) return row;
        }
        return QJsonObject{};
    };
    const auto mandatoryUpload = find(QStringLiteral("standard"), QStringLiteral("builtin_slot:3"));
    const auto dmlUpload = backendRow(mandatoryUpload, QStringLiteral("directml"));
    QCOMPARE(dmlUpload.value(QStringLiteral("status")).toString(), QStringLiteral("unavailable"));
    QCOMPARE(dmlUpload.value(QStringLiteral("reasonKey")).toString(), QStringLiteral("processing.shaderUploadUnavailable"));
    const auto alternateUpload = find(QStringLiteral("standard"), QStringLiteral("builtin_slot:4"));
    const auto alternateChains = alternateUpload.value(QStringLiteral("chains")).toArray();
    QCOMPARE(alternateChains.size(), 2);
    QCOMPARE(backendRow(alternateChains[0].toObject(), QStringLiteral("directml"))
                 .value(QStringLiteral("reasonKey")).toString(), QStringLiteral("processing.shaderUploadUnavailable"));
    QVERIFY(backendRow(alternateChains[1].toObject(), QStringLiteral("directml"))
                .value(QStringLiteral("reasonKey")).toString() != QLatin1String("processing.shaderUploadUnavailable"));
#ifdef Q_OS_WIN
    QCOMPARE(backendRow(alternateUpload, QStringLiteral("directml"))
                 .value(QStringLiteral("status")).toString(), QStringLiteral("selectable"));
    blocked.selectionId = QStringLiteral("builtin_slot:4");
    blocked.backend = native::Backend::DirectML;
    QVERIFY2(cast::validateProcessingSelection(blocked, runtime, &streamingKey, &streamingReason),
             qPrintable(streamingReason));
#endif
    blocked.selectionId = QStringLiteral("builtin_slot:3");
    blocked.backend = native::Backend::DirectML;
    QVERIFY(!cast::validateProcessingSelection(blocked, runtime, &streamingKey, &streamingReason));
    QCOMPARE(streamingKey, QStringLiteral("processing.shaderUploadUnavailable"));
    selected.anime4kId.clear();
    selected.anime4kScale = 1;
    selected.selectionRevision = revision;
    QString reasonKey;
    std::shared_ptr<const native::AnimeJanaiConfig> acceptedConfig;
    QVERIFY2(cast::validateProcessingSelection(selected, runtime, &reasonKey, &error, &acceptedConfig), qPrintable(error));
    QVERIFY(acceptedConfig);
    config.customSlots[0].chains[1].steps[0].scaleFactor = 2;
    QVERIFY2(native::AnimeJanaiConfigStore::save(config, &error), qPrintable(error));
    QCOMPARE(acceptedConfig->customSlots[0].chains[1].steps[0].scaleFactor, 4);
    // Preparing an accepted snapshot must never reread the edited slot. This
    // metadata-only shader plan needs neither a GPU nor an installed AJI backend.
    const auto shaderProgram = [](const QString&, QString*) { return QByteArray("//!HOOK MAIN\n//!BIND HOOKED\nvec4 hook() { return HOOKED_tex(HOOKED_pos); }\n"); };
    const auto snapshotPlan = native::prepareAnimeJanaiPlan(*acceptedConfig, selected.selectionId,
        native::Backend::TensorRT, {}, {1920, 1080, 24.0}, shaderProgram);
    QVERIFY2(snapshotPlan.available, qPrintable(snapshotPlan.reason));
    QVERIFY(snapshotPlan.filterSpec.contains("w=iw*4"));
    const auto currentPlan = native::prepareAnimeJanaiPlan(selected.selectionId,
        native::Backend::TensorRT, {}, {1920, 1080, 24.0}, shaderProgram);
    QVERIFY2(currentPlan.available, qPrintable(currentPlan.reason));
    QVERIFY(currentPlan.filterSpec.contains("w=iw*2"));
    QVERIFY(snapshotPlan.filterSpec != currentPlan.filterSpec);
    QVERIFY(snapshotPlan.sourceMatchedChain);
    QCOMPARE(snapshotPlan.sourceMatchedChain->number, 2);
    const auto configured = cast::processingEffectiveDescription(selected, snapshotPlan);
    QCOMPARE(configured.value(QStringLiteral("selectedChain")).toInt(), 2);
    QCOMPARE(configured.value(QStringLiteral("stageIdentity")).toString(), QStringLiteral("selected-plan"));
    const auto configuredStages = configured.value(QStringLiteral("stages")).toArray();
    QCOMPARE(configuredStages.size(), 1);
    QCOMPARE(configuredStages[0].toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("anime4k"));
    QCOMPARE(configuredStages[0].toObject().value(QStringLiteral("scale")).toInt(), 4);
    QVERIFY(!configured.value(QStringLiteral("nativeProcessingConfirmed")).toBool());
    QVERIFY(!configured.value(QStringLiteral("chainIdentityConfirmed")).toBool());
    QVERIFY(configured.value(QStringLiteral("output")).toObject().value(QStringLiteral("width")).isNull());
    QVERIFY(!QJsonDocument(configured).toJson().contains(configRoot.toUtf8()));

    QVERIFY(!cast::validateProcessingSelection(selected, runtime, &reasonKey, &error));
    QCOMPARE(reasonKey, QStringLiteral("selectionChanged"));
    runtime.preparedNative = true;
    const auto prepared = cast::processingCapabilities(runtime);
    for (const auto& value : prepared.value(QStringLiteral("selections")).toArray()) {
        const auto row = value.toObject();
        if (row.value(QStringLiteral("family")).toString() != QLatin1String("prepared-native")) continue;
        for (const auto& entry : row.value(QStringLiteral("backends")).toArray()) {
            QCOMPARE(entry.toObject().value(QStringLiteral("status")).toString(), QStringLiteral("unavailable"));
            QVERIFY(!entry.toObject().value(QStringLiteral("streamingAvailable")).toBool());
        }
    }
}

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
    QVERIFY(page.body.contains("processing-family"));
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
    const auto capabilityUrl = first.resolved(QUrl(QStringLiteral("api/capabilities")));
    QCOMPARE(get(browser, capabilityUrl, false).status, 403);
    const auto capabilityResponse = get(browser, capabilityUrl);
    QCOMPARE(capabilityResponse.status, 200);
    const auto capabilities = capabilityResponse.object();
    QCOMPARE(capabilities.value(QStringLiteral("schema")).toString(), QStringLiteral("mikai.companion.capabilities/1"));
    QVERIFY(mplayer::native::isSha256Hex(capabilities.value(QStringLiteral("revision")).toString()));
    QVERIFY(!capabilities.value(QStringLiteral("selections")).toArray().isEmpty());
    QVERIFY(!capabilityResponse.body.contains("fixture-private-key"));

    const auto playV2 = first.resolved(QUrl(QStringLiteral("api/play")));
    auto jsonPlay = [&](const QJsonObject& object) {
        return get(browser, playV2, true, true, {}, {}, QJsonDocument(object).toJson(QJsonDocument::Compact));
    };
    mplayer::cast::ProcessingSelection staleSelection;
    staleSelection.family = mplayer::cast::ProcessingFamily::Standard;
    staleSelection.selectionId = QStringLiteral("builtin1002");
    staleSelection.backend = mplayer::native::Backend::TensorRT;
    staleSelection.selectionRevision = QString(64, QLatin1Char('0'));
    const QString framedId = QStringLiteral("abcdefabcdefabcdefabcdefabcdefab");
    QJsonObject requestV2{{QStringLiteral("schema"), QStringLiteral("mikai.companion.play/2")},
        {QStringLiteral("requestId"), framedId},
        {QStringLiteral("source"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("direct")},
            {QStringLiteral("url"), base + QStringLiteral("/fixture.mp4")}}},
        {QStringLiteral("processing"), mplayer::cast::processingSelectionToJson(staleSelection)}};
    auto invalidV2 = requestV2;
    invalidV2.insert(QStringLiteral("unknown"), true);
    QCOMPARE(jsonPlay(invalidV2).status, 400);
    invalidV2 = requestV2;
    invalidV2.insert(QStringLiteral("source"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("direct")},
        {QStringLiteral("url"), QStringLiteral("file:///private/source.mp4")}});
    QCOMPARE(jsonPlay(invalidV2).status, 400);
    invalidV2 = requestV2;
    auto invalidProcessing = invalidV2.value(QStringLiteral("processing")).toObject();
    invalidProcessing.insert(QStringLiteral("anime4kScale"), 3);
    invalidV2.insert(QStringLiteral("processing"), invalidProcessing);
    QCOMPARE(jsonPlay(invalidV2).status, 400);

    // A split TCP body must not be mistaken for an empty legacy request or
    // dispatched after only the headers. It becomes one accepted receipt once
    // all declared bytes arrive; source-aware validation then rejects staleness.
    const auto payload = QJsonDocument(requestV2).toJson(QJsonDocument::Compact);
    const auto authority = first.host().toUtf8() + ':' + QByteArray::number(first.port());
    QTcpSocket fragmented;
    fragmented.setProxy(QNetworkProxy::NoProxy);
    fragmented.connectToHost(first.host(), static_cast<quint16>(first.port()));
    QVERIFY(fragmented.waitForConnected(3000));
    const auto requestLine = QByteArray("POST ") + playV2.path().toUtf8() + " HTTP/1.1\r\nHost: " + authority +
        "\r\nX-Mikai-Companion: 1\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(payload.size()) + "\r\n\r\n";
    fragmented.write(requestLine + payload.first(13));
    fragmented.flush();
    QTest::qWait(30);
    QCOMPARE(fragmented.bytesAvailable(), 0);
    QCOMPARE(fragmented.state(), QAbstractSocket::ConnectedState);
    fragmented.write(payload.mid(13));
    fragmented.flush();
    QTRY_COMPARE_WITH_TIMEOUT(fragmented.state(), QAbstractSocket::UnconnectedState, 5000);
    QVERIFY(fragmented.readAll().startsWith("HTTP/1.1 202 Accepted\r\n"));
    const auto framedState = first.resolved(QUrl(QStringLiteral("api/state?id=") + framedId));
    QJsonObject rejectedSelection;
    QTRY_VERIFY_WITH_TIMEOUT((rejectedSelection = get(browser, framedState).object()).value(QStringLiteral("finished")).toBool(), 5000);
    QVERIFY(!rejectedSelection.value(QStringLiteral("ready")).toBool());
    QCOMPARE(rejectedSelection.value(QStringLiteral("errorKey")).toString(), QStringLiteral("selectionChanged"));
    QCOMPARE(rejectedSelection.value(QStringLiteral("requestedProcessing")).toObject(),
        mplayer::cast::processingSelectionToJson(staleSelection));
    QVERIFY(rejectedSelection.value(QStringLiteral("producer")).toObject().value(QStringLiteral("sourceDurationSeconds")).isNull());
    const auto replayV2 = jsonPlay(requestV2);
    QCOMPARE(replayV2.status, 202);
    QCOMPARE(replayV2.object().value(QStringLiteral("id")).toString(), framedId);
    invalidV2 = requestV2;
    staleSelection.selectionRevision = capabilities.value(QStringLiteral("revision")).toString();
    invalidV2.insert(QStringLiteral("processing"), mplayer::cast::processingSelectionToJson(staleSelection));
    QCOMPARE(jsonPlay(invalidV2).status, 409);
    QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=") + framedId)), true, true).status, 200);
    QCOMPARE(jsonPlay(requestV2).status, 410);

    // Reject ambiguous framing and oversized bodies before allocating a worker.
    for (const auto& framing : {QByteArray("Content-Length: 1\r\nContent-Length: 1"),
                               QByteArray("Transfer-Encoding: chunked"), QByteArray("Content-Length: 65537")}) {
        QTcpSocket invalidFrame;
        invalidFrame.setProxy(QNetworkProxy::NoProxy);
        invalidFrame.connectToHost(first.host(), static_cast<quint16>(first.port()));
        QVERIFY(invalidFrame.waitForConnected(3000));
        invalidFrame.write(QByteArray("POST ") + playV2.path().toUtf8() + " HTTP/1.1\r\nHost: " + authority +
            "\r\nX-Mikai-Companion: 1\r\nContent-Type: application/json\r\n" + framing + "\r\n\r\n");
        invalidFrame.flush();
        QTRY_COMPARE_WITH_TIMEOUT(invalidFrame.state(), QAbstractSocket::UnconnectedState, 5000);
        const auto response = invalidFrame.readAll();
        QVERIFY(response.startsWith("HTTP/1.1 400 ") || response.startsWith("HTTP/1.1 413 "));
    }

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
        const QString secondRequest = QStringLiteral("11111111111111111111111111111111");
        // The same ownership contract also covers the JSON direct-source union.
        auto directRequest = requestV2;
        directRequest.insert(QStringLiteral("requestId"), secondRequest);
        directRequest.insert(QStringLiteral("processing"), mplayer::cast::processingSelectionToJson({}));
        const auto second = jsonPlay(directRequest);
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
