#include "pages/CompanionSession.hpp"
#include "theme/Theme.hpp"
#include "state/WatchHistory.hpp"
#include "state/FavouriteTeams.hpp"
#include "state/SettingsKeys.hpp"
#include "support/PlaybackSelection.hpp"
#include "workers/Runner.hpp"
#include <QSettings>

#include <backend/MikaiClient.hpp>
#include <player/cast/ProcessingSelection.hpp>
#include <player/cast/CastDialog.hpp>
#include <player/cast/CastPreparation.hpp>
#include <player/cast/LanMediaSession.hpp>
#include <player/native/components/AnimeJanaiConfig.hpp>
#include <player/native/components/AnimeJanaiRuntime.hpp>
#include <player/native/models/NativeProfiles.hpp>
#include <player/shaders/Anime4K.hpp>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QTranslator>
#include <QApplication>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTimer>
#include <QTest>
#include <QUrlQuery>
#include <cstdio>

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
    void defaultProcessingIsBalancedWithoutChangingSavedSelections();
    void qrDialogLayout_data();
    void qrDialogLayout();
    void inactiveHistoryUsesTheSharedDesktopStore();
    void fixedApiAdaptersValidateAndForward();
    void directSharingAndWebRetireIndependently();
    void activePlaybackRecoveryIsExplicitAndGenerationSafe();
    void cataloguePlaybackAndRevocation();
    void unknownDurationCompletionRequiresFinalEndpoint();
    void labelOnlySpecialsSerializeAndResolveAndDesktopRefusalReturnsConflict();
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

void TestCompanion::defaultProcessingIsBalancedWithoutChangingSavedSelections() {
    namespace cast = mplayer::cast;
    namespace native = mplayer::native;
    QSettings settings;
    QCOMPARE(settings.status(), QSettings::NoError);
    const QString presetKey = QStringLiteral("player/animejanai/preset");
    const QString shaderKey = QStringLiteral("player/anime4k");
    const QString backendKey = QStringLiteral("player/animejanai/backend");
    const QStringList keys{presetKey, shaderKey, backendKey,
        QStringLiteral("player/native/schema"), QStringLiteral("player/native/enabled"),
        QStringLiteral("player/native/backend"), QStringLiteral("player/native/recipe"),
        QStringLiteral("player/native/customModelsDir")};
    QVariantList previousValues;
    for (const auto& key : keys) previousValues.append(settings.value(key));
    const auto restoreSettings = qScopeGuard([&] {
        for (qsizetype i = 0; i < keys.size(); ++i) {
            if (previousValues.at(i).isValid()) settings.setValue(keys.at(i), previousValues.at(i));
            else settings.remove(keys.at(i));
        }
    });
    for (const auto& key : keys) settings.remove(key);

    const auto configRoot = QDir(native::nativeRoot()).filePath(QStringLiteral("animejanai"));
    QVERIFY2(!QFileInfo::exists(configRoot), "The default-selection fixture requires an empty isolated native store");
    const auto cleanup = qScopeGuard([&] { QDir(configRoot).removeRecursively(); });
    cast::ProcessingRuntime runtime;
    runtime.loaded = true;
    runtime.standardAji = true;
    runtime.shaderFilterAvailable = true;
    const auto checkDefault = [](const QJsonObject& caps) {
        cast::ProcessingSelection selected;
        QVERIFY(cast::parseProcessingSelection(caps.value(QStringLiteral("defaultSelection")).toObject(), &selected));
        QCOMPARE(selected.family, cast::ProcessingFamily::Standard);
        QCOMPARE(selected.selectionId, QStringLiteral("builtin1002"));
        QCOMPARE(selected.selectionRevision, caps.value(QStringLiteral("revision")).toString());
        QCOMPARE(selected.backend.value_or(native::Backend::TensorRTRTX), native::Backend::TensorRT);
        QVERIFY(selected.anime4kId.isEmpty());
        QCOMPARE(selected.anime4kScale, 1);
        QJsonObject balanced;
        for (const auto& value : caps.value(QStringLiteral("selections")).toArray()) {
            const auto row = value.toObject();
            if (row.value(QStringLiteral("family")) == QLatin1String("standard") &&
                row.value(QStringLiteral("id")) == QLatin1String("builtin1002")) balanced = row;
        }
        QVERIFY(!balanced.isEmpty());
        const auto chains = balanced.value(QStringLiteral("chains")).toArray();
        QVERIFY(!chains.isEmpty());
        for (const auto& value : chains) {
            const auto chain = value.toObject();
            QVERIFY(!chain.value(QStringLiteral("rife")).toObject().value(QStringLiteral("enabled")).toBool());
            QVERIFY(!chain.value(QStringLiteral("usesAnime4k")).toBool());
            const auto stages = chain.value(QStringLiteral("stages")).toArray();
            QVERIFY(!stages.isEmpty());
            for (const auto& stage : stages)
                QCOMPARE(stage.toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("onnx"));
        }
    };

    // A clean Web default is a real Balanced request even without an installed
    // backend. It never silently becomes Original and it writes no preferences.
    const auto clean = cast::processingCapabilities(runtime);
    checkDefault(clean);
    QCOMPARE(clean.value(QStringLiteral("current")).toObject().value(QStringLiteral("family")).toString(), QStringLiteral("none"));
    for (const auto& key : keys) QVERIFY(!settings.contains(key));
    cast::ProcessingSelection unavailable;
    QVERIFY(cast::parseProcessingSelection(clean.value(QStringLiteral("defaultSelection")).toObject(), &unavailable));
    QString reasonKey, reason;
    QVERIFY(!cast::validateProcessingSelection(unavailable, runtime, &reasonKey, &reason));
    QVERIFY(!reasonKey.isEmpty() && !reason.isEmpty());
    QCOMPARE(unavailable.family, cast::ProcessingFamily::Standard);
    QCOMPARE(unavailable.selectionId, QStringLiteral("builtin1002"));

    // Saved custom RIFE/shader chains are still offered and are reflected in
    // current, but neither their stages nor a finishing shader leak into default.
    native::AnimeJanaiConfig config;
    config.balancedSharp = true;
    native::AnimeJanaiSlot custom;
    custom.number = 1;
    custom.profileName = QStringLiteral("Saved RIFE and Anime4K");
    native::AnimeJanaiChain chain;
    chain.maxResolution = QStringLiteral("1920x1080");
    chain.rifeEnabled = true;
    chain.steps.append({1, native::AnimeJanaiStepKind::Anime4K, QStringLiteral("fast_a"), 0, 100, 2});
    chain.steps.append({2, native::AnimeJanaiStepKind::OnnxModel, QStringLiteral("Saved_Custom_Model"), 0, 100, 2});
    custom.chains = {chain};
    config.customSlots = {custom};
    QString error;
    QVERIFY2(native::AnimeJanaiConfigStore::save(config, &error), qPrintable(error));
    QFile manager(native::AnimeJanaiConfigStore::configFilePath());
    QVERIFY(manager.open(QIODevice::ReadOnly));
    const auto savedConfig = manager.readAll();
    manager.close();
    settings.setValue(presetKey, QStringLiteral("builtin_slot:1"));
    settings.setValue(shaderKey, QStringLiteral("hq_a"));
    settings.setValue(backendKey, QStringLiteral("tensorrt"));
    settings.sync();
    QCOMPARE(settings.status(), QSettings::NoError);
    const auto saved = cast::processingCapabilities(runtime);
    checkDefault(saved);
    const auto current = saved.value(QStringLiteral("current")).toObject();
    QCOMPARE(current.value(QStringLiteral("family")).toString(), QStringLiteral("standard"));
    QCOMPARE(current.value(QStringLiteral("selectionId")).toString(), QStringLiteral("builtin_slot:1"));
    QCOMPARE(current.value(QStringLiteral("anime4kId")).toString(), QStringLiteral("hq_a"));
    QCOMPARE(settings.value(presetKey).toString(), QStringLiteral("builtin_slot:1"));
    QCOMPARE(settings.value(shaderKey).toString(), QStringLiteral("hq_a"));

    settings.setValue(presetKey, QStringLiteral("rife:rife_v4.25.onnx"));
    const auto rife = cast::processingCapabilities(runtime);
    checkDefault(rife);
    QCOMPARE(rife.value(QStringLiteral("current")).toObject().value(QStringLiteral("selectionId")).toString(), QStringLiteral("rife:rife_v4.25.onnx"));

    // TensorRT-RTX remains an explicit desktop choice, but it cannot be the
    // fresh Web backend because its pinned runtime lacks streaming admission.
    settings.setValue(backendKey, QStringLiteral("tensorrt-rtx"));
    const auto rtx = cast::processingCapabilities(runtime);
    checkDefault(rtx);
    QCOMPARE(rtx.value(QStringLiteral("current")).toObject().value(QStringLiteral("backend")).toString(), QStringLiteral("tensorrt-rtx"));
    QCOMPARE(settings.value(backendKey).toString(), QStringLiteral("tensorrt-rtx"));

    // An explicitly saved Off remains Off, including its empty stored value.
    settings.setValue(presetKey, QString());
    settings.setValue(shaderKey, QStringLiteral("off"));
    const auto off = cast::processingCapabilities(runtime);
    checkDefault(off);
    QCOMPARE(off.value(QStringLiteral("current")).toObject().value(QStringLiteral("family")).toString(), QStringLiteral("none"));
    QVERIFY(off.value(QStringLiteral("current")).toObject().value(QStringLiteral("anime4kId")).toString().isEmpty());
    QVERIFY(settings.contains(presetKey));
    QVERIFY(settings.value(presetKey).toString().isEmpty());
    QCOMPARE(settings.value(shaderKey).toString(), QStringLiteral("off"));
    QVERIFY(manager.open(QIODevice::ReadOnly));
    QCOMPARE(manager.readAll(), savedConfig);
}

