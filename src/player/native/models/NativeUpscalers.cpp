#include "NativeUpscalers.hpp"
#include "NativeModelFiles.hpp"

#include <backend/Cancellation.hpp>

#include "native/components/AnimeJanaiConfig.hpp"
#include "native/bundle/NativePaths.hpp"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryFile>

namespace mplayer {
namespace native {

namespace {

// The licence position is the acquisition record's, not an invention: neither
// publisher ships a licence in the download and this project redistributes
// neither graph. The viewer fetches the pinned bytes for private use, and the
// catalogue states exactly that instead of implying a permission that was never
// granted.
const QString kUndeclaredLicense = QStringLiteral(
    "The model card declares no licence. Downloaded by the viewer for private use; "
    "this project does not redistribute these bytes.");

QVector<UpscalerModel> makeCatalog() {
    return {
        {QStringLiteral("sha256:78baa685a1a92cac6e14ab2af2a8ad0ef56fa48629563b1414e3a7acc54d86e2"),
         QStringLiteral("4x Real-ESRGAN AnimeVideo v3 (fp32)"),
         QStringLiteral("realesr-animevideov3-4x-fp32.onnx"),
         QStringLiteral("https://huggingface.co/buckets/smyhlin/realesr-animevideov3-bucket/"
                        "resolve/model.onnx?download=true"),
         2492908,
         QStringLiteral("78baa685a1a92cac6e14ab2af2a8ad0ef56fa48629563b1414e3a7acc54d86e2"),
         4,
         QStringLiteral("fp32"),
         QStringLiteral("https://huggingface.co/buckets/smyhlin/realesr-animevideov3-bucket"),
         kUndeclaredLicense},
        {QStringLiteral("sha256:3e8ba0496441c428408c9b8f1192d956100095f4a978322aa93fcd630ce144c9"),
         QStringLiteral("4x Real-ESRGAN AnimeVideo v3 (fp16)"),
         QStringLiteral("realesr-animevideov3-4x-fp16.onnx"),
         QStringLiteral("https://huggingface.co/buckets/smyhlin/realesr-animevideov3-bucket/"
                        "resolve/model_fp16.onnx?download=true"),
         1253495,
         QStringLiteral("3e8ba0496441c428408c9b8f1192d956100095f4a978322aa93fcd630ce144c9"),
         4,
         QStringLiteral("fp16"),
         QStringLiteral("https://huggingface.co/buckets/smyhlin/realesr-animevideov3-bucket"),
         kUndeclaredLicense},
        {QStringLiteral("sha256:eef4f756cebad996c95d11aa863cba0d70174ec2865f87d5b1bb5cc69578ff3c"),
         QStringLiteral("2x HFA2kCompact (fp32)"),
         QStringLiteral("2xHFA2kCompact-fp32-opset17.onnx"),
         QStringLiteral("https://huggingface.co/nesaorg/2xHFA2kCompact_fp32_opset17/resolve/main/"
                        "2xHFA2kCompact_fp32_opset17.onnx"),
         2412381,
         QStringLiteral("eef4f756cebad996c95d11aa863cba0d70174ec2865f87d5b1bb5cc69578ff3c"),
         2,
         QStringLiteral("fp32"),
         QStringLiteral("https://huggingface.co/nesaorg/2xHFA2kCompact_fp32_opset17"),
         kUndeclaredLicense},
        {QStringLiteral("sha256:aac5853cc061a53126d733c16e0a2532ec4c029c1449fdede40d5139c995d3ff"),
         QStringLiteral("2x HFA2kCompact multijpg (fp32)"),
         QStringLiteral("2xHFA2k-compact-multijpg-fp32-opset17.onnx"),
         QStringLiteral("https://huggingface.co/nesaorg/"
                        "2xHFA2k_compact_multijpg_fp32_opset17/resolve/main/"
                        "2xHFA2k_compact_multijpg_fp32_opset17.onnx"),
         2412381,
         QStringLiteral("aac5853cc061a53126d733c16e0a2532ec4c029c1449fdede40d5139c995d3ff"),
         2,
         QStringLiteral("fp32"),
         QStringLiteral("https://huggingface.co/nesaorg/2xHFA2k_compact_multijpg_fp32_opset17"),
         kUndeclaredLicense},
    };
}

}  // namespace

bool verifyUpscalerBytes(const UpscalerModel& model, const QByteArray& bytes,
                         QString* reasonOut) {
    const auto fail = [reasonOut](const QString& reason) {
        if (reasonOut != nullptr) *reasonOut = reason;
        return false;
    };
    if (model.sha256.isEmpty() || model.bytes <= 0) return fail(QStringLiteral("invalid pin"));
    // Length first: a truncated transfer never has to be hashed to be refused.
    if (bytes.size() != model.bytes) {
        return fail(QStringLiteral("expected %1 bytes, received %2")
                        .arg(model.bytes)
                        .arg(bytes.size()));
    }
    const QString actual = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    if (actual != model.sha256) {
        return fail(QStringLiteral("digest mismatch: expected %1, received %2")
                        .arg(model.sha256, actual));
    }
    if (reasonOut != nullptr) reasonOut->clear();
    return true;
}

QString installedUpscalerPath(const UpscalerModel& model) {
    const QString path = QDir(customAnimeJanaiModelsDir()).filePath(model.fileName);
    return QFileInfo(path).isFile() ? path : QString();
}

namespace {

QString installUpscalerInput(const UpscalerModel& model, QIODevice& input, QString* reasonOut) {
    const auto fail = [reasonOut](const QString& reason) {
        if (reasonOut) *reasonOut = reason;
        return QString();
    };
    QString reason;
    if (!detail::copyPinnedModel(input, nullptr, model.bytes, model.sha256, &reason)) {
        return fail(reason);
    }
    static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*\\.onnx$"));
    if (!safeName.match(model.fileName).hasMatch()) {
        return fail(QCoreApplication::translate("NativeUpscalers", "The model filename is invalid."));
    }
    const QString directory = customAnimeJanaiModelsDir();
    const auto owned = [&] {
        return !directory.isEmpty() && nativePathTrust(directory, true).trusted &&
               pathWithinRoot(nativeRoot(), directory) &&
               pathHasNoReparsePoints(nativeRoot(), directory);
    };
    if (!owned() || !QDir().mkpath(directory) || !owned()) {
        return fail(QCoreApplication::translate("NativeUpscalers", "The app-owned model store is unavailable or redirected."));
    }
    const QString target = QDir(directory).filePath(model.fileName);
    const QString sidecar = target + QStringLiteral(".source.json");
    const QString lockPath = target + QStringLiteral(".install.lock");
    if (QFileInfo(lockPath).isSymLink()) {
        return fail(QCoreApplication::translate("NativeUpscalers", "The model installation lock is redirected."));
    }
    QLockFile lock(lockPath);
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        return fail(QCoreApplication::translate("NativeUpscalers", "This model is already being installed."));
    }

