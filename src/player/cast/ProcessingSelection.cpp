#include "ProcessingSelection.hpp"

#include "../native/bundle/NativePrefs.hpp"
#include "../native/bundle/NativeRuntimeSelection.hpp"
#include "../native/components/AnimeJanaiConfig.hpp"
#include "../native/components/AnimeJanaiRuntime.hpp"
#include "../native/components/NativeComponentStore.hpp"
#include "../native/models/NativeProfiles.hpp"
#include "../native/models/NativeRife.hpp"
#include "../native/models/NativeSpatialAssets.hpp"
#include "../native/models/NativeUpscalers.hpp"
#include "../native/models/NativeUserRecipes.hpp"
#include "../shaders/Anime4K.hpp"
#include "../../backend/Diagnostics.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSettings>
#include <algorithm>
#include <utility>

namespace mplayer::cast {
namespace {

QString safeReason(const QString& value) { return mikai::backend::redactDiagnostic(value); }

bool platformBackend(native::Backend backend) {
#ifdef Q_OS_WIN
    Q_UNUSED(backend);
    return true;
#else
    return backend == native::Backend::TensorRT;
#endif
}

QString backendLabel(native::Backend backend) {
    switch (backend) {
    case native::Backend::TensorRT: return QStringLiteral("TensorRT");
    case native::Backend::DirectML: return QStringLiteral("DirectML");
    case native::Backend::TensorRTRTX: return QStringLiteral("TensorRT for RTX");
    }
    return {};
}

QJsonObject availability(bool selectable, const QString& key = {}, const QString& reason = {}) {
    return {{QStringLiteral("status"), selectable ? QStringLiteral("selectable") : QStringLiteral("unavailable")},
            {QStringLiteral("reasonKey"), key}, {QStringLiteral("reason"), safeReason(reason)}};
}

void applyAvailability(QJsonObject& target, bool selectable, const QString& key = {}, const QString& reason = {}) {
    const auto fields = availability(selectable, key, reason);
    for (auto it = fields.begin(); it != fields.end(); ++it) target.insert(it.key(), it.value());
}

QJsonObject stepDescription(const native::AnimeJanaiChainStep& step) {
    const auto kind = step.kind == native::AnimeJanaiStepKind::Anime4K ? QStringLiteral("anime4k") :
        step.kind == native::AnimeJanaiStepKind::OnnxModel ? QStringLiteral("onnx") : QStringLiteral("unsupported");
    QString label = step.id;
    if (step.kind == native::AnimeJanaiStepKind::Anime4K) {
        const auto candidate = anime4k::candidateForId(step.id);
        if (!candidate.label.isEmpty()) label = candidate.label;
    }
    return {{QStringLiteral("index"), step.number}, {QStringLiteral("kind"), kind},
            {QStringLiteral("id"), step.id}, {QStringLiteral("label"), label},
            {QStringLiteral("scale"), step.scaleFactor},
            {QStringLiteral("preResizeHeight"), step.resizeHeightBeforeUpscale},
            {QStringLiteral("preResizePercent"), step.resizeFactorBeforeUpscale},
            {QStringLiteral("frames"), step.frames},
            {QStringLiteral("sceneThreshold"), step.temporalSceneThreshold}};
}

bool chainNeedsAji(const native::AnimeJanaiChain& chain) {
    return chain.rifeEnabled || !chain.temporalFixModel.trimmed().isEmpty() ||
        (chain.upscaleEnabled && std::any_of(chain.steps.cbegin(), chain.steps.cend(), [](const auto& step) {
            return step.kind == native::AnimeJanaiStepKind::OnnxModel;
        }));
}

bool chainUsesShaders(const native::AnimeJanaiChain& chain) {
    return std::any_of(chain.steps.cbegin(), chain.steps.cend(), [](const auto& step) {
        return step.kind == native::AnimeJanaiStepKind::Anime4K;
    });
}

QJsonObject chainDescription(const native::AnimeJanaiChain& chain) {
    QJsonArray stages;
    const auto temporalFix = [&] {
        return QJsonObject{{QStringLiteral("kind"), QStringLiteral("temporal")},
            {QStringLiteral("id"), chain.temporalFixModel}, {QStringLiteral("label"), chain.temporalFixModel},
            {QStringLiteral("scale"), 1}, {QStringLiteral("sceneThreshold"), chain.temporalFixSceneThreshold}};
    };
    if (!chain.temporalFixModel.isEmpty() && chain.temporalFixBeforeUpscale) stages.append(temporalFix());
    for (const auto& step : chain.steps) {
        if (!chain.upscaleEnabled && step.kind == native::AnimeJanaiStepKind::OnnxModel) continue;
        stages.append(stepDescription(step));
    }
    if (!chain.temporalFixModel.isEmpty() && !chain.temporalFixBeforeUpscale) stages.append(temporalFix());
    return {{QStringLiteral("number"), chain.number}, {QStringLiteral("minResolution"), chain.minResolution},
        {QStringLiteral("maxResolution"), chain.maxResolution}, {QStringLiteral("minFps"), chain.minFps},
        {QStringLiteral("maxFps"), chain.maxFps}, {QStringLiteral("requiresAji"), chainNeedsAji(chain)},
        {QStringLiteral("usesAnime4k"), chainUsesShaders(chain)}, {QStringLiteral("stages"), stages},
        {QStringLiteral("rife"), QJsonObject{{QStringLiteral("enabled"), chain.rifeEnabled},
            {QStringLiteral("model"), chain.rifeModel}, {QStringLiteral("factorNumerator"), chain.rifeFactorNumerator},
            {QStringLiteral("factorDenominator"), chain.rifeFactorDenominator},
            {QStringLiteral("beforeUpscale"), chain.rifeBeforeUpscale}, {QStringLiteral("ensemble"), chain.rifeEnsemble},
            {QStringLiteral("sceneThreshold"), chain.rifeSceneDetectThreshold},
            {QStringLiteral("sceneDetectEnhanced"), chain.rifeSceneDetectEnhanced}}}};
}

// Metadata may identify a required upload without loading or hashing a graph.
// RIFE can move after temporal models during canonical preparation, so the
// selected plan is checked again after those source/model-dependent decisions.
bool chainRequiresShaderUpload(const native::AnimeJanaiChain& chain) {
    bool shaderSeen = false;
    for (const auto& step : chain.steps) {
        if (step.kind == native::AnimeJanaiStepKind::Anime4K) shaderSeen = true;
        else if (shaderSeen && chain.upscaleEnabled &&
                 step.kind == native::AnimeJanaiStepKind::OnnxModel) return true;
    }
    return shaderSeen &&
        ((!chain.temporalFixModel.trimmed().isEmpty() && !chain.temporalFixBeforeUpscale) ||
         (chain.rifeEnabled && !chain.rifeBeforeUpscale &&
          !native::isLowGainRifeFactor(chain.rifeFactorNumerator, chain.rifeFactorDenominator)));
}

bool validateShaderUpload(native::Backend backend, bool required,
                          QString* reasonKey, QString* reason) {
    if (backend != native::Backend::DirectML || !required) return true;
    // The pinned headless VO has no hwdec device registry for mpv's uploader.
    // FFmpeg's generic hwupload also requires that supplied device; unlike
    // hwupload_cuda, it cannot create its own D3D11 device from filter options.
    if (reasonKey) *reasonKey = QStringLiteral("processing.shaderUploadUnavailable");
    if (reason) *reason = QStringLiteral("This DirectML runtime cannot pass Anime4K output to a later AI stage in a web stream. Select TensorRT, or place Anime4K after the AI stages.");
    return false;
}

struct Requirements {
    bool aji = true;
    bool shaders = false;
    bool shaderUpload = false;
};

QJsonArray standardBackends(const ProcessingRuntime& runtime,
                           const QVector<native::AnimeJanaiInstallation>& installations,
                           const QVector<Requirements>& alternatives, bool supported,
                           const QString& intrinsicReason, bool heavyRife = false) {
    QJsonArray rows;
    const auto backends = native::allBackends();
    for (qsizetype i = 0; i < backends.size(); ++i) {
        const auto backend = backends.at(i);
        const auto& installation = installations.at(i);
        bool accepted = false;
        QString key, reason;
        for (const auto& requirement : alternatives) {
            QString blockedKey, blockedReason;
            if (!supported) { blockedKey = QStringLiteral("processing.selectionUnavailable"); blockedReason = intrinsicReason; }
            else if (!validateProcessingStreamBackend(backend, requirement.aji, &blockedKey, &blockedReason)) {
                // The pinned dispatcher refuses this backend's required stream
                // policy. An independent shader-only alternative may still win.
            } else if (!validateShaderUpload(backend, requirement.shaderUpload, &blockedKey, &blockedReason)) {
                // Preserve valid alternate chains. The selected canonical plan
                // is checked again before a headless producer is launched.
            } else if (!platformBackend(backend)) {
                blockedKey = QStringLiteral("animejanai.provision.platformUnsupported");
                blockedReason = QStringLiteral("This backend is only available on Windows.");
            } else if (!runtime.loaded) {
                blockedKey = QStringLiteral("processing.runtimeUnavailable"); blockedReason = runtime.reason;
            } else if (requirement.aji && !runtime.standardAji) {
                blockedKey = QStringLiteral("processing.standardRuntimeRequired");
                blockedReason = QStringLiteral("This selection requires the Standard AnimeJaNai runtime.");
            } else if (requirement.aji && !installation.installed) {
                blockedKey = installation.reasonKey.isEmpty() ? QStringLiteral("processing.backendUnavailable") : installation.reasonKey;
                blockedReason = installation.reason;
            } else if (requirement.aji && heavyRife && !installation.heavyRifeSupported) {
                blockedKey = QStringLiteral("animejanai.preset.rifeHeavyUnsupported");
                blockedReason = QStringLiteral("The installed runtime does not support this heavy RIFE model.");
            } else if (requirement.shaders && runtime.shaderFilterAvailable == false) {
                blockedKey = QStringLiteral("processing.shaderFilterUnavailable");
                blockedReason = runtime.shaderFilterReason;
            }
            if (blockedKey.isEmpty()) { accepted = true; break; }
            if (key.isEmpty()) { key = blockedKey; reason = blockedReason; }
        }
        QJsonObject row{{QStringLiteral("id"), native::stableName(backend)},
            {QStringLiteral("installed"), installation.installed},
            {QStringLiteral("requiresAji"), std::all_of(alternatives.cbegin(), alternatives.cend(), [](const auto& item) { return item.aji; })},
            {QStringLiteral("validationRequired"), true}};
        if (reason.isEmpty() && !accepted) reason = QStringLiteral("The selected processing runtime is unavailable.");
        applyAvailability(row, accepted, accepted ? QString() : key, accepted ? QString() : reason);
        rows.append(row);
    }
    return rows;
}

QJsonArray preparedBackends(const ProcessingRuntime& runtime, std::optional<native::Backend> exactBackend = {}) {
    QJsonArray rows;
    for (const auto backend : native::allBackends()) {
        bool nativeAvailable = runtime.preparedNative && native::privateNativeCarries(backend) &&
            (!exactBackend || *exactBackend == backend);
#ifndef Q_OS_WIN
        nativeAvailable = false;
#endif
        const bool accepted = nativeAvailable && runtime.preparedStreamingAvailable;
        QString key, reason;
        if (!native::privateNativeCarries(backend)) {
            key = QStringLiteral("native.backendUnsupported"); reason = QStringLiteral("Prepared Native does not carry TensorRT for RTX.");
        } else if (exactBackend && *exactBackend != backend) {
            key = QStringLiteral("processing.recipeBackendMismatch"); reason = QStringLiteral("This recipe names a different backend.");
        } else if (nativeAvailable && !runtime.preparedStreamingAvailable) {
            key = QStringLiteral("processing.preparedStreamingUnavailable");
            reason = QStringLiteral("This Prepared Native runtime cannot yet guarantee processed frames from the start of a web stream.");
        } else if (!accepted) {
            key = QStringLiteral("native.runtimeUnavailable");
            reason = QStringLiteral("Prepared Native requires its Windows runtime to be selected; Standard AnimeJaNai is a separate mode.");
        }
        QJsonObject row{{QStringLiteral("id"), native::stableName(backend)}, {QStringLiteral("installed"), runtime.preparedNative},
            {QStringLiteral("requiresAji"), true}, {QStringLiteral("validationRequired"), true},
            {QStringLiteral("nativeAvailable"), nativeAvailable}, {QStringLiteral("streamingAvailable"), accepted}};
        applyAvailability(row, accepted, key, reason);
        rows.append(row);
    }
    return rows;
}

} // namespace

ProcessingRuntime processingRuntimeSnapshot() {
    const auto& runtime = native::currentSelection();
    ProcessingRuntime result;
    result.loaded = runtime.loaded;
    result.standardAji = native::isAnimeJanaiForkRuntime(runtime);
    result.preparedNative = runtime.loaded && runtime.kind == native::BundleKind::Native;
    result.reason = runtime.reason;
    return result;
}

QString processingFamilyName(ProcessingFamily family) {
    switch (family) {
    case ProcessingFamily::None: return QStringLiteral("none");
    case ProcessingFamily::Standard: return QStringLiteral("standard");
    case ProcessingFamily::PreparedNative: return QStringLiteral("prepared-native");
    }
    return {};
}

QJsonObject processingSelectionToJson(const ProcessingSelection& selection) {
    return {{QStringLiteral("family"), processingFamilyName(selection.family)},
        {QStringLiteral("selectionId"), selection.selectionId}, {QStringLiteral("selectionRevision"), selection.selectionRevision},
        {QStringLiteral("backend"), selection.backend ? QJsonValue(native::stableName(*selection.backend)) : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("anime4kId"), selection.anime4kId}, {QStringLiteral("anime4kScale"), selection.anime4kScale}};
}

bool parseProcessingSelection(const QJsonObject& object, ProcessingSelection* selection, QString* error) {
    if (error) error->clear();
    const auto fail = [&] { if (error) *error = QStringLiteral("The processing selection is invalid."); return false; };
    if (!selection) return fail();
    const QSet<QString> allowed{QStringLiteral("family"), QStringLiteral("selectionId"),
        QStringLiteral("selectionRevision"), QStringLiteral("backend"), QStringLiteral("anime4kId"), QStringLiteral("anime4kScale")};
    if (object.size() != allowed.size()) return fail();
    for (auto it = object.begin(); it != object.end(); ++it) if (!allowed.contains(it.key())) return fail();
    for (const auto& key : {QStringLiteral("family"), QStringLiteral("selectionId"), QStringLiteral("selectionRevision"), QStringLiteral("anime4kId")})
        if (!object.value(key).isString()) return fail();
    ProcessingSelection result;
    const auto family = object.value(QStringLiteral("family")).toString();
    if (family == QLatin1String("none")) result.family = ProcessingFamily::None;
    else if (family == QLatin1String("standard")) result.family = ProcessingFamily::Standard;
    else if (family == QLatin1String("prepared-native")) result.family = ProcessingFamily::PreparedNative;
    else return fail();
    result.selectionId = object.value(QStringLiteral("selectionId")).toString();
    result.selectionRevision = object.value(QStringLiteral("selectionRevision")).toString();
    result.anime4kId = object.value(QStringLiteral("anime4kId")).toString();
    const auto scale = object.value(QStringLiteral("anime4kScale"));
    if (!scale.isDouble() || (scale.toDouble() != 1 && scale.toDouble() != 2 && scale.toDouble() != 4)) return fail();
    result.anime4kScale = scale.toInt();
    if (result.anime4kId.isEmpty() && result.anime4kScale != 1) return fail();
    if (result.selectionId.size() > 512 || result.anime4kId.size() > 256 ||
        result.selectionId.contains(QChar::Null) || result.anime4kId.contains(QChar::Null)) return fail();
    const auto backend = object.value(QStringLiteral("backend"));
    if (!backend.isNull()) {
        if (!backend.isString()) return fail();
        result.backend = native::backendFromName(backend.toString());
        if (!result.backend) return fail();
    }
    if (result.family == ProcessingFamily::None) {
        if (!result.selectionId.isEmpty() || result.backend) return fail();
    } else if (result.selectionId.isEmpty() || !result.backend) return fail();
    const bool processed = result.family != ProcessingFamily::None || !result.anime4kId.isEmpty();
    if ((processed && !native::isSha256Hex(result.selectionRevision)) ||
        (!result.selectionRevision.isEmpty() && !native::isSha256Hex(result.selectionRevision))) return fail();
    *selection = std::move(result);
    return true;
}

QJsonObject processingEffectiveDescription(const ProcessingSelection& selection,
                                           const native::AnimeJanaiPlan& plan) {
    auto result = processingSelectionToJson(selection);
    QJsonArray stages;
    QString identity = QStringLiteral("unknown");
    if (plan.sourceMatchedChain) {
        const auto& chain = *plan.sourceMatchedChain;
        stages = chainDescription(chain).value(QStringLiteral("stages")).toArray();
        if (chain.rifeEnabled) {
            const auto code = native::AnimeJanaiConfigStore::rifeLabelToValue(chain.rifeModel).toInt();
            QString id = chain.rifeModel;
            for (const auto& pin : native::rifeModelPins())
                if (native::rifeModelCode(pin.version, pin.variant) == code && pin.ensemble == chain.rifeEnsemble) {
                    id = pin.fileName; break;
                }
            const QJsonObject rife{{QStringLiteral("kind"), QStringLiteral("rife")},
                {QStringLiteral("id"), id}, {QStringLiteral("label"), chain.rifeModel},
                {QStringLiteral("scale"), 1}, {QStringLiteral("factorNumerator"), chain.rifeFactorNumerator},
                {QStringLiteral("factorDenominator"), chain.rifeFactorDenominator},
                {QStringLiteral("beforeUpscale"), chain.rifeBeforeUpscale}, {QStringLiteral("ensemble"), chain.rifeEnsemble},
                {QStringLiteral("sceneThreshold"), chain.rifeSceneDetectThreshold},
                {QStringLiteral("sceneDetectEnhanced"), chain.rifeSceneDetectEnhanced}};
            if (chain.rifeBeforeUpscale) stages.prepend(rife); else stages.append(rife);
        }
        identity = plan.selectedChainNumber > 0 ? QStringLiteral("selected-plan") :
            selection.selectionId.startsWith(QLatin1String("builtin")) ? QStringLiteral("source-rule") : QStringLiteral("fixed-plan");
    } else if (!plan.enabled) {
        identity = QStringLiteral("fixed-plan");
    }
    if (!selection.anime4kId.isEmpty()) {
        const auto candidate = anime4k::candidateForId(selection.anime4kId);
        stages.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("anime4k")},
            {QStringLiteral("id"), selection.anime4kId}, {QStringLiteral("label"), candidate.label},
            {QStringLiteral("scale"), selection.anime4kScale}, {QStringLiteral("finishing"), true}});
    }
    for (qsizetype index = 0; index < stages.size(); ++index) {
        auto stage = stages[index].toObject();
        if (stage.contains(QStringLiteral("index"))) stage.insert(QStringLiteral("nativeStep"), stage.value(QStringLiteral("index")));
        stage.insert(QStringLiteral("index"), static_cast<int>(index) + 1);
        stages.replace(index, stage);
    }
    result.insert(QStringLiteral("stages"), stages);
    result.insert(QStringLiteral("stageIdentity"), identity);
    result.insert(QStringLiteral("selectedChain"), plan.selectedChainNumber > 0 ? QJsonValue(plan.selectedChainNumber) : QJsonValue(QJsonValue::Null));
    result.insert(QStringLiteral("sourceMatchedChain"), plan.sourceMatchedChain ? QJsonValue(plan.sourceMatchedChain->number) : QJsonValue(QJsonValue::Null));
    result.insert(QStringLiteral("chainIdentityConfirmed"), false);
    result.insert(QStringLiteral("nativeProcessingConfirmed"), false);
    result.insert(QStringLiteral("requiresAji"), plan.requiresAji);
    result.insert(QStringLiteral("note"), safeReason(plan.note));
    result.insert(QStringLiteral("output"), QJsonObject{{QStringLiteral("width"), QJsonValue(QJsonValue::Null)},
        {QStringLiteral("height"), QJsonValue(QJsonValue::Null)}, {QStringLiteral("fpsNumerator"), QJsonValue(QJsonValue::Null)},
        {QStringLiteral("fpsDenominator"), QJsonValue(QJsonValue::Null)}});
    return result;
}