void TestCompanion::qrDialogLayout_data() {
    QTest::addColumn<bool>("ukrainian");
    QTest::addColumn<bool>("largeFont");
    QTest::newRow("english") << false << false;
    QTest::newRow("ukrainian-large") << true << true;
}

void TestCompanion::qrDialogLayout() {
    QFETCH(bool, ukrainian);
    QFETCH(bool, largeFont);
    if (QStandardPaths::findExecutable(QStringLiteral("qrencode")).isEmpty())
        QSKIP("QR encoder is not installed.");
    QTranslator translator;
    const bool translated = ukrainian && translator.load(
        QCoreApplication::applicationDirPath() + QStringLiteral("/mikai_uk.qm"));
    if (translated) qApp->installTranslator(&translator);
    const auto oldStyle = qApp->styleSheet();
    qApp->setStyleSheet(mikai::app::theme::buildStylesheet() +
        (largeFont ? QStringLiteral("QDialog QLabel { font-size: 18px; }") : QString()));
    const auto restore = qScopeGuard([&] {
        qApp->setStyleSheet(oldStyle);
        if (translated) qApp->removeTranslator(&translator);
    });
    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"),
                                     QStringLiteral("http://127.0.0.1:1"));
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* qr = sharing.findChild<QLabel*>(QStringLiteral("companionQr"));
    auto* status = sharing.findChild<QLabel*>(QStringLiteral("companionStatus"));
    auto* scroll = sharing.findChild<QScrollArea*>(QStringLiteral("companionContent"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && qr && status && scroll && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for QR fixture.");
    sharing.show();
    QTRY_VERIFY(sharing.isVisible());
    toggle->click();
    QTRY_VERIFY_WITH_TIMEOUT(qr->isVisible() && !qr->pixmap().isNull(), 5000);
    if (ukrainian && !translated)
        status->setText(QString::fromUtf8("Відкрийте посилання на своєму пристрої. Mikai Web працюватиме, доки ви його не зупините або не закриєте програму."));
    QTRY_VERIFY(!qr->geometry().intersects(status->geometry()));
    QTRY_VERIFY(status->height() >= status->heightForWidth(status->width()));
    QVERIFY(scroll->widget()->rect().contains(qr->geometry()));
    QVERIFY(scroll->widget()->rect().contains(status->geometry()));
    const auto footer = QRect(toggle->mapTo(&sharing, QPoint()), toggle->size());
    QVERIFY(sharing.rect().contains(footer));
    QVERIFY(!scroll->geometry().intersects(footer));
    QVERIFY(qr->pixmap().deviceIndependentSize().width() <= qr->contentsRect().width());
    QVERIFY(qr->pixmap().deviceIndependentSize().height() <= qr->contentsRect().height());
    // Read the actual painted widget, not the source QR file. This catches
    // cropping, an incorrect quiet zone and scaling at the selected DPI.
    const auto decoder = QStandardPaths::findExecutable(QStringLiteral("zbarimg"));
    if (!decoder.isEmpty()) {
        scroll->ensureWidgetVisible(qr, 0, 0);
        QCoreApplication::processEvents();
        QTemporaryDir scratch;
        QVERIFY(scratch.isValid());
        const auto png = scratch.filePath(QStringLiteral("qr.png"));
        QVERIFY(qr->grab().save(png));
        QProcess decode;
        decode.start(decoder, {QStringLiteral("--quiet"), QStringLiteral("--raw"), png});
        QVERIFY(decode.waitForFinished(5000));
        QCOMPARE(decode.exitCode(), 0);
        // Do not echo the capability URL into CI logs on mismatch.
        QVERIFY(decode.readAllStandardOutput().trimmed() == link->text().toUtf8());
        qInfo("Rendered QR decodes to the exact listener URL at DPR %.2f", qr->devicePixelRatioF());
    }
    toggle->click();
    QTRY_VERIFY(!qr->isVisible() && qr->pixmap().isNull());
    toggle->click();
    QTRY_VERIFY_WITH_TIMEOUT(qr->isVisible() && !qr->pixmap().isNull(), 5000);
    QTRY_VERIFY(!qr->geometry().intersects(status->geometry()));
    toggle->click();
}

void TestCompanion::inactiveHistoryUsesTheSharedDesktopStore() {
    using mikai::app::WatchHistory;
    WatchHistory desktopHistory;
    desktopHistory.clear();
    const auto cleanup = qScopeGuard([&] { desktopHistory.clear(); WatchHistory::flushHistoryWrites(); });
    desktopHistory.setCurrent(QStringLiteral("older-title"), QStringLiteral("2"));
    desktopHistory.setOffset(QStringLiteral("older-title"), QStringLiteral("2"), 80, 300);
    for (int i = 0; i < 105; ++i)
        desktopHistory.setCurrent(QStringLiteral("archive-%1").arg(i, 3, 10, QLatin1Char('0')), QStringLiteral("1"));
    mikai::backend::MikaiClient client({}, QStringLiteral("http://127.0.0.1:1"));
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the hosted companion fixture.");
    toggle->click();
    const QUrl base(link->text());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);
    const auto historyUrl = base.resolved(QUrl(QStringLiteral("api/history?ref=older-title")));
    const auto mutation = base.resolved(QUrl(QStringLiteral("api/history-action")));
    const auto post = [&](const QJsonObject& action) {
        return get(browser, mutation, true, true, {}, {}, QJsonDocument(action).toJson(QJsonDocument::Compact));
    };
    QCOMPARE(get(browser, base.resolved(QUrl(QStringLiteral("api/history?limit=100&page=1")))).object()
        .value(QStringLiteral("total")).toInt(), 106);
    const auto olderPage = get(browser, base.resolved(QUrl(QStringLiteral("api/history?limit=100&page=2")))).object();
    QCOMPARE(olderPage.value(QStringLiteral("entries")).toArray().size(), 6);
    QCOMPARE(olderPage.value(QStringLiteral("pages")).toInt(), 2);
    QCOMPARE(get(browser, historyUrl).object().value(QStringLiteral("history")).toObject()
        .value(QStringLiteral("offsets")).toObject().value(QStringLiteral("2")).toDouble(), 80.0);
    const QJsonObject watched{{QStringLiteral("action"), QStringLiteral("watched")},
        {QStringLiteral("ref"), QStringLiteral("older-title")}, {QStringLiteral("episode"), QStringLiteral("2")},
        {QStringLiteral("watched"), true}};
    QCOMPARE(get(browser, mutation).status, 404);
    QCOMPARE(get(browser, mutation, false, true, {}, {}, QJsonDocument(watched).toJson()).status, 403);
    QCOMPARE(get(browser, mutation, true, true, "http://unrelated.invalid", {}, QJsonDocument(watched).toJson()).status, 403);
    QVERIFY(!desktopHistory.isWatched(QStringLiteral("older-title"), QStringLiteral("2")));
    QCOMPARE(desktopHistory.offset(QStringLiteral("older-title"), QStringLiteral("2")), 80.0);
    QCOMPARE(post(watched).status, 200);
    QVERIFY(desktopHistory.isWatched(QStringLiteral("older-title"), QStringLiteral("2")));
    QCOMPARE(desktopHistory.offset(QStringLiteral("older-title"), QStringLiteral("2")), 0.0);
    auto invalid = watched;
    invalid.insert(QStringLiteral("watched"), QStringLiteral("true"));
    QCOMPARE(post(invalid).status, 400);
    invalid = watched;
    invalid.insert(QStringLiteral("path"), QStringLiteral("/not-an-endpoint"));
    QCOMPARE(post(invalid).status, 400);
    QCOMPARE(post({{QStringLiteral("action"), QStringLiteral("reset")}, {QStringLiteral("ref"), QStringLiteral("older-title")},
        {QStringLiteral("episode"), QStringLiteral("2")}}).status, 200);
    QVERIFY(!desktopHistory.isWatched(QStringLiteral("older-title"), QStringLiteral("2")));
    QCOMPARE(desktopHistory.offset(QStringLiteral("older-title"), QStringLiteral("2")), 0.0);
    desktopHistory.setOffset(QStringLiteral("older-title"), QStringLiteral("2"), 95, 300);
    QCOMPARE(get(browser, historyUrl).object().value(QStringLiteral("history")).toObject()
        .value(QStringLiteral("offsets")).toObject().value(QStringLiteral("2")).toDouble(), 95.0);
    QCOMPARE(post({{QStringLiteral("action"), QStringLiteral("remove-title")},
        {QStringLiteral("ref"), QStringLiteral("older-title")}}).status, 200);
    QVERIFY(!desktopHistory.entries().contains(QStringLiteral("older-title")));
    QCOMPARE(post({{QStringLiteral("action"), QStringLiteral("clear")}}).status, 200);
    QVERIFY(desktopHistory.entries().isEmpty());
    // There was never an active media receipt: these are ordinary library edits.
    QCOMPARE(get(browser, base.resolved(QUrl(QStringLiteral("api/state?id=inactive")))).status, 404);
    toggle->click();
}