    // Verify existing bytes without loading a second graph into memory. A
    // matching graph is a no-op only when its owned integrity record also
    // matches; an orphan/corrupt record must never be treated as registration.
    const QFileInfo existingInfo(target);
    if (existingInfo.exists() || existingInfo.isSymLink()) {
        if (!existingInfo.isFile() || existingInfo.isSymLink() ||
            !pathHasNoReparsePoints(nativeRoot(), target)) {
            return fail(QCoreApplication::translate("NativeUpscalers", "The existing model is not an app-owned regular file."));
        }
        QFile existing(target);
        if (!existing.open(QIODevice::ReadOnly) ||
            !detail::copyPinnedModel(existing, nullptr, model.bytes, model.sha256, &reason)) {
            return fail(reason.isEmpty() ? existing.errorString() : reason);
        }
        const auto registered = findCustomAnimeJanaiModel(model.fileName);
        if (registered && registered->bytes == model.bytes &&
            registered->sha256.compare(model.sha256, Qt::CaseInsensitive) == 0 &&
            QFileInfo(registered->filePath).canonicalFilePath() == existingInfo.canonicalFilePath()) {
            if (reasonOut) reasonOut->clear();
            return registered->id;
        }
        if (QFileInfo::exists(sidecar) || QFileInfo(sidecar).isSymLink()) {
            return fail(QCoreApplication::translate("NativeUpscalers", "The existing model integrity record does not match its pin."));
        }
        CustomAnimeJanaiModel registeredExisting;
        if (!registerOwnedCustomAnimeJanaiModel(target, &registeredExisting, &reason)) {
            return fail(reason);
        }
        if (registeredExisting.bytes != model.bytes ||
            registeredExisting.sha256.compare(model.sha256, Qt::CaseInsensitive) != 0) {
            QFile::remove(sidecar);
            return fail(QCoreApplication::translate("NativeUpscalers", "The model changed while its integrity record was being prepared."));
        }
        if (reasonOut) reasonOut->clear();
        return registeredExisting.id;
    }
    if (QFileInfo::exists(sidecar) || QFileInfo(sidecar).isSymLink()) {
        return fail(QCoreApplication::translate("NativeUpscalers", "A model integrity record already exists at the destination."));
    }

