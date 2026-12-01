// Offline browser fixture. Run through mikai_test_launcher, never beside an
// installed native store. Its control file is local-only, not an HTTP route.
#include "pages/CompanionSession.hpp"
#include "workers/Runner.hpp"
#include <backend/MikaiClient.hpp>
#include <player/cast/ProgressiveEncoder.hpp>
#include <player/cast/CastDialog.hpp>
#include <player/cast/CastPreparation.hpp>
#include <player/core/VideoSession.hpp>
#include <player/quick/PlayerController.hpp>
#include <player/core/MpvHandle.hpp>
#include <player/native/bundle/NativeRuntimeSelection.hpp>
#include <player/native/components/AnimeJanaiConfig.hpp>
#include <player/native/components/AnimeJanaiRuntimeStore.hpp>
#include <player/native/components/NativeComponentStore.hpp>
#include <player/shaders/Anime4K.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QComboBox>
#include <QPointer>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QVariantMap>
#include <QUuid>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <utility>

namespace {

// The optional GPU matrix uses only a separately staged store explicitly marked
// by its owner. The ordinary browser fixture never reads the desktop model store.
bool selectProofStore(const QString& root) {
    const QFileInfo directory(root);
    const auto canonical = directory.canonicalFilePath();
    if (!directory.isAbsolute() || !directory.isDir() || directory.isSymLink() ||
        canonical != QDir::cleanPath(directory.absoluteFilePath()) ||
        !mplayer::native::pathHasNoReparsePoints(canonical, canonical)) return false;
    QFile marker(QDir(canonical).filePath(QStringLiteral(".mikai-processing-proof")));
    if (QFileInfo(marker).isSymLink() || !marker.open(QIODevice::ReadOnly) ||
        marker.read(128).trimmed() != "mikai.companion.processing-proof/1") return false;
    const auto native = QDir(canonical).filePath(QStringLiteral("native"));
    const auto shared = QDir(canonical).filePath(QStringLiteral("shared"));
    if (!QFileInfo(native).isDir() || !QFileInfo(shared).isDir() ||
        !mplayer::native::pathHasNoReparsePoints(canonical, native) ||
        !mplayer::native::pathHasNoReparsePoints(canonical, shared)) return false;
    qputenv("MIKAI_NATIVE_ROOT", native.toUtf8());
    qputenv("AJI_RUNTIME_STORE", shared.toUtf8());
    qunsetenv("AJI_RUNTIME_JSON");
    return true;
}

QVariant prepareProofStore(const QString& root) {
    namespace native = mplayer::native;
    namespace cast = mplayer::cast;
    const auto fail = [](const QString& stage, const QString& reason) {
        return QVariant::fromValue(QVariantMap{{QStringLiteral("stage"), stage},
                                               {QStringLiteral("error"), reason.left(4096)}});
    };
    // Missing packs/tools are a setup failure. Relocating an already verified
    // proof copy still needs canonical publication of its absolute backend
    // mapping together with the install record that hashes that mapping.
    const auto missing = native::animeJanaiSharedRuntimeMissingDownloads(native::Backend::TensorRT);
    if (!missing.isEmpty()) return fail(QStringLiteral("runtime-inventory"),
        QStringLiteral("The isolated proof store is missing a pinned runtime pack or tool: ") + missing.first().label);
    const auto dispatcher = QDir(native::nativeRoot()).filePath(QStringLiteral("components/aji/v0.33.0/trt"));
#ifdef Q_OS_WIN
    const QStringList shims{QStringLiteral("aji.dll"), QStringLiteral("aji_trt.dll")};
#else
    const QStringList shims{QStringLiteral("libaji.so"), QStringLiteral("libaji_trt.so")};
#endif
    for (const auto& name : shims) {
        const auto path = QDir(dispatcher).filePath(name);
        const auto pinned = native::detail::officialAjiDigest(name);
        if (pinned.isEmpty() || !native::pathHasNoReparsePoints(native::nativeRoot(), path) ||
            native::hashFile(path) != pinned)
            return fail(QStringLiteral("runtime-shims"),
                QStringLiteral("The isolated proof store is missing its exact pinned runtime member: ") + name);
    }
    // The isolated launcher assigns a new executable path each run. Retain its
    // pack reference before canonical validation/recovery, otherwise the valid
    // installed tree fails solely because this new application ID is unknown.
    // An empty dispatcher path updates only the reference, never an existing
    // mapping or the install record that authenticates it.
    const auto reference = native::provisionAnimeJanaiSharedRuntime(
        native::Backend::TensorRT, QString(), {}, {});
    if (!reference.ok) return fail(QStringLiteral("runtime-reference"), reference.reason);
    auto installed = native::describeAnimeJanaiInstallation(native::Backend::TensorRT, true);
    if (!installed.installed) {
        const auto registration = native::provisionAnimeJanaiRuntime(native::Backend::TensorRT, {}, {});
        if (!registration.ok) return fail(QStringLiteral("runtime-registration"), registration.reason);
        installed = native::describeAnimeJanaiInstallation(native::Backend::TensorRT, true);
    }
    if (!installed.installed) return fail(QStringLiteral("runtime-verification"), installed.reason);
    const QString fileName = QStringLiteral("2xHFA2kCompact-fp32-opset17.onnx");
    native::CustomAnimeJanaiModel custom;
    if (const auto existing = native::findCustomAnimeJanaiModel(fileName); existing && existing->valid) custom = *existing;
    else {
        QString error;
        const auto incoming = QDir(root).filePath(QStringLiteral("incoming/") + fileName);
        if (!native::importCustomAnimeJanaiModel(incoming, &custom, &error)) return fail(QStringLiteral("custom-model"), error);
    }
    const auto* rife = native::rifeModelPin(native::RifeVersion::V4_14, native::RifeVariant::Lite, false);
    if (!rife || !native::verifyRifeGraph(native::rifeArchiveStore(), *rife).installed)
        return fail(QStringLiteral("rife-model"), QStringLiteral("The isolated proof store is missing its exact RIFE 4.14 Lite graph."));

    const auto* rife425 = native::rifeModelPin(native::RifeVersion::V4_25, native::RifeVariant::Full, false);
    if (!rife425 || !native::verifyRifeGraph(native::rifeArchiveStore(), *rife425).installed)
        return fail(QStringLiteral("rife-model"), QStringLiteral("The isolated proof store is missing its exact RIFE 4.25 Full graph."));

    native::AnimeJanaiConfig config;
    const native::AnimeJanaiChainStep onnx{1, native::AnimeJanaiStepKind::OnnxModel, custom.id, 0, 100, 2};
    const native::AnimeJanaiChainStep shader{1, native::AnimeJanaiStepKind::Anime4K, QStringLiteral("fast_a"), 0, 100, 1};
    const auto addSlot = [&](int number, const QString& label, QVector<native::AnimeJanaiChainStep> steps, bool withRife = false) {
        native::AnimeJanaiSlot slot;
        slot.number = number;
        slot.profileName = label;
        native::AnimeJanaiChain chain;
        chain.steps = std::move(steps);
        for (qsizetype index = 0; index < chain.steps.size(); ++index) chain.steps[index].number = static_cast<int>(index) + 1;
        chain.rifeEnabled = withRife;
        chain.rifeModel = QStringLiteral("RIFE 4.14 Lite");
        chain.rifeFactorNumerator = 2;
        chain.rifeFactorDenominator = 1;
        chain.rifeBeforeUpscale = true;
        slot.chains.append(chain);
        config.customSlots.append(slot);
    };
    addSlot(1, QStringLiteral("Proof · custom spatial + RIFE"), {onnx}, true);
    auto leadingShader = shader;
    leadingShader.scaleFactor = 2;
    addSlot(2, QStringLiteral("Proof · Anime4K before custom AI"), {leadingShader, onnx});
    addSlot(3, QStringLiteral("Proof · custom AI before Anime4K"), {onnx, shader});
    addSlot(4, QStringLiteral("Proof · shader-only native slot"), {shader});
    addSlot(6, QStringLiteral("Proof · fractional RIFE 5:2"), {}, true);
    config.customSlots.last().chains[0].upscaleEnabled = false;
    config.customSlots.last().chains[0].rifeFactorNumerator = 5;
    config.customSlots.last().chains[0].rifeFactorDenominator = 2;
    auto missingGraph = onnx;
    missingGraph.id = QStringLiteral("proof_graph_that_is_not_registered");
    addSlot(5, QStringLiteral("Proof · refuse missing graph"), {missingGraph});
    QString error;
    if (!native::AnimeJanaiConfigStore::save(config, &error)) return fail(QStringLiteral("native-config"), error);

    QJsonArray cases;
    const auto addCase = [&](const QString& name, const QString& id, const QString& finish = {}, int scale = 1,
                             bool expectFailure = false) {
        cast::ProcessingSelection selection;
        if (!id.isEmpty()) {
            selection.family = cast::ProcessingFamily::Standard;
            selection.selectionId = id;
            selection.backend = native::Backend::TensorRT;
        }
        selection.anime4kId = finish;
        selection.anime4kScale = scale;
        cases.append(QJsonObject{{QStringLiteral("name"), name},
            {QStringLiteral("processing"), cast::processingSelectionToJson(selection)},
            {QStringLiteral("expectFailure"), expectFailure}});
    };
    for (const auto& id : {QStringLiteral("builtin1001"), QStringLiteral("builtin1002"), QStringLiteral("builtin1003")}) addCase(id, id);
    addCase(QStringLiteral("registered-custom-spatial"), QStringLiteral("spatial:custom:") + custom.id);
    addCase(QStringLiteral("rife-only"), QStringLiteral("rife:") + rife->fileName);
    addCase(QStringLiteral("rife-4.25-full"), QStringLiteral("rife:") + rife425->fileName);
    addCase(QStringLiteral("spatial-plus-rife"), QStringLiteral("builtin_slot:1"));
    addCase(QStringLiteral("spatial-rife-plus-anime4k"), QStringLiteral("builtin_slot:1"), QStringLiteral("fast_a"), 1);
    addCase(QStringLiteral("fractional-rife-5-to-2"), QStringLiteral("builtin_slot:6"));
    addCase(QStringLiteral("anime4k-before-ai"), QStringLiteral("builtin_slot:2"));
    addCase(QStringLiteral("ai-before-anime4k"), QStringLiteral("builtin_slot:3"));
    addCase(QStringLiteral("shader-only-slot"), QStringLiteral("builtin_slot:4"));
    addCase(QStringLiteral("standalone-anime4k"), {}, QStringLiteral("fast_a"), 2);
    addCase(QStringLiteral("ai-plus-finishing-anime4k"), QStringLiteral("spatial:custom:") + custom.id, QStringLiteral("fast_a"), 2);
    addCase(QStringLiteral("missing-graph-refused"), QStringLiteral("builtin_slot:5"), {}, 1, true);
    const auto stage = [](const QString& kind, const QString& id, int scale = 1) {
        return QJsonObject{{QStringLiteral("kind"), kind}, {QStringLiteral("id"), id}, {QStringLiteral("scale"), scale}};
    };
    const auto defaults = native::AnimeJanaiConfigStore::defaultProfiles(config);
    const auto customStage = stage(QStringLiteral("onnx"), custom.id, 2);
    const auto rifeStage = stage(QStringLiteral("rife"), rife->fileName);
    for (qsizetype index = 0; index < cases.size(); ++index) {
        auto item = cases[index].toObject();
        const auto name = item.value(QStringLiteral("name")).toString();
        QJsonArray stages;
        int scale = 2, fpsNumerator = 1, fpsDenominator = 1;
        if (name.startsWith(QLatin1String("builtin"))) {
            const int number = name.mid(7).toInt();
            for (const auto& profile : defaults) if (profile.number == number)
                for (const auto& chain : profile.chains) if (chain.number == 2)
                    for (const auto& step : chain.steps) stages.append(stage(QStringLiteral("onnx"), step.id, step.scaleFactor));
        } else if (name == QLatin1String("rife-4.25-full")) {
            scale = 1; fpsNumerator = 2;
            stages.append(stage(QStringLiteral("rife"), rife425->fileName));
        } else if (name == QLatin1String("rife-only") || name == QLatin1String("fractional-rife-5-to-2")) {
            scale = 1; fpsNumerator = name == QLatin1String("rife-only") ? 2 : 5;
            fpsDenominator = name == QLatin1String("rife-only") ? 1 : 2;
            stages.append(rifeStage);
        } else if (name == QLatin1String("spatial-plus-rife") || name == QLatin1String("spatial-rife-plus-anime4k")) {
            fpsNumerator = 2; stages.append(rifeStage); stages.append(customStage);
            if (name == QLatin1String("spatial-rife-plus-anime4k")) stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 1));
        } else if (name == QLatin1String("anime4k-before-ai")) {
            scale = 4; stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 2)); stages.append(customStage);
        } else if (name == QLatin1String("ai-before-anime4k")) {
            stages.append(customStage); stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 1));
        } else if (name == QLatin1String("shader-only-slot")) {
            scale = 1; stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 1));
        } else if (name == QLatin1String("standalone-anime4k")) {
            stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 2));
        } else if (name == QLatin1String("ai-plus-finishing-anime4k")) {
            scale = 4; stages.append(customStage); stages.append(stage(QStringLiteral("anime4k"), QStringLiteral("fast_a"), 2));
        } else if (name == QLatin1String("registered-custom-spatial")) stages.append(customStage);
        item.insert(QStringLiteral("expect"), QJsonObject{{QStringLiteral("sourceWidth"), 640},
            {QStringLiteral("sourceHeight"), 480}, {QStringLiteral("sourceFpsNumerator"), 24},
            {QStringLiteral("sourceFpsDenominator"), 1}, {QStringLiteral("scale"), scale},
            {QStringLiteral("fpsFactorNumerator"), fpsNumerator}, {QStringLiteral("fpsFactorDenominator"), fpsDenominator},
            {QStringLiteral("orderedStages"), stages}});
        cases.replace(index, item);
    }
    const auto runtime = native::resolveRuntime(native::RuntimeChoice::Standard);
    if (!runtime.resolvedBundle) return fail(QStringLiteral("mpv-runtime"), runtime.reason);
    return QVariant::fromValue(QVariantMap{{QStringLiteral("runtime"), QVariant::fromValue(runtime)},
        {QStringLiteral("matrix"), QVariant::fromValue(cases)}});
}