void TestCompanion::fixedApiAdaptersValidateAndForward() {
    struct Request { QByteArray method; QUrl url; QJsonObject body; };
    QList<Request> forwarded;
    QTcpServer upstream;
    QVERIFY(upstream.listen(QHostAddress::LocalHost));
    connect(&upstream, &QTcpServer::newConnection, this, [&] {
        while (upstream.hasPendingConnections()) {
            auto* socket = upstream.nextPendingConnection();
            const auto bytes = std::make_shared<QByteArray>();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket, bytes] {
                *bytes += socket->readAll();
                const auto headerEnd = bytes->indexOf("\r\n\r\n");
                if (headerEnd < 0) return;
                int length = 0;
                for (const auto& line : bytes->first(headerEnd).split('\n'))
                    if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
                if (bytes->size() < headerEnd + 4 + length) return;
                const auto parts = bytes->split('\n').first().split(' ');
                const Request received{parts.value(0), QUrl::fromEncoded(parts.value(1)),
                    QJsonDocument::fromJson(bytes->mid(headerEnd + 4, length)).object()};
                forwarded.append(received);
                QJsonObject payload{{QStringLiteral("ok"), true}};
                if (received.url.path() == QLatin1String("/anime")) {
                    payload.insert(QStringLiteral("result"), QJsonArray{});
                    payload.insert(QStringLiteral("page"), 1);
                    payload.insert(QStringLiteral("pages"), 1);
                } else if (received.url.path() == QLatin1String("/me/list")) {
                    payload.insert(QStringLiteral("result"), QJsonArray{QJsonObject{{QStringLiteral("ref"), QStringLiteral("sample")},
                        {QStringLiteral("status"), QStringLiteral("watching")}, {QStringLiteral("apiKey"), QStringLiteral("never-export-fixture-key")}}});
                    payload.insert(QStringLiteral("page"), 2);
                    payload.insert(QStringLiteral("pages"), 3);
                    payload.insert(QStringLiteral("total"), 15);
                } else payload.insert(QStringLiteral("result"), received.body.isEmpty()
                    ? QJsonObject{{QStringLiteral("accepted"), true}} : received.body);
                const auto body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        }
    });
    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"),
        QStringLiteral("http://127.0.0.1:%1").arg(upstream.serverPort()));
    const auto drain = qScopeGuard([] {
        const auto done = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([done] { *done = true; });
        QElapsedTimer deadline; deadline.start();
        while (!*done && deadline.elapsed() < 7000) QTest::qWait(5);
        QVERIFY2(*done, "API fixture workers must retire before their borrowed client");
    });
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the hosted companion fixture.");
    toggle->click();
    const QUrl base(link->text());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);
    const auto filtered = base.resolved(QUrl(QStringLiteral("api/search?q=&genres=Action,Comedy&genres=Drama&tags=School&formats=TV&yearFrom=2020&yearTo=2026&licensed=false&licenseHolders=Fixture&page=1&limit=7&sort=year&order=desc")));
    QCOMPARE(get(browser, filtered).status, 200);
    QCOMPARE(forwarded.size(), 1);
    QCOMPARE(forwarded.last().url.path(), QStringLiteral("/anime"));
    const QUrlQuery query(forwarded.last().url);
    QCOMPARE(query.queryItemValue(QStringLiteral("genres")), QStringLiteral("Action,Comedy,Drama"));
    QCOMPARE(query.queryItemValue(QStringLiteral("tags")), QStringLiteral("School"));
    QCOMPARE(query.queryItemValue(QStringLiteral("formats")), QStringLiteral("TV"));
    QCOMPARE(query.queryItemValue(QStringLiteral("yearFrom")), QStringLiteral("2020"));
    QCOMPARE(query.queryItemValue(QStringLiteral("yearTo")), QStringLiteral("2026"));
    QCOMPARE(query.queryItemValue(QStringLiteral("hasUaLicense")), QStringLiteral("false"));
    QCOMPARE(query.queryItemValue(QStringLiteral("licensedBy")), QStringLiteral("Fixture"));
    QVERIFY(!query.hasQueryItem(QStringLiteral("licensed")));
    QVERIFY(!query.hasQueryItem(QStringLiteral("licenseHolders")));
    QCOMPARE(query.queryItemValue(QStringLiteral("limit")), QStringLiteral("7"));
    QCOMPARE(query.queryItemValue(QStringLiteral("sort")), QStringLiteral("year"));
    const auto list = get(browser, base.resolved(QUrl(QStringLiteral("api/account?section=list&page=2&limit=7"))));
    QCOMPARE(list.status, 200);
    QCOMPARE(forwarded.last().url.path(), QStringLiteral("/me/list"));
    QCOMPARE(list.object().value(QStringLiteral("page")).toInt(), 2);
    QCOMPARE(list.object().value(QStringLiteral("items")).toArray().size(), 1);
    QVERIFY(!list.body.contains("never-export-fixture-key"));
    QVERIFY(!list.body.contains("fixture-private-key"));
    const auto mutation = base.resolved(QUrl(QStringLiteral("api/account-action")));
    const auto post = [&](const QJsonObject& request) {
        return get(browser, mutation, true, true, {}, {}, QJsonDocument(request).toJson(QJsonDocument::Compact));
    };
    const QJsonObject values{{QStringLiteral("status"), QStringLiteral("watching")},
        {QStringLiteral("episodes"), 3}, {QStringLiteral("score"), 7.5},
        {QStringLiteral("note"), QStringLiteral("A fixture note")}, {QStringLiteral("startedAt"), QStringLiteral("2026-12-01")}};
    const QJsonObject action{{QStringLiteral("action"), QStringLiteral("list.put")},
        {QStringLiteral("ref"), QStringLiteral("sample")}, {QStringLiteral("payload"), values}};
    QCOMPARE(post(action).status, 200);
    QCOMPARE(forwarded.last().method, QByteArray("PUT"));
    QCOMPARE(forwarded.last().url.path(), QStringLiteral("/me/list/sample"));
    QCOMPARE(forwarded.last().body, values);
    QCOMPARE(post({{QStringLiteral("action"), QStringLiteral("collection.add")}, {QStringLiteral("id"), QStringLiteral("42")},
        {QStringLiteral("ref"), QStringLiteral("sample")}, {QStringLiteral("payload"), QJsonObject{{QStringLiteral("position"), 2}}}}).status, 200);
    QCOMPARE(forwarded.last().method, QByteArray("PUT"));
    QCOMPARE(forwarded.last().url.path(), QStringLiteral("/me/collections/42/anime/sample"));
    const int acceptedCount = forwarded.size();
    auto invalid = action;
    invalid.insert(QStringLiteral("action"), QStringLiteral("auth.revoke"));
    QCOMPARE(post(invalid).status, 400);
    invalid = action;
    invalid.insert(QStringLiteral("url"), QStringLiteral("https://unrelated.invalid/"));
    QCOMPARE(post(invalid).status, 400);
    invalid = action;
    auto invalidPayload = values;
    invalidPayload.insert(QStringLiteral("apiKey"), QStringLiteral("not-allowed"));
    invalid.insert(QStringLiteral("payload"), invalidPayload);
    QCOMPARE(post(invalid).status, 400);
    invalidPayload = values;
    invalidPayload.insert(QStringLiteral("score"), 11);
    invalid.insert(QStringLiteral("payload"), invalidPayload);
    QCOMPARE(post(invalid).status, 400);
    QCOMPARE(get(browser, mutation).status, 404);
    QCOMPARE(get(browser, mutation, false, true, {}, {}, QJsonDocument(action).toJson()).status, 403);
    QCOMPARE(get(browser, mutation, true, true, "http://unrelated.invalid", {}, QJsonDocument(action).toJson()).status, 403);
    QCOMPARE(get(browser, base.resolved(QUrl(QStringLiteral("api/account?section=arbitrary")))).status, 400);
    QCOMPARE(get(browser, base.resolved(QUrl(QStringLiteral("api/search?genres=Action&limit=61")))).status, 400);
    QCOMPARE(get(browser, base.resolved(QUrl(QStringLiteral("api/search?target=https://unrelated.invalid")))).status, 400);
    QCOMPARE(forwarded.size(), acceptedCount);
    toggle->click();
}

