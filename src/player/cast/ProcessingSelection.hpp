#pragma once

#include "../native/status/NativeTypes.hpp"
#include "../native/components/AnimeJanaiConfig.hpp"
#include <QJsonObject>
#include <QString>
#include <optional>
#include <memory>

namespace mplayer::native { struct AnimeJanaiPlan; }

namespace mplayer::cast {

// Stable native identities. The web request never supplies a filesystem path,
// a filter expression, a model replacement, or a different backend fallback.
enum class ProcessingFamily { None, Standard, PreparedNative };

struct ProcessingSelection {
    ProcessingFamily family = ProcessingFamily::None;
    QString selectionId;
    QString selectionRevision;
    std::optional<native::Backend> backend;
    QString anime4kId; // Empty means off; otherwise the native candidate ID.
    int anime4kScale = 1; // 1, 2 or 4; canonical 1 while off, applied after the native plan.
    bool operator==(const ProcessingSelection&) const = default;
};

// Capture the selected runtime on the GUI thread before scheduling work. A
// worker must not inspect startup's mutable runtime-selection globals.
struct ProcessingRuntime {
    bool loaded = false;
    bool standardAji = false;
    bool preparedNative = false;
    // Native playback availability alone cannot prove admission before the
    // encoder emits its first frame. Keep this separate and default closed.
    bool preparedStreamingAvailable = false;
    QString reason;
    // Observation from the encoding runtime, not from shader asset presence.
    // Unknown requires validation by the actual encoder before publication.
    std::optional<bool> shaderFilterAvailable;
    QString shaderFilterReason;
};

ProcessingRuntime processingRuntimeSnapshot();
QString processingFamilyName(ProcessingFamily family);
QJsonObject processingSelectionToJson(const ProcessingSelection& selection);
bool parseProcessingSelection(const QJsonObject& object, ProcessingSelection* selection,
                              QString* error = nullptr);

// Path-free configured plan metadata. Runtime confirmation and observed output
// must be filled separately by the encoder; a source-rule match is not a
// per-model or per-chain receipt from AJI.
QJsonObject processingEffectiveDescription(const ProcessingSelection& selection,
                                           const native::AnimeJanaiPlan& plan);

// Worker-only, metadata enumeration. Does not prepare a plan, hash ONNX graphs,
// install components, write preferences, or execute inference.
QJsonObject processingCapabilities(const ProcessingRuntime& runtime);

// Pinned AJI streaming-policy admission, independent of source-rule selection.
// Catalogue enumeration checks each conditional alternative independently.
bool validateProcessingStreamBackend(native::Backend backend, bool requiresAji,
                                     QString* reasonKey = nullptr,
                                     QString* reason = nullptr);

// Recheck the canonical source-selected stages before any producer starts.
// This includes required software-to-hardware bridges after shader stages;
// a conditional profile may have admitted a different, valid alternative.
bool validateProcessingStreamPlan(const native::AnimeJanaiPlan& plan,
                                  QString* reasonKey = nullptr, QString* reason = nullptr);

// Worker-only static admission/revision check. The source-aware native planner
// and the encoder still prove the actual selected chain and activation later.
bool validateProcessingSelection(const ProcessingSelection& selection,
                                 const ProcessingRuntime& runtime,
                                 QString* reasonKey = nullptr, QString* reason = nullptr,
                                 std::shared_ptr<const native::AnimeJanaiConfig>* acceptedConfig = nullptr);

} // namespace mplayer::cast