QVariant prepareColdCancellationCase() {
    namespace native = mplayer::native;
    namespace cast = mplayer::cast;
    const auto fail = [](const QString& reason) { return QVariant::fromValue(QJsonObject{{QStringLiteral("error"), reason}}); };
    QString error;
    auto config = native::AnimeJanaiConfigStore::load(&error);
    if (!error.isEmpty()) return fail(error);
    std::optional<native::AnimeJanaiSlot> templateProfile;
    for (const auto& profile : config.customSlots) if (profile.number == 2) templateProfile = profile;
    if (!templateProfile) return fail(QStringLiteral("The owned proof matrix has no leading-Anime4K template."));
    const auto installed = native::describeAnimeJanaiInstallation(native::Backend::TensorRT);
    const auto builder = QFileInfo(installed.trtexecPath).canonicalFilePath();
    if (!installed.installed || builder.isEmpty()) return fail(QStringLiteral("The exact isolated TensorRT builder is unavailable."));
    auto profile = *templateProfile;
    profile.number = 7;
    profile.profileName = QStringLiteral("Proof · cold cancellation · ") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    config.customSlots.erase(std::remove_if(config.customSlots.begin(), config.customSlots.end(),
        [](const auto& entry) { return entry.number == 7; }), config.customSlots.end());
    config.customSlots.append(profile);
    // This graph is supported by the native CUDA kernels, which need no
    // TensorRT engine even in a fresh directory. Use the real manager setting
    // for the isolated cold phase so an actual trtexec build is required.
    config.useNativeKernels = false;
    if (!native::AnimeJanaiConfigStore::save(config, &error)) return fail(error);
    const auto resolver = [](const QString& id, QString* reason) {
        return mplayer::anime4k::filterShaderProgramForCandidate(id, {}, reason);
    };
    // Canonical plan preparation stages verified graph bytes and determines the
    // actual model/engine namespace, but does not build or run GPU processing.
    const auto plan = native::prepareAnimeJanaiPlan(config, QStringLiteral("builtin_slot:7"),
        native::Backend::TensorRT, {}, {640, 480, 24.0}, resolver);
    if (!plan.available) return fail(plan.reason);
    const auto ajiStages = std::count_if(plan.stages.cbegin(), plan.stages.cend(),
        [](const auto& stage) { return stage.kind == native::AnimeJanaiPlanStage::Kind::Aji; });
    if (!plan.requiresAji || ajiStages != 1 || plan.modelDir.isEmpty())
        return fail(QStringLiteral("The cold proof requires exactly one canonical AJI engine stage."));

    QFile stagedConfig(plan.configPath);
    if (!native::pathWithinRoot(native::nativeRoot(), plan.configPath) ||
        !native::pathHasNoReparsePoints(native::nativeRoot(), plan.configPath) ||
        !stagedConfig.open(QIODevice::ReadOnly) || stagedConfig.size() > 1024 * 1024 ||
        !stagedConfig.readAll().split('\n').contains(QByteArrayLiteral("native=no")))
        return fail(QStringLiteral("The canonical cold-stage configuration did not disable native kernels."));

    // cacheKeys are lease identities, not necessarily filesystem directories.
    // For this single-AJI mixed plan the canonical modelDir/rifeModelDir are
    // the paths passed to the filter and used by the runtime for engine files.
    QJsonArray directories;
    QJsonArray stagedGraphs;
    const QStringList candidates{plan.modelDir, plan.rifeModelDir};
    for (const auto& directory : candidates) {
        if (directory.isEmpty()) continue;
        if (!native::pathWithinRoot(native::nativeRoot(), directory) ||
            !native::pathHasNoReparsePoints(native::nativeRoot(), directory))
            return fail(QStringLiteral("The cold-case engine directory is not owned by this proof store."));
        const QFileInfo directoryInfo(directory);
        if (!directoryInfo.exists() && !directoryInfo.isSymLink() && directory != plan.modelDir)
            continue; // This template has no RIFE stage or RIFE engine directory.
        if (!directoryInfo.isDir() || directoryInfo.isSymLink())
            return fail(QStringLiteral("The actual cold-case model directory is missing or redirected."));
        const auto entries = QDir(directory).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const auto& entry : entries) {
            if (!entry.isFile() || entry.isSymLink() ||
                (!entry.fileName().endsWith(QLatin1String(".onnx")) &&
                 !entry.fileName().endsWith(QLatin1String(".onnx.source.json"))))
                return fail(QStringLiteral("The fresh cold-case engine directory already contains a cache artifact."));
            if (entry.fileName().endsWith(QLatin1String(".onnx")))
                stagedGraphs.append(entry.absoluteFilePath());
        }
        directories.append(directory);
    }
    if (directories.isEmpty() || stagedGraphs.isEmpty())
        return fail(QStringLiteral("The cold-case engine namespace has no staged model graph."));
    cast::ProcessingSelection selection;
    selection.family = cast::ProcessingFamily::Standard;
    selection.selectionId = QStringLiteral("builtin_slot:7");
    selection.backend = native::Backend::TensorRT;
    return QVariant::fromValue(QJsonObject{{QStringLiteral("name"), QStringLiteral("cold-cancellation-retry")},
        {QStringLiteral("processing"), cast::processingSelectionToJson(selection)},
        {QStringLiteral("expectedBuilderExecutable"), builder}, {QStringLiteral("coldCacheDirectories"), directories},
        {QStringLiteral("stagedModelGraphs"), stagedGraphs}, {QStringLiteral("stageConfig"), plan.configPath},
        {QStringLiteral("nativeKernels"), false}, {QStringLiteral("cacheWasEmpty"), true},
        {QStringLiteral("profileIdentity"), profile.profileName},
        {QStringLiteral("expect"), QJsonObject{{QStringLiteral("scale"), 4}, {QStringLiteral("fpsFactorNumerator"), 1},
            {QStringLiteral("fpsFactorDenominator"), 1}}}});
}