void TestCompanion::directSharingAndWebRetireIndependently() {
    namespace cast = mplayer::cast;
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");
    QVERIFY(!cast::CastDialog::hasPendingPreparations());
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const auto input = files.filePath(QStringLiteral("handoff.mp4"));
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
        QStringLiteral("testsrc2=size=160x96:rate=24"), QStringLiteral("-t"), QStringLiteral("30"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"),
        QStringLiteral("ultrafast"), QStringLiteral("-threads"), QStringLiteral("1"),
        QStringLiteral("-g"), QStringLiteral("48"), QStringLiteral("-pix_fmt"),
        QStringLiteral("yuv420p"), QStringLiteral("-movflags"), QStringLiteral("+faststart"), input});
    QVERIFY(generate.waitForFinished(12000));
    QCOMPARE(generate.exitCode(), 0);

    // These are real independent delivery paths. The local HTTP source avoids
    // accounts, remote providers, signed URLs and an installed neural runtime.
    // CPU encoding keeps both producers alive for cancellation/retirement; this
    // contract is not evidence about neural concurrency or GPU capacity.
    cast::LanMediaSession upstream;
    QVERIFY(upstream.start(QHostAddress::LocalHost, input, nullptr));
    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"),
        QStringLiteral("http://127.0.0.1:9"));
    std::unique_ptr<cast::CastDialog> direct;
    std::unique_ptr<mikai::app::CompanionSession> web;
    const auto cleanup = qScopeGuard([&] {
        direct.reset();
        web.reset();
        cast::CastDialog::cancelPendingPreparations();
        const auto drained = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([drained] { *drained = true; });
        QElapsedTimer clock;
        clock.start();
        while ((!*drained || cast::CastDialog::hasPendingPreparations()) && clock.elapsed() < 7000)
            QTest::qWait(5);
        QVERIFY2(*drained && !cast::CastDialog::hasPendingPreparations(),
            "Both delivery paths must retire before their source and client are destroyed");
    });
    cast::Source source{upstream.mediaUrl().toString(), QStringLiteral("Owned handoff fixture"), 30.0};
    source.videoEncoder = cast::VideoEncoder::Cpu;
    source.streamEncoding.cpuThreads = 1;
    direct = std::make_unique<cast::CastDialog>(source, nullptr);
    auto* network = direct->findChild<QComboBox*>(QStringLiteral("castNetwork"));
    QVERIFY(network);
    if (!network->count()) QSKIP("No eligible private IPv4 interface is available.");
    QPushButton* ipad = nullptr;
    for (auto* button : direct->findChildren<QPushButton*>())
        if (button->accessibleName() == QLatin1String("iPad")) ipad = button;
    QVERIFY(ipad);
    ipad->click();
    auto* mode = direct->findChild<QComboBox*>(QStringLiteral("castVideoMode"));
    QVERIFY(mode);
    const int compatible = mode->findData(int(cast::VideoMode::Compatible));
    QVERIFY(compatible >= 0);
    mode->setCurrentIndex(compatible);
    auto* directStart = direct->findChild<QPushButton*>(QStringLiteral("castPrimary"));
    auto* directStop = direct->findChild<QPushButton*>(QStringLiteral("castStop"));
    auto* directLink = direct->findChild<QLineEdit*>(QStringLiteral("castPlaybackLink"));
    QVERIFY(directStart && directStop && directLink);
    QVERIFY(directStart->isEnabled());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);

    web = std::make_unique<mikai::app::CompanionSession>(client, nullptr);
    auto* toggle = web->findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* webLink = web->findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && webLink && toggle->isEnabled());
    toggle->click();
    QUrl origin(webLink->text());
    QVERIFY(!origin.isEmpty());
    const auto play = [&](const QString& id, const QString& previous = QString()) {
        QJsonObject payload{{QStringLiteral("schema"), QStringLiteral("mikai.companion.play/2")},
            {QStringLiteral("requestId"), id}, {QStringLiteral("previous"), previous},
            {QStringLiteral("source"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("direct")},
                {QStringLiteral("url"), upstream.mediaUrl().toString()}}},
            {QStringLiteral("processing"), cast::processingSelectionToJson({})},
            {QStringLiteral("videoEncoder"), QStringLiteral("cpu")},
            {QStringLiteral("streamEncoding"), cast::streamEncodingToJson(source.streamEncoding)}};
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/play"))), true, true, {}, {},
            QJsonDocument(payload).toJson(QJsonDocument::Compact));
    };
    const auto state = [&](const QString& id) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/state?id=") + id)));
    };
    const auto stop = [&](const QString& id) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true);
    };
    // Start Web while direct preparation has not published its first segment.
    directStart->click();
    QVERIFY(cast::CastDialog::hasPendingPreparations());
    QVERIFY(directLink->text().isEmpty());
    const QString firstId = QStringLiteral("c1111111111111111111111111111111");
    const auto first = play(firstId);
    QCOMPARE(first.status, 202);
    QTRY_VERIFY_WITH_TIMEOUT(!directLink->text().isEmpty(), 9000);
    QVERIFY(cast::CastDialog::hasPendingPreparations());
    const QUrl firstDirect(directLink->text());
    const auto directManifest = get(browser, firstDirect.resolved(QUrl(QStringLiteral("media.m3u8"))), false);
    QCOMPARE(directManifest.status, 200);
    QVERIFY(directManifest.body.startsWith("#EXTM3U"));
    QVERIFY(!directManifest.body.contains("#EXT-X-ENDLIST"));
    QJsonObject progress;
    QTRY_VERIFY_WITH_TIMEOUT(
        ((progress = state(firstId).object()).value(QStringLiteral("ready")).toBool() ||
        !progress.value(QStringLiteral("error")).toString().isEmpty()), 10000);
    QVERIFY2(progress.value(QStringLiteral("ready")).toBool(),
        qPrintable(progress.value(QStringLiteral("error")).toString()));
    const QUrl firstWeb(progress.value(QStringLiteral("url")).toString());
    QVERIFY(get(browser, firstWeb, false).body.startsWith("#EXTM3U"));
    QCOMPARE(get(browser, firstDirect, false).status, 200);

    // A direct source opened through Web still belongs to its original tab.
    // Missing ownership is an explicit rejection, not a global native lock.
    const QString replacementId = QStringLiteral("c2222222222222222222222222222222");
    const auto contender = play(replacementId);
    QCOMPARE(contender.status, 409);
    QCOMPARE(contender.object().value(QStringLiteral("error")).toString(), QStringLiteral("busy"));
    QCOMPARE(state(firstId).object().value(QStringLiteral("url")).toString(), firstWeb.toString());
    QCOMPARE(play(replacementId, firstId).status, 202);
    QCOMPARE(state(firstId).status, 404);
    QVERIFY(get(browser, firstWeb, false).status != 200);
    QCOMPARE(stop(replacementId).status, 200);
    QCOMPARE(play(replacementId, firstId).status, 410);
    QCOMPARE(get(browser, firstDirect, false).status, 200);

    directStop->click();
    QVERIFY(get(browser, firstDirect, false).status != 200);
    QTRY_VERIFY_WITH_TIMEOUT(!cast::CastDialog::hasPendingPreparations(), 5000);
    QTRY_VERIFY(directStart->isEnabled());
    directStart->click();
    QTRY_VERIFY_WITH_TIMEOUT(!directLink->text().isEmpty(), 9000);
    const QUrl secondDirect(directLink->text());
    QVERIFY(secondDirect != firstDirect);
    QVERIFY(cast::CastDialog::hasPendingPreparations());

    // Retiring callbacks from canceled work must not poison a restarted Web
    // listener's request count, owner, or later successful publication.
    const QString pendingId = QStringLiteral("c3333333333333333333333333333333");
    QCOMPARE(play(pendingId).status, 202);
    const QUrl oldOrigin = origin;
    toggle->click();
    toggle->click();
    origin = QUrl(webLink->text());
    QVERIFY(origin != oldOrigin);
    QVERIFY(get(browser, oldOrigin, false).status != 200);
    const QString finalId = QStringLiteral("c4444444444444444444444444444444");
    QCOMPARE(play(finalId).status, 202);
    QTRY_VERIFY_WITH_TIMEOUT(
        ((progress = state(finalId).object()).value(QStringLiteral("ready")).toBool() ||
        !progress.value(QStringLiteral("error")).toString().isEmpty()), 10000);
    QVERIFY2(progress.value(QStringLiteral("ready")).toBool(),
        qPrintable(progress.value(QStringLiteral("error")).toString()));
    QCOMPARE(state(pendingId).status, 404);
    QCOMPARE(get(browser, secondDirect, false).status, 200);
    const QUrl finalWeb(progress.value(QStringLiteral("url")).toString());
    direct.reset();
    QTRY_VERIFY_WITH_TIMEOUT(!cast::CastDialog::hasPendingPreparations(), 5000);
    QVERIFY(get(browser, secondDirect, false).status != 200);
    QCOMPARE(get(browser, finalWeb, false).status, 200);
    QCOMPARE(state(finalId).object().value(QStringLiteral("ready")).toBool(), true);
    QCOMPARE(stop(finalId).status, 200);
    QCOMPARE(state(finalId).status, 404);
    QVERIFY(get(browser, finalWeb, false).status != 200);
}