    // A private sibling is hash-checked while copying. rename() refuses an
    // existing target, unlike committing QSaveFile over a racing installation.
    QTemporaryFile staged(QDir(directory).filePath(
        QStringLiteral(".%1.part-XXXXXX").arg(model.fileName)));
    if (!staged.open()) return fail(staged.errorString());
    if (!detail::copyPinnedModel(input, &staged, model.bytes, model.sha256, &reason)) {
        return fail(reason);
    }
    const bool flushed = staged.flush();
    staged.close();
    if (!flushed || staged.error() != QFileDevice::NoError) return fail(staged.errorString());
    if (mikai::backend::WorkCancellationScope::cancellationRequested()) {
        return fail(QCoreApplication::translate("NativeUpscalers", "Model publication was cancelled."));
    }
    if (!owned() || QFileInfo::exists(sidecar) || QFileInfo(sidecar).isSymLink() ||
        !staged.rename(target)) {
        return fail(QCoreApplication::translate("NativeUpscalers", "The verified model could not be published without replacing an existing file."));
    }

    // The temporary file retains ownership through registration: a failure
    // removes only this call's new graph, never a pre-existing graph or record.
    CustomAnimeJanaiModel registered;
    if (!registerOwnedCustomAnimeJanaiModel(target, &registered, &reason)) return fail(reason);
    if (registered.bytes != model.bytes ||
        registered.sha256.compare(model.sha256, Qt::CaseInsensitive) != 0) {
        QFile::remove(sidecar);
        return fail(QCoreApplication::translate("NativeUpscalers", "The model changed while its integrity record was being prepared."));
    }
    staged.setAutoRemove(false);
    if (reasonOut) reasonOut->clear();
    return registered.id;
}

}  // namespace

QString installUpscalerBytes(const UpscalerModel& model, const QByteArray& bytes,
                             QString* reasonOut) {
    QBuffer input;
    input.setData(bytes);
    input.open(QIODevice::ReadOnly);
    return installUpscalerInput(model, input, reasonOut);
}

QString installUpscalerFile(const UpscalerModel& model, const QString& sourcePath,
                            QString* reasonOut) {
    const QFileInfo info(sourcePath);
    QFile input(sourcePath);
    if (!info.isFile() || info.isSymLink() || !input.open(QIODevice::ReadOnly)) {
        if (reasonOut) *reasonOut = QCoreApplication::translate(
            "NativeUpscalers", "The model input is not a readable regular file.");
        return {};
    }
    return installUpscalerInput(model, input, reasonOut);
}

bool removeInstalledUpscaler(const UpscalerModel& model, QString* reasonOut) {
    const QString path = installedUpscalerPath(model);
    if (path.isEmpty()) {
        if (reasonOut != nullptr) *reasonOut = QStringLiteral("not installed");
        return false;
    }
    QString reason;
    const bool removed = removeCustomAnimeJanaiModel(model.fileName, &reason);
    if (!removed) {
        if (reasonOut != nullptr) *reasonOut = reason;
        return false;
    }
    if (reasonOut != nullptr) reasonOut->clear();
    return true;
}

QVector<UpscalerModel> upscalerCatalog() {
    return makeCatalog();
}

std::optional<UpscalerModel> upscalerForId(QStringView idOrName) {
    const QString key = idOrName.toString().trimmed();
    if (key.isEmpty()) return std::nullopt;
    for (const UpscalerModel& model : makeCatalog()) {
        // The row's own stem, never the caller's: comparing the key with a stem
        // derived from itself would match the first row for every input.
        if (key == model.id || key == model.fileName ||
            key == QFileInfo(model.fileName).completeBaseName()) {
            return model;
        }
    }
    return std::nullopt;
}

std::optional<UpscalerModel> upscalerForDigest(QStringView sha256) {
    const QString key = sha256.toString().trimmed().toLower();
    for (const UpscalerModel& model : makeCatalog()) {
        if (key == model.sha256) return model;
    }
    return std::nullopt;
}

}  // namespace native
}  // namespace mplayer