// Local-only diagnostic controls for the real desktop -> direct iPad -> Web
// transition. They are accepted only with the explicitly owned GPU proof store.
// No production server route, user setting or installed model tree is involved.
class NativeTransition final {
public:
    void command(const QByteArray& command, const QUrl& upstream) {
        if (command == "native-desktop-start") {
            if (desktop_) { error_ = QStringLiteral("The owned desktop player already exists."); return; }
            error_.clear();
            desktop_ = std::make_unique<mplayer::quick::PlayerController>(
                QStringLiteral("Owned native transition fixture"),
                upstream.resolved(QUrl(QStringLiteral("fixture.mp4?case=native-transition"))).toString());
            desktop_->applyAnimeJanaiBackend(QStringLiteral("tensorrt"));
            desktop_->showWindow();
            desktop_->startPlayer();
        } else if (command == "native-desktop-process") {
            if (!desktop_ || !desktop_->session() || !desktop_->session()->hasVideo() ||
                desktop_->session()->sourceEpoch() == 0) {
                error_ = QStringLiteral("Open the owned source before selecting its native processing.");
                return;
            }
            error_.clear();
            desktop_->applyAnimeJanaiRequest(QStringLiteral("builtin1002"));
        } else if (command == "native-desktop-pause") {
            if (desktop_) desktop_->pauseIfPlaying();
        } else if (command == "native-desktop-close") {
            desktop_.reset();
        } else if (command == "native-direct-start") {
            error_.clear();
            if (!desktop_ || !desktop_->session() || !desktop_->session()->animeJanaiProcessingObserved()) {
                error_ = QStringLiteral("The actual desktop backend has not confirmed its selected configuration.");
                return;
            }
            desktop_->openCastDialog();
            for (auto* widget : QApplication::topLevelWidgets()) {
                if (auto* dialog = qobject_cast<mplayer::cast::CastDialog*>(widget)) {
                    direct_ = dialog;
                    break;
                }
            }
            if (!direct_) { error_ = QStringLiteral("The desktop did not open its real sharing dialog."); return; }
            QPushButton* ipad = nullptr;
            for (auto* button : direct_->findChildren<QPushButton*>())
                if (button->accessibleName() == QLatin1String("iPad")) ipad = button;
            auto* mode = direct_->findChild<QComboBox*>(QStringLiteral("castVideoMode"));
            auto* start = direct_->findChild<QPushButton*>(QStringLiteral("castPrimary"));
            if (!ipad || !mode || !start) { error_ = QStringLiteral("The sharing controls are unavailable."); return; }
            ipad->click();
            const int processed = mode->findData(int(mplayer::cast::VideoMode::AnimeJanai));
            if (processed < 0) { error_ = QStringLiteral("The selected desktop plan is not admitted for progressive sharing."); return; }
            mode->setCurrentIndex(processed);
            if (!start->isEnabled()) { error_ = QStringLiteral("The owned direct producer is still retiring or cannot start."); return; }
            start->click();
        } else if (command == "native-direct-stop") {
            if (direct_) if (auto* stop = direct_->findChild<QPushButton*>(QStringLiteral("castStop"))) stop->click();
        } else if (command == "native-direct-close") {
            if (direct_) direct_->close();
        }
    }