void TestCompanion::activePlaybackRecoveryIsExplicitAndGenerationSafe() {
    // Keep the catalogue response pending so this contract has a healthy,
    // cancelable producer without starting an encoder or requiring a GPU.
    QTcpServer upstream;
    QVERIFY(upstream.listen(QHostAddress::LocalHost));
    int received = 0;
    connect(&upstream, &QTcpServer::newConnection, this, [&] {
        while (upstream.hasPendingConnections()) {
            auto* socket = upstream.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (socket->property("recorded").toBool() ||
                    !socket->peek(8192).contains("\r\n\r\n")) return;
                socket->setProperty("recorded", true);
                socket->readAll();
                ++received;
            });
        }
    });
    const auto upstreamUrl = QStringLiteral("http://127.0.0.1:%1").arg(upstream.serverPort());
    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"), upstreamUrl);
    const auto drain = qScopeGuard([] {
        const auto done = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([done] { *done = true; });
        QElapsedTimer deadline;
        deadline.start();
        while (!*done && deadline.elapsed() < 7000) QTest::qWait(5);
        QVERIFY2(*done, "Recovery workers must drain before their borrowed client is destroyed");
    });
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the recovery fixture.");
    toggle->click();
    QUrl origin(link->text());
    QVERIFY(origin.isValid() && !origin.isEmpty());
    const auto endpoint = [&](const QString& name) { return origin.resolved(QUrl(QStringLiteral("api/") + name)); };
    const auto playUrl = [&](const QString& id, const QString& previous = QString()) {
        QUrl url = endpoint(QStringLiteral("play"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("ref"), QStringLiteral("sample"));
        query.addQueryItem(QStringLiteral("release"), QStringLiteral("release-1"));
        query.addQueryItem(QStringLiteral("episode"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("height"), QStringLiteral("720"));
        query.addQueryItem(QStringLiteral("requestId"), id);
        if (!previous.isEmpty()) query.addQueryItem(QStringLiteral("previous"), previous);
        url.setQuery(query);
        return url;
    };
    const auto play = [&](QNetworkAccessManager& browser, const QString& id, const QString& previous = QString()) {
        return get(browser, playUrl(id, previous), true, true);
    };
    auto owner = std::make_unique<QNetworkAccessManager>();
    owner->setProxy(QNetworkProxy::NoProxy);
    const auto inactive = get(*owner, endpoint(QStringLiteral("active-playback")));
    QCOMPARE(inactive.status, 200);
    QCOMPARE(inactive.object().value(QStringLiteral("schema")).toString(), QStringLiteral("mikai.companion.active-playback/1"));
    QCOMPARE(inactive.object().value(QStringLiteral("active")).toBool(), false);
    QCOMPARE(inactive.object().size(), 2);
    const QString firstId = QStringLiteral("d1111111111111111111111111111111");
    QCOMPARE(play(*owner, firstId).status, 202);
    QTRY_COMPARE_WITH_TIMEOUT(received, 1, 5000);
    owner.reset(); // The original client has gone away without issuing Stop.

    QNetworkAccessManager reopened;
    reopened.setProxy(QNetworkProxy::NoProxy);
    const auto active = [&] { return get(reopened, endpoint(QStringLiteral("active-playback"))); };
    const auto state = [&](const QString& id) { return get(reopened, endpoint(QStringLiteral("state?id=") + id)); };
    const auto bodyFor = [](const QString& token) {
        return QJsonDocument(QJsonObject{{QStringLiteral("recoveryToken"), token}}).toJson(QJsonDocument::Compact);
    };
    const auto cancel = [&](const QString& token) {
        return get(reopened, endpoint(QStringLiteral("stop-active")), true, true, {}, {}, bodyFor(token));
    };
    const auto first = active();
    QCOMPARE(first.status, 200);
    const auto firstSnapshot = first.object();
    QCOMPARE(firstSnapshot.size(), 6);
    QCOMPARE(firstSnapshot.value(QStringLiteral("active")).toBool(), true);
    QCOMPARE(firstSnapshot.value(QStringLiteral("ready")).toBool(), false);
    QCOMPARE(firstSnapshot.value(QStringLiteral("finished")).toBool(), false);
    QVERIFY(firstSnapshot.value(QStringLiteral("title")).isString());
    QVERIFY(firstSnapshot.value(QStringLiteral("title")).toString().size() <= 300);
    const auto firstToken = firstSnapshot.value(QStringLiteral("recoveryToken")).toString();
    QVERIFY(QRegularExpression(QStringLiteral("\\A[0-9a-f]{32}\\z")).match(firstToken).hasMatch());
    QVERIFY(firstToken != firstId);
    QVERIFY(!first.body.contains(firstId.toUtf8()));
    QVERIFY(!first.body.contains(upstreamUrl.toUtf8()));
    QVERIFY(!first.body.contains("fixture-private-key"));
    QVERIFY(!first.body.contains("source") && !first.body.contains("url") && !first.body.contains("path"));

    const QString nextId = QStringLiteral("d2222222222222222222222222222222");
    const auto contender = play(reopened, nextId);
    QCOMPARE(contender.status, 409);
    QCOMPARE(contender.object().value(QStringLiteral("error")).toString(), QStringLiteral("busy"));
    QCOMPARE(state(firstId).status, 200);
    // Knowing the recovery token does not confer normal replacement ownership.
    QCOMPARE(play(reopened, nextId, firstToken).status, 409);

    const auto activeUrl = endpoint(QStringLiteral("active-playback"));
    const auto stopUrl = endpoint(QStringLiteral("stop-active"));
    QCOMPARE(get(reopened, activeUrl, false).status, 403);
    QCOMPARE(get(reopened, activeUrl, true, false, "http://example.invalid").status, 403);
    QCOMPARE(get(reopened, activeUrl, true, false, {}, "example.invalid").status, 400);
    QCOMPARE(get(reopened, activeUrl, true, true).status, 404);
    QCOMPARE(get(reopened, endpoint(QStringLiteral("active-playback?unexpected=1"))).status, 400);
    QCOMPARE(get(reopened, stopUrl).status, 404);
    QCOMPARE(get(reopened, stopUrl, false, true, {}, {}, bodyFor(firstToken)).status, 403);
    QCOMPARE(get(reopened, stopUrl, true, true, "http://example.invalid", {}, bodyFor(firstToken)).status, 403);
    QCOMPARE(get(reopened, stopUrl, true, true, {}, "example.invalid", bodyFor(firstToken)).status, 400);
    QCOMPARE(get(reopened, endpoint(QStringLiteral("stop-active?unexpected=1")), true, true, {}, {}, bodyFor(firstToken)).status, 400);
    for (const QByteArray& bad : {QByteArray(), QByteArray("{}"), QByteArray("[]"),
            QByteArray("{\"recoveryToken\":null}"), QByteArray("{\"recoveryToken\":\"bad\"}"),
            QByteArray("{\"recoveryToken\":\"") + firstToken.toUtf8() + "\",\"force\":true}"}) {
        QCOMPARE(get(reopened, stopUrl, true, true, {}, {}, bad).status, 400);
    }
    const auto unknown = cancel(QString(32, QLatin1Char('f')));
    QCOMPARE(unknown.status, 409);
    QCOMPARE(unknown.object().value(QStringLiteral("error")).toString(), QStringLiteral("recoveryChanged"));
    QCOMPARE(active().object().value(QStringLiteral("recoveryToken")).toString(), firstToken);
    QCOMPARE(state(firstId).status, 200);

    // A page may inspect A just before its actual owner replaces it with B.
    // Its old confirmation must never stop B.
    QCOMPARE(play(reopened, nextId, firstId).status, 202);
    QTRY_COMPARE_WITH_TIMEOUT(received, 2, 5000);
    const auto nextToken = active().object().value(QStringLiteral("recoveryToken")).toString();
    QVERIFY(!nextToken.isEmpty() && nextToken != firstToken);
    const auto stale = cancel(firstToken);
    QCOMPARE(stale.status, 409);
    QCOMPARE(stale.object().value(QStringLiteral("error")).toString(), QStringLiteral("recoveryChanged"));
    QCOMPARE(state(nextId).status, 200);

    const auto stopped = cancel(nextToken);
    QCOMPARE(stopped.status, 200);
    QCOMPARE(stopped.object(), (QJsonObject{{QStringLiteral("stopped"), true}}));
    QCOMPARE(state(nextId).status, 404);
    QCOMPARE(active().object().value(QStringLiteral("active")).toBool(), false);
    QCOMPARE(cancel(nextToken).status, 200);
    QCOMPARE(play(reopened, nextId).status, 410); // Delayed original POST stays canceled.

    const QString finalId = QStringLiteral("d3333333333333333333333333333333");
    QCOMPARE(play(reopened, finalId).status, 202);
    QTRY_COMPARE_WITH_TIMEOUT(received, 3, 5000);
    const auto finalToken = active().object().value(QStringLiteral("recoveryToken")).toString();
    QVERIFY(finalToken != nextToken && finalToken != firstToken);
    const auto repeated = cancel(nextToken); // Lost response retry while C is active.
    QCOMPARE(repeated.status, 200);
    QCOMPARE(repeated.object().value(QStringLiteral("stopped")).toBool(), true);
    QCOMPARE(state(finalId).status, 200);
    QCOMPARE(active().object().value(QStringLiteral("recoveryToken")).toString(), finalToken);
    QCOMPARE(cancel(firstToken).status, 409);
    QCOMPARE(state(finalId).status, 200);
    // Hold completion delivery while a real replacement and recovery are in
    // flight. This reproduces pending retirement deterministically, without
    // sleeps, a production hook, or assuming a network cancellation duration.
    class CompletionHold final : public QObject {
    public:
        bool holding = true;
        QList<QEventLoop*> loops;
        void release() {
            holding = false;
            for (auto* loop : loops) loop->quit();
        }
        bool eventFilter(QObject* receiver, QEvent* event) override {
            if (!holding || event->type() != QEvent::MetaCall ||
                !QString::fromLatin1(receiver->metaObject()->className()).endsWith(
                    QLatin1String("Runner::Dispatcher"))) return false;
            QEventLoop loop;
            loops.append(&loop);
            loop.exec();
            loops.removeOne(&loop);
            return false;
        }
    } hold;
    QEventLoop sequence;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    bool timedOut = false;
    QList<QPointer<QNetworkReply>> replies;
    const auto release = [&] {
        hold.release();
        sequence.quit();
    };
    connect(&watchdog, &QTimer::timeout, &sequence, [&] {
        timedOut = true;
        release();
    });
    qApp->installEventFilter(&hold);
    const auto releaseHold = qScopeGuard([&] {
        hold.release();
        qApp->removeEventFilter(&hold);
        for (const auto& reply : replies) if (reply) {
            QObject::disconnect(reply, nullptr, &sequence, nullptr);
            if (!reply->isFinished()) reply->abort();
            reply->deleteLater();
        }
    });
    const auto send = [&](const QUrl& url, bool post, const QByteArray& body,
                          std::function<void(Response)> completed) {
        QNetworkRequest request(url);
        request.setTransferTimeout(4000);
        request.setRawHeader("X-Mikai-Companion", "1");
        if (post) request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        auto* reply = post ? reopened.post(request, body) : reopened.get(request);
        replies.append(reply);
        connect(reply, &QNetworkReply::finished, &sequence, [reply, completed = std::move(completed)] {
            const Response response{reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll()};
            reply->deleteLater();
            completed(response);
        });
    };
    const QString heldId = QStringLiteral("d4444444444444444444444444444444");
    const QString retryId = QStringLiteral("d5555555555555555555555555555555");
    Response replacement, foreign, recovery, retiring;
    send(playUrl(heldId, finalId), true, {}, [&](Response result) {
        replacement = std::move(result);
        if (replacement.status != 202) { release(); return; }
        send(endpoint(QStringLiteral("active-playback")), false, {}, [&](Response snapshot) {
            const auto token = snapshot.object().value(QStringLiteral("recoveryToken")).toString();
            if (snapshot.status != 200 || token.isEmpty()) { release(); return; }
            send(playUrl(retryId), true, {}, [&, token](Response contenderResult) {
                foreign = std::move(contenderResult);
                send(endpoint(QStringLiteral("stop-active")), true, bodyFor(token), [&](Response stopResult) {
                    recovery = std::move(stopResult);
                    send(playUrl(retryId), true, {}, [&](Response retryResult) {
                        retiring = std::move(retryResult);
                        release();
                    });
                });
            });
        });
    });
    watchdog.start(6500);
    sequence.exec();
    watchdog.stop();
    hold.release();
    qApp->removeEventFilter(&hold);
    QVERIFY2(!timedOut, "The held-retirement HTTP sequence must finish inside its watchdog");
    QCOMPARE(replacement.status, 202);
    QCOMPARE(foreign.status, 409);
    QCOMPARE(foreign.object().value(QStringLiteral("error")).toString(), QStringLiteral("busy"));
    QCOMPARE(recovery.status, 200);
    QCOMPARE(recovery.object().value(QStringLiteral("stopped")).toBool(), true);
    QCOMPARE(retiring.status, 409);
    QCOMPARE(retiring.object().value(QStringLiteral("error")).toString(), QStringLiteral("retiring"));
    QCOMPARE(active().object().value(QStringLiteral("active")).toBool(), false);
    Response retried;
    QTRY_VERIFY_WITH_TIMEOUT(((retried = play(reopened, retryId)).status == 202), 5000);
    QCOMPARE(retried.object().value(QStringLiteral("id")).toString(), retryId);
    QCOMPARE(state(retryId).status, 200);
    QCOMPARE(cancel(active().object().value(QStringLiteral("recoveryToken")).toString()).status, 200);
    QCOMPARE(state(retryId).status, 404);

    toggle->click();
    toggle->click();
    origin = QUrl(link->text());
    QCOMPARE(active().object().value(QStringLiteral("active")).toBool(), false);
    QCOMPARE(cancel(nextToken).status, 409); // A new listener does not inherit recovery tokens.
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

    const auto mediaUrl = base + QStringLiteral("/fixture.mp4");
    const auto catalogue = QByteArray(R"({"ok":true,"result":{"licensed":false,"releases":[
        {"id":"release-1","isCollab":false,"teams":[{"name":"Fixture dub"}],"episodes":[
            {"number":1,"sources":[{"embedUrl":")") + mediaUrl.toUtf8() +
        R"("}]},{"number":2,"sources":[{"provider":"moon","embedUrl":")" + mediaUrl.toUtf8() +
        R"("}]}]},{"id":"other-dub","isCollab":false,"teams":[{"name":"Other dub"}],"episodes":[
            {"number":1,"sources":[{"provider":"direct","embedUrl":")" + mediaUrl.toUtf8() + R"("}]}]}]}})";
    const auto releases = mikai::backend::parsePlayer(QJsonDocument::fromJson(catalogue).object()
        .value(QStringLiteral("result")).toObject()).releases;
    QCOMPARE(releases.size(), 2);
    const auto checkHandoff = [&](const QJsonObject& state, const QString& episode) {
        using namespace mikai::app::selection;
        SelectionInput input;
        input.releases = releases;
        input.sharedReleaseId = QStringLiteral("release-1");
        input.sharedProvider = state.value(QStringLiteral("sourceProvider")).toString();
        input.sharedEpisode = episode;
        input.sharedTimeSec = 4;
        QCOMPARE(input.sharedProvider, QStringLiteral("direct"));
        const auto handoff = resolve(input);
        QVERIFY(handoff.valid);
        QCOMPARE(handoff.releaseIndex, 0);
        QCOMPARE(handoff.episodeNumber, episode);
        QCOMPARE(handoff.startTimeSec.value_or(-1), 4);
        QCOMPARE(input.releases[handoff.releaseIndex].episodes[handoff.episodeIndex]
            .sources[handoff.sourceIndex].embed_url, mediaUrl);

        // The other dub can still play episode 1 on this provider, but must
        // not be chosen for an exact-release handoff after that source vanishes.
        input.releases[handoff.releaseIndex].episodes[handoff.episodeIndex].sources.clear();
        QVERIFY(!resolve(input).valid);
    };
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
                    body = catalogue;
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
        checkHandoff(progress, QStringLiteral("1"));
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
        QTRY_VERIFY_WITH_TIMEOUT((progress = get(browser, state).object()).value(QStringLiteral("finished")).toBool(), 5000);
        const auto sourceDuration = progress.value(QStringLiteral("producer")).toObject()
            .value(QStringLiteral("sourceDurationSeconds")).toDouble();
        QVERIFY(sourceDuration > 0);
        const auto ref = QStringLiteral("sample");
        mikai::app::WatchHistory history;
        const auto cleanHistory = qScopeGuard([&] { history.removeTitle(ref); });
        history.setOffset(ref, QStringLiteral("1"), 40, 120);
        QSignalSpy historyChanges(&sharing, &mikai::app::CompanionSession::watchHistoryChanged);
        const auto completion = first.resolved(QUrl(QStringLiteral("api/progress?id=") + id +
            QStringLiteral("&finished=1&position=") + QString::number(sourceDuration)));
        const auto written = get(browser, completion, true, true);
        QCOMPARE(written.status, 200);
        QCOMPARE(written.object().value(QStringLiteral("episode")).toString(), QStringLiteral("1"));
        QVERIFY(history.isWatched(ref, QStringLiteral("1")));
        QCOMPARE(history.offset(ref, QStringLiteral("1")), 0.0);
        // Replaying an accepted completion after a response was lost must not
        // override a newer desktop choice, even before the Web receipt stops.
        history.setCurrent(ref, QStringLiteral("2"));
        const auto retry = get(browser, completion, true, true);
        QCOMPARE(retry.status, 200);
        const auto retriedHistory = retry.object().value(QStringLiteral("history")).toObject();
        QVERIFY(retriedHistory.value(QStringLiteral("watched")).toArray().contains(QJsonValue(QStringLiteral("1"))));
        QCOMPARE(retriedHistory.value(QStringLiteral("current")).toString(), QStringLiteral("2"));
        QCOMPARE(historyChanges.size(), 1);
        QCOMPARE(get(browser, play, true, true).status, 409);
        QCOMPARE(get(browser, first.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true).status, 200);
        QCOMPARE(get(browser, state).status, 404);
        QVERIFY(get(browser, playlist, false).status != 200);
        QCOMPARE(get(browser, completion, true, true).status, 404);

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
        const auto replacement = first.resolved(QUrl(QStringLiteral(
            "api/play?ref=sample&release=release-1&episode=2&height=1080&previous=") + secondId));
        const auto replaced = get(browser, replacement, true, true);
        QCOMPARE(replaced.status, 202);
        QCOMPARE(get(browser, secondState).status, 404);
        const auto replacementState = first.resolved(QUrl(QStringLiteral("api/state?id=") +
            replaced.object().value(QStringLiteral("id")).toString()));
        QTRY_VERIFY_WITH_TIMEOUT(!(progress = get(browser, replacementState).object())
            .value(QStringLiteral("sourceProvider")).toString().isEmpty(), 5000);
        checkHandoff(progress, QStringLiteral("2"));
        QCOMPARE(get(browser, completion, true, true).status, 404);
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