static QJsonObject capabilitiesForConfig(const ProcessingRuntime& runtime,
                                        const native::AnimeJanaiConfig& config, QString configError) {
    const bool configValid = configError.isEmpty() && native::AnimeJanaiConfigStore::validateAnimeJanaiConfig(config, &configError);
    QVector<native::AnimeJanaiInstallation> installations;
    QJsonArray backends, selections, shaders, models;
    for (const auto backend : native::allBackends()) {
        const auto installed = native::describeAnimeJanaiInstallation(backend, false);
        installations.append(installed);
        QJsonObject row{{QStringLiteral("id"), native::stableName(backend)}, {QStringLiteral("label"), backendLabel(backend)},
            {QStringLiteral("installed"), installed.installed}, {QStringLiteral("platformSupported"), platformBackend(backend)}};
        applyAvailability(row, installed.installed, installed.reasonKey, installed.reason);
        backends.append(row);
    }
    const auto defaults = native::AnimeJanaiConfigStore::defaultProfiles(config);
    const auto presets = native::animeJanaiPresets(config);
    const auto rifeStore = native::rifeArchiveStore();
    for (const auto& preset : presets) {
        QString category = QStringLiteral("spatial");
        if (preset.id.startsWith(QLatin1String("builtin_slot:"))) category = QStringLiteral("profile");
        else if (preset.id.startsWith(QLatin1String("builtin"))) category = QStringLiteral("builtin");
        else if (preset.id.startsWith(QLatin1String("spatial:custom:"))) category = QStringLiteral("custom");
        else if (preset.rife) category = QStringLiteral("rife");
        const auto& profileChoices = category == QLatin1String("profile") ? config.customSlots : defaults;
        const auto slot = std::find_if(profileChoices.cbegin(), profileChoices.cend(), [&](const auto& value) { return value.number == preset.slot; });
        QJsonArray chains, stages;
        QVector<Requirements> requirements;
        if ((category == QLatin1String("profile") || category == QLatin1String("builtin")) && slot != profileChoices.cend()) {
            for (const auto& chain : slot->chains) {
                chains.append(chainDescription(chain));
                requirements.append(Requirements{chainNeedsAji(chain), chainUsesShaders(chain), chainRequiresShaderUpload(chain)});
            }
            if (chains.size() == 1) stages = chains.first().toObject().value(QStringLiteral("stages")).toArray();
        } else {
            requirements.append(Requirements{true, false});
            stages.append(QJsonObject{{QStringLiteral("index"), 1},
                {QStringLiteral("kind"), preset.rife ? QStringLiteral("rife") : QStringLiteral("onnx")},
                {QStringLiteral("id"), preset.id}, {QStringLiteral("label"), preset.label}});
        }
        if (requirements.isEmpty()) requirements.append(Requirements{true, false});
        bool supported = preset.supported && configValid;
        QString intrinsicReason = configValid ? preset.reason : configError;
        bool heavy = false;
        if (preset.rife) {
            for (const auto& pin : native::rifeModelPins()) if (pin.fileName == preset.modelFile) {
                const auto stored = native::storedRifeGraph(rifeStore, pin);
                heavy = pin.variant == native::RifeVariant::Heavy;
                if (!stored.installed) { supported = false; intrinsicReason = stored.reason; }
                auto stage = stages.first().toObject();
                stage.insert(QStringLiteral("factorNumerator"), 2); stage.insert(QStringLiteral("factorDenominator"), 1);
                stage.insert(QStringLiteral("model"), pin.fileName); stage.insert(QStringLiteral("ensemble"), pin.ensemble);
                stages.replace(0, stage);
                break;
            }
        }
        for (qsizetype i = 0; i < chains.size(); ++i) {
            auto chain = chains[i].toObject();
            chain.insert(QStringLiteral("backends"), standardBackends(runtime, installations,
                {requirements.at(i)}, supported, intrinsicReason, heavy));
            chains.replace(i, chain);
        }
        selections.append(QJsonObject{{QStringLiteral("family"), QStringLiteral("standard")},
            {QStringLiteral("id"), preset.id}, {QStringLiteral("label"), preset.label}, {QStringLiteral("category"), category},
            {QStringLiteral("sourceDependent"), !chains.isEmpty()},
            {QStringLiteral("requiresAji"), std::all_of(requirements.cbegin(), requirements.cend(), [](const auto& value) { return value.aji; })},
            {QStringLiteral("stages"), stages}, {QStringLiteral("chains"), chains},
            {QStringLiteral("backends"), standardBackends(runtime, installations, requirements, supported, intrinsicReason, heavy)}});
    }
    for (const auto& model : native::listCustomAnimeJanaiModels()) {
        models.append(QJsonObject{{QStringLiteral("id"), model.id}, {QStringLiteral("label"), model.displayName},
            {QStringLiteral("family"), QStringLiteral("standard")}, {QStringLiteral("sha256"), model.sha256},
            {QStringLiteral("bytes"), model.bytes}, {QStringLiteral("registered"), model.valid},
            {QStringLiteral("scaleHint"), model.scaleFactor}});
    }
    for (const auto& model : native::upscalerCatalog()) {
        const bool installed = !native::installedUpscalerPath(model).isEmpty();
        selections.append(QJsonObject{{QStringLiteral("family"), QStringLiteral("standard")},
            {QStringLiteral("id"), QStringLiteral("upscaler:") + model.fileName}, {QStringLiteral("label"), model.displayName},
            {QStringLiteral("category"), QStringLiteral("upscaler")}, {QStringLiteral("sourceDependent"), false},
            {QStringLiteral("requiresAji"), true}, {QStringLiteral("chains"), QJsonArray{}},
            {QStringLiteral("stages"), QJsonArray{QJsonObject{{QStringLiteral("index"), 1}, {QStringLiteral("kind"), QStringLiteral("onnx")},
                {QStringLiteral("id"), model.id}, {QStringLiteral("label"), model.displayName}, {QStringLiteral("scale"), model.scale},
                {QStringLiteral("precision"), model.precision}}}},
            {QStringLiteral("backends"), standardBackends(runtime, installations, {{true, false}}, installed && configValid,
                configValid ? QStringLiteral("Download this model in the native model manager first.") : configError)}});
    }
    for (const auto& profile : native::profileTemplates()) {
        QJsonArray chains;
        for (const auto& window : profile.windows) {
            const QJsonArray windowStages{QJsonObject{{QStringLiteral("kind"), QStringLiteral("onnx")},
                {QStringLiteral("id"), window.modelSha256}, {QStringLiteral("label"), window.modelName}}};
            chains.append(QJsonObject{{QStringLiteral("minPixels"), window.minPixels},
                {QStringLiteral("maxPixels"), window.maxPixels}, {QStringLiteral("minFps"), window.minFps},
                {QStringLiteral("maxFps"), window.maxFps}, {QStringLiteral("stages"), windowStages}});
        }
        selections.append(QJsonObject{{QStringLiteral("family"), QStringLiteral("prepared-native")},
            {QStringLiteral("id"), profile.id}, {QStringLiteral("label"), profile.label}, {QStringLiteral("category"), QStringLiteral("builtin")},
            {QStringLiteral("sourceDependent"), true}, {QStringLiteral("requiresAji"), true},
            {QStringLiteral("stages"), QJsonArray{}}, {QStringLiteral("chains"), chains}, {QStringLiteral("backends"), preparedBackends(runtime)}});
    }
    const auto recipes = native::UserRecipeStore().recipes();
    for (const auto& recipe : recipes) {
        QJsonArray stages;
        for (const auto& step : recipe.spatial) stages.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("onnx")},
            {QStringLiteral("id"), step.modelId}, {QStringLiteral("label"), step.modelId},
            {QStringLiteral("preResizeEnabled"), step.preResizeEnabled},
            {QStringLiteral("preResizeWidth"), step.preResize.width()}, {QStringLiteral("preResizeHeight"), step.preResize.height()}});
        if (recipe.temporal) {
            const auto& stage = *recipe.temporal;
            const QJsonObject temporal{{QStringLiteral("kind"), QStringLiteral("rife")}, {QStringLiteral("id"), stage.modelId()},
                {QStringLiteral("label"), stage.modelId()}, {QStringLiteral("factorNumerator"), stage.factor.num},
                {QStringLiteral("factorDenominator"), stage.factor.den}, {QStringLiteral("sceneThreshold"), stage.sceneThreshold},
                {QStringLiteral("ensemble"), stage.ensemble}};
            if (stage.order == native::TemporalOrder::BeforeSpatial) stages.prepend(temporal); else stages.append(temporal);
        }
        selections.append(QJsonObject{{QStringLiteral("family"), QStringLiteral("prepared-native")},
            {QStringLiteral("id"), recipe.id}, {QStringLiteral("label"), recipe.label}, {QStringLiteral("category"), QStringLiteral("recipe")},
            {QStringLiteral("sourceDependent"), true}, {QStringLiteral("requiresAji"), true},
            {QStringLiteral("stages"), stages}, {QStringLiteral("chains"), QJsonArray{}},
            {QStringLiteral("backends"), preparedBackends(runtime, recipe.backend)}, {QStringLiteral("recipe"), native::recipeToJson(recipe)}});
    }
    const auto shaderDirectory = anime4k::findShadersDir();
    QJsonArray shaderIdentity;
    for (const auto& mode : anime4k::availableModes()) {
        if (mode.mode == anime4k::Mode::Off) continue;
        const auto candidate = anime4k::candidateForId(mode.id, shaderDirectory);
        const bool complete = anime4k::chainIsComplete(candidate, shaderDirectory);
        const bool usable = complete && runtime.loaded && runtime.shaderFilterAvailable != false;
        QJsonObject row{{QStringLiteral("id"), mode.id}, {QStringLiteral("label"), mode.label},
            {QStringLiteral("category"), mode.category}, {QStringLiteral("scale"), candidate.scale},
            {QStringLiteral("outputScales"), QJsonArray{1, 2, 4}}, {QStringLiteral("defaultOutputScale"), 2},
            {QStringLiteral("validationRequired"), true}};
        const QString key = !complete ? QStringLiteral("processing.shaderMissing") : !runtime.loaded ?
            QStringLiteral("processing.runtimeUnavailable") : QStringLiteral("processing.shaderFilterUnavailable");
        const QString reason = !complete ? QStringLiteral("One or more native shader files are missing.") :
            !runtime.loaded ? runtime.reason : runtime.shaderFilterReason;
        applyAvailability(row, usable, usable ? QString() : key, usable ? QString() : reason);
        shaders.append(row);
        for (const auto& name : mode.files) {
            const QFileInfo file(shaderDirectory + QLatin1Char('/') + name);
            shaderIdentity.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("size"), file.size()},
                {QStringLiteral("modified"), file.lastModified().toMSecsSinceEpoch()}});
        }
    }
    QJsonObject result{{QStringLiteral("schema"), QStringLiteral("mikai.companion.capabilities/1")},
        {QStringLiteral("backends"), backends}, {QStringLiteral("selections"), selections},
        {QStringLiteral("anime4k"), shaders}, {QStringLiteral("models"), models}};
    // Only bounded metadata enters the generation. Whole graph verification is
    // the existing native planner's worker task, never catalogue enumeration.
    QJsonObject fingerprint = result;
    fingerprint.insert(QStringLiteral("manager"), native::AnimeJanaiConfigStore::serialize(config));
    fingerprint.insert(QStringLiteral("shaderInventory"), shaderIdentity);
    const auto revision = QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(fingerprint).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
    result.insert(QStringLiteral("revision"), revision);
    for (const auto& key : {QStringLiteral("selections"), QStringLiteral("anime4k")}) {
        auto rows = result.value(key).toArray();
        for (qsizetype i = 0; i < rows.size(); ++i) { auto row = rows[i].toObject(); row.insert(QStringLiteral("revision"), revision); rows.replace(i, row); }
        result.insert(key, rows);
    }
    QJsonArray families;
    for (const auto family : {ProcessingFamily::None, ProcessingFamily::Standard, ProcessingFamily::PreparedNative}) {
        QJsonObject row{{QStringLiteral("id"), processingFamilyName(family)}, {QStringLiteral("revision"), revision},
            {QStringLiteral("label"), family == ProcessingFamily::None ? QStringLiteral("Original") :
                family == ProcessingFamily::Standard ? QStringLiteral("Standard AnimeJaNai") : QStringLiteral("Prepared Native")}};
        bool available = family != ProcessingFamily::PreparedNative ||
            (runtime.preparedNative && runtime.preparedStreamingAvailable);
#ifndef Q_OS_WIN
        if (family == ProcessingFamily::PreparedNative) available = false;
#endif
        const bool streamingBlocked = runtime.preparedNative && !runtime.preparedStreamingAvailable;
        applyAvailability(row, available, available ? QString() : streamingBlocked ?
            QStringLiteral("processing.preparedStreamingUnavailable") : QStringLiteral("native.runtimeUnavailable"),
            available ? QString() : streamingBlocked ?
                QStringLiteral("This Prepared Native runtime cannot yet guarantee processed frames from the start of a web stream.") :
                QStringLiteral("Prepared Native requires its Windows runtime; Standard AnimeJaNai is a separate mode."));
        families.append(row);
    }
    result.insert(QStringLiteral("families"), families);
    ProcessingSelection current;
    const QSettings settings;
    current.selectionId = settings.value(QStringLiteral("player/animejanai/preset")).toString();
    current.anime4kId = settings.value(QStringLiteral("player/anime4k")).toString();
    if (current.anime4kId == QLatin1String("off")) current.anime4kId.clear();
    current.anime4kScale = current.anime4kId.isEmpty() ? 1 : 2;
    const auto privatePreferences = native::loadNativePreferences();
    if (privatePreferences.enabled) {
        current.family = ProcessingFamily::PreparedNative; current.selectionId = privatePreferences.recipeId; current.backend = privatePreferences.backend;
    } else if (!current.selectionId.isEmpty()) {
        current.family = ProcessingFamily::Standard;
        current.backend = native::backendFromName(settings.value(QStringLiteral("player/animejanai/backend")).toString()).value_or(native::Backend::TensorRT);
    }
    current.selectionRevision = current.family != ProcessingFamily::None || !current.anime4kId.isEmpty() ? revision : QString();
    result.insert(QStringLiteral("current"), processingSelectionToJson(current));

    // A fresh Web session has its own processing default; it must not inherit
    // a saved desktop RIFE/custom chain or finishing shader. The built-in
    // Balanced profile is spatial-only, including its source-dependent SD/HD
    // alternatives. Explicit saved Web choices and "Use PC settings" remain
    // separate consumers of this catalogue and `current` respectively.
    ProcessingSelection defaultSelection;
    defaultSelection.family = ProcessingFamily::Standard;
    defaultSelection.selectionId = QStringLiteral("builtin1002");
    defaultSelection.selectionRevision = revision;
    const auto savedBackend = native::backendFromName(
        settings.value(QStringLiteral("player/animejanai/backend")).toString());
    const auto eligibleBackend = [](native::Backend backend) {
        return platformBackend(backend) && validateProcessingStreamBackend(backend, true);
    };
    native::Backend defaultBackend = savedBackend && eligibleBackend(*savedBackend)
        ? *savedBackend : native::Backend::TensorRT;
    const auto backendChoices = native::allBackends();
    const auto isInstalled = [&](native::Backend backend) {
        const auto index = backendChoices.indexOf(backend);
        return index >= 0 && installations.at(index).installed;
    };
    if (!isInstalled(defaultBackend)) {
        for (const auto backend : backendChoices) {
            if (eligibleBackend(backend) && isInstalled(backend)) {
                defaultBackend = backend;
                break;
            }
        }
    }
    // Absence of a suitable installed backend leaves a named unavailable
    // Balanced request. It never turns processing off or rewrites preferences.
    defaultSelection.backend = defaultBackend;
    result.insert(QStringLiteral("defaultSelection"), processingSelectionToJson(defaultSelection));
    return result;
}