    QJsonObject snapshot() const {
        QJsonObject result{{QStringLiteral("error"), error_},
            {QStringLiteral("desktopExists"), bool(desktop_)},
            {QStringLiteral("directExists"), !direct_.isNull()},
            {QStringLiteral("directPending"), mplayer::cast::CastDialog::hasPendingPreparations()}};
        if (desktop_) {
            auto* session = desktop_->session();
            result.insert(QStringLiteral("desktopPlaying"), desktop_->playing());
            result.insert(QStringLiteral("desktopPosition"), desktop_->position());
            result.insert(QStringLiteral("desktopSourceEpoch"), session ? QString::number(session->sourceEpoch()) : QString());
            result.insert(QStringLiteral("desktopSourceReady"), session && session->hasVideo() &&
                session->sourceEpoch() != 0 && session->videoWidth() > 0 && session->videoHeight() > 0);
            result.insert(QStringLiteral("desktopStatus"), desktop_->animeJanaiStatus());
            result.insert(QStringLiteral("desktopPreset"), desktop_->animeJanaiPresetId());
            result.insert(QStringLiteral("desktopBackend"), session && session->animeJanaiPlan().enabled
                ? QJsonValue(mplayer::native::stableName(session->animeJanaiPlan().backend)) : QJsonValue(QJsonValue::Null));
            result.insert(QStringLiteral("desktopBackendObserved"), session && session->animeJanaiProcessingObserved());
            result.insert(QStringLiteral("desktopBuilding"), session && session->animeJanaiEngineBuildActive());
            if (session && session->animeJanaiProcessingObserved() && !session->animeJanaiEngineBuildActive()) {
                const auto property = [session](const QString& name) -> QJsonValue {
                    const auto value = session->probeMpvProperty(name, mplayer::ProbePropertyKind::Number);
                    return value && value->isNumeric() ? QJsonValue(value->asNumber()) : QJsonValue(QJsonValue::Null);
                };
                result.insert(QStringLiteral("desktopOutputWidth"), property(QStringLiteral("video-out-params/w")));
                result.insert(QStringLiteral("desktopOutputHeight"), property(QStringLiteral("video-out-params/h")));
                const auto decoder = session->probeMpvProperty(QStringLiteral("hwdec-current"), mplayer::ProbePropertyKind::Text);
                result.insert(QStringLiteral("desktopDecoder"), decoder ? QJsonValue(decoder->text) : QJsonValue(QJsonValue::Null));
            }
        }
        if (direct_) {
            if (auto* link = direct_->findChild<QLineEdit*>(QStringLiteral("castPlaybackLink")))
                result.insert(QStringLiteral("directUrl"), link->text());
            if (auto* start = direct_->findChild<QPushButton*>(QStringLiteral("castPrimary")))
                result.insert(QStringLiteral("directCanStart"), start->isEnabled());
        }
        return result;
    }