void TestCompanion::unknownDurationCompletionRequiresFinalEndpoint() {
    const auto ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) QSKIP("External FFmpeg is unavailable.");
    QTemporaryDir files;
    QVERIFY(files.isValid());
    QFile input(files.filePath(QStringLiteral("unknown.mkv")));
    // Live Matroska writes no Segment Duration, but still supplies frame timestamps
    // and a clean EOF. Use the real encoder and the production HLS manifest.
    QProcess generate;
    generate.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
        QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=size=160x96:rate=24"),
        QStringLiteral("-t"), QStringLiteral("9"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-g"), QStringLiteral("48"), QStringLiteral("-live"), QStringLiteral("1"), input.fileName()});
    QVERIFY(generate.waitForFinished(10000));
    QCOMPARE(generate.exitCode(), 0);
    QVERIFY(input.open(QIODevice::ReadOnly));
    const auto clip = input.readAll();
    QVERIFY(clip.size() > 1);

    QTcpServer upstream;
    QVERIFY(upstream.listen(QHostAddress::LocalHost));
    const auto base = QStringLiteral("http://127.0.0.1:%1").arg(upstream.serverPort());
    const auto catalogue = QStringLiteral(R"({"ok":true,"result":{"licensed":false,"releases":[
        {"id":"release-1","isCollab":false,"episodes":[{"number":1,"sources":[{"embedUrl":"%1/unknown.mkv"}]},
        {"number":2,"sources":[{"embedUrl":"%1/broken.mkv"}]}]}]}})").arg(base).toUtf8();
    int sourceRequests = 0;
    QPointer<QTcpSocket> heldInput;
    connect(&upstream, &QTcpServer::newConnection, this, [&] {
        while (upstream.hasPendingConnections()) {
            auto* socket = upstream.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->peek(8192).contains("\r\n\r\n")) return;
                const auto target = QUrl::fromEncoded(socket->readAll().split('\n').first().split(' ').value(1));
                const bool playable = target.path() == QLatin1String("/unknown.mkv");
                const bool broken = target.path() == QLatin1String("/broken.mkv");
                const auto body = playable ? clip : broken ? QByteArray("Not a Matroska file") : catalogue;
                const auto type = playable || broken ? "video/x-matroska" : "application/json";
                socket->write(QByteArray("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: ") + type +
                    "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n");
                // Let ffprobe see a complete input. Hold EOF during encoding so
                // the growing playlist can be tested without a timing race.
                if (playable && ++sourceRequests > 1) {
                    socket->write(body.constData(), body.size() - 1);
                    heldInput = socket;
                    return;
                }
                socket->write(body);
                socket->disconnectFromHost();
            });
        }
    });
    mikai::backend::MikaiClient client(QStringLiteral("fixture-private-key"), base);
    const auto drain = qScopeGuard([] {
        const auto done = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([done] { *done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(*done, 7000);
    });
    mikai::app::CompanionSession sharing(client, nullptr);
    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the hosted companion fixture.");
    toggle->click();
    const QUrl origin(link->text());
    QVERIFY(origin.isValid() && !origin.isEmpty());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);

    const auto ref = QStringLiteral("unknown-endpoint");
    const auto firstEpisode = QStringLiteral("1");
    mikai::app::WatchHistory history;
    const auto cleanHistory = qScopeGuard([&] { history.removeTitle(ref); });
    history.setOffset(ref, firstEpisode, 40, 120);
    QSignalSpy changes(&sharing, &mikai::app::CompanionSession::watchHistoryChanged);
    const auto play = [&](const QString& episode) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/play?ref=") + ref +
            QStringLiteral("&release=release-1&height=1080&episode=") + episode)), true, true);
    };
    const auto state = [&](const QString& id) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/state?id=") + id))).object();
    };
    const auto complete = [&](const QString& id, double position) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/progress?finished=1&id=") + id +
            QStringLiteral("&position=") + QString::number(position))), true, true);
    };
    const auto stop = [&](const QString& id) {
        return get(browser, origin.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true);
    };

    const auto started = play(firstEpisode);
    QCOMPARE(started.status, 202);
    const auto id = started.object().value(QStringLiteral("id")).toString();
    QJsonObject status;
    QTRY_VERIFY_WITH_TIMEOUT((status = state(id)).value(QStringLiteral("ready")).toBool() ||
        status.value(QStringLiteral("finished")).toBool(), 10000);
    QVERIFY2(status.value(QStringLiteral("ready")).toBool(), qPrintable(status.value(QStringLiteral("error")).toString()));
    QVERIFY(!status.value(QStringLiteral("finished")).toBool());
    QVERIFY(heldInput);
    const QUrl manifest(status.value(QStringLiteral("url")).toString());
    const auto growing = get(browser, manifest, false);
    QCOMPARE(growing.status, 200);
    QVERIFY(!growing.body.contains("#EXT-X-ENDLIST"));
    auto producer = status.value(QStringLiteral("producer")).toObject();
    QVERIFY(producer.value(QStringLiteral("sourceDurationSeconds")).isNull());
    const auto growingEnd = producer.value(QStringLiteral("producedUntilSeconds")).toDouble();
    QVERIFY(growingEnd > 0);
    QCOMPARE(complete(id, growingEnd).status, 400);
    QVERIFY(!history.isWatched(ref, firstEpisode));
    QCOMPARE(history.offset(ref, firstEpisode), 40.0);

    heldInput->write(clip.constData() + clip.size() - 1, 1);
    heldInput->disconnectFromHost();
    QTRY_VERIFY_WITH_TIMEOUT((status = state(id)).value(QStringLiteral("finished")).toBool(), 8000);
    QVERIFY2(status.value(QStringLiteral("ready")).toBool(), qPrintable(status.value(QStringLiteral("error")).toString()));
    producer = status.value(QStringLiteral("producer")).toObject();
    QVERIFY(producer.value(QStringLiteral("sourceDurationSeconds")).isNull());
    QVERIFY(producer.value(QStringLiteral("processingComplete")).toBool());
    QVERIFY(get(browser, manifest, false).body.contains("#EXT-X-ENDLIST"));
    const auto end = producer.value(QStringLiteral("producedUntilSeconds")).toDouble();
    QVERIFY(end > 4);
    QCOMPARE(complete(id, end - 4).status, 400);
    QCOMPARE(changes.size(), 0);
    const auto accepted = complete(id, end);
    QCOMPARE(accepted.status, 200);
    QCOMPARE(accepted.object().value(QStringLiteral("episode")).toString(), firstEpisode);
    QVERIFY(history.isWatched(ref, firstEpisode));
    QCOMPARE(history.offset(ref, firstEpisode), 0.0);
    QCOMPARE(complete(id, end).status, 200);
    QCOMPARE(changes.size(), 1);
    QCOMPARE(stop(id).status, 200);
    QCOMPARE(complete(id, end).status, 404);

    const auto secondEpisode = QStringLiteral("2");
    const auto failed = play(secondEpisode);
    QCOMPARE(failed.status, 202);
    const auto failedId = failed.object().value(QStringLiteral("id")).toString();
    QTRY_VERIFY_WITH_TIMEOUT((status = state(failedId)).value(QStringLiteral("finished")).toBool(), 8000);
    QVERIFY(!status.value(QStringLiteral("error")).toString().isEmpty());
    QCOMPARE(complete(failedId, end).status, 400);
    QVERIFY(!history.isWatched(ref, secondEpisode));
    QCOMPARE(changes.size(), 1);
}

