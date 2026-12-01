#include "companion/PreparedProcessing.hpp"

#include "cast/ProgressiveEncoder.hpp"
#include "native/prepare/NativePreparedPlan.hpp"
#include "state/NativePlaybackAssembly.hpp"

#include <QCoreApplication>
#include <limits>
#include <memory>
#include <mutex>

namespace mikai::app {

void installCompanionPreparedProcessingResolver() {
    static std::once_flag installed;
    std::call_once(installed, [] {
        mplayer::cast::setPreparedProcessingResolver(
            [](const mplayer::cast::ProcessingSelection& selection,
               const mplayer::native::NativePreparationContext& context,
               const QString& requestId, quint64 revision, quint64 sourceEpoch,
               QString* reasonKey, QString* reason)
                -> std::optional<mplayer::cast::PreparedProcessingAdmission> {
                using namespace mplayer;
                if (selection.family != cast::ProcessingFamily::PreparedNative ||
                    !selection.backend.has_value() || requestId.isEmpty() ||
                    sourceEpoch == 0 ||
                    revision > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
                    if (reasonKey) *reasonKey = QStringLiteral("companion.native.request");
                    if (reason) *reason = QCoreApplication::translate("CompanionProcessing",
                        "The encoder supplied no complete prepared admission identity.");
                    return std::nullopt;
                }
                NativeAssemblyRequest input;
                input.selection.recipeId = selection.selectionId;
                input.selection.backend = *selection.backend;
                input.context = context;
                input.requestId = requestId;
                input.revision = static_cast<qint64>(revision);
                input.coreEpoch = sourceEpoch;
                const NativeAssemblyOutcome assembled = assembleNativeAdmission(input);
                if (!assembled.ok) {
                    if (reasonKey) *reasonKey = assembled.reasonKey;
                    if (reason) *reason = assembled.reason;
                    return std::nullopt;
                }
                auto admitted = native::resolvePreparedAdmission(
                    assembled.request, reasonKey, reason);
                if (!admitted) return std::nullopt;
                auto ownership =
                    std::make_shared<native::PreparedAdmission>(std::move(*admitted));
                cast::PreparedProcessingAdmission result;
                result.command = ownership->command;
                result.ownership = std::move(ownership);
                // This is a proved admission request, not observed output.
                // The helper's own acknowledgement and output evidence are
                // still required before any effective state is published.
                result.effectiveProcessing = QJsonObject{
                    {QStringLiteral("family"), QStringLiteral("prepared-native")},
                    {QStringLiteral("selectionId"), selection.selectionId},
                    {QStringLiteral("backend"), native::stableName(*selection.backend)},
                    {QStringLiteral("confirmed"), false}};
                return result;
            });
    });
}

} // namespace mikai::app