QJsonObject processingCapabilities(const ProcessingRuntime& runtime) {
    QString error;
    const auto config = native::AnimeJanaiConfigStore::load(&error);
    return capabilitiesForConfig(runtime, config, error);
}

bool validateProcessingStreamBackend(native::Backend backend, bool requiresAji,
                                     QString* reasonKey, QString* reason) {
    if (reasonKey) reasonKey->clear();
    if (reason) reason->clear();
    // Pinned animejanai-inference v0.33.0 returns policy 0 for TensorRT-RTX;
    // the mpv fork requires policy 1 for both prepare and required streaming.
    // Classic TensorRT and DirectML implement that policy. Shader-only plans
    // never instantiate an AJI backend and do not inherit this restriction.
    if (!requiresAji || backend != native::Backend::TensorRTRTX) return true;
    if (reasonKey) *reasonKey = QStringLiteral("processing.streamingBackendUnsupported");
    if (reason) *reason = QStringLiteral("This TensorRT for RTX runtime does not support progressive web processing. Select TensorRT or DirectML, or use a shader-only native chain.");
    return false;
}

bool validateProcessingStreamPlan(const native::AnimeJanaiPlan& plan,
                                  QString* reasonKey, QString* reason) {
    if (!validateProcessingStreamBackend(plan.backend, plan.requiresAji, reasonKey, reason)) return false;
    if (!plan.enabled || !plan.requiresAji) return true;
    bool shaderSeen = false;
    for (const auto& stage : plan.stages) {
        if (stage.kind == native::AnimeJanaiPlanStage::Kind::Anime4K) shaderSeen = true;
        else if (shaderSeen && stage.kind == native::AnimeJanaiPlanStage::Kind::Aji)
            return validateShaderUpload(plan.backend, true, reasonKey, reason);
    }
    return true;
}