    void close() {
        if (direct_) direct_->close();
        desktop_.reset();
        mplayer::cast::CastDialog::cancelPendingPreparations();
    }
private:
    std::unique_ptr<mplayer::quick::PlayerController> desktop_;
    QPointer<mplayer::cast::CastDialog> direct_;
    QString error_;
};

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && QByteArrayView(argv[1]) == mplayer::cast::kProgressiveEncoderFlag) {
        QCoreApplication helper(argc, argv);
        return mplayer::cast::runProgressiveEncoderHelper();
    }
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MikaiBrowserFixture"));
    app.setApplicationName(QStringLiteral("MikaiBrowserFixture"));
    app.setApplicationVersion(QStringLiteral(MIKAI_PROJECT_VERSION));
    app.setQuitOnLastWindowClosed(false);
    if (!mplayer::ensureMpvNumericLocale()) return 2;
    const bool gpu = argc == 6 && QByteArrayView(argv[4]) == "--gpu-store";
    if (argc != 4 && !gpu) return 2;
    const QString reportPath = QString::fromLocal8Bit(argv[2]);
    const auto setupFailure = [&](const QString& stage, const QString& reason, int exitCode) {
        const auto detail = reason.isEmpty() ? QStringLiteral("No setup diagnostic was provided.") : reason.left(4096);
        const QByteArray printableStage = stage.toUtf8().left(128);
        const QByteArray printableDetail = detail.toUtf8().left(4096);
        // Qt logging may be disabled in the release fixture. Keep the actionable
        // reason in both launcher stderr and the fixture's durable local report.
        std::fprintf(stderr, "[companion_browser_fixture] setup %s failed: %s\n",
                     printableStage.constData(), printableDetail.constData());
        std::fflush(stderr);
        QSaveFile report(reportPath);
        if (report.open(QIODevice::WriteOnly)) {
            report.write(QJsonDocument(QJsonObject{{QStringLiteral("url"), QString{}},
                {QStringLiteral("setupStage"), stage}, {QStringLiteral("setupError"), detail},
                {QStringLiteral("fixturePid"), QCoreApplication::applicationPid()}}).toJson(QJsonDocument::Compact));
            report.commit();
        }
        return exitCode;
    };
    QJsonArray processingMatrix;
    if (gpu) {
        const auto root = QString::fromLocal8Bit(argv[5]);
        if (!selectProofStore(root)) return setupFailure(QStringLiteral("proof-store"),
            QStringLiteral("Explicit GPU proof store is absent, redirected or unmarked."), 8);
        QEventLoop setupLoop;
        mikai::app::Runner setupWorker;
        QVariantMap result;
        setupWorker.run([root] { return prepareProofStore(root); }, [&result, &setupLoop](const QVariant& value) {
            result = value.toMap(); setupLoop.quit();
        }, [&result, &setupLoop](const mikai::backend::Failure& failure) {
            result.insert(QStringLiteral("stage"), QStringLiteral("setup-worker"));
            result.insert(QStringLiteral("error"), failure.message); setupLoop.quit();
        });
        setupLoop.exec();
        if (result.contains(QStringLiteral("error"))) return setupFailure(
            result.value(QStringLiteral("stage")).toString(), result.value(QStringLiteral("error")).toString(), 9);
        const auto runtime = mplayer::native::commitRuntime(result.value(QStringLiteral("runtime")).value<mplayer::native::RuntimeSelection>());
        if (!runtime.loaded || !mplayer::native::isAnimeJanaiForkRuntime(runtime))
            return setupFailure(QStringLiteral("mpv-commit"), runtime.reason, 10);
        processingMatrix = result.value(QStringLiteral("matrix")).toJsonArray();
        qInfo() << "GPU proof uses the exact bundled Standard runtime and a separately owned native store; cases:" << processingMatrix.size();
    }
    const QUrl upstream(QString::fromLocal8Bit(argv[1]));
    if (upstream.scheme() != QLatin1String("http") ||
        upstream.host() != QLatin1String("127.0.0.1")) return 2;
    const QString controlPath = QString::fromLocal8Bit(argv[3]);
    mikai::backend::MikaiClient client(QStringLiteral("offline-fixture"), upstream.toString());
    auto session = std::make_unique<mikai::app::CompanionSession>(client, nullptr);
    auto* toggle = session->findChild<QPushButton*>(QStringLiteral("companionToggle"));
    auto* link = session->findChild<QLineEdit*>(QStringLiteral("companionLink"));
    if (!toggle || !link) return 3;
    QJsonObject coldCancellationCase;
    QString coldCancellationError;
    bool coldPreparing = false;
    mikai::app::Runner fixtureWorker;
    int generation = 0;
    NativeTransition transition;
    const auto report = [&] {
        QSaveFile file(reportPath);
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("url"), link->text()},
            {QStringLiteral("generation"), ++generation}, {QStringLiteral("fixturePid"), QCoreApplication::applicationPid()},
            {QStringLiteral("processingMatrix"), processingMatrix},
            {QStringLiteral("coldCancellationCase"), coldCancellationCase},
            {QStringLiteral("coldCancellationError"), coldCancellationError},
            {QStringLiteral("nativeTransition"), transition.snapshot()}}).toJson(QJsonDocument::Compact));
        return file.commit();
    };
    toggle->click();
    if (link->text().isEmpty()) return 77; // No eligible private IPv4 interface.
    if (!report()) return 3;

    bool shuttingDown = false;
    const auto shutdown = [&](int exitCode = 0) {
        if (shuttingDown) return;
        shuttingDown = true;
        session.reset(); // Revoke routes and cancel before retiring the client.
        transition.close();
        mikai::app::Runner::shutdownAll([&app, exitCode] {
            if (!mplayer::cast::CastDialog::hasPendingPreparations()) { app.exit(exitCode); return; }
            auto* drain = new QTimer(&app);
            QObject::connect(drain, &QTimer::timeout, &app, [&app, drain, exitCode] {
                if (mplayer::cast::CastDialog::hasPendingPreparations()) return;
                drain->stop();
                drain->deleteLater();
                app.exit(exitCode);
            });
            drain->start(20);
        });
    };
    QTimer commands;
    QObject::connect(&commands, &QTimer::timeout, &app, [&] {
        if (shuttingDown) return;
        QFile file(controlPath);
        if (!file.open(QIODevice::ReadOnly)) return;
        const auto command = file.readAll().trimmed();
        file.close();
        QFile::remove(controlPath);
        if (command == "quit") {
            shutdown();
        } else if (command.startsWith("native-") && gpu) {
            transition.command(command, upstream);
            if (!report()) shutdown(3);
        } else if (command == "prepare-cold-case" && gpu && !coldPreparing) {
            if (!coldCancellationCase.isEmpty()) { if (!report()) shutdown(3); return; }
            coldPreparing = true;
            fixtureWorker.run([] { return prepareColdCancellationCase(); }, [&](const QVariant& value) {
                coldPreparing = false;
                if (shuttingDown) return;
                const auto result = value.toJsonObject();
                coldCancellationError = result.value(QStringLiteral("error")).toString();
                if (coldCancellationError.isEmpty()) coldCancellationCase = result;
                if (!report()) shutdown(3);
            }, [&](const mikai::backend::Failure&) {
                coldPreparing = false;
                if (shuttingDown) return;
                coldCancellationError = QStringLiteral("The isolated cold-case setup failed.");
                if (!report()) shutdown(3);
            });
        } else if (command == "restart") {
            toggle->click();
            toggle->click();
            if (!report()) shutdown(3);
        } else if (command == "stop") {
            toggle->click();
            if (!report()) shutdown(3);
        }
    });
    commands.start(50);
    // The external isolated launcher enforces the hard process-tree deadline.
    QTimer::singleShot(gpu ? 30 * 60 * 1000 : 4 * 60 * 1000 + 30 * 1000, &app, [&] { shutdown(4); });
    return app.exec();
}