void TestCompanion::labelOnlySpecialsSerializeAndResolveAndDesktopRefusalReturnsConflict() {
    QTcpServer upstream;
    QVERIFY(upstream.listen(QHostAddress::LocalHost));
    const auto base = QStringLiteral("http://127.0.0.1:%1").arg(upstream.serverPort());
    QByteArray clip;
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!ffmpeg.isEmpty()) {
        QTemporaryDir files;
        QVERIFY(files.isValid());
        const auto path = files.filePath(QStringLiteral("special.mp4"));
        QProcess makeClip;
        makeClip.start(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
            QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=size=160x96:rate=24"),
            QStringLiteral("-t"), QStringLiteral("4"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-g"), QStringLiteral("24"), QStringLiteral("-movflags"), QStringLiteral("+faststart"), path});
        QVERIFY(makeClip.waitForFinished(10000));
        QFile video(path);
        if (makeClip.exitCode() == 0 && video.open(QIODevice::ReadOnly)) clip = video.readAll();
    }

    const auto mediaUrl = base + QStringLiteral("/special.mp4");
    const auto playerJson = QByteArray(R"({"ok":true,"result":{"licensed":false,"releases":[
        {"id":"release-mixed","isCollab":false,"teams":[{"name":"Mixed Dub"}],"episodes":[
            {"number":1,"sources":[{"provider":"direct","embedUrl":")") + mediaUrl.toUtf8() + R"("}]},
            {"number":null,"label":"Special 1 & OVA","sources":[{"provider":"moon","embedUrl":")" + mediaUrl.toUtf8() + R"("}]},
            {"number":null,"label":"No Source OVA","sources":[]},
            {"number":null,"label":"","sources":[{"provider":"direct","embedUrl":")" + mediaUrl.toUtf8() + R"("}]}
        ]},
        {"id":"release-special-only","isCollab":false,"teams":[{"name":"Special Dub"}],"episodes":[
            {"number":null,"label":"Special 1 & OVA","sources":[
                {"provider":"broken","embedUrl":")" + base.toUtf8() + R"(/missing.mp4"},
                {"provider":"moon","embedUrl":")" + mediaUrl.toUtf8() + R"("}
            ]}
        ]}
    ]}})";

    connect(&upstream, &QTcpServer::newConnection, this, [&] {
        while (upstream.hasPendingConnections()) {
            auto* socket = upstream.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->peek(8192).contains("\r\n\r\n")) return;
                const auto parts = socket->readAll().split('\n').first().split(' ');
                const auto path = QUrl::fromEncoded(parts.value(1)).path();
                QByteArray body;
                QByteArray type = "application/json";
                if (path == QLatin1String("/anime/special-show")) {
                    body = R"({"ok":true,"result":{"ids":{"mikai":"special-show"},"titles":{"ua":"Спецвипуск"},"licensed":false}})";
                } else if (path == QLatin1String("/anime/special-show/player")) {
                    body = playerJson;
                } else if (path == QLatin1String("/special.mp4")) {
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
    const auto drain = qScopeGuard([] {
        const auto done = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([done] { *done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(*done, 7000);
    });
    mikai::app::CompanionSession sharing(client, nullptr);
    bool allowDesktopAction = false;
    QJsonObject lastDesktopAction;
    sharing.setDesktopBridge(
        [] { return QJsonObject{{QStringLiteral("active"), false}}; },
        [&](const QJsonObject& action) {
            lastDesktopAction = action;
            return allowDesktopAction;
        });

    auto* toggle = sharing.findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = sharing.findChild<QLineEdit*>(QStringLiteral("companionLink"));
    QVERIFY(toggle && link);
    if (!toggle->isEnabled()) QSKIP("No private IPv4 interface for the hosted companion fixture.");
    toggle->click();
    const QUrl origin(link->text());
    QNetworkAccessManager browser;
    browser.setProxy(QNetworkProxy::NoProxy);

    // Issue #559: desktop action refusal returns HTTP 409 desktopRejected; acceptance returns 200.
    const QByteArray desktopBody = QJsonDocument(QJsonObject{
        {QStringLiteral("action"), QStringLiteral("title")},
        {QStringLiteral("ref"), QStringLiteral("special-show")}}).toJson(QJsonDocument::Compact);
    const auto rejected = get(browser, origin.resolved(QUrl(QStringLiteral("api/desktop-action"))),
                              true, true, {}, {}, desktopBody);
    QCOMPARE(rejected.status, 409);
    QCOMPARE(rejected.object().value(QStringLiteral("error")).toString(), QStringLiteral("desktopRejected"));
    QCOMPARE(lastDesktopAction.value(QStringLiteral("ref")).toString(), QStringLiteral("special-show"));

    allowDesktopAction = true;
    const auto acceptedAction = get(browser, origin.resolved(QUrl(QStringLiteral("api/desktop-action"))),
                                    true, true, {}, {}, desktopBody);
    QCOMPARE(acceptedAction.status, 200);
    QCOMPARE(acceptedAction.object().value(QStringLiteral("accepted")).toBool(), true);

    // Issue #601: mixed and special-only releases serialize label-only specials, skip empty/source-less rows.
    const auto title = get(browser, origin.resolved(QUrl(QStringLiteral("api/title?ref=special-show"))));
    QCOMPARE(title.status, 200);
    const auto releasesArray = title.object().value(QStringLiteral("releases")).toArray();
    QCOMPARE(releasesArray.size(), 2);
    const auto mixedEps = releasesArray.at(0).toObject().value(QStringLiteral("episodes")).toArray();
    QCOMPARE(mixedEps.size(), 2);
    QCOMPARE(mixedEps.at(0).toObject().value(QStringLiteral("number")).toString(), QStringLiteral("1"));
    QCOMPARE(mixedEps.at(1).toObject().value(QStringLiteral("number")).toString(), QStringLiteral("Special 1 & OVA"));
    const auto specialOnlyEps = releasesArray.at(1).toObject().value(QStringLiteral("episodes")).toArray();
    QCOMPARE(specialOnlyEps.size(), 1);
    QCOMPARE(specialOnlyEps.at(0).toObject().value(QStringLiteral("number")).toString(), QStringLiteral("Special 1 & OVA"));
    QVERIFY(specialOnlyEps.at(0).toObject().value(QStringLiteral("providers")).toArray().contains(QJsonValue(QStringLiteral("moon"))));

    // Issue #601: history round-trip with label-only special identifier.
    mikai::app::WatchHistory history;
    const auto cleanHistory = qScopeGuard([&] { history.removeTitle(QStringLiteral("special-show")); });
    const QByteArray watchedBody = QJsonDocument(QJsonObject{
        {QStringLiteral("action"), QStringLiteral("watched")},
        {QStringLiteral("ref"), QStringLiteral("special-show")},
        {QStringLiteral("episode"), QStringLiteral("Special 1 & OVA")},
        {QStringLiteral("watched"), true}}).toJson(QJsonDocument::Compact);
    QCOMPARE(get(browser, origin.resolved(QUrl(QStringLiteral("api/history-action"))),
                 true, true, {}, {}, watchedBody).status, 200);
    QVERIFY(history.isWatched(QStringLiteral("special-show"), QStringLiteral("Special 1 & OVA")));

    // Issue #601: playback resolves label-only special with explicit provider.
    if (!clip.isEmpty()) {
        const QJsonObject playBody{
            {QStringLiteral("schema"), QStringLiteral("mikai.companion.play/2")},
            {QStringLiteral("requestId"), QStringLiteral("22222222222222222222222222222222")},
            {QStringLiteral("source"), QJsonObject{
                {QStringLiteral("kind"), QStringLiteral("catalogue")},
                {QStringLiteral("ref"), QStringLiteral("special-show")},
                {QStringLiteral("release"), QStringLiteral("release-special-only")},
                {QStringLiteral("episode"), QStringLiteral("Special 1 & OVA")},
                {QStringLiteral("height"), 1080},
                {QStringLiteral("provider"), QStringLiteral("moon")}}},
            {QStringLiteral("processing"), mplayer::cast::processingSelectionToJson({})},
            {QStringLiteral("videoEncoder"), QStringLiteral("auto")},
            {QStringLiteral("streamEncoding"), mplayer::cast::streamEncodingToJson({})},
            {QStringLiteral("startSeconds"), 0}};
        const auto started = get(browser, origin.resolved(QUrl(QStringLiteral("api/play"))),
                                 true, true, {}, {}, QJsonDocument(playBody).toJson(QJsonDocument::Compact));
        QCOMPARE(started.status, 202);
        const QString id = started.object().value(QStringLiteral("id")).toString();
        QJsonObject state;
        QTRY_VERIFY_WITH_TIMEOUT(
            (state = get(browser, origin.resolved(QUrl(QStringLiteral("api/state?id=") + id))).object())
                .value(QStringLiteral("ready")).toBool() ||
            !state.value(QStringLiteral("error")).toString().isEmpty(), 12000);
        QVERIFY2(state.value(QStringLiteral("ready")).toBool(),
                 qPrintable(state.value(QStringLiteral("error")).toString()));
        QVERIFY(!state.value(QStringLiteral("sourceProvider")).toString().isEmpty());
        QCOMPARE(get(browser, origin.resolved(QUrl(QStringLiteral("api/stop?id=") + id)), true, true).status, 200);
    }
    toggle->click();
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    QApplication::setApplicationName(QStringLiteral("mikai_companion_tests"));
    QApplication::setOrganizationName(QStringLiteral("Mikai"));
    // Default QSettings needs an organization on Windows. Keep all preference
    // writes in an owned INI directory, matching the main suite's isolation.
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir settingsDirectory;
    if (!settingsDirectory.isValid()) {
        std::fprintf(stderr, "[mikai_companion_tests] cannot create isolated settings directory\n");
        std::fflush(stderr);
        return 2;
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settingsDirectory.path());
    const auto arguments = QCoreApplication::arguments();
    TestCompanion tests;
    QTEST_SET_MAIN_SOURCE_PATH
    // Detached Windows tests do not reliably forward QTest's default output.
    // Use the main suite's report capture without overriding an explicit -o.
    QStringList suiteArguments = arguments;
    QTemporaryFile report;
    const bool captureReport = !arguments.contains(QStringLiteral("-o"));
    if (captureReport) {
        if (!report.open()) {
            std::fprintf(stderr, "[mikai_companion_tests] cannot create QTest report\n");
            std::fprintf(stderr, "[mikai_companion_tests] TestCompanion: FAIL (rc=2)\n");
            std::fflush(stderr);
            return 2;
        }
        report.close();
        suiteArguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
    }
    const int rc = QTest::qExec(&tests, suiteArguments);
    if (captureReport && rc != 0) {
        QFile output(report.fileName());
        if (output.open(QIODevice::ReadOnly)) {
            const QByteArray text = output.readAll();
            std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
        } else {
            std::fprintf(stderr, "[mikai_companion_tests] cannot read QTest report\n");
        }
    }
    std::fprintf(stderr, "[mikai_companion_tests] TestCompanion: %s (rc=%d)\n",
                 rc == 0 ? "PASS" : "FAIL", rc);
    std::fflush(stderr);
    return rc;
}
#include "TestCompanion.moc"