bool validateProcessingSelection(const ProcessingSelection& selection, const ProcessingRuntime& runtime,
                                 QString* reasonKey, QString* reason,
                                 std::shared_ptr<const native::AnimeJanaiConfig>* acceptedConfig) {
    if (acceptedConfig) acceptedConfig->reset();
    if (reasonKey) reasonKey->clear();
    if (reason) reason->clear();
    const auto fail = [&](const QString& key, const QString& text) {
        if (reasonKey) *reasonKey = key;
        if (reason) *reason = safeReason(text);
        return false;
    };
    if (selection.family == ProcessingFamily::None && selection.anime4kId.isEmpty()) return true;
    QString configError;
    const auto config = native::AnimeJanaiConfigStore::load(&configError);
    const auto capabilities = capabilitiesForConfig(runtime, config, configError);
    const auto accept = [&] {
        if (acceptedConfig && selection.family == ProcessingFamily::Standard)
            *acceptedConfig = std::make_shared<const native::AnimeJanaiConfig>(config);
        return true;
    };
    if (selection.selectionRevision != capabilities.value(QStringLiteral("revision")).toString())
        return fail(QStringLiteral("selectionChanged"), QStringLiteral("The native processing catalogue changed. Refresh it and select the pipeline again."));
    if (!selection.anime4kId.isEmpty()) {
        bool found = false;
        for (const auto& value : capabilities.value(QStringLiteral("anime4k")).toArray()) {
            const auto row = value.toObject();
            if (row.value(QStringLiteral("id")).toString() != selection.anime4kId) continue;
            found = true;
            if (row.value(QStringLiteral("status")) != QLatin1String("selectable"))
                return fail(row.value(QStringLiteral("reasonKey")).toString(), row.value(QStringLiteral("reason")).toString());
            break;
        }
        if (!found) return fail(QStringLiteral("processing.unknownShader"), QStringLiteral("The selected Anime4K mode no longer exists."));
    }
    if (selection.family == ProcessingFamily::None) return accept();
    for (const auto& value : capabilities.value(QStringLiteral("selections")).toArray()) {
        const auto row = value.toObject();
        if (row.value(QStringLiteral("family")).toString() != processingFamilyName(selection.family) ||
            row.value(QStringLiteral("id")).toString() != selection.selectionId) continue;
        for (const auto& entry : row.value(QStringLiteral("backends")).toArray()) {
            const auto backend = entry.toObject();
            if (!selection.backend || backend.value(QStringLiteral("id")).toString() != native::stableName(*selection.backend)) continue;
            if (backend.value(QStringLiteral("status")) == QLatin1String("selectable")) return accept();
            return fail(backend.value(QStringLiteral("reasonKey")).toString(), backend.value(QStringLiteral("reason")).toString());
        }
        return fail(QStringLiteral("processing.backendUnavailable"), QStringLiteral("The selected backend cannot run this native selection."));
    }
    return fail(QStringLiteral("processing.unknownSelection"), QStringLiteral("The selected native pipeline no longer exists."));
}

} // namespace mplayer::cast
