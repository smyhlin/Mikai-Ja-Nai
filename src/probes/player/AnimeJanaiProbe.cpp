#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QSGRendererInterface>
#include <QSettings>
#include <QSize>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QVector>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QPointer>
#include <QTimer>
#include <QTest>
#include <QRegularExpression>
#include <QScreen>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "quick/PlayerController.hpp"
#include "quick/PlayerWindow.hpp"
#include "quick/MpvVideoItem.hpp"
#include "quick/PreparationWindow.hpp"
#include "core/RenderDiagnostics.hpp"
#include "core/VideoSession.hpp"
#include "native/bundle/NativePrefs.hpp"
#include "native/bundle/NativeRuntimeSelection.hpp"
#include "native/components/AnimeJanaiRuntime.hpp"
#include "native/components/NativeComponentStore.hpp"
#include "native/bundle/NativePaths.hpp"
#include "native/models/NativeSpatialAssets.hpp"
#include "native/models/NativeRife.hpp"
#include "ProbeRuntime.hpp"
#include "gui/UiProfile.hpp"
#include "ForegroundPeer.hpp"
#ifdef MIKAI_PROBE_HAS_APP
#include "WindowRaisePolicy.hpp"
#endif

using namespace mplayer;

namespace {

QMutex logMutex;
QStringList observedLogs;

QStringList capturedLogs() {
    QMutexLocker lock(&logMutex);
    return observedLogs;
}

QStringList capturedLogsSince(int first) {
    const QStringList logs = capturedLogs();
    return logs.mid(qBound(0, first, logs.size()));
}

void captureLog(QtMsgType type, const QMessageLogContext&, const QString& message) {
    Q_UNUSED(type);
    {
        QMutexLocker lock(&logMutex);
        observedLogs.append(message);
    }
    std::fprintf(stderr, "%s\n", qPrintable(message));
}

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        if (predicate()) return true;
        QThread::msleep(20);
    }
    return predicate();
}

#ifdef Q_OS_WIN
// What may be published about a foreground holder: its process, thread, class
// name and visibility. A window title can name the user's own content, so it is
// never read here.
struct NativeWindowFacts {
    HWND hwnd = nullptr;
    DWORD pid = 0;
    DWORD threadId = 0;
    QString className;
    bool reachable() const { return hwnd != nullptr; }
};

NativeWindowFacts nativeWindowFacts(HWND hwnd) {
    NativeWindowFacts facts;
    facts.hwnd = hwnd;
    if (hwnd == nullptr) return facts;
    facts.threadId = GetWindowThreadProcessId(hwnd, &facts.pid);
    wchar_t className[256]{};
    const int length = GetClassNameW(hwnd, className, 256);
    if (length > 0) facts.className = QString::fromWCharArray(className);
    return facts;
}

// A transient native window this process owns and shows over the player window - the
// engine popover is one - keeps the input stream with us while the pointer
// traverses, so it counts as owning the foreground. Any window from another
// process does not.
bool nativeOwnedVisibleMenuForeground(HWND host, HWND foreground) {
    if (host == nullptr || foreground == nullptr) return false;
    const NativeWindowFacts facts = nativeWindowFacts(foreground);
    if (facts.pid == 0 || facts.pid != GetCurrentProcessId() || !IsWindowVisible(foreground))
        return false;
    return GetWindow(foreground, GW_OWNER) == host ||
           GetAncestor(foreground, GA_ROOTOWNER) == host;
}

// Ownership of the input stream, as the traversal and every click must see it.
bool nativeForegroundAllowsInput(QWindow* host) {
    if (host == nullptr) return false;
    const HWND hwnd = reinterpret_cast<HWND>(host->winId());
    const HWND foreground = GetForegroundWindow();
    if (foreground == hwnd && !host->isActive()) return false;
    return foreground == hwnd || nativeOwnedVisibleMenuForeground(hwnd, foreground);
}

bool nativeForegroundOwned(QWindow* host) {
    if (host != nullptr && nativeForegroundAllowsInput(host)) return true;
    const HWND hwnd = host != nullptr ? reinterpret_cast<HWND>(host->winId()) : nullptr;
    const HWND foreground = GetForegroundWindow();
    const NativeWindowFacts facts = nativeWindowFacts(foreground);
    std::fprintf(stderr,
                 "FAIL native foreground ownership lost before input: "
                 "active=%d foreground=%p dialog=%p (pointer left untouched)\n"
                 "     foreground pid=%lu thread=%lu class=%s sameProcess=%d visible=%d "
                 "ownedByDialog=%d\n",
                 host != nullptr && host->isActive() ? 1 : 0,
                 static_cast<void*>(foreground), static_cast<void*>(hwnd),
                 static_cast<unsigned long>(facts.pid),
                 static_cast<unsigned long>(facts.threadId),
                 facts.className.isEmpty() ? "<unavailable>" : qPrintable(facts.className),
                 facts.pid == GetCurrentProcessId() ? 1 : 0,
                 facts.reachable() && IsWindowVisible(foreground) ? 1 : 0,
                 facts.reachable() && GetWindow(foreground, GW_OWNER) == hwnd ? 1 : 0);
    return false;
}

// Borrows the current foreground thread's input queue for this scope and always
// detaches again, so a refused activation cannot leave the probe's queue joined
// to another thread. Borrowing is skipped when there is nothing foreign to
// borrow from; that is the unnecessary-attach case, and no window of another
// process is touched beyond the documented attach call itself.
class ForegroundInputBorrow {
public:
    explicit ForegroundInputBorrow(DWORD foregroundThread) : threadId_(foregroundThread) {
        if (threadId_ == 0 || threadId_ == GetCurrentThreadId()) return;
        SetLastError(ERROR_SUCCESS);
        attached_ = AttachThreadInput(threadId_, GetCurrentThreadId(), TRUE) != FALSE;
        attachError_ = GetLastError();
    }

    ~ForegroundInputBorrow() {
        if (!attached_) return;
        SetLastError(ERROR_SUCCESS);
        if (AttachThreadInput(threadId_, GetCurrentThreadId(), FALSE) == FALSE)
            detachError_ = GetLastError();
    }

    bool attached() const { return attached_; }
    DWORD attachError() const { return attachError_; }
    DWORD detachError() const { return detachError_; }

private:
    DWORD threadId_;
    bool attached_ = false;
    DWORD attachError_ = ERROR_SUCCESS;
    DWORD detachError_ = ERROR_SUCCESS;
};

// The foreground goes to the process that last received real input, so a
// console-launched probe is refused by a bare SetForegroundWindow without any
// last error being set. The legitimate order is: restore a minimised window,
// then ask once, and when the OS still refuses, ask again while borrowing the
// holder's input queue. Every call's result and last error is checked. Nothing
// is synthesized and no permission is invented: a refusal is reported with the
// holder's process, thread and class name, and the caller fails.
bool nativeActivateForeground(QWindow* host, int waitMs) {
    if (host == nullptr) return false;
    const HWND hwnd = reinterpret_cast<HWND>(host->winId());
    if (IsIconic(hwnd)) {
        SetLastError(ERROR_SUCCESS);
        const BOOL shown = ShowWindow(hwnd, SW_RESTORE);
        const DWORD restoreError = GetLastError();
        if (IsIconic(hwnd)) {
            std::fprintf(stderr,
                         "FAIL native foreground restore refused: dialog=%p shown=%d "
                         "lastError=%lu (pointer left untouched)\n",
                         static_cast<void*>(hwnd), shown ? 1 : 0, restoreError);
            return false;
        }
    }
    const HWND holder = GetForegroundWindow();
    const NativeWindowFacts holderFacts = nativeWindowFacts(holder);
    BOOL accepted = FALSE;
    DWORD activationError = ERROR_SUCCESS;
    DWORD attachError = ERROR_SUCCESS;
    DWORD detachError = ERROR_SUCCESS;
    bool borrowed = false;
    if (holderFacts.reachable() && holder != hwnd && holderFacts.threadId != 0 &&
        holderFacts.threadId != GetCurrentThreadId()) {
        ForegroundInputBorrow borrow(holderFacts.threadId);
        borrowed = borrow.attached();
        attachError = borrow.attachError();
        SetLastError(ERROR_SUCCESS);
        accepted = SetForegroundWindow(hwnd);
        activationError = GetLastError();
        detachError = borrow.detachError();
    } else {
        SetLastError(ERROR_SUCCESS);
        accepted = SetForegroundWindow(hwnd);
        activationError = GetLastError();
    }
    const bool owned = waitUntil([&] { return nativeForegroundAllowsInput(host); }, waitMs);
    if (owned) {
        std::fprintf(stderr, "[AnimeJanaiProbe] foreground-owned player-window=%p route=%s\n",
                     static_cast<void*>(hwnd),
                     borrowed ? "thread-input-borrow" : (accepted ? "direct" : "deferred"));
        return true;
    }
    std::fprintf(stderr,
                 "FAIL native foreground activation denied: accepted=%d borrowedInput=%d "
                 "lastError=%lu attachLastError=%lu detachLastError=%lu active=%d "
                 "foreground=%p dialog=%p (pointer left untouched)\n"
                 "     foreground pid=%lu thread=%lu class=%s sameProcess=%d visible=%d "
                 "ownedByDialog=%d\n",
                 accepted ? 1 : 0, borrowed ? 1 : 0, activationError, attachError, detachError,
                 host->isActive() ? 1 : 0,
                 static_cast<void*>(GetForegroundWindow()), static_cast<void*>(hwnd),
                 static_cast<unsigned long>(holderFacts.pid),
                 static_cast<unsigned long>(holderFacts.threadId),
                 holderFacts.className.isEmpty() ? "<unavailable>"
                                                 : qPrintable(holderFacts.className),
                 holderFacts.pid == GetCurrentProcessId() ? 1 : 0,
                 holderFacts.reachable() && IsWindowVisible(holder) ? 1 : 0,
                 holderFacts.reachable() && GetWindow(holder, GW_OWNER) == hwnd ? 1 : 0);
    return false;
}

#endif

bool selectAnimeJanaiBackend(quick::PlayerController* controller, const QString& backend) {
    if (controller == nullptr) return false;
    controller->applyAnimeJanaiBackend(backend);
    return true;
}

bool submitAnimeJanaiRequest(quick::PlayerController* controller, const QString& presetId) {
    if (controller == nullptr) return false;
    controller->applyAnimeJanaiRequest(presetId);
    return true;
}

native::AnimeJanaiPlan prepareOnWorker(const QString& presetId, native::Backend backend) {
    native::AnimeJanaiPlan plan;
    std::atomic<bool> finished{false};
    std::thread worker([&] {
        plan = native::prepareAnimeJanaiPlan(presetId, backend);
        finished.store(true, std::memory_order_release);
    });
    while (!finished.load(std::memory_order_acquire)) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(20);
    }
    worker.join();
    return plan;
}

bool changed(const QImage& left, const QImage& right) {
    if (left.isNull() || right.isNull() || left.size() != right.size()) return false;
    const QImage a = left.convertToFormat(QImage::Format_RGB32);
    const QImage b = right.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < a.height(); y += 4) {
        for (int x = 0; x < a.width(); x += 4) {
            if (a.pixel(x, y) != b.pixel(x, y)) return true;
        }
    }
    return false;
}

bool nonBlack(const QImage& image) {
    if (image.isNull()) return false;
    const QImage rgb = image.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < rgb.height(); y += 8) {
        for (int x = 0; x < rgb.width(); x += 8) {
            const QRgb pixel = rgb.pixel(x, y);
            if (qRed(pixel) > 8 || qGreen(pixel) > 8 || qBlue(pixel) > 8) return true;
        }
    }
    return false;
}
QMap<QString, QString> engineSnapshot(const QString& modelDir) {
    QMap<QString, QString> result;
    QDirIterator it(modelDir,
                    {QStringLiteral("*.engine")},
                    QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (hash.addData(&file)) result.insert(QFileInfo(path).absoluteFilePath(),
                                               QString::fromLatin1(hash.result().toHex()));
    }
    return result;
}

QString fileSha256(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) return {};
    return QString::fromLatin1(hash.result().toHex());
}

QStringList freshEngineFiles(const QString& modelDir, const QMap<QString, QString>& before) {
    QStringList files;
    QDirIterator it(modelDir,
                    {QStringLiteral("*.engine")},
                    QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = QFileInfo(it.next()).absoluteFilePath();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const qint64 bytes = file.size();
        if (bytes <= 0) continue;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!hash.addData(&file)) continue;
        const QString digest = QString::fromLatin1(hash.result().toHex());
        if (!before.contains(path) || before.value(path) != digest)
            files.append(QStringLiteral("%1|%2|%3").arg(path).arg(bytes).arg(digest));
    }
    return files;
}
QString selectedModelIdentity(const native::AnimeJanaiPlan& plan) {
    if (plan.presetId.startsWith(QStringLiteral("rife:"))) {
        for (const native::AnimeJanaiPreset& preset : native::animeJanaiPresets()) {
            if (preset.id == plan.presetId)
                return QFileInfo(preset.modelFile).completeBaseName();
        }
        return {};
    }
    if (plan.presetId.startsWith(QStringLiteral("builtin"))) {
        // A builtin config contains multiple slots and resolution-dependent chains.
        // Its first model key is not evidence of the graph selected by the backend.
        return {};
    }
    QFile config(plan.configPath);
    if (!config.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    const QString contents = QString::fromUtf8(config.readAll());
    const QString key = QStringLiteral("chain_1_model_1_name=");
    const int start = contents.indexOf(key);
    if (start < 0) return {};
    const int valueStart = start + key.size();
    int end = contents.indexOf(QLatin1Char('\n'), valueStart);
    if (end < 0) end = contents.size();
    return contents.mid(valueStart, end - valueStart).trimmed();
}

/// The path as the filesystem spells it: a case-folded spelling is a different name
/// on a case-sensitive filesystem, so folding is only ever for comparison.
QString absoluteArtifactPath(QString path, const QString& baseDirectory) {
    path = path.trimmed();
    if (path.size() >= 2 &&
        ((path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) ||
         (path.startsWith(QLatin1Char('\'')) && path.endsWith(QLatin1Char('\'')))))
        path = path.mid(1, path.size() - 2);
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!QDir::isAbsolutePath(path)) path = QDir(baseDirectory).filePath(path);
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString normalizedArtifactPath(QString path, const QString& baseDirectory) {
    return absoluteArtifactPath(std::move(path), baseDirectory)
        .replace(QLatin1Char('\\'), QLatin1Char('/')).toCaseFolded();
}

QString trtexecOptionValue(const QString& logContents, const QString& option) {
    const QString expression =
        QStringLiteral("(?:^|\\s)--%1(?:=|\\s+)(?:\"([^\"]+)\"|'([^']+)'|([^\\s]+))")
            .arg(QRegularExpression::escape(option));
    const QRegularExpression regex(expression, QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = regex.match(logContents);
    if (!match.hasMatch()) return {};
    for (int group = 1; group <= 3; ++group)
        if (!match.captured(group).isEmpty()) return match.captured(group);
    return {};
}

QString finalEngineArtifactPath(const QString& saveEnginePath) {
    // The build hands trtexec "<final>.engine.tmp" and renames it after PASSED, so the
    // passed line names the temporary file the installed artifact came from. The engine
    // name need not start with the graph digest: the binding is the path.
    QString path = saveEnginePath.trimmed();
    const QLatin1String temporarySuffix(".tmp");
    if (path.endsWith(temporarySuffix, Qt::CaseInsensitive)) path.chop(temporarySuffix.size());
    if (!path.endsWith(QLatin1String(".engine"), Qt::CaseInsensitive)) return {};
    return path;
}

QStringList selectedFreshEngineFiles(const QStringList& fresh,
                                     const QStringList& buildLogs) {
    QStringList selected;
    for (const QString& entry : fresh) {
        const int separator = entry.indexOf(QLatin1Char('|'));
        if (separator <= 0) continue;
        const QString path = normalizedArtifactPath(entry.left(separator), {});
        for (const QString& evidence : buildLogs) {
            const QStringList fields = evidence.split(QLatin1Char('|'));
            if (fields.size() >= 3 &&
                normalizedArtifactPath(fields.at(2), {}).compare(path) == 0) {
                selected.append(entry);
                break;
            }
        }
    }
    return selected;
}
QMap<QString, QString> buildLogSnapshot(const QString& modelDir) {
    QMap<QString, QString> result;
    QDirIterator it(modelDir, {QStringLiteral("*.log")},
                    QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = QFileInfo(it.next()).absoluteFilePath();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (hash.addData(&file))
            result.insert(path, QString::fromLatin1(hash.result().toHex()));
    }
    return result;
}

QStringList selectedBuildLogEvidence(const QString& modelDir,
                                     const QMap<QString, QString>& before,
                                     const QString& selectedGraphPath) {
    QStringList evidence;
    if (selectedGraphPath.isEmpty()) return evidence;
    const QString normalizedModelDirectory = normalizedArtifactPath(modelDir, {});
    const QString normalizedSelectedGraph = normalizedArtifactPath(selectedGraphPath, modelDir);
    QDirIterator it(modelDir, {QStringLiteral("*.log")}, QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = QFileInfo(it.next()).absoluteFilePath();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!hash.addData(&file)) continue;
        const QString digest = QString::fromLatin1(hash.result().toHex());
        if (before.contains(path) && before.value(path) == digest) continue;
        if (!file.seek(0)) continue;
        const QString contents = QString::fromUtf8(file.readAll());
        QString passedLine;
        for (const QString& line : contents.split(QLatin1Char('\n'))) {
            if (line.contains(QStringLiteral("&&&&PASSED"), Qt::CaseInsensitive) ||
                line.contains(QStringLiteral("&&&& PASSED"), Qt::CaseInsensitive)) {
                passedLine = line.trimmed();
                break;
            }
        }
        if (passedLine.isEmpty()) continue;
        // The PASSED line binds these exact arguments to the run; the progress lines
        // above name the same paths but say nothing about how the build was invoked.
        QString onnxArgument = trtexecOptionValue(passedLine, QStringLiteral("onnx"));
        QString saveEngineArgument =
            trtexecOptionValue(passedLine, QStringLiteral("saveEngine"));
        if (onnxArgument.isEmpty())
            onnxArgument = trtexecOptionValue(contents, QStringLiteral("onnx"));
        if (saveEngineArgument.isEmpty())
            saveEngineArgument = trtexecOptionValue(contents, QStringLiteral("saveEngine"));
        const QString normalizedGraph = normalizedArtifactPath(onnxArgument, modelDir);
        const QString engineArgumentPath = absoluteArtifactPath(saveEngineArgument, modelDir);
        QString finalEngine = finalEngineArtifactPath(engineArgumentPath);
        if (normalizedGraph.compare(normalizedSelectedGraph, Qt::CaseInsensitive) != 0 ||
            finalEngine.isEmpty() || !QFileInfo(finalEngine).isFile() ||
            normalizedArtifactPath(QFileInfo(finalEngine).absolutePath(), {})
                .compare(normalizedModelDirectory, Qt::CaseInsensitive) != 0)
            continue;
        const QString reportedEngine = finalEngine.replace(QLatin1Char('\\'), QLatin1Char('/'));
        evidence.append(QStringLiteral("%1|%2|%3|%4|%5")
                            .arg(path, digest, reportedEngine, engineArgumentPath, passedLine));
    }
    return evidence;
}

std::optional<double> numericProperty(VideoSession* surface, const QString& name) {
    const auto value = surface->probeMpvProperty(name, ProbePropertyKind::Number);
    if (!value || !value->isNumeric()) return std::nullopt;
    return value->asNumber();
}

std::optional<QString> textProperty(VideoSession* surface, const QString& name) {
    const auto value = surface->probeMpvProperty(name, ProbePropertyKind::Text);
    if (!value || value->kind != ProbePropertyValue::Kind::Text) return std::nullopt;
    return value->text;
}

void result(bool ok, const char* description) {
    std::fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", description);
}

bool saveQuickGlTextures(const std::vector<RenderDiagnosticsTexture>& textures,
                         int liveTextureCount, QSize outputSize, const QString& folder) {
    const auto fail = [](const QString& reason) {
        std::fprintf(stderr, "[gl-textures] FAIL %s\n", qPrintable(reason));
        return false;
    };
    if (outputSize.isEmpty()) return fail(QStringLiteral("invalid capture size"));
    const QDir directory(folder);
    if (!directory.exists() && !directory.mkpath(QStringLiteral(".")))
        return fail(QStringLiteral("cannot create capture directory"));
    const auto saveBytes = [&](const QString& name, const QByteArray& bytes) {
        QFile file(directory.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() &&
               file.flush() && file.error() == QFile::NoError;
    };
    int lumaCount = 0;
    int chromaCount = 0;
    bool activePlanesFinite = true;
    QByteArray luma;
    QByteArray chroma;
    for (const RenderDiagnosticsTexture& texture : textures) {
        const bool color = texture.plane == RenderDiagnosticsTexture::Plane::Color;
        const bool isLuma = texture.plane == RenderDiagnosticsTexture::Plane::Luma;
        const bool isChroma = texture.plane == RenderDiagnosticsTexture::Plane::Chroma;
        const QString stem = QStringLiteral("%1-t%2-%3x%4")
                                 .arg(color ? QStringLiteral("rgba-f32")
                                            : isLuma ? QStringLiteral("nv12-luma")
                                                     : QStringLiteral("nv12-chroma"))
                                 .arg(texture.textureName).arg(texture.width).arg(texture.height);
        std::fprintf(stderr, "[gl-textures] id=%u format=0x%x size=%dx%d\n",
                     texture.textureName, texture.internalFormat, texture.width, texture.height);
        if (!saveBytes(stem + QStringLiteral(".bin"), texture.bytes))
            return fail(QStringLiteral("cannot save %1").arg(stem));
        if (!texture.preview.isNull() &&
            !texture.preview.save(directory.filePath(stem + QStringLiteral(".png")), "PNG"))
            return fail(QStringLiteral("cannot save %1 preview").arg(stem));
        if (color) {
            std::fprintf(stderr,
                         "[gl-textures] id=%u nonfinite=%llu/%llu/%llu/%llu file=%s\n",
                         texture.textureName,
                         static_cast<unsigned long long>(texture.nonFiniteCounts[0]),
                         static_cast<unsigned long long>(texture.nonFiniteCounts[1]),
                         static_cast<unsigned long long>(texture.nonFiniteCounts[2]),
                         static_cast<unsigned long long>(texture.nonFiniteCounts[3]),
                         qPrintable(stem));
            if (texture.height == outputSize.height() &&
                (texture.width == outputSize.width() ||
                 texture.width == (outputSize.width() + 1) / 2)) {
                for (quint64 count : texture.nonFiniteCounts)
                    activePlanesFinite = activePlanesFinite && count == 0;
            }
        } else if (isLuma) {
            ++lumaCount;
            luma = texture.bytes;
        } else if (isChroma) {
            ++chromaCount;
            chroma = texture.bytes;
        }
    }
    std::fprintf(stderr, "[gl-textures] ids=1..512 live=%d luma=%d chroma=%d; bounded scan only\n",
                 liveTextureCount, lumaCount, chromaCount);
    if (lumaCount != 1 || chromaCount != 1)
        return fail(QStringLiteral("no unambiguous NV12 texture pair"));
    QFile combined(directory.filePath(QStringLiteral("nv12-combined-%1x%2.bin")
                                          .arg(outputSize.width()).arg(outputSize.height())));
    if (!combined.open(QIODevice::WriteOnly) || combined.write(luma) != luma.size() ||
        combined.write(chroma) != chroma.size() || !combined.flush() ||
        combined.error() != QFile::NoError)
        return fail(QStringLiteral("cannot save combined NV12 planes"));
    std::fprintf(stderr, "[gl-textures] combined=%s\n", qPrintable(combined.fileName()));
    if (!activePlanesFinite)
        return fail(QStringLiteral("non-finite values in active output-sized color/chroma planes"));
    return true;
}

struct ProcessedRawCapture {
    VideoSession* surface = nullptr;
    quick::PlayerWindow* window = nullptr;
    QString nativeRoot;
    native::AnimeJanaiPlan plan;
    std::optional<double> requestedAt;
    bool isolateSubtitles = false;
    bool captureGlTextures = false;

    bool run() {
        QPointer<VideoSession> owner(surface);
        QPointer<quick::PlayerWindow> player(window);
        if (!owner || !player || player->videoItem() == nullptr) return false;
        quick::MpvVideoItem* videoItem = player->videoItem();
        const auto pause = owner->probeMpvProperty(QStringLiteral("pause"), ProbePropertyKind::Flag);
        if (!pause || pause->kind != ProbePropertyValue::Kind::Flag) {
            std::fprintf(stderr, "FAIL processed-raw: pause state unavailable\n");
            return false;
        }
        const bool wasPaused = pause->flag;
        owner->setPaused(true);
        const auto settlePaint = [&]() {
            if (!owner || !player) return false;
            QObject receiver;
            int swaps = 0;
            QObject::connect(player, &QQuickWindow::frameSwapped, &receiver,
                             [&] { ++swaps; });
            player->requestRepaint();
            return waitUntil([&] {
                if (!player) return true;
                if (swaps < 2) player->requestRepaint();
                return swaps >= 2;
            }, 5000) && player;
        };
        const bool captured = [&]() {
            if (!waitUntil([&] { return !owner || owner->pauseObserved(); }, 5000) || !owner)
                return false;
            if (requestedAt) {
                owner->seek(*requestedAt);
                if (!waitUntil([&] {
                        if (!owner) return true;
                        const auto time = numericProperty(owner, QStringLiteral("time-pos"));
                        const auto seeking = owner->probeMpvProperty(
                            QStringLiteral("seeking"), ProbePropertyKind::Flag);
                        return time && std::abs(*time - *requestedAt) <= 0.01 &&
                               seeking && seeking->kind == ProbePropertyValue::Kind::Flag &&
                               !seeking->flag;
                    }, 10000) || !owner)
                    return false;
            }
            if (!settlePaint()) {
                std::fprintf(stderr, "FAIL processed-raw: held frame was not presented\n");
                return false;
            }
            const uint64_t epoch = owner->sourceEpoch();
            const quint64 generation = owner->animeJanaiGeneration();
            const auto position = numericProperty(owner, QStringLiteral("time-pos"));
            const auto vf = textProperty(owner, QStringLiteral("vf"));
            const auto shaders = textProperty(owner, QStringLiteral("glsl-shaders"));
            const auto hwdec = textProperty(owner, QStringLiteral("hwdec-current"));
            const auto inputW = numericProperty(owner, QStringLiteral("video-params/w"));
            const auto inputH = numericProperty(owner, QStringLiteral("video-params/h"));
            const auto outputW = numericProperty(owner, QStringLiteral("video-out-params/w"));
            const auto outputH = numericProperty(owner, QStringLiteral("video-out-params/h"));
            if (!position || !vf || !shaders || !hwdec ||
                !vf->contains(QStringLiteral("@mikai_aji")) || plan.presetId.isEmpty()) {
                std::fprintf(stderr, "FAIL processed-raw: live frame/filter facts unavailable\n");
                return false;
            }
            std::fprintf(stderr,
                         "[processed-raw] epoch=%llu position=%.6f input=%.0fx%.0f "
                         "output=%.0fx%.0f hwdec=%s surface=%dx%d dpr=%.3f vf=%s shaders=%s\n",
                         static_cast<unsigned long long>(epoch), *position,
                         inputW.value_or(-1), inputH.value_or(-1),
                         outputW.value_or(-1), outputH.value_or(-1), qPrintable(*hwdec),
                         player->width(), player->height(), player->devicePixelRatio(),
                         qPrintable(*vf), qPrintable(*shaders));
            const QDir folder(nativeRoot);
            const QString beforePath =
                folder.filePath(QStringLiteral("animejanai-probe-processed-raw-fbo-before.png"));
            const QString rawPath =
                folder.filePath(QStringLiteral("animejanai-probe-processed-raw-raw-postvf.png"));
            const QString afterPath =
                folder.filePath(QStringLiteral("animejanai-probe-processed-raw-fbo-after.png"));
            std::optional<RenderDiagnosticsResult> beforeDiagnostics;
            const auto requestDiagnostics = [&](bool textures) {
                struct CompletionState {
                    bool answered = false;
                    std::optional<RenderDiagnosticsResult> result;
                };
                const auto completed = std::make_shared<CompletionState>();
                RenderDiagnosticsRequest request;
                request.captureGlTextures = textures;
                request.contextGeneration = videoItem->renderContextGeneration();
                request.sourceEpoch = epoch;
                request.position = *position;
                player->requestRenderDiagnostics(
                    request, [completed](RenderDiagnosticsResult value) {
                        completed->result = std::move(value);
                        completed->answered = true;
                    });
                if (!waitUntil([&] { return completed->answered || !player; }, 10000) ||
                    !completed->answered || !player)
                    return std::optional<RenderDiagnosticsResult>{};
                return std::move(completed->result);
            };
            beforeDiagnostics = requestDiagnostics(captureGlTextures);
            if (!beforeDiagnostics || !beforeDiagnostics->success ||
                beforeDiagnostics->sourceEpoch != epoch ||
                beforeDiagnostics->contextGeneration != videoItem->renderContextGeneration() ||
                std::abs(beforeDiagnostics->position - *position) > 0.01) {
                std::fprintf(stderr, "FAIL processed-raw: stale or failed Quick render diagnostic: %s\n",
                             beforeDiagnostics ? qPrintable(beforeDiagnostics->error)
                                               : "request timed out");
                return false;
            }
            const auto& gl = beforeDiagnostics->glState;
            std::fprintf(stderr,
                         "[processed-raw] GL stencil=%d depth=%d blend=%d scissor=%d "
                         "dither=%d color-mask=%d%d%d%d unpack-buffer=%d alignment=%d rows=%d\n",
                         gl.stencilTest, gl.depthTest, gl.blend, gl.scissorTest, gl.dither,
                         gl.colorWriteMask[0], gl.colorWriteMask[1], gl.colorWriteMask[2],
                         gl.colorWriteMask[3], gl.pixelUnpackBufferBinding,
                         gl.unpackAlignment, gl.unpackRowLength);
            const QImage before = beforeDiagnostics->framebuffer;
            const bool beforeSaved = !before.isNull() && before.save(beforePath, "PNG");
            const bool texturesSaved = !captureGlTextures ||
                (outputW && outputH &&
                 saveQuickGlTextures(beforeDiagnostics->textures,
                                     beforeDiagnostics->liveTextureCount,
                                     QSize(static_cast<int>(*outputW), static_cast<int>(*outputH)),
                                     folder.filePath(QStringLiteral("gl-texture-readback"))));

            // Destroying this receiver also cancels queued replies after a timeout.
            QObject receiver;
            bool answered = false;
            bool rawSaved = false;
            double rawPosition = -1;
            QSize rawSize;
            QString failure;
            QObject::connect(
                owner, &VideoSession::nativeReferenceFrameReady, &receiver,
                [&](const native::FrameFixture& frame, quint64 frameEpoch,
                    double framePosition, int frameIndex, std::optional<native::Rational>) {
                    if (answered) return;
                    answered = true;
                    rawPosition = framePosition;
                    rawSize = frame.size;
                    const qint64 bytes = qint64(frame.size.width()) * frame.size.height() * 3;
                    if (frameIndex != 0 || frameEpoch != epoch ||
                        !std::isfinite(framePosition) ||
                        std::abs(framePosition - *position) > 0.01 ||
                        frame.size.isEmpty() || bytes != frame.rgb.size()) {
                        failure = QStringLiteral("stale or malformed postfilter frame");
                        return;
                    }
                    const QImage image(reinterpret_cast<const uchar*>(frame.rgb.constData()),
                                       frame.size.width(), frame.size.height(),
                                       frame.size.width() * 3, QImage::Format_RGB888);
                    rawSaved = !image.isNull() && image.save(rawPath, "PNG");
                });
            QObject::connect(
                owner, &VideoSession::nativeReferenceFrameFailed, &receiver,
                [&](const QString& key, const QString& reason, int) {
                    if (answered) return;
                    answered = true;
                    failure = key + QStringLiteral(": ") + reason;
                });
            owner->requestNativeReferenceFrame(0);
            const bool received =
                waitUntil([&] { return answered || !owner; }, 10000);
            if (!owner) return false;
            // Keep the same source, plan generation and position around native postfilter readback.
            const auto afterDiagnostics = requestDiagnostics(false);
            if (!afterDiagnostics || !afterDiagnostics->success ||
                afterDiagnostics->sourceEpoch != epoch ||
                afterDiagnostics->contextGeneration != beforeDiagnostics->contextGeneration ||
                std::abs(afterDiagnostics->position - *position) > 0.01) {
                std::fprintf(stderr, "FAIL processed-raw: postfilter Quick framebuffer identity changed\n");
                return false;
            }
            const QImage after = afterDiagnostics->framebuffer;
            const bool afterSaved = !after.isNull() && after.save(afterPath, "PNG");
            bool subtitleCaptured = !isolateSubtitles;
            if (isolateSubtitles) {
                const auto originalSid = textProperty(owner, QStringLiteral("sid"));
                const auto cycleTo = [&](const QString& expected) {
                    for (int attempt = 0; attempt < 4 && owner; ++attempt) {
                        const auto prior = textProperty(owner, QStringLiteral("sid"));
                        if (prior == expected) return true;
                        if (!prior || !owner->probeCycleMpvTrack(QStringLiteral("sid")))
                            return false;
                        if (!waitUntil([&] {
                                return !owner ||
                                       textProperty(owner, QStringLiteral("sid")) != prior;
                            }, 3000) || !owner)
                            return false;
                    }
                    return owner && textProperty(owner, QStringLiteral("sid")) == expected;
                };
                const bool disabled = originalSid && *originalSid != QStringLiteral("no") &&
                                      cycleTo(QStringLiteral("no")) && settlePaint();
                const QString disabledPath = folder.filePath(
                    QStringLiteral("animejanai-probe-processed-raw-subtitles-off.png"));
                const bool disabledSaved = disabled && owner &&
                    player->grabVideoFrame().save(disabledPath, "PNG");
                const bool restored = originalSid && cycleTo(*originalSid) && settlePaint();
                const QString restoredPath = folder.filePath(
                    QStringLiteral("animejanai-probe-processed-raw-subtitles-restored.png"));
                const bool restoredSaved = restored && owner &&
                    player->grabVideoFrame().save(restoredPath, "PNG");
                subtitleCaptured = disabledSaved && restoredSaved;
                std::fprintf(stderr,
                             "[processed-raw] subtitle-isolation original=%s off=%d restored=%d "
                             "off-image=%s restored-image=%s\n",
                             originalSid ? qPrintable(*originalSid) : "unavailable",
                             disabledSaved, restoredSaved, qPrintable(disabledPath),
                             qPrintable(restoredPath));
            }
            if (!owner) return false;
            const auto endPosition = numericProperty(owner, QStringLiteral("time-pos"));
            const bool sameFrame =
                owner->sourceEpoch() == epoch && owner->animeJanaiGeneration() == generation &&
                endPosition && std::abs(*endPosition - *position) <= 0.01 &&
                textProperty(owner, QStringLiteral("vf")) == vf &&
                textProperty(owner, QStringLiteral("glsl-shaders")) == shaders &&
                textProperty(owner, QStringLiteral("hwdec-current")) == hwdec &&
                owner->pauseObserved();
            std::fprintf(stderr,
                         "[processed-raw] before=%s saved=%d raw=%s saved=%d raw-size=%dx%d "
                         "after=%s saved=%d positions=%.6f/%.6f/%.6f "
                         "same-frame=%d received=%d failure=%s\n",
                         qPrintable(beforePath), beforeSaved, qPrintable(rawPath), rawSaved,
                         rawSize.width(), rawSize.height(), qPrintable(afterPath), afterSaved,
                         *position, rawPosition, endPosition.value_or(-1),
                         sameFrame, received, qPrintable(failure));
            return beforeSaved && received && rawSaved && afterSaved && sameFrame &&
                   subtitleCaptured && texturesSaved;
        }();
        if (owner) owner->setPaused(wasPaused);
        result(captured, "presented held postfilter raw and FBO captures; not a pixel verdict");
        return captured;
    }
};

struct EngineBuildPlaybackEvidence {
    bool armed = false;
    bool originallyPlaying = false;
    bool started = false;
    bool held = true;
    bool completed = false;
    bool succeeded = false;
    bool completionObservedProcessing = false;
    /// The same source was observed while the build held it paused. A sample taken
    /// before mpv's own filter-restart lands cannot read the core's identity at all;
    /// that is neither a source change nor proof of one, so only an observed identity
    /// counts, and only once the pause is acknowledged.
    bool identityConfirmed = false;
    int unobservableIdentitySamples = 0;
    int framebufferMismatches = 0;
    qint64 corePathNoticeAt = -1;
    QString source;
    QString corePath;
    uint64_t sourceEpoch = 0;
    QElapsedTimer clock;
    qint64 acknowledgedAt = -1;
    qint64 framebufferAt = -1;
    qint64 lastHeldAt = -1;
    int heldSamples = 0;
    int framebufferSamples = 0;
    int lastNotice = -5000;
    std::optional<double> heldTime;
    QImage heldFramebuffer;
    bool heldImageSaved = false;

    void arm(VideoSession* surface, bool baselineAdvanced) {
        armed = true;
        const auto pause = surface->probeMpvProperty(QStringLiteral("pause"), ProbePropertyKind::Flag);
        const auto path = surface->probeMpvProperty(QStringLiteral("path"), ProbePropertyKind::Text);
        const auto time = numericProperty(surface, QStringLiteral("time-pos"));
        originallyPlaying = baselineAdvanced && pause &&
            pause->kind == ProbePropertyValue::Kind::Flag && !pause->flag &&
            time && std::isfinite(*time);
        source = surface->sourceUrl();
        sourceEpoch = surface->sourceEpoch();
        if (path && path->kind == ProbePropertyValue::Kind::Text) corePath = path->text;
        held = !source.isEmpty() && sourceEpoch != 0 && !corePath.isEmpty();
    }

    void begin() {
        if (!armed || started) return;
        started = true;
        clock.start();
    }

    void sample(VideoSession* surface, const QString& nativeRoot) {
        if (!armed || !started || completed) return;
        const qint64 elapsed = clock.elapsed();
        const auto pause = surface->probeMpvProperty(QStringLiteral("pause"), ProbePropertyKind::Flag);
        const auto path = surface->probeMpvProperty(QStringLiteral("path"), ProbePropertyKind::Text);
        const auto time = numericProperty(surface, QStringLiteral("time-pos"));
        const bool paused = pause && pause->kind == ProbePropertyValue::Kind::Flag && pause->flag;
        const QString observedPath =
            path && path->kind == ProbePropertyValue::Kind::Text ? path->text : QString();
        const QString observedSource = surface->sourceUrl();
        const uint64_t observedEpoch = surface->sourceEpoch();
        // probeMpvProperty refuses a nested read rather than answering from a stale
        // queue, so the build's own first sample can read nothing. That is not a source
        // change, and it only passes before the pause is acknowledged.
        const bool identityReadable =
            !observedPath.isEmpty() && !observedSource.isEmpty() && observedEpoch != 0;
        // Epoch plus the requested URL is the exact source identity, and a reload of the
        // same URL is a new epoch. A differing core path string is reported, not folded in.
        const bool sameSource = identityReadable && observedEpoch == sourceEpoch &&
            observedSource == source;
        const bool sameCorePath = sameSource && observedPath == corePath;
        if (!identityReadable) {
            ++unobservableIdentitySamples;
            if (acknowledgedAt >= 0) {
                if (held)
                    std::fprintf(stderr,
                                 "FAIL [engine-pause] source identity unobservable after the pause acknowledgement at %lld ms: path=%s epoch=%llu source=%s\n",
                                 static_cast<long long>(elapsed),
                                 observedPath.isEmpty() ? "unavailable" : qPrintable(observedPath),
                                 static_cast<unsigned long long>(observedEpoch),
                                 observedSource.isEmpty() ? "unavailable"
                                                          : qPrintable(observedSource));
                held = false;
            } else if (unobservableIdentitySamples == 1) {
                std::fprintf(stderr,
                             "[engine-pause] source identity not observable at %lld ms: path=%s epoch=%llu source=%s; before the pause acknowledgement this is not a source change, and it must be observable once the pause is acknowledged\n",
                             static_cast<long long>(elapsed),
                             observedPath.isEmpty() ? "unavailable" : qPrintable(observedPath),
                             static_cast<unsigned long long>(observedEpoch),
                             observedSource.isEmpty() ? "unavailable"
                                                      : qPrintable(observedSource));
            }
        } else if (!sameSource) {
            if (held)
                std::fprintf(stderr,
                             "FAIL [engine-pause] source identity changed during build at %lld ms: path=%s expected-path=%s epoch=%llu expected-epoch=%llu source=%s expected-source=%s\n",
                             static_cast<long long>(elapsed), qPrintable(observedPath),
                             qPrintable(corePath),
                             static_cast<unsigned long long>(observedEpoch),
                             static_cast<unsigned long long>(sourceEpoch),
                             qPrintable(observedSource), qPrintable(source));
            held = false;
        } else if (paused) {
            if (!sameCorePath && corePathNoticeAt < 0) {
                corePathNoticeAt = elapsed;
                std::fprintf(stderr,
                             "[engine-pause] core path spelling differs while held at %lld ms: path=%s expected-path=%s (same source epoch and URL)\n",
                             static_cast<long long>(elapsed), qPrintable(observedPath),
                             qPrintable(corePath));
            }
            identityConfirmed = true;
        }
        if (!paused) {
            // libmpv acknowledges the async pause on its next event pump.
            if (acknowledgedAt >= 0 || elapsed > 2000) held = false;
        } else if (!time || !std::isfinite(*time)) {
            held = false;
        } else {
            if (acknowledgedAt < 0) {
                acknowledgedAt = elapsed;
                heldTime = *time;
            }
            const bool sameTime = heldTime && std::abs(*time - *heldTime) <= 0.0001;
            if (held && !sameTime)
                std::fprintf(stderr, "FAIL [engine-pause] time progressed during build: held=%.6f current=%.6f\n",
                             heldTime ? *heldTime : -1.0, *time);
            held &= sameTime;
            lastHeldAt = elapsed;
            ++heldSamples;
            // Permit one queued presentation after pause acknowledgement.
            if (elapsed - acknowledgedAt >= 250) {
                const QImage frame = surface->grabVideoFramebuffer();
                if (framebufferAt < 0) {
                    framebufferAt = elapsed;
                    heldFramebuffer = frame;
                    held &= nonBlack(frame);
                    heldImageSaved = frame.save(
                        QDir(nativeRoot).filePath(QStringLiteral("animejanai-probe-build-held.png")), "PNG");
                } else {
                    // Exact on purpose: a held picture is the same pixels, size, format
                    // and scale, and the failure names which one differed.
                    const bool sameShape = !frame.isNull() &&
                        frame.size() == heldFramebuffer.size() &&
                        frame.format() == heldFramebuffer.format() &&
                        frame.devicePixelRatio() == heldFramebuffer.devicePixelRatio();
                    qsizetype differingPixels = -1;
                    if (sameShape) {
                        const QImage current = frame.convertToFormat(QImage::Format_RGB32);
                        const QImage reference =
                            heldFramebuffer.convertToFormat(QImage::Format_RGB32);
                        differingPixels = 0;
                        for (int y = 0; y < current.height(); ++y) {
                            const QRgb* currentRow =
                                reinterpret_cast<const QRgb*>(current.constScanLine(y));
                            const QRgb* referenceRow =
                                reinterpret_cast<const QRgb*>(reference.constScanLine(y));
                            for (int x = 0; x < current.width(); ++x)
                                if (currentRow[x] != referenceRow[x]) ++differingPixels;
                        }
                    }
                    const bool sameFramebuffer = sameShape && differingPixels == 0;
                    if (!sameFramebuffer) ++framebufferMismatches;
                    if (held && !sameFramebuffer)
                        std::fprintf(stderr,
                                     "FAIL [engine-pause] native framebuffer changed during build at %lld ms: capture=%s reference=%s format=%d reference-format=%d dpr=%.2f reference-dpr=%.2f differing-pixels=%lld\n",
                                     static_cast<long long>(elapsed),
                                     frame.isNull()
                                         ? "unavailable"
                                         : qPrintable(QStringLiteral("%1x%2")
                                                          .arg(frame.width())
                                                          .arg(frame.height())),
                                     qPrintable(QStringLiteral("%1x%2")
                                                    .arg(heldFramebuffer.width())
                                                    .arg(heldFramebuffer.height())),
                                     static_cast<int>(frame.format()),
                                     static_cast<int>(heldFramebuffer.format()),
                                     frame.devicePixelRatio(),
                                     heldFramebuffer.devicePixelRatio(),
                                     static_cast<long long>(differingPixels));
                    held &= sameFramebuffer;
                }
                ++framebufferSamples;
            }
        }
        if (elapsed - lastNotice >= 5000) {
            lastNotice = static_cast<int>(elapsed);
            std::fprintf(stderr,
                         "[engine-pause] during-build-ms=%lld mpv-pause=%d mpv-time-pos=%.6f held-time-pos=%.6f same-source=%d identity-confirmed=%d unobservable-identity-samples=%d held=%d pause-samples=%d framebuffer-samples=%d framebuffer-mismatches=%d\n",
                         static_cast<long long>(elapsed), paused ? 1 : 0,
                         time ? *time : -1.0, heldTime ? *heldTime : -1.0,
                         sameSource ? 1 : 0, identityConfirmed ? 1 : 0,
                         unobservableIdentitySamples, held ? 1 : 0, heldSamples,
                         framebufferSamples, framebufferMismatches);
        }
    }

    bool proved() const {
        return originallyPlaying && started && held && completed && succeeded &&
            completionObservedProcessing && acknowledgedAt >= 0 && acknowledgedAt <= 2000 &&
            identityConfirmed && framebufferMismatches == 0 && heldSamples >= 4 &&
            framebufferSamples >= 3 && framebufferAt >= 0 &&
            lastHeldAt - framebufferAt >= 1000 && heldImageSaved;
    }
};

void reportPlaybackMetrics(VideoSession* surface, const char* phase) {
    const PlaybackDiagnostics metrics = surface->playbackDiagnostics();
    std::fprintf(stderr, "[AnimeJanaiProbe] %s estimated-vf-fps=", phase);
    if (metrics.estimatedVfFps) std::fprintf(stderr, "%.3f\n", *metrics.estimatedVfFps);
    else std::fprintf(stderr, "unavailable\n");
    std::fprintf(stderr, "[AnimeJanaiProbe] %s decoder-frame-drop-count=", phase);
    if (metrics.decoderDropCount) std::fprintf(stderr, "%lld\n", static_cast<long long>(*metrics.decoderDropCount));
    else std::fprintf(stderr, "unavailable\n");
    std::fprintf(stderr, "[AnimeJanaiProbe] %s frame-drop-count=", phase);
    if (metrics.voDropCount) std::fprintf(stderr, "%lld\n", static_cast<long long>(*metrics.voDropCount));
    else std::fprintf(stderr, "unavailable\n");
}

uint64_t observedRenderedOutputFrames(VideoSession* surface, int durationMs) {
    const uint64_t before = surface->playbackDiagnostics().renderedOutputFrames;
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < durationMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(8);
    }
    const uint64_t after = surface->playbackDiagnostics().renderedOutputFrames;
    return after >= before ? after - before : 0;
}

int observedPtsChanges(VideoSession* surface, int durationMs) {
    QElapsedTimer clock;
    clock.start();
    std::optional<double> previous;
    int changes = 0;
    while (clock.elapsed() < durationMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        const auto pts = numericProperty(surface, QStringLiteral("time-pos"));
        if (pts && (!previous || *pts > *previous + 0.0001)) {
            if (previous) ++changes;
            previous = pts;
        }
        QThread::msleep(20);
    }
    return changes;
}

void exerciseTrack(VideoSession* surface, const QString& property,
                   const std::optional<ProbePropertyValue>& selected, const char* label,
                   int* failures) {
    if (!selected || !selected->isNumeric()) {
        std::fprintf(stderr, "FAIL %s fixture track is unavailable; selected id is not observable\n",
                     label);
        if (failures != nullptr) ++*failures;
        return;
    }
    const double original = selected->asNumber();
    if (!surface->probeCycleMpvTrack(property)) {
        std::fprintf(stderr, "FAIL %s fixture track cycle was not submitted to embedded mpv\n", label);
        if (failures != nullptr) ++*failures;
        return;
    }
    const bool changedTrack = waitUntil([&] {
        const auto current = surface->probeMpvProperty(property, ProbePropertyKind::Number);
        return current && current->isNumeric() && current->asNumber() != original;
    }, 3000);
    if (changedTrack) {
        std::fprintf(stderr, "PASS embedded mpv cycled the %s fixture track %.0f -> observed new track\n",
                     label, original);
    } else {
        std::fprintf(stderr, "FAIL %s fixture did not expose an alternate selected track id\n", label);
        if (failures != nullptr) ++*failures;
    }
}

bool samePreparedPlan(const native::AnimeJanaiPlan& actual,
                      const native::AnimeJanaiPlan& requested) {
    return actual.enabled && actual.available && actual.presetId == requested.presetId &&
           actual.backend == requested.backend && actual.slot == requested.slot &&
           actual.libraryPath == requested.libraryPath &&
           actual.configPath == requested.configPath &&
           actual.modelDir == requested.modelDir &&
           actual.rifeModelDir == requested.rifeModelDir &&
           actual.trtexecPath == requested.trtexecPath &&
           actual.trtexecLibDir == requested.trtexecLibDir &&
           actual.filterSpec == requested.filterSpec;
}

bool hasSelectedFilterLabel(const std::optional<ProbePropertyValue>& vf) {
    return vf && vf->kind == ProbePropertyValue::Kind::Text &&
           vf->text.contains(QStringLiteral("@mikai_aji"), Qt::CaseSensitive);
}

bool compatibleHwdec(const std::optional<ProbePropertyValue>& hwdec, native::Backend backend) {
    if (!hwdec || hwdec->kind != ProbePropertyValue::Kind::Text) return false;
    const QString decoder = hwdec->text.trimmed().toLower();
    if (decoder.isEmpty() || decoder == QLatin1String("no") ||
        decoder.endsWith(QLatin1String("-copy")) || decoder.contains(QLatin1String("software")))
        return false;
    return backend == native::Backend::TensorRT
        ? decoder == QLatin1String("nvdec")
        : decoder == QLatin1String("d3d11va");
}

bool selectedEngineUseLogLine(const QString& line, const QString& spatialPrefix, bool rife) {
    return rife
        ? line.contains(QStringLiteral("RIFE active:"), Qt::CaseInsensitive) &&
              line.contains(QStringLiteral("2/1"), Qt::CaseInsensitive)
        : line.contains(spatialPrefix, Qt::CaseInsensitive);
}

QStringList selectedRifeStatsEvidence(const native::AnimeJanaiPlan& plan) {
    QFile config(plan.configPath);
    QFile stats(plan.statsPath);
    if (!config.open(QIODevice::ReadOnly | QIODevice::Text) ||
        !stats.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QString contents = QString::fromUtf8(config.readAll());
    const QString key = QStringLiteral("chain_1_rife_model=");
    const int start = contents.indexOf(key);
    if (start < 0) return {};
    const int valueStart = start + key.size();
    int valueEnd = contents.indexOf(QLatin1Char('\n'), valueStart);
    if (valueEnd < 0) valueEnd = contents.size();
    const QString modelCode = contents.mid(valueStart, valueEnd - valueStart).trimmed();
    if (modelCode.isEmpty()) return {};
    const QStringList lines = QString::fromUtf8(stats.readAll()).split(QLatin1Char('\n'));
    QStringList evidence;
    const QString modelMarker = QStringLiteral("Applied RIFE v%1 Interpolation 2.000x")
                                   .arg(modelCode);
    for (const QString& line : lines) {
        if (line.contains(modelMarker, Qt::CaseInsensitive) &&
            line.contains(QStringLiteral("New Video FPS"), Qt::CaseInsensitive))
            evidence.append(line.trimmed());
    }
    return evidence;
}

QStringList selectedRifeGraphEvidence(const native::AnimeJanaiPlan& plan) {
    const native::AnimeJanaiPreset* selectedPreset = nullptr;
    for (const native::AnimeJanaiPreset& preset : native::animeJanaiPresets()) {
        if (preset.id == plan.presetId && preset.rife) {
            selectedPreset = &preset;
            break;
        }
    }
    if (selectedPreset == nullptr) return {};
    const native::RifeModelPin* selectedPin = nullptr;
    for (const native::RifeModelPin& pin : native::rifeModelPins()) {
        if (pin.fileName == selectedPreset->modelFile) {
            selectedPin = &pin;
            break;
        }
    }
    if (selectedPin == nullptr) return {};

    QSettings config(plan.configPath, QSettings::IniFormat);
    config.beginGroup(QStringLiteral("slot_%1").arg(plan.slot));
    bool modelCodeOk = false;
    const int configuredModelCode =
        config.value(QStringLiteral("chain_1_rife_model")).toString().toInt(&modelCodeOk);
    config.endGroup();
    const int expectedModelCode =
        native::rifeModelCode(selectedPin->version, selectedPin->variant);
    const QString graphPath = QDir(plan.rifeModelDir).filePath(selectedPin->fileName);
    const QFileInfo graphInfo(graphPath);
    if (!modelCodeOk || configuredModelCode != expectedModelCode ||
        !graphInfo.isFile() || graphInfo.size() != selectedPin->bytes)
        return {};
    const QString digest = fileSha256(graphPath);
    if (digest.compare(selectedPin->graphSha256, Qt::CaseInsensitive) != 0) return {};
    return {QStringLiteral("%1|%2|%3|model-code=%4")
                .arg(graphPath)
                .arg(graphInfo.size())
                .arg(digest)
                .arg(configuredModelCode)};
}

int observedFrameChanges(VideoSession* surface, int durationMs) {
    QImage previous;
    int changes = 0;
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < durationMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        const QImage current = surface->grabVideoFramebuffer();
        if (!previous.isNull() && changed(previous, current)) ++changes;
        previous = current;
        QThread::msleep(16);
    }
    return changes;
}

bool validateRifePlans(native::Backend backend) {
    const QVector<native::AnimeJanaiPreset> presets = native::animeJanaiPresets();
    int expectedCount = 0;
    int failures = 0;
    std::fprintf(stderr,
                 "[AnimeJanaiProbe] RIFE model-plan validation only: no filter is attached and no engine is built\n");
    for (const native::AnimeJanaiPreset& preset : presets) {
        if (!preset.rife) continue;
        ++expectedCount;
        const native::RifeModelPin* pin = nullptr;
        for (const native::RifeModelPin& candidate : native::rifeModelPins()) {
            if (candidate.fileName == preset.modelFile) {
                pin = &candidate;
                break;
            }
        }
        const native::AnimeJanaiPlan plan =
            native::prepareAnimeJanaiPlan(preset.id, backend);
        const QString graphPath =
            pin != nullptr ? QDir(plan.rifeModelDir).filePath(pin->fileName) : QString();
        const int expectedModelCode =
            pin != nullptr ? native::rifeModelCode(pin->version, pin->variant) : 0;
        const QString expectedEnsemble =
            pin != nullptr && pin->ensemble ? QStringLiteral("yes") : QStringLiteral("no");
        QString actualModelCode;
        QString actualEnsemble;
        bool configReadable = false;
        if (!plan.configPath.isEmpty()) {
            QSettings config(plan.configPath, QSettings::IniFormat);
            config.beginGroup(QStringLiteral("slot_%1").arg(preset.slot));
            actualModelCode = config.value(QStringLiteral("chain_1_rife_model")).toString();
            actualEnsemble = config.value(QStringLiteral("chain_1_rife_ensemble")).toString();
            config.endGroup();
            configReadable = config.status() == QSettings::NoError;
        }
        const QFileInfo graphInfo(graphPath);
        const bool graphVerified = pin != nullptr && graphInfo.isFile() &&
            graphInfo.size() == pin->bytes &&
            fileSha256(graphPath).compare(pin->graphSha256, Qt::CaseInsensitive) == 0;
        const bool exactConfig = configReadable &&
            actualModelCode == QString::number(expectedModelCode) &&
            actualEnsemble.compare(expectedEnsemble, Qt::CaseInsensitive) == 0;
        const bool filesExist = QFileInfo(plan.configPath).isFile() &&
            QFileInfo(plan.libraryPath).isFile() && QFileInfo(plan.trtexecPath).isFile() &&
            graphVerified;
        const bool valid = pin != nullptr && plan.enabled && plan.available &&
            plan.presetId == preset.id && plan.backend == backend &&
            !plan.configPath.isEmpty() && !plan.filterSpec.isEmpty() &&
            exactConfig && filesExist;
        std::fprintf(stderr,
                     "%s RIFE plan id=%s backend=%s available=%d slot=%d model-code=%s "
                     "ensemble=%s config=%s graph=%s reason=[%s] %s\n",
                     valid ? "PASS" : "FAIL", qPrintable(preset.id),
                     backend == native::Backend::TensorRT ? "tensorrt" : "directml",
                     plan.available ? 1 : 0, plan.slot, qPrintable(actualModelCode),
                     qPrintable(actualEnsemble), qPrintable(plan.configPath),
                     qPrintable(graphPath), qPrintable(plan.reasonKey), qPrintable(plan.reason));
        if (!valid) {
            ++failures;
            std::fprintf(stderr,
                         "[AnimeJanaiProbe] plan-checks enabled=%d id=%d backend=%d "
                         "filter=%d config=%d config-values=%d library=%d trtexec=%d "
                         "pinned-graph=%d expected-model-code=%d expected-ensemble=%s\n",
                         plan.enabled ? 1 : 0, plan.presetId == preset.id ? 1 : 0,
                         plan.backend == backend ? 1 : 0, plan.filterSpec.isEmpty() ? 0 : 1,
                         QFileInfo(plan.configPath).isFile() ? 1 : 0, exactConfig ? 1 : 0,
                         QFileInfo(plan.libraryPath).isFile() ? 1 : 0,
                         QFileInfo(plan.trtexecPath).isFile() ? 1 : 0,
                         graphVerified ? 1 : 0, expectedModelCode, qPrintable(expectedEnsemble));
        }
    }
    if (expectedCount == 0) {
        std::fprintf(stderr, "FAIL no RIFE presets are present in the AnimeJaNai catalogue\n");
        return false;
    }
    std::fprintf(stderr, "%s validated %d RIFE model plans; no engine build was requested\n",
                 failures == 0 ? "PASS" : "FAIL", expectedCount);
    return failures == 0;
}

// ── Native focus switching during the real engine build ─────────────────────
// Opt-in (--focus-during-build), Windows only. The subjects are the real
// request-bound build, its real preparation overlay, and the shipping raise
// policy; the only helper is the existing separate-process foreground peer.
// Nothing here stands in for the build.

constexpr qint64 kFocusVisibleCompositionDeadlineMs = 2500;
constexpr qint64 kFocusAwayHoldMs = 180;
constexpr int kFocusWarmupAttempts = 6;
constexpr double kFocusBrightBandLuma = 40.0;
constexpr double kFocusVisibleLatencyTargetMs = 300.0;

#if defined(Q_OS_WIN) && defined(MIKAI_PROBE_HAS_APP)
constexpr bool kFocusAttachMetricSupported = true;
#else
constexpr bool kFocusAttachMetricSupported = false;
#endif

struct FocusDuringBuildEvidence {
    bool requested = false;
    bool unavailable = false;
    bool calibrated = false;
    bool peerStarted = false;
    bool countersEnabled = false;
    bool attachMetricSupported = kFocusAttachMetricSupported;
    QString unavailableReason;
    QRect crop;
    QString cropPlacement;
    double baselineLuma = -1.0;
    QString gpuRenderer = QStringLiteral("unavailable");
    QString gpuVendor = QStringLiteral("unavailable");
    int cyclesRequested = 10;
    int attempts = 0;
    int cyclesCompleted = 0;
    int cyclesAbandoned = 0;
    int awayVerified = 0;
    int occlusionVerified = 0;
    int stackingPollActiveAway = 0;
    int stackingPollInactiveForeground = 0;
    quint64 awayStackingStops = 0;
    quint64 attachCallsAway = 0;
    quint64 contextGenerationChanges = 0;
    quint64 initializeGlCalls = 0;
    int retainedFramesCompared = 0;
    int retainedFrameMismatches = 0;
    int retainedFrameUnproven = 0;
    int blackSamples = 0;
    int blackSamplesMeasured = 0;
    int visibleTimeouts = 0;
    qint64 awayHeldMinMs = -1;
    qint64 awayHeldMaxMs = -1;
    QVector<qint64> activationToFirstSwapMs;
    QVector<qint64> activationToVisibleCompositionMs;
    QVector<qint64> activationToVisibleLowerBoundMs;
};

#ifdef Q_OS_WIN
QImage focusDesktopCrop(QScreen* screen, const QRect& globalRect) {
    if (screen == nullptr || globalRect.isEmpty()) return QImage();
    // grabWindow(0, ...) takes screen-relative coordinates.
    const QRect local = globalRect.translated(-screen->geometry().topLeft());
    return screen->grabWindow(0, local.x(), local.y(), local.width(), local.height()).toImage();
}

double focusMeanLuma(const QImage& image) {
    if (image.isNull()) return -1.0;
    double total = 0.0;
    int samples = 0;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2) {
            const QColor color = image.pixelColor(x, y);
            total += 0.2126 * color.red() + 0.7152 * color.green() + 0.0722 * color.blue();
            ++samples;
        }
    }
    return samples > 0 ? total / samples : -1.0;
}

/// A stable fingerprint of the composed widget picture: exact pixels are compared
/// after a fixed downscale so a re-read of one retained frame matches.
QString focusFingerprint(const QImage& image) {
    if (image.isNull()) return QString();
    const QImage scaled = image.convertToFormat(QImage::Format_RGB32)
                              .scaled(64, 36, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray(reinterpret_cast<const char*>(scaled.constBits()),
                            static_cast<int>(scaled.sizeInBytes())));
    return QString::fromLatin1(hash.result().toHex());
}

#endif

double focusPercentileMs(QVector<qint64> values, double percentile) {
    if (values.isEmpty()) return -1.0;
    std::sort(values.begin(), values.end());
    const int index = std::clamp(static_cast<int>(std::ceil(percentile * values.size())) - 1, 0,
                                 static_cast<int>(values.size()) - 1);
    return static_cast<double>(values.at(index));
}

#ifdef Q_OS_WIN
/// Drives the away/back cycles from the real event loop. Every step returns to
/// Qt between actions, so the probe's own engine-pause observer keeps sampling
/// while the cycles run: a nested wait here would starve that observer and make
/// the build's pause acknowledgement and held-framebuffer proof unobservable.
/// A cycle whose foreground was taken by a third process, or that ends after the
/// build settled, is named and abandoned rather than counted; an observation that
/// ran out of time stays in the p95 as its deadline lower bound.
class FocusDuringBuildRunner : public QObject {
public:
    FocusDuringBuildRunner(quick::PlayerWindow* dialog, VideoSession* surface,
                           quick::PreparationWindow* preparation,
                           FocusDuringBuildEvidence& evidence,
                           std::function<bool()> buildActive,
                           std::function<bool()> frameHeld,
                           std::function<bool()> samplingSettled)
        : QObject(dialog), dialog_(dialog), surface_(surface), evidence_(evidence),
          buildActive_(std::move(buildActive)), frameHeld_(std::move(frameHeld)),
          samplingSettled_(std::move(samplingSettled)) {
        videoItem_ = dialog_ != nullptr ? dialog_->videoItem() : nullptr;
        preparation_ = preparation;
        timer_.setInterval(5);
        QObject::connect(&timer_, &QTimer::timeout, this, [this] { step(); });
    }

    void begin() {
        phaseClock_.start();
        timer_.start();
    }
    /// The focus evidence is final as soon as finish() runs; the Teardown phase
    /// only reaps the helper and never mutates it. Readers wait for this, not for
    /// the process exit, so a still-active build cannot stretch their wait.
    bool evidenceReady() const {
        return phase_ == Phase::Teardown || phase_ == Phase::Finished;
    }

private:
    enum class Phase {
        Calibrate,
        PeerStart,
        Warmup,
        Restore,
        HeldWait,
        SamplingSettled,
        ForegroundPoll,
        AwayHold,
        BackOwn,
        BackVisible,
        BackPaint,
        BackSample,
        Cooldown,
        Teardown,
        Finished
    };

    void step();
    void calibrate();
    void startWarmupAttempt();
    void startCycle();
    void startBack();
    void recordSample();
    void logCycle(bool valid, bool stillBuilding);
    void fail(const QString& reason);
    void finish();
    void completeTeardown();
    void enter(Phase phase) {
        phase_ = phase;
        phaseClock_.start();
    }
    void readGpuIdentity();

    quick::PlayerWindow* dialog_ = nullptr;
    VideoSession* surface_ = nullptr;
    quick::MpvVideoItem* videoItem_ = nullptr;
    quick::PreparationWindow* preparation_ = nullptr;
    FocusDuringBuildEvidence& evidence_;
    std::function<bool()> buildActive_;
    std::function<bool()> frameHeld_;
    std::function<bool()> samplingSettled_;
    QTimer timer_;
    mikai::probes::ForegroundPeer peer_;
    QScreen* screen_ = nullptr;
    QRect overlayRect_;
    Phase phase_ = Phase::Calibrate;
    QElapsedTimer phaseClock_;
    QElapsedTimer backClock_;
    int warmupAttempt_ = 0;
    int restoreAttempt_ = 0;
    int activationAttempts_ = 0;
    // One cycle's captured state.
    bool pollActiveForeground_ = false;
    quint64 stopsBeforeAway_ = 0;
    quint64 attachAtOwned_ = 0;
    quint64 attachAfterAway_ = 0;
    quint64 stopsAfterAway_ = 0;
    quint64 generationBefore_ = 0;
    quint64 glBefore_ = 0;
    double cycleBaseline_ = -1.0;
    bool heldBefore_ = false;
    QString fingerprintBefore_;
    bool awayOwned_ = false;
    bool stillAway_ = false;
    bool awayQtInactive_ = false;
    bool occluded_ = false;
    bool pollActiveAway_ = false;
    qint64 awayHeldMs_ = -1;
    double awayLuma_ = -1.0;
    bool paintSeen_ = false;
    qint64 paintAtNs_ = 0;
    qint64 activationAtNs_ = 0;
    bool visibleObserved_ = false;
    qint64 visibleAtMs_ = -1;
    bool foregroundTaken_ = false;
    bool foregroundLost_ = false;
    QMetaObject::Connection swapConnection_;
};

void FocusDuringBuildRunner::readGpuIdentity() {
    if (dialog_ == nullptr || videoItem_ == nullptr || surface_ == nullptr) {
        evidence_.gpuRenderer = QStringLiteral("unavailable: render target detached");
        evidence_.gpuVendor = evidence_.gpuRenderer;
        return;
    }
    RenderDiagnosticsRequest request;
    request.contextGeneration = videoItem_->renderContextGeneration();
    request.sourceEpoch = surface_->sourceEpoch();
    request.position = surface_->position();
    const QPointer<FocusDuringBuildRunner> guard(this);
    const quint64 expectedContextGeneration = request.contextGeneration;
    const uint64_t expectedSourceEpoch = request.sourceEpoch;
    const double expectedPosition = request.position;
    dialog_->requestRenderDiagnostics(
        request, [guard, expectedContextGeneration, expectedSourceEpoch,
                  expectedPosition](RenderDiagnosticsResult result) {
            if (!guard) return;
            if (!result.success || result.contextGeneration != expectedContextGeneration ||
                result.sourceEpoch != expectedSourceEpoch ||
                std::abs(result.position - expectedPosition) > 0.01 ||
                result.glRenderer.isEmpty() || result.glVendor.isEmpty()) {
                const QString reason = result.error.isEmpty()
                    ? QStringLiteral("OpenGL renderer identity unavailable")
                    : result.error;
                guard->evidence_.gpuRenderer = QStringLiteral("unavailable: ") + reason;
                guard->evidence_.gpuVendor = guard->evidence_.gpuRenderer;
                return;
            }
            guard->evidence_.gpuRenderer = result.glRenderer;
            guard->evidence_.gpuVendor = result.glVendor;
        });
}

void FocusDuringBuildRunner::calibrate() {
    evidence_.countersEnabled = mikai::gui::uiprofile::countersEnabled();
    // Calibrate on the frame the build itself holds, not on whatever was on
    // screen at the instant the build was announced.
    if (!frameHeld_()) {
        if (!buildActive_()) {
            fail(QStringLiteral("the build settled before its held frame became observable"));
            return;
        }
        if (phaseClock_.elapsed() >= 3000) {
            fail(QStringLiteral("the build's held frame was not observable within 3000 ms; "
                                "its pause/framebuffer proof would be invalid"));
        }
        return;
    }
    if (preparation_ == nullptr || !preparation_->isVisible()) {
        fail(QStringLiteral("the real Quick engine-preparation window was not visible when the build became active"));
        return;
    }
    screen_ = dialog_->screen();
    if (screen_ == nullptr) {
        fail(QStringLiteral("the player has no screen to sample"));
        return;
    }
    readGpuIdentity();
    overlayRect_ = QRect(preparation_->position(), preparation_->size());
    const QRect surfaceGlobal(dialog_->mapToGlobal(QPoint(0, 0)), dialog_->size());
    if (surfaceGlobal.width() < 160 || surfaceGlobal.height() < 120) {
        fail(QStringLiteral("the player surface is too small for an off-centre fixture band (%1x%2)")
                 .arg(surfaceGlobal.width())
                 .arg(surfaceGlobal.height()));
        return;
    }
    // A band inside the picture, off centre, that the build overlay does not own:
    // the overlay is a separate topmost tool window near the top of the screen.
    const int bandWidth = std::clamp(surfaceGlobal.width() / 4, 120, 220);
    const int bandHeight = 48;
    const double xPlacements[] = {0.16, 0.72, 0.42};
    const double yPlacements[] = {0.64, 0.76, 0.32, 0.46};
    for (const double fy : yPlacements) {
        for (const double fx : xPlacements) {
            const QRect candidate(
                surfaceGlobal.x() + static_cast<int>((surfaceGlobal.width() - bandWidth) * fx),
                surfaceGlobal.y() + static_cast<int>((surfaceGlobal.height() - bandHeight) * fy),
                bandWidth, bandHeight);
            if (!surfaceGlobal.contains(candidate)) continue;
            const bool clearsOverlay = !candidate.intersects(overlayRect_.adjusted(-8, -8, 8, 8));
            const double luma = clearsOverlay
                                    ? focusMeanLuma(focusDesktopCrop(screen_, candidate))
                                    : -1.0;
            std::fprintf(stderr,
                         "[focus-build] crop-candidate fx=%.2f fy=%.2f rect=%d,%d,%d,%d "
                         "clears-overlay=%d luma=%.1f\n",
                         fx, fy, candidate.x(), candidate.y(), candidate.width(),
                         candidate.height(), clearsOverlay ? 1 : 0, luma);
            if (!clearsOverlay || luma < kFocusBrightBandLuma) continue;
            evidence_.crop = candidate;
            evidence_.baselineLuma = luma;
            evidence_.calibrated = true;
            evidence_.cropPlacement =
                QStringLiteral("offscreen-band x=%1 y=%2 clears-overlay=1").arg(fx).arg(fy);
            break;
        }
        if (evidence_.calibrated) break;
    }
    if (!evidence_.calibrated) {
        fail(QStringLiteral("no off-centre fixture band outside the build overlay reached mean luma %1")
                 .arg(kFocusBrightBandLuma, 0, 'f', 0));
        return;
    }
    std::fprintf(stderr,
                 "[focus-build] calibrated crop=%d,%d,%d,%d baseline-luma=%.1f overlay=%d,%d,%d,%d "
                 "gpu-renderer=%s gpu-vendor=%s attach-metric=%d counters=%d\n",
                 evidence_.crop.x(), evidence_.crop.y(), evidence_.crop.width(),
                 evidence_.crop.height(), evidence_.baselineLuma, overlayRect_.x(),
                 overlayRect_.y(), overlayRect_.width(), overlayRect_.height(),
                 qPrintable(evidence_.gpuRenderer), qPrintable(evidence_.gpuVendor),
                 evidence_.attachMetricSupported ? 1 : 0, evidence_.countersEnabled ? 1 : 0);
    enter(Phase::HeldWait);
}

void FocusDuringBuildRunner::startWarmupAttempt() {
    peer_.activate();
    peer_.raiseToFront();
    phaseClock_.start();
}

void FocusDuringBuildRunner::startCycle() {
    if (!buildActive_()) {
        finish();
        return;
    }
    if (evidence_.cyclesCompleted >= evidence_.cyclesRequested ||
        evidence_.attempts >= evidence_.cyclesRequested + 4) {
        finish();
        return;
    }
    ++evidence_.attempts;
    const mikai::gui::uiprofile::Snapshot countersBefore = mikai::gui::uiprofile::snapshot();
    stopsBeforeAway_ = countersBefore.awayStackingStops;
    const auto profileBefore = videoItem_ != nullptr ? videoItem_->uiProfileCounters()
                                                     : UiProfileCounters{};
    generationBefore_ = profileBefore.contextGeneration;
    glBefore_ = profileBefore.initializeGlCalls;
    cycleBaseline_ = focusMeanLuma(focusDesktopCrop(screen_, evidence_.crop));
    heldBefore_ = frameHeld_();
    fingerprintBefore_ =
        heldBefore_ ? focusFingerprint(surface_->grabVideoFramebuffer()) : QString();
    stillAway_ = false;
    awayQtInactive_ = false;
    occluded_ = false;
    pollActiveAway_ = false;
    awayLuma_ = -1.0;
    awayHeldMs_ = -1;
    visibleObserved_ = false;
    visibleAtMs_ = -1;
    foregroundLost_ = false;
    foregroundTaken_ = false;
    awayOwned_ = peer_.activate();
    attachAtOwned_ = mikai::gui::uiprofile::snapshot().threadInputAttaches;
    enter(Phase::AwayHold);
}

void FocusDuringBuildRunner::startBack() {
    if (swapConnection_) QObject::disconnect(swapConnection_);
    paintSeen_ = false;
    paintAtNs_ = 0;
    swapConnection_ = QObject::connect(
        dialog_, &QQuickWindow::frameSwapped, dialog_,
        [this] {
            if (paintSeen_) return;
            paintSeen_ = true;
            paintAtNs_ = mikai::gui::uiprofile::nowNs();
        },
        Qt::DirectConnection);
    activationAttempts_ = 1;
    peer_.sendToBack();
    dialog_->raise();
    dialog_->requestActivate();
    dialog_->requestRepaint();
    backClock_.start();
    if (!nativeForegroundAllowsInput(dialog_))
        nativeActivateForeground(dialog_, 0);
    foregroundTaken_ = nativeForegroundAllowsInput(dialog_);
    if (foregroundTaken_) {
        // The interval starts only once this process owns the foreground; a swap
        // that landed while the foreground was being taken belongs to the steal.
        paintSeen_ = false;
        paintAtNs_ = 0;
        activationAtNs_ = mikai::gui::uiprofile::nowNs();
        enter(Phase::BackVisible);
    } else {
        enter(Phase::BackOwn);
    }
}

void FocusDuringBuildRunner::recordSample() {
    if (swapConnection_) {
        QObject::disconnect(swapConnection_);
        swapConnection_ = QMetaObject::Connection();
    }
    const bool foregroundAtEnd = nativeForegroundAllowsInput(dialog_);
    const bool stillBuilding = buildActive_();
    const bool valid = awayOwned_ && stillAway_ && occluded_ && foregroundTaken_ &&
        !foregroundLost_ && foregroundAtEnd;
    if (valid && stillBuilding) {
        ++evidence_.cyclesCompleted;
        if (visibleObserved_) {
            evidence_.activationToVisibleCompositionMs.append(visibleAtMs_);
            evidence_.activationToVisibleLowerBoundMs.append(visibleAtMs_);
        } else {
            ++evidence_.visibleTimeouts;
            // A timeout is not "no measurement": it is at least the deadline.
            evidence_.activationToVisibleLowerBoundMs.append(
                kFocusVisibleCompositionDeadlineMs);
        }
        if (paintSeen_)
            evidence_.activationToFirstSwapMs.append(
                (paintAtNs_ - activationAtNs_) / 1000000);
        // A composed picture may only be sampled while this player is expected
        // visible; the peer's own black window is never read as the player's.
        if (foregroundAtEnd) {
            const QImage composed = surface_->grabVideoFramebuffer();
            if (!composed.isNull()) {
                ++evidence_.blackSamplesMeasured;
                // Whole composed picture: one lit pixel anywhere means the
                // player was not showing an all-black frame.
                if (!nonBlack(composed)) ++evidence_.blackSamples;
                if (heldBefore_) {
                    ++evidence_.retainedFramesCompared;
                    if (focusFingerprint(composed) != fingerprintBefore_)
                        ++evidence_.retainedFrameMismatches;
                } else {
                    ++evidence_.retainedFrameUnproven;
                }
            }
        }
        const auto profileAfter = videoItem_ != nullptr ? videoItem_->uiProfileCounters()
                                                        : UiProfileCounters{};
        evidence_.contextGenerationChanges +=
            profileAfter.contextGeneration - generationBefore_;
        evidence_.initializeGlCalls += profileAfter.initializeGlCalls - glBefore_;
    } else {
        ++evidence_.cyclesAbandoned;
    }
    logCycle(valid && stillBuilding, stillBuilding);
    if (!stillBuilding) {
        finish();
        return;
    }
    enter(Phase::Cooldown);
}

void FocusDuringBuildRunner::logCycle(bool valid, bool stillBuilding) {
    std::fprintf(stderr,
                 "[focus-build] cycle=%d attempt=%d build-active=%d away-owned=%d "
                 "away-held-ms=%lld away-qt-inactive=%d away-native-owned=%d occluded=%d "
                 "baseline-luma=%.1f away-luma=%.1f visible-observed=%d visible-ms=%lld "
                 "swap-ms=%lld foreground-lost=%d poll-active-away=%d "
                 "poll-active-foreground=%d attach-calls-away=%lld away-stacking-stops=%lld "
                 "valid=%d context-generation=%lld\n",
                 evidence_.cyclesCompleted, evidence_.attempts, stillBuilding ? 1 : 0,
                 awayOwned_ ? 1 : 0, static_cast<long long>(awayHeldMs_),
                 awayQtInactive_ ? 1 : 0, stillAway_ ? 1 : 0, occluded_ ? 1 : 0,
                 cycleBaseline_, awayLuma_, visibleObserved_ ? 1 : 0,
                 static_cast<long long>(visibleAtMs_),
                 paintSeen_ ? static_cast<long long>((paintAtNs_ - activationAtNs_) / 1000000)
                            : -1LL,
                 foregroundLost_ ? 1 : 0, pollActiveAway_ ? 1 : 0,
                 pollActiveForeground_ ? 1 : 0,
                 static_cast<long long>(attachAfterAway_ - attachAtOwned_),
                 static_cast<long long>(stopsAfterAway_ - stopsBeforeAway_), valid ? 1 : 0,
                 static_cast<long long>(generationBefore_));
}

void FocusDuringBuildRunner::step() {
    if (phase_ == Phase::Finished) return;
    if (surface_ == nullptr) {
        fail(QStringLiteral("the player surface went away during the build"));
        return;
    }
    switch (phase_) {
    case Phase::Calibrate:
        calibrate();
        return;
    case Phase::PeerStart: {
        if (!buildActive_()) {
            fail(QStringLiteral("the build settled before the foreground peer could settle"));
            return;
        }
        QString peerError;
        const QRect peerGeometry(evidence_.crop.center() - QPoint(240, 180), QSize(480, 360));
        if (!peer_.start(peerGeometry, &peerError)) {
            fail(peerError);
            return;
        }
        evidence_.peerStarted = true;
        std::fprintf(stderr,
                     "[focus-build] foreground-peer pid=%lld window=%lld foreign=%d\n",
                     static_cast<long long>(peer_.processId()),
                     static_cast<long long>(peer_.windowId()),
                     peer_.processId() != QCoreApplication::applicationPid() ? 1 : 0);
        warmupAttempt_ = 0;
        startWarmupAttempt();
        enter(Phase::Warmup);
        return;
    }
    case Phase::Warmup: {
        // A freshly activated peer needs a compositor dwell: sampling its band
        // in the same millisecond it took the foreground would read the player's
        // own bright picture and exhaust the attempts.
        if (phaseClock_.elapsed() < 250) return;
        if (peer_.ownsForeground()) {
            const double luma = focusMeanLuma(focusDesktopCrop(screen_, evidence_.crop));
            const bool settled = evidence_.baselineLuma >= kFocusBrightBandLuma &&
                luma >= 0.0 && luma < evidence_.baselineLuma * 0.5;
            std::fprintf(stderr,
                         "[focus-build] warmup attempt=%d owned=1 occluded-luma=%.1f "
                         "settled=%d\n",
                         warmupAttempt_ + 1, luma, settled ? 1 : 0);
            if (settled) {
                restoreAttempt_ = 0;
                peer_.sendToBack();
                dialog_->raise();
                dialog_->requestActivate();
                if (!nativeForegroundAllowsInput(dialog_))
                    nativeActivateForeground(dialog_, 0);
                enter(Phase::Restore);
                return;
            }
            if (++warmupAttempt_ >= kFocusWarmupAttempts) {
                fail(QStringLiteral("the foreign helper never occluded the calibrated band"));
                return;
            }
            startWarmupAttempt();
            return;
        }
        if (phaseClock_.elapsed() >= 400) {
            std::fprintf(stderr, "[focus-build] warmup attempt=%d owned=0\n",
                         warmupAttempt_ + 1);
            if (++warmupAttempt_ >= kFocusWarmupAttempts) {
                fail(QStringLiteral("the foreign helper never owned the foreground"));
                return;
            }
            startWarmupAttempt();
        }
        return;
    }
    case Phase::Restore: {
        if (nativeForegroundAllowsInput(dialog_) &&
            focusMeanLuma(focusDesktopCrop(screen_, evidence_.crop)) >=
                evidence_.baselineLuma * 0.6) {
            enter(Phase::ForegroundPoll);
            return;
        }
        if (phaseClock_.elapsed() >= 700) {
            if (restoreAttempt_ >= 3) {
                fail(QStringLiteral("the player did not restore its foreground picture after "
                                    "the peer warmup"));
                return;
            }
            ++restoreAttempt_;
            nativeActivateForeground(dialog_, 0);
            peer_.sendToBack();
            phaseClock_.start();
        }
        return;
    }
    case Phase::HeldWait: {
        if (frameHeld_()) {
            std::fprintf(stderr,
                         "[focus-build] build-held-frame=1 after-ms=%lld build-active=%d\n",
                         static_cast<long long>(phaseClock_.elapsed()),
                         buildActive_() ? 1 : 0);
            // The peer starts only after the build's own hold and framebuffer
            // sampling are settled: ForegroundPeer::start() is a blocking helper
            // call, so it must not be able to land inside the sampling window
            // the engine-pause proof measures.
            enter(Phase::SamplingSettled);
            return;
        }
        if (!buildActive_()) {
            fail(QStringLiteral("the build settled before its held frame became observable"));
            return;
        }
        if (phaseClock_.elapsed() >= 3000) {
            fail(QStringLiteral("the build's held frame was not observable within 3000 ms; "
                                "its pause/framebuffer proof would be invalid"));
            return;
        }
        return;
    }
    case Phase::SamplingSettled: {
        if (samplingSettled_()) {
            enter(Phase::PeerStart);
            return;
        }
        if (!buildActive_()) {
            fail(QStringLiteral("the build settled before its held-framebuffer sampling settled"));
            return;
        }
        if (phaseClock_.elapsed() >= 5000) {
            fail(QStringLiteral("the build's held-framebuffer sampling did not settle within "
                                "5000 ms; its pause/framebuffer proof would be invalid"));
        }
        return;
    }
    case Phase::ForegroundPoll: {
        if (!buildActive_()) {
            finish();
            return;
        }
        pollActiveForeground_ = preparation_ != nullptr && preparation_->stackingPollActive();
        if (pollActiveForeground_) {
            startCycle();
            return;
        }
        if (phaseClock_.elapsed() < 400) return;
        ++evidence_.stackingPollInactiveForeground;
        startCycle();
        return;
    }
    case Phase::AwayHold: {
        if (phaseClock_.elapsed() < kFocusAwayHoldMs) return;
        awayHeldMs_ = phaseClock_.elapsed();
        // Native ownership is the truth that the peer switch happened; Qt's own
        // inactive state is required as well, because it is the state the
        // overlay's poll reacts to, and it is logged captured at this instant
        // (never re-read after the return, where it would read active again).
        awayQtInactive_ = QGuiApplication::applicationState() != Qt::ApplicationActive;
        stillAway_ = peer_.ownsForeground() && awayQtInactive_;
        awayLuma_ = focusMeanLuma(focusDesktopCrop(screen_, evidence_.crop));
        occluded_ = stillAway_ && cycleBaseline_ >= kFocusBrightBandLuma &&
            awayLuma_ >= 0.0 && awayLuma_ < cycleBaseline_ * 0.5;
        pollActiveAway_ = preparation_ != nullptr && preparation_->stackingPollActive();
        attachAfterAway_ = mikai::gui::uiprofile::snapshot().threadInputAttaches;
        stopsAfterAway_ = mikai::gui::uiprofile::snapshot().awayStackingStops;
        if (awayOwned_ && stillAway_) {
            ++evidence_.awayVerified;
            evidence_.attachCallsAway += attachAfterAway_ - attachAtOwned_;
            evidence_.awayStackingStops += stopsAfterAway_ - stopsBeforeAway_;
            if (pollActiveAway_) ++evidence_.stackingPollActiveAway;
            evidence_.awayHeldMinMs = evidence_.awayHeldMinMs < 0
                                          ? awayHeldMs_
                                          : std::min(evidence_.awayHeldMinMs, awayHeldMs_);
            evidence_.awayHeldMaxMs = std::max(evidence_.awayHeldMaxMs, awayHeldMs_);
        }
        if (occluded_) ++evidence_.occlusionVerified;
        startBack();
        return;
    }
    case Phase::BackOwn: {
        if (nativeForegroundAllowsInput(dialog_)) {
            // The interval starts only once this process owns the foreground.
            foregroundTaken_ = true;
            paintSeen_ = false;
            paintAtNs_ = 0;
            activationAtNs_ = mikai::gui::uiprofile::nowNs();
            enter(Phase::BackVisible);
            return;
        }
        if (backClock_.elapsed() >= 900) {
            foregroundTaken_ = false;
            foregroundLost_ = true;
            enter(Phase::BackPaint);
            return;
        }
        if (phaseClock_.elapsed() >= 150 && activationAttempts_ < 4) {
            peer_.sendToBack();
            dialog_->raise();
            dialog_->requestActivate();
            if (!nativeForegroundAllowsInput(dialog_))
                nativeActivateForeground(dialog_, 0);
            ++activationAttempts_;
            phaseClock_.start();
        }
        return;
    }
    case Phase::BackVisible: {
        if (!nativeForegroundAllowsInput(dialog_)) {
            foregroundLost_ = true;
            enter(Phase::BackPaint);
            return;
        }
        const double threshold = std::max(30.0, cycleBaseline_ * 0.6);
        if (focusMeanLuma(focusDesktopCrop(screen_, evidence_.crop)) >= threshold) {
            visibleObserved_ = true;
            visibleAtMs_ = (mikai::gui::uiprofile::nowNs() - activationAtNs_) / 1000000;
            enter(Phase::BackPaint);
            return;
        }
        if (phaseClock_.elapsed() >= kFocusVisibleCompositionDeadlineMs)
            enter(Phase::BackPaint);
        return;
    }
    case Phase::BackPaint: {
        if (!paintSeen_ && phaseClock_.elapsed() < 600) return;
        enter(Phase::BackSample);
        return;
    }
    case Phase::BackSample:
        recordSample();
        return;
    case Phase::Teardown: {
        // Bounded: the build normally settles within a few seconds of the last
        // cycle, and a hung build must not leave the runner alive forever.
        if (!buildActive_() || phaseClock_.elapsed() >= 15000) completeTeardown();
        return;
    }
    case Phase::Cooldown: {
        if (phaseClock_.elapsed() < 150) return;
        if (evidence_.cyclesCompleted >= evidence_.cyclesRequested ||
            evidence_.attempts >= evidence_.cyclesRequested + 4) {
            finish();
            return;
        }
        enter(Phase::ForegroundPoll);
        return;
    }
    case Phase::Finished:
        return;
    }
}

void FocusDuringBuildRunner::fail(const QString& reason) {
    evidence_.unavailable = true;
    evidence_.unavailableReason = reason;
    std::fprintf(stderr, "FAIL [focus-build] %s\n", qPrintable(reason));
    finish();
    // No PASS is claimed from this run, so the observer window no longer needs
    // protecting and the helper is reaped immediately.
    if (phase_ == Phase::Teardown) completeTeardown();
}

void FocusDuringBuildRunner::finish() {
    if (phase_ == Phase::Finished || phase_ == Phase::Teardown) return;
    if (swapConnection_) {
        QObject::disconnect(swapConnection_);
        swapConnection_ = QMetaObject::Connection();
    }
    // The peer's black window leaves the foreground as soon as the run is done;
    // killing the helper is the blocking part, so it waits for the build to
    // settle. Nothing measured after this point depends on the peer.
    peer_.sendToBack();
    dialog_->raise();
    dialog_->requestActivate();
    if (!nativeForegroundAllowsInput(dialog_))
        nativeActivateForeground(dialog_, 0);
    std::fprintf(stderr,
                 "[focus-build] cycles-requested=%d completed=%d abandoned=%d attempts=%d "
                 "build-active-at-end=%d\n",
                 evidence_.cyclesRequested, evidence_.cyclesCompleted,
                 evidence_.cyclesAbandoned, evidence_.attempts,
                 buildActive_() ? 1 : 0);
    if (buildActive_()) {
        // ForegroundPeer::stop() kills and reaps the helper on the GUI thread
        // (up to 2 s), so it must not overlap the build the engine-pause proof
        // is still observing. The bound below keeps the deferral finite.
        enter(Phase::Teardown);
        timer_.start(100);
        return;
    }
    completeTeardown();
}

void FocusDuringBuildRunner::completeTeardown() {
    peer_.stop();
    phase_ = Phase::Finished;
    timer_.stop();
    deleteLater();
}
#endif

// ── close during a real engine build ─────────────────────────────────────
//
// The bound this measures is GOAL-F's: a close request that arrives while the
// player is waiting on an AnimeJaNai engine build must return control in <= 2.2 s,
// showing what it is doing, and then really tear the Quick window and controller down.
// Nothing here is synthesised - the build is the fork's own, the plan is submitted
// through the typed controller API, and the close is acknowledged by that controller.

/// Engine build logs the fork wrote at or after `sinceUtc`. The backend redirects
/// trtexec's own output into `<engine>.build.log` beside the graph it builds, so a
/// log from this request is evidence that a build process really ran - not a
/// notification the probe asked for.
QStringList freshEngineBuildLogs(const QString& modelDirectory, const QDateTime& sinceUtc) {
    QStringList logs;
    if (modelDirectory.isEmpty() || !sinceUtc.isValid()) return logs;
    QDirIterator it(modelDirectory, {QStringLiteral("*.engine.build.log")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        if (info.lastModified().toUTC() < sinceUtc) continue;
        logs.append(info.absoluteFilePath());
    }
    return logs;
}

/// Runs the opt-in close-during-build scenario and returns the process exit code.
///
/// The caller has already submitted `plan`; this waits for the fork to report a
/// build, samples its real preparation status before close, and measures from the
/// close request to destruction of the controller-owned Quick window and session.
int runQuickCloseDuringBuild(quick::PlayerController* controller,
                             const native::AnimeJanaiPlan& plan,
                             const QString& modelDirectory,
                             const QMap<QString, QString>& enginesBefore,
                             const QDateTime& requestedAtUtc,
                             const QString& buildRequestTimeUtc,
                             const QString& nativeRoot,
                             quint64 priorPlanGeneration) {
    constexpr int kCloseBudgetMs = 2200;
    QPointer<quick::PlayerController> controllerGuard(controller);
    QPointer<quick::PlayerWindow> windowGuard(controller->window());
    QPointer<VideoSession> sessionGuard(controller->session());
    int failures = 0;
    const auto backendName = plan.backend == native::Backend::TensorRT ? "tensorrt" : "directml";
    std::fprintf(stderr,
                 "[close-build] mode=on preset=%s backend=%s submission=PlayerController::applyAnimeJanaiRequest "
                 "activation=none plan-source=typed-controller store=%s\n",
                 qPrintable(plan.presetId), backendName, qPrintable(nativeRoot));

    QStringList buildLogs;
    QElapsedTimer buildClock;
    buildClock.start();
    int lastBuildNotice = -10000;
    const bool buildStarted = waitUntil([&] {
        if (controllerGuard.isNull() || sessionGuard.isNull()) return true;
        if (buildClock.elapsed() - lastBuildNotice >= 10000) {
            lastBuildNotice = static_cast<int>(buildClock.elapsed());
            std::fprintf(stderr, "[close-build] waiting for a fork-reported engine build (%lld s): status=%s\n",
                         static_cast<long long>(buildClock.elapsed() / 1000),
                         qPrintable(controllerGuard->animeJanaiStatus()));
        }
        const native::AnimeJanaiPlan livePlan = sessionGuard->animeJanaiPlan();
        const bool requestedPlanObserved =
            controllerGuard->animeJanaiPlanGeneration() > priorPlanGeneration &&
            livePlan.enabled && livePlan.presetId == plan.presetId &&
            livePlan.backend == plan.backend && livePlan.slot == plan.slot;
        return requestedPlanObserved && sessionGuard->animeJanaiEngineBuildActive();
    }, 120000);
    const qint64 buildStartMs = buildClock.elapsed();
    if (!buildStarted) {
        std::fprintf(stderr,
                     "[close-build] no fork-reported engine build within %lld s: a cached engine "
                     "for this graph and resolution produces no build at all; use an owned store "
                     "without that engine, or a graph whose engine has not been built\n",
                     static_cast<long long>(buildStartMs / 1000));
    }
    if (controllerGuard.isNull() || sessionGuard.isNull() || windowGuard.isNull()) {
        std::fprintf(stderr, "FAIL [close-build] the Quick player went away before build state was observed\n");
        return 1;
    }
    const bool buildLogSeen = waitUntil([&] {
        buildLogs = freshEngineBuildLogs(modelDirectory, requestedAtUtc);
        return !buildLogs.isEmpty();
    }, 10000);
    for (const QString& log : buildLogs)
        std::fprintf(stderr, "[close-build] build-log=%s\n", qPrintable(log));
    if (controllerGuard.isNull() || sessionGuard.isNull() || windowGuard.isNull()) {
        std::fprintf(stderr,
                     "FAIL [close-build] the Quick player went away while waiting for the build log; "
                     "no close was requested and nothing is claimed\n");
        return 1;
    }

    const native::AnimeJanaiPlan livePlanAtClose = sessionGuard->animeJanaiPlan();
    const bool requestPlanIdentity =
        controllerGuard->animeJanaiPlanGeneration() > priorPlanGeneration &&
        livePlanAtClose.enabled && livePlanAtClose.presetId == plan.presetId &&
        livePlanAtClose.backend == plan.backend && livePlanAtClose.slot == plan.slot;
    const QString buildDetail = sessionGuard->animeJanaiEngineBuildDetail();
    const QString buildStatus = sessionGuard->animeJanaiStatus();
    quick::PreparationWindow* preparation = nullptr;
    for (QWindow* candidate : QGuiApplication::allWindows()) {
        auto* typed = qobject_cast<quick::PreparationWindow*>(candidate);
        if (typed != nullptr && typed->controller() == controllerGuard.data()) {
            preparation = typed;
            break;
        }
    }
    const bool preparationVisible = preparation != nullptr && preparation->isVisible() &&
                                    controllerGuard->enginePreparationVisible();
    const bool buildActiveAtClose = sessionGuard->animeJanaiEngineBuildActive();
    const bool buildProved = buildStarted && requestPlanIdentity && buildActiveAtClose &&
                             !buildDetail.isEmpty() && preparationVisible &&
                             preparation->property("running").toBool();
    result(buildProved,
           "a fork-reported TensorRT engine build was still running when the close was requested "
           "(session active, typed preparation window visible, backend detail present)");
    if (!buildProved) ++failures;
    if (buildStarted && !buildActiveAtClose)
        std::fprintf(stderr,
                     "[close-build] the fork-reported build ended before the close was requested; "
                     "the timing below is not close-during-build evidence\n");

    const QString finishingText = QCoreApplication::translate(
        "mplayer::quick::PlayerController", "Finishing enhancement…");
    bool finishingNoticeObserved = false;
    QStringList finishingNoticeTexts;
    // Observe the notice produced by acknowledged close; do not write it into
    // the preparation window here, or this probe would manufacture its own proof.
    QTimer noticeTimer;
    noticeTimer.setInterval(16);
    QObject::connect(&noticeTimer, &QTimer::timeout, controllerGuard.data(), [&] {
        if (controllerGuard.isNull()) return;
        for (QWindow* candidate : QGuiApplication::allWindows()) {
            auto* typed = qobject_cast<quick::PreparationWindow*>(candidate);
            if (typed == nullptr || typed->controller() != controllerGuard.data() ||
                !typed->isVisible()) continue;
            const QString displayed = controllerGuard->preparationDetail();
            if (!displayed.contains(finishingText, Qt::CaseInsensitive)) continue;
            finishingNoticeObserved = true;
            if (!finishingNoticeTexts.contains(displayed)) finishingNoticeTexts.append(displayed);
        }
    });
    const int closeLogStart = capturedLogs().size();
    QElapsedTimer closeClock;
    closeClock.start();
    noticeTimer.start();
    const bool acceptedClose = controllerGuard->requestClose();
    const qint64 closeReturnMs = closeClock.elapsed();
    noticeTimer.stop();
    const bool refusedVisible = !windowGuard.isNull() && windowGuard->isVisible();
    const bool settleAbandoned =
        !sessionGuard.isNull() && sessionGuard->nativeTeardownSettleAbandoned();
    const QString statusAfterClose =
        sessionGuard.isNull() ? QString() : sessionGuard->animeJanaiStatus();
    const quint64 finalPlanGeneration = controllerGuard->animeJanaiPlanGeneration();
    bool abandonedLogged = false;
    bool refusalLogged = false;
    for (const QString& line : capturedLogsSince(closeLogStart)) {
        abandonedLogged |= line.contains(QStringLiteral("teardownSettleAbandoned")) ||
                           line.contains(QStringLiteral("teardown settle abandoned"));
        refusalLogged |= line.contains(QStringLiteral("close refused"));
    }
    delete controllerGuard.data();
    const qint64 destroyedMs = closeClock.elapsed();
    const bool destroyed = controllerGuard.isNull() && windowGuard.isNull() && sessionGuard.isNull();
    QCoreApplication::processEvents();

    std::fprintf(stderr,
                 "[close-build] summary build-started=%d build-active-at-close=%d build-ms=%lld "
                 "build-log=%d overlay-visible=%d close-accepted=%d close-return-ms=%lld "
                 "dialog-destroyed-ms=%lld destroyed=%d finishing-notice=%d "
                 "settle-abandoned=%d abandoned-logged=%d refused=%d budget-ms=%d "
                 "notice-text=%s status=%s\n",
                 buildStarted ? 1 : 0, buildActiveAtClose ? 1 : 0,
                 static_cast<long long>(buildStartMs), buildLogSeen ? 1 : 0,
                 preparationVisible ? 1 : 0, acceptedClose ? 1 : 0,
                 static_cast<long long>(closeReturnMs), static_cast<long long>(destroyedMs),
                 destroyed ? 1 : 0, finishingNoticeObserved ? 1 : 0,
                 settleAbandoned ? 1 : 0, abandonedLogged ? 1 : 0,
                 (refusedVisible || refusalLogged) ? 1 : 0, kCloseBudgetMs,
                 qPrintable(finishingText), qPrintable(statusAfterClose));
    result(acceptedClose && destroyed && !refusedVisible && !refusalLogged,
           "the real typed Quick controller accepted its close during the build and was destroyed");
    if (!(acceptedClose && destroyed && !refusedVisible && !refusalLogged)) ++failures;
    result(destroyedMs <= kCloseBudgetMs,
           "close during an active engine build returned control within the 2.2 s budget");
    if (destroyedMs > kCloseBudgetMs) ++failures;
    const bool noticeRequired = closeReturnMs >= 300;
    const bool noticeProved = !noticeRequired || finishingNoticeObserved;
    result(noticeProved,
           noticeRequired
               ? "a close settle longer than 300 ms showed the Finishing enhancement notice"
               : "the close finished inside the 300 ms notice deadline, so no notice was required");
    if (!noticeProved) ++failures;
    result(!settleAbandoned || abandonedLogged,
           settleAbandoned
               ? "the abandoned teardown settle named itself in the log"
               : "the teardown settle completed without abandonment, so no abandonment line was required");
    if (settleAbandoned && !abandonedLogged) ++failures;

    const QJsonObject evidence{
        {"scope", QStringLiteral("real PlayerController, PlayerWindow and VideoSession with a "
                                 "request-bound TensorRT engine build; preset submitted through "
                                 "typed controller API; no native activation or synthetic build")},
        {"presetId", plan.presetId},
        {"backend", backendName},
        {"buildRequestedUtc", buildRequestTimeUtc},
        {"enginesBefore", static_cast<qint64>(enginesBefore.size())},
        {"modelDirectory", modelDirectory},
        {"buildStarted", buildStarted},
        {"buildStartMs", static_cast<qint64>(buildStartMs)},
        {"buildDetail", buildDetail},
        {"buildStatusAtClose", buildStatus},
        {"controllerPlanGeneration", static_cast<qint64>(finalPlanGeneration)},
        {"requestPlanIdentity", requestPlanIdentity},
        {"buildActiveAtClose", buildActiveAtClose},
        {"overlayVisibleAtClose", preparationVisible},
        {"buildLogs", QJsonArray::fromStringList(buildLogs)},
        {"finishingNoticeText", finishingText},
        {"finishingNoticeRequired", noticeRequired},
        {"finishingNoticeObserved", finishingNoticeObserved},
        {"finishingNoticeTexts", QJsonArray::fromStringList(finishingNoticeTexts)},
        {"closeReturnMs", static_cast<qint64>(closeReturnMs)},
        {"dialogDestroyedMs", static_cast<qint64>(destroyedMs)},
        {"budgetMs", kCloseBudgetMs},
        {"destroyed", destroyed},
        {"settleAbandoned", settleAbandoned},
        {"abandonedLogged", abandonedLogged},
        {"closeRefused", refusedVisible || refusalLogged},
        {"statusAfterClose", statusAfterClose},
        {"passes", failures == 0}};
    const QString evidencePath =
        QDir(nativeRoot).filePath(QStringLiteral("animejanai-close-during-build.json"));
    QFile evidenceFile(evidencePath);
    if (evidenceFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        evidenceFile.write(QJsonDocument(evidence).toJson(QJsonDocument::Indented));
        evidenceFile.close();
        std::fprintf(stderr, "[close-build] evidence=%s\n", qPrintable(evidencePath));
    } else {
        std::fprintf(stderr, "FAIL [close-build] unable to write evidence at %s\n",
                     qPrintable(evidencePath));
        ++failures;
    }
    if (failures != 0) {
        std::fprintf(stderr, "FAIL [close-build] the close-during-build scenario did not pass (%d criterion/criteria)\n",
                     failures);
        return 1;
    }
    std::fprintf(stderr,
                 "PASS close-during-build: a real TensorRT build was running and the Quick player "
                 "returned control in %lld ms\n",
                 static_cast<long long>(destroyedMs));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QApplication app(argc, argv);
    // The separate-process peer runs this executable with its own positional
    // geometry arguments, so it must be dispatched before any option parsing.
    if (QCoreApplication::arguments().contains(QStringLiteral("--foreground-helper")))
        return mikai::probes::runForegroundHelperMode(app, QCoreApplication::arguments());
    QStandardPaths::setTestModeEnabled(true);
    qInstallMessageHandler(captureLog);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Real embedded-libmpv AnimeJaNai integration probe"));
    parser.addHelpOption();
    QCommandLineOption presetOption(QStringList{QStringLiteral("p"), QStringLiteral("preset")},
                                    QStringLiteral("Prepared AnimeJaNai preset id"),
                                    QStringLiteral("id"));
    QCommandLineOption backendOption(QStringList{QStringLiteral("b"), QStringLiteral("backend")},
                                     QStringLiteral("Explicit backend: tensorrt or directml"),
                                     QStringLiteral("backend"), QStringLiteral("tensorrt"));
    QCommandLineOption importOption(QStringLiteral("install-local-runtime"),
                                    QStringLiteral("Import an existing complete AnimeJaNai runtime directory"),
                                    QStringLiteral("directory"));
    QCommandLineOption provisionOption(QStringLiteral("provision-runtime"),
                                       QStringLiteral("Explicitly provision the AnimeJaNai runtime closure"));
    QCommandLineOption rifeSourceOption(QStringLiteral("rife-source"),
                                        QStringLiteral("Import exact pinned RIFE graphs from an existing extraction root"),
                                        QStringLiteral("extraction-root"));
    QCommandLineOption spatialSourceOption(QStringLiteral("spatial-source"),
                                           QStringLiteral("Publish all exact catalogue ONNX files from an existing directory"),
                                           QStringLiteral("directory"));
    QCommandLineOption appNameOption(QStringLiteral("probe-app-name"),
                                     QStringLiteral("Isolated Qt application name used for probe storage"),
                                     QStringLiteral("name"), QStringLiteral("AnimeJanaiProbe"));
    QCommandLineOption naturalOption(QStringLiteral("natural-player"),
                                     QStringLiteral("Exercise the real player presentation and session"));
    QCommandLineOption requireBuildOption(QStringLiteral("require-engine-build"),
                                          QStringLiteral("Require a fresh request-bound TensorRT engine build; "
                                                         "builtin selected-engine identity proof is unsupported"));
    QCommandLineOption validatePlansOption(QStringLiteral("validate-model-plans"),
                                           QStringLiteral("Validate every real prepared RIFE plan; does not build engines"));
    QCommandLineOption captureProcessedRawOption(
        QStringLiteral("capture-processed-raw"),
        QStringLiteral("At the processed evidence point, park the ACTUAL surface and capture the "
                       "FBO-before frame, the raw post-video-filter frame, and the FBO-after "
                       "frame at one identical paused time under one source epoch. Diagnostic "
                       "only: the raw frame is a postfilter observation and is never an Original "
                       "reference. With no --capture-at the capture holds the position the core "
                       "was already parked at; HTTP/HTTPS sources use the same live-core capture "
                       "and require a known media position."));
    QCommandLineOption captureAtOption(
        QStringLiteral("capture-at"),
        QStringLiteral("Non-negative seconds to hold for the --capture-processed-raw triplet. One "
                       "seek is issued after the processing is live; omitted, the observed park "
                       "position is held instead."),
        QStringLiteral("seconds"));
    QCommandLineOption subtitleIsolationOption(
        QStringLiteral("capture-subtitle-isolation"),
        QStringLiteral("With --capture-processed-raw, capture subtitles off and restored at the "
                       "held frame to distinguish subtitle composition from video processing."));
    QCommandLineOption glTexturesOption(
        QStringLiteral("capture-gl-textures"),
        QStringLiteral("With --capture-processed-raw, capture NV12/color-pass GL textures and "
                       "reject non-finite active output planes; requires desktop OpenGL 4.5."));
    QCommandLineOption focusDuringBuildOption(
        QStringLiteral("focus-during-build"),
        QStringLiteral("With --natural-player --backend tensorrt --require-engine-build, run 10 "
                       "native away/back focus cycles with a separate foreground peer while the "
                       "real request-bound engine build is active (Windows only), and require "
                       "owned activation to the first visible composited picture p95 below "
                       "300 ms. The assembly-time always-on-top diagnostic flag is omitted in "
                       "this mode so the peer can occlude the player."));
    QCommandLineOption closeDuringBuildOption(
        QStringLiteral("close-during-build"),
        QStringLiteral("With --natural-player --backend tensorrt --require-engine-build and a "
                       "preset, submit it through PlayerController::applyAnimeJanaiRequest "
                       "(no menu or activation), wait for the fork's own active engine build, "
                       "then request acknowledged close on the real Quick controller and require "
                       "request-to-destruction control return within 2200 ms. Reports the observed "
                       "finishing notice, settle-abandonment diagnostic and a clean exit in "
                       "<native-root>/animejanai-close-during-build.json. This mode proves "
                       "teardown, not build completion."));
    parser.addOption(presetOption);
    parser.addOption(backendOption);
    parser.addOption(closeDuringBuildOption);
    parser.addOption(importOption);
    parser.addOption(provisionOption);
    parser.addOption(rifeSourceOption);
    parser.addOption(spatialSourceOption);
    parser.addOption(appNameOption);
    parser.addOption(naturalOption);
    parser.addOption(requireBuildOption);
    parser.addOption(validatePlansOption);
    parser.addOption(focusDuringBuildOption);
    parser.addOption(captureProcessedRawOption);
    parser.addOption(captureAtOption);
    parser.addOption(subtitleIsolationOption);
    parser.addOption(glTexturesOption);
    parser.addPositionalArgument(QStringLiteral("video"),
                                 QStringLiteral("Local video file or HTTP/HTTPS media URL (including HLS)"));
    parser.addPositionalArgument(QStringLiteral("preset"), QStringLiteral("Prepared preset id"),
                                 QStringLiteral("[preset]"));
    parser.addPositionalArgument(QStringLiteral("backend"), QStringLiteral("Backend: tensorrt or directml"),
                                 QStringLiteral("[backend]"));
    parser.process(app);
    const bool focusDuringBuild = parser.isSet(focusDuringBuildOption);
    const bool closeDuringBuild = parser.isSet(closeDuringBuildOption);
    const QString appName = parser.value(appNameOption).trimmed();
    if (appName.isEmpty()) {
        std::fprintf(stderr, "FAIL --probe-app-name must not be empty\n");
        return 1;
    }
    QCoreApplication::setOrganizationName(QStringLiteral("MikaiAnimeJanaiProbe"));
    QCoreApplication::setApplicationName(appName);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    const QString actualAppLocalData =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString actualNativeRoot = native::nativeRoot();
    if (actualAppLocalData.isEmpty() || actualNativeRoot.isEmpty() ||
        !QDir().mkpath(actualAppLocalData) || !QDir().mkpath(actualNativeRoot)) {
        std::fprintf(stderr, "FAIL unable to create isolated probe app-local/native root: %s / %s\n",
                     qPrintable(actualAppLocalData), qPrintable(actualNativeRoot));
        return 1;
    }
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, actualAppLocalData);
    std::fprintf(stderr, "[AnimeJanaiProbe] probe-app-name=%s app-local-data=%s native-root=%s\n",
                 qPrintable(appName), qPrintable(actualAppLocalData), qPrintable(actualNativeRoot));
    const bool validatePlansOnly = parser.isSet(validatePlansOption);
    const QStringList positional = parser.positionalArguments();
    if (positional.isEmpty() && !validatePlansOnly) {
        std::fprintf(stderr, "SKIP missing prerequisite: provide a local video file or HTTP/HTTPS media URL\n");
        return 77;
    }
    const QString mediaInput = positional.isEmpty() ? QString() : positional.first();
    const QUrl mediaUrl(mediaInput, QUrl::StrictMode);
    const bool remoteMedia =
        mediaInput.startsWith(QStringLiteral("http:"), Qt::CaseInsensitive) ||
        mediaInput.startsWith(QStringLiteral("https:"), Qt::CaseInsensitive);
    if (!validatePlansOnly && remoteMedia &&
        (!mediaUrl.isValid() || mediaUrl.host().isEmpty() ||
         (mediaUrl.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) != 0 &&
          mediaUrl.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0))) {
        std::fprintf(stderr,
                     "FAIL invalid HTTP/HTTPS media URL: a valid URL with a host is required: %s\n",
                     qPrintable(mediaInput));
        return 1;
    }
    if (!validatePlansOnly && !remoteMedia && !QFileInfo(mediaInput).isFile()) {
        std::fprintf(stderr, "SKIP missing prerequisite: video file does not exist: %s\n",
                     qPrintable(mediaInput));
        return 77;
    }
    // Use QUrl only for validation: reserialization or QFileInfo would alter the
    // request (notably signed HLS URLs). Keep the exact input for every open/log.
    const QString mediaSource = validatePlansOnly ? QString()
        : remoteMedia ? mediaInput : QFileInfo(mediaInput).absoluteFilePath();
    if (!validatePlansOnly)
        std::fprintf(stderr, "[AnimeJanaiProbe] source-kind=%s source=%s\n",
                     remoteMedia ? "http-media" : "local-file", qPrintable(mediaSource));
    if (validatePlansOnly &&
        (parser.isSet(naturalOption) || parser.isSet(requireBuildOption) ||
         parser.isSet(presetOption) || positional.size() > 1)) {
        std::fprintf(stderr,
                     "FAIL --validate-model-plans is plan-only and cannot be combined with "
                     "natural playback, an engine-build requirement, or a selected preset\n");
        return 1;
    }
    if (parser.isSet(subtitleIsolationOption) && !parser.isSet(captureProcessedRawOption)) {
        std::fprintf(stderr, "FAIL --capture-subtitle-isolation requires --capture-processed-raw\n");
        return 1;
    }
    if (parser.isSet(glTexturesOption) && !parser.isSet(captureProcessedRawOption)) {
        std::fprintf(stderr, "FAIL --capture-gl-textures requires --capture-processed-raw\n");
        return 1;
    }
    std::optional<double> captureAtSeconds;
    if (parser.isSet(captureAtOption)) {
        if (!parser.isSet(captureProcessedRawOption)) {
            std::fprintf(stderr,
                         "FAIL --capture-at requires --capture-processed-raw; a capture "
                         "position without the capture itself would silently do nothing\n");
            return 1;
        }
        bool secondsOk = false;
        const double seconds = parser.value(captureAtOption).toDouble(&secondsOk);
        if (!secondsOk || !std::isfinite(seconds) || seconds < 0.0) {
            std::fprintf(stderr,
                         "FAIL --capture-at needs a finite non-negative seconds value "
                         "(received %s)\n",
                         qPrintable(parser.value(captureAtOption).trimmed()));
            return 1;
        }
        captureAtSeconds = seconds;
    }
    if (parser.isSet(captureProcessedRawOption) && validatePlansOnly) {
        std::fprintf(stderr,
                     "FAIL --capture-processed-raw captures a live processed postfilter frame and "
                     "cannot be combined with --validate-model-plans\n");
        return 1;
    }
    if (parser.isSet(captureProcessedRawOption) && positional.isEmpty()) {
        std::fprintf(stderr,
                     "FAIL --capture-processed-raw needs a media source to capture from\n");
        return 1;
    }
    if (parser.isSet(captureProcessedRawOption) && parser.isSet(requireBuildOption)) {
        std::fprintf(stderr,
                     "FAIL --capture-processed-raw cannot be combined with --require-engine-build: "
                     "a fresh multi-minute engine build runs the probe on a different processing "
                     "trigger than a cached engine does\n");
        return 1;
    }
    const QString backendArg =
        (parser.isSet(backendOption) ? parser.value(backendOption)
                                     : (positional.size() > 2 ? positional.at(2)
                                                              : QStringLiteral("tensorrt"))).toLower();
    native::Backend backend = native::Backend::TensorRT;
    if (backendArg == QStringLiteral("tensorrt")) backend = native::Backend::TensorRT;
    else if (backendArg == QStringLiteral("directml")) backend = native::Backend::DirectML;
    else {
        std::fprintf(stderr, "FAIL --backend must be tensorrt or directml (received %s)\n",
                     qPrintable(backendArg));
        return 1;
    }
    if (focusDuringBuild) {
#ifndef Q_OS_WIN
        std::fprintf(stderr,
                     "FAIL --focus-during-build [unavailable]: native activation of another "
                     "process's window is Windows only (platform=%s); the mode cannot be "
                     "observed here\n",
                     qPrintable(QGuiApplication::platformName()));
        return 1;
#else
        const bool focusPreset = parser.isSet(presetOption) || positional.size() > 1;
        if (!parser.isSet(naturalOption) || !parser.isSet(requireBuildOption) ||
            backend != native::Backend::TensorRT || !focusPreset) {
            std::fprintf(stderr,
                         "FAIL --focus-during-build requires --natural-player, "
                         "--require-engine-build, --backend tensorrt, and a preset\n");
            return 1;
        }
        if (!kFocusAttachMetricSupported) {
            std::fprintf(stderr,
                         "FAIL --focus-during-build [unavailable]: the shipping raise policy "
                         "(mikai_app with MIKAI_PROBE_HAS_APP) is not linked into this probe, "
                         "so a zero attach count would not be evidence and no PASS is claimed\n");
            return 1;
        }
        // The measurement is the counters themselves: the attach count comes from
        // the shipping raise policy and the stacking stops from the real overlay.
        qputenv("MIKAI_UI_PROFILE", QByteArrayLiteral("1"));
#ifdef MIKAI_PROBE_HAS_APP
        mikai::app::WindowRaisePolicy::install();
#endif
        std::fprintf(stderr,
                     "[focus-build] mode=on platform=%s attach-metric=%d counters=%d "
                     "raise-policy=%s attach-counter-scope=%s\n",
                     qPrintable(QGuiApplication::platformName()),
                     kFocusAttachMetricSupported ? 1 : 0,
                     mikai::gui::uiprofile::countersEnabled() ? 1 : 0,
                     kFocusAttachMetricSupported ? "shipping-installed" : "unavailable",
                     "shipping WindowRaisePolicy only; the probe's own activation borrow is "
                     "not counted");
#endif
    }
    if ((parser.isSet(importOption) && parser.isSet(provisionOption)) ||
        (parser.isSet(rifeSourceOption) && parser.value(rifeSourceOption).trimmed().isEmpty()) ||
        (parser.isSet(spatialSourceOption) && parser.value(spatialSourceOption).trimmed().isEmpty())) {
        std::fprintf(stderr, "FAIL mutually exclusive runtime operations or empty fixture source\n");
        return 1;
    }
    if (!mplayer::probes::selectRuntime()) {
        std::fprintf(stderr, "SKIP missing prerequisite: no selected embedded libmpv runtime\n");
        return 77;
    }
    const native::RuntimeSelection& selection = native::currentSelection();
    std::fprintf(stderr, "[AnimeJanaiProbe] loaded=%d kind=%s version=%s module=%s\n",
                 selection.loaded ? 1 : 0, qPrintable(native::bundleKindName(selection.kind)),
                 qPrintable(selection.version), qPrintable(selection.modulePath));

    if (parser.isSet(naturalOption)) {
        native::NativePreferencePatch stale;
        stale.enabled = true;
        stale.recipeId = QStringLiteral("janai.legacy.unavailable");
        QString reason;
        if (!native::saveNativePreferences(stale, &reason)) {
            std::fprintf(stderr, "FAIL isolated legacy preference setup: %s\n", qPrintable(reason));
            return 1;
        }
        QSettings settings;
        settings.setValue(QStringLiteral("player/native/shortcuts/toggleProcessing"),
                          QStringLiteral("Ctrl+Shift+J"));
        settings.sync();
    }

    const bool hasPreset = parser.isSet(presetOption) || positional.size() > 1;
    const QString presetId = parser.isSet(presetOption) ? parser.value(presetOption)
                                                       : (positional.size() > 1 ? positional.at(1)
                                                                                : QString());
    if (parser.isSet(requireBuildOption) &&
        presetId.startsWith(QStringLiteral("builtin"))) {
        std::fprintf(stderr,
                     "FAIL --require-engine-build [builtin-selected-engine-identity-unavailable]: "
                     "builtin slots select resolution-dependent chains; the probe has no "
                     "request-bound active graph identity observation. Use --natural-player "
                     "--preset %s without --require-engine-build for backend processing, "
                     "geometry, and moving nonblack framebuffer evidence; no engine identity "
                     "is claimed by that run.\n",
                     qPrintable(presetId));
        return 1;
    }
    if (closeDuringBuild) {
        const bool closePreset = parser.isSet(presetOption) || positional.size() > 1;
        if (!parser.isSet(naturalOption) || !parser.isSet(requireBuildOption) ||
            backend != native::Backend::TensorRT || !closePreset) {
            std::fprintf(stderr,
                         "FAIL --close-during-build requires --natural-player, "
                         "--require-engine-build, --backend tensorrt, and a preset: the scenario "
                         "needs the real typed Quick player, a request-bound fresh build, and a "
                         "graph identity it can require\n");
            return 1;
        }
        if (focusDuringBuild) {
            std::fprintf(stderr,
                         "FAIL --close-during-build and --focus-during-build measure different "
                         "things and cannot share one run: the focus proof needs the dialog to "
                         "stay open while the close proof takes it down\n");
            return 1;
        }
        if (parser.isSet(captureProcessedRawOption)) {
            std::fprintf(stderr,
                         "FAIL --close-during-build cannot be combined with "
                         "--capture-processed-raw: the capture needs a live processed frame the "
                         "close removes\n");
            return 1;
        }
    }
    const auto progress = [](const native::ComponentProvisionProgress& item) {
        std::fprintf(stderr, "[AnimeJanaiProbe] component=%s received=%lld total=%lld\n",
                     qPrintable(item.pack), static_cast<long long>(item.received),
                     static_cast<long long>(item.total));
    };
    if (parser.isSet(importOption) || parser.isSet(provisionOption)) {
        native::ComponentProvisionResult operation;
        if (parser.isSet(importOption)) {
            operation = native::importAnimeJanaiRuntime(parser.value(importOption), backend,
                                                        progress, [] { return false; });
        } else {
            operation = native::provisionAnimeJanaiRuntime(backend, progress, [] { return false; });
        }
        if (!operation.ok) {
            std::fprintf(stderr, "FAIL AnimeJaNai runtime operation [%s]: %s\n",
                         qPrintable(operation.reasonKey), qPrintable(operation.reason));
            return 1;
        }
        std::fprintf(stderr, "PASS AnimeJaNai runtime operation installed %d component pack(s)\n",
                     static_cast<int>(operation.installedPacks.size()));
    }
    if (parser.isSet(rifeSourceOption)) {
        QString reason;
        const QString root = QFileInfo(parser.value(rifeSourceOption)).absoluteFilePath();
        if (!native::installRifeGraphs(native::rifeArchiveStore(), native::rifeModelPins(),
                                       root, [] { return false; }, &reason)) {
            std::fprintf(stderr, "FAIL exact pinned RIFE fixture import from %s: %s\n",
                         qPrintable(root), qPrintable(reason));
            return 1;
        }
        std::fprintf(stderr, "PASS exact pinned RIFE graph inventory imported from %s\n",
                     qPrintable(root));
    }
    if (parser.isSet(spatialSourceOption)) {
        const QString source = QFileInfo(parser.value(spatialSourceOption)).absoluteFilePath();
        native::SpatialAssetStore store;
        for (const native::SpatialAsset& asset : native::spatialAssetCatalog()) {
            QFile graph(QDir(source).filePath(asset.name));
            if (!graph.open(QIODevice::ReadOnly)) {
                std::fprintf(stderr, "FAIL spatial fixture missing/unreadable catalogue file %s\n",
                             qPrintable(graph.fileName()));
                return 1;
            }
            const QByteArray bytes = graph.readAll();
            QString reasonKey;
            QString reason;
            const native::SpatialAssetPublication published =
                store.publish(asset, bytes, &reasonKey, &reason);
            if (!published.ok) {
                std::fprintf(stderr, "FAIL spatial fixture %s [%s]: %s\n",
                             qPrintable(asset.name), qPrintable(reasonKey), qPrintable(reason));
                return 1;
            }
            std::fprintf(stderr, "PASS exact spatial fixture %s bytes=%lld sha256=%s licence=%s path=%s\n",
                         qPrintable(asset.name), static_cast<long long>(asset.bytes),
                         qPrintable(asset.sha256), qPrintable(native::spatialAssetLicense().spdx),
                         qPrintable(published.graphPath));
        }
    }
    if (closeDuringBuild) {
        std::fprintf(stderr,
                     "[close-build] mode=requested submission=PlayerController::applyAnimeJanaiRequest "
                     "activation=none budget-ms=2200 (the run proves teardown during a real build, "
                     "not build completion)\n");
        const native::AnimeJanaiPlan prepared = prepareOnWorker(presetId, backend);
        if (!prepared.enabled || !prepared.available ||
            !native::isAnimeJanaiForkRuntime(selection)) {
            std::fprintf(stderr,
                         "SKIP missing close-build prerequisite [%s]: %s\n",
                         qPrintable(prepared.reasonKey),
                         qPrintable(prepared.reason.isEmpty()
                                        ? QStringLiteral("the AnimeJaNai fork/runtime is unavailable")
                                        : prepared.reason));
            return 77;
        }
        const QString modelDirectory = QDir(actualNativeRoot).filePath(
            QStringLiteral("animejanai/models/") +
            (presetId.startsWith(QStringLiteral("rife:"))
                 ? QStringLiteral("rife") : QStringLiteral("spatial")));
        const QMap<QString, QString> enginesBefore = engineSnapshot(modelDirectory);
        const QDateTime requestedAtUtc = QDateTime::currentDateTimeUtc();
        const QString buildRequestTimeUtc = requestedAtUtc.toString(Qt::ISODateWithMs);
        std::fprintf(stderr,
                     "[AnimeJanaiProbe] fresh-build-request utc=%s root=%s model-directory=%s "
                     "selected-preset=%s\n",
                     qPrintable(buildRequestTimeUtc), qPrintable(actualNativeRoot),
                     qPrintable(modelDirectory), qPrintable(presetId));

        auto* controller = new quick::PlayerController(
            QStringLiteral("AnimeJaNai natural-player probe"), mediaSource);
        QString sceneError;
        QObject::connect(controller->window(), &quick::PlayerWindow::sceneLoadFailed,
                         controller, [&sceneError](const QString& error) {
                             sceneError = error;
                         });
        controller->toggleFullscreen();
        controller->window()->resize(800, 450);
        controller->showWindow();
        if (!waitUntil([&] {
                return !sceneError.isEmpty() ||
                       (controller->window()->isVisible() && controller->session() != nullptr);
            }, 5000) || !sceneError.isEmpty()) {
            std::fprintf(stderr, "FAIL Quick player scene did not load: %s\n",
                         sceneError.isEmpty() ? "window did not become visible"
                                              : qPrintable(sceneError));
            delete controller;
            return 1;
        }
        controller->startPlayer();
        VideoSession* const session = controller->session();
        if (!waitUntil([session] { return session != nullptr && session->hasVideo(); }, 30000)) {
            std::fprintf(stderr,
                         "FAIL the Quick player's real VideoSession did not load the source\n");
            delete controller;
            return 1;
        }
        controller->applyAnimeJanaiBackend(QStringLiteral("tensorrt"));
        const quint64 priorPlanGeneration = controller->animeJanaiPlanGeneration();
        controller->applyAnimeJanaiRequest(presetId);
        return runQuickCloseDuringBuild(controller, prepared, modelDirectory,
                                        enginesBefore, requestedAtUtc,
                                        buildRequestTimeUtc, actualNativeRoot,
                                        priorPlanGeneration);
    }

    if (validatePlansOnly) return validateRifePlans(backend) ? 0 : 1;

    auto* playerController = new quick::PlayerController(
        QStringLiteral("AnimeJaNai player probe"), mediaSource);
    QPointer<quick::PlayerController> controllerGuard(playerController);
    QPointer<quick::PlayerWindow> playerWindow(playerController->window());
    VideoSession* surface = playerController->session();
    if (playerController == nullptr || playerWindow == nullptr || surface == nullptr) {
        std::fprintf(stderr, "FAIL the typed Quick player could not create its window and session\n");
        delete playerController;
        return 1;
    }
    if (!parser.isSet(naturalOption) && playerController->fullscreen())
        playerController->toggleFullscreen();
    playerWindow->resize(parser.isSet(naturalOption) ? QSize(800, 450) : QSize(960, 540));
    playerController->showWindow();
    const auto preparationWindowForPlayer = [controllerGuard]() -> quick::PreparationWindow* {
        if (controllerGuard.isNull()) return nullptr;
        for (QWindow* candidate : QGuiApplication::allWindows()) {
            auto* typed = qobject_cast<quick::PreparationWindow*>(candidate);
            if (typed != nullptr && typed->controller() == controllerGuard.data()) return typed;
        }
        return nullptr;
    };
    int failures = 0;
    int captureTripletFailures = 0;
    bool ajiInconclusive = false;
    bool buildActive = false;
    bool buildWindowVisible = false;
    bool buildIndeterminate = false;
    bool buildWindowAbovePlayer = false;
    bool buildElapsedAdvanced = false;
    bool buildScreenshot = false;
    bool buildCompletionVisible = false;
    QString firstElapsedText;
    EngineBuildPlaybackEvidence buildPlayback;
    FocusDuringBuildEvidence focusBuild;
    focusBuild.requested = focusDuringBuild;
    bool focusRunStarted = false;
#ifdef Q_OS_WIN
    QPointer<FocusDuringBuildRunner> focusRunner;
#endif
    bool buildFailureObserved = false;
    bool buildFailureTimerSampled = false;
    bool buildFailureTimerStopped = false;
    QTimer buildWindowSampler;
    buildWindowSampler.setInterval(250);
    QObject::connect(&buildWindowSampler, &QTimer::timeout, playerController, [&] {
        if (!buildActive || controllerGuard.isNull() || surface == nullptr) return;
        buildPlayback.sample(surface, actualNativeRoot);
        quick::PreparationWindow* const preparation = preparationWindowForPlayer();
        if (preparation == nullptr || !preparation->isVisible()) return;
        const QString elapsedText = QStringLiteral("Elapsed: %1")
                                        .arg(preparation->property("elapsedSeconds").toInt());
        if (firstElapsedText.isEmpty()) firstElapsedText = elapsedText;
        else buildElapsedAdvanced |= elapsedText != firstElapsedText;
    });
    QObject::connect(surface, &VideoSession::animeJanaiEngineBuildChanged, playerController,
                     [&](bool active, bool succeeded, const QString& detail) {
        buildActive = active;
        quick::PreparationWindow* preparation = preparationWindowForPlayer();
        if (active) {
            buildPlayback.begin();
            buildPlayback.sample(surface, actualNativeRoot);
            const bool visible = preparation != nullptr && preparation->isVisible() &&
                                 playerController->enginePreparationVisible();
            buildWindowVisible |= visible;
            buildIndeterminate |= visible && preparation->property("running").toBool() &&
                                  playerController->preparationStageCount() <= 0;
            buildWindowAbovePlayer |= visible &&
                preparation->flags().testFlag(Qt::WindowStaysOnTopHint);
            if (visible && !buildScreenshot)
                buildScreenshot = preparation->grabWindow().save(
                    QDir(actualNativeRoot).filePath(QStringLiteral("animejanai-probe-build-progress.png")));
            buildWindowSampler.start();
            if (focusDuringBuild && !focusRunStarted) {
                focusRunStarted = true;
#ifdef Q_OS_WIN
                focusRunner = new FocusDuringBuildRunner(
                    playerWindow, surface, preparationWindowForPlayer(), focusBuild,
                    [&] { return buildActive; },
                    [&] { return buildPlayback.held && buildPlayback.framebufferAt >= 0; },
                    [&] {
                        return buildPlayback.originallyPlaying && buildPlayback.started &&
                               buildPlayback.held && buildPlayback.acknowledgedAt >= 0 &&
                               buildPlayback.acknowledgedAt <= 2000 &&
                               buildPlayback.identityConfirmed &&
                               buildPlayback.framebufferMismatches == 0 &&
                               buildPlayback.heldSamples >= 4 &&
                               buildPlayback.framebufferSamples >= 3 &&
                               buildPlayback.framebufferAt >= 0 &&
                               buildPlayback.lastHeldAt - buildPlayback.framebufferAt >= 1000 &&
                               buildPlayback.heldImageSaved;
                    });
                focusRunner->begin();
#endif
            }
        } else {
            buildWindowSampler.stop();
            if (buildPlayback.armed && buildPlayback.started && !buildPlayback.completed) {
                buildPlayback.completed = true;
                buildPlayback.succeeded = succeeded && !detail.isEmpty();
                buildPlayback.completionObservedProcessing =
                    succeeded && surface->animeJanaiProcessingObserved();
            }
            const bool visible = preparation != nullptr && preparation->isVisible();
            if (succeeded && visible && !detail.isEmpty())
                buildCompletionVisible =
                    playerController->preparationSummary().contains(detail);
            else if (!succeeded && buildPlayback.armed && buildPlayback.started &&
                     !buildPlayback.succeeded && !buildFailureObserved) {
                buildFailureObserved = true;
                QPointer<quick::PreparationWindow> failedPreparation(preparation);
                const int elapsedAtFailure =
                    preparation != nullptr ? preparation->property("elapsedSeconds").toInt() : -1;
                QTimer::singleShot(1200, playerController,
                                   [&, failedPreparation, elapsedAtFailure, detail] {
                    buildFailureTimerSampled = true;
                    if (failedPreparation.isNull() || !failedPreparation->isVisible() ||
                        elapsedAtFailure < 0) return;
                    buildFailureTimerStopped =
                        failedPreparation->property("failed").toBool() &&
                        !failedPreparation->property("running").toBool() &&
                        failedPreparation->property("elapsedSeconds").toInt() == elapsedAtFailure &&
                        playerController->preparationSummary().contains(detail) &&
                        playerController->preparationStageCount() == 0;
                });
            }
        }
        const bool visible = preparation != nullptr && preparation->isVisible() &&
                             playerController->enginePreparationVisible();
        std::fprintf(stderr, "[engine-operation] active=%d succeeded=%d visible=%d indeterminate=%d detail=%s\n",
                     active, succeeded, visible, buildIndeterminate, qPrintable(detail));
    });
    QStringList animeJanaiFailures;
    QObject::connect(surface, &VideoSession::animeJanaiFailure, playerController,
                     [&animeJanaiFailures](const QString& reason) {
                         animeJanaiFailures.append(reason);
                         std::fprintf(stderr, "[AnimeJaNai processing failure] %s\n",
                                      qPrintable(reason));
                     });
    QStringList mediaErrors;
    QObject::connect(surface, &VideoSession::errorOccurred, playerController,
                     [&mediaErrors](const QString& message) { mediaErrors.append(message); });
    QStringList privateNativeFailures;
    QObject::connect(surface, &VideoSession::nativeProcessingFailure, playerController,
                     [&privateNativeFailures](const QString& key, const QString& reason) {
                         privateNativeFailures.append(key + QStringLiteral(": ") + reason);
                     });
    playerController->startPlayer();
    if (!surface->waitForContext(10000)) {
        std::fprintf(stderr, "FAIL Quick player OpenGL render context unavailable after source dispatch; "
                             "contextReady=%d source=%s\n",
                     surface->isContextReady() ? 1 : 0, qPrintable(mediaSource));
        playerController->requestClose();
        delete playerController;
        return 1;
    }
    if (!waitUntil([&] { return surface->hasVideo(); }, 30000)) {
        std::fprintf(stderr,
                     "FAIL embedded libmpv did not decode the supplied media source within 30s; "
                     "contextReady=%d hasVideo=%d source=%s",
                     surface->isContextReady() ? 1 : 0, surface->hasVideo() ? 1 : 0,
                     qPrintable(mediaSource));
        if (!mediaErrors.isEmpty())
            std::fprintf(stderr, " last-error=%s", qPrintable(mediaErrors.constLast()));
        std::fprintf(stderr, "\n");
        const QStringList logs = capturedLogs();
        const int first = qMax(0, logs.size() - 30);
        for (const QString& line : logs.mid(first))
            std::fprintf(stderr, "[AnimeJanaiProbe] decode-context: %s\n", qPrintable(line));
        playerController->requestClose();
        delete playerController;
        return 1;
    }
    if (parser.isSet(naturalOption)) {
        const bool startedFullscreen = playerWindow->visibility() == QWindow::FullScreen;
        if (startedFullscreen) playerController->toggleFullscreen();
        const QSize narrowSize = QSize(800, 450).expandedTo(playerWindow->minimumSize());
        playerWindow->resize(narrowSize);
        const bool narrowWindowReady = waitUntil([&] {
            return playerWindow->isVisible() && playerWindow->visibility() != QWindow::FullScreen &&
                   playerWindow->size() == narrowSize;
        }, 5000);
        const QRect actualHost(playerWindow->mapToGlobal(QPoint(0, 0)),
                               playerWindow->size());
        std::fprintf(stderr,
                     "[AnimeJanaiProbe] narrow-window mode=%s actual-host=%dx%d "
                     "global=(%d,%d) requested=800x450 dpr=%.2f\n",
                     (playerWindow->visibility() == QWindow::FullScreen) ? "fullscreen" : "windowed",
                     playerWindow->width(), playerWindow->height(), actualHost.x(),
                     actualHost.y(), playerWindow->devicePixelRatio());
        result(startedFullscreen && narrowWindowReady,
               "natural Quick player entered fullscreen at startup and its actual minimum-supported windowed size");
        if (!startedFullscreen || !narrowWindowReady) {
            playerController->requestClose();
            delete playerController;
            return 1;
        }
    }
    result(surface->isContextReady() && surface->videoWidth() > 0 && surface->videoHeight() > 0,
           "Quick MpvVideoItem decoded a real video frame through the shared vo=libmpv session");
    if (!surface->isContextReady() || surface->videoWidth() <= 0 || surface->videoHeight() <= 0)
        ++failures;
    const auto actualCoreVersion =
        surface->probeMpvProperty(QStringLiteral("mpv-version"), ProbePropertyKind::Text);
    if (actualCoreVersion) {
        std::fprintf(stderr, "[AnimeJanaiProbe] actual libmpv API version: %s\n",
                     qPrintable(actualCoreVersion->text));
    } else {
        std::fprintf(stderr, "SKIP actual core-version observation: mpv-version property unavailable\n");
    }

    bool seekObserved = false;
    if (parser.isSet(naturalOption)) {
        const auto sendPlayerKey = [&](Qt::Key key) -> bool {
            if (playerWindow.isNull()) return false;
            playerWindow->requestActivate();
            QCoreApplication::processEvents();
            QTest::keyClick(playerWindow.data(), key);
            QCoreApplication::processEvents();
            std::fprintf(stderr,
                         "[AnimeJanaiProbe] quick-key-delivery key=%s active-window=%d delivered=1\n",
                         qPrintable(QKeySequence(key).toString(QKeySequence::NativeText)),
                         playerWindow->isActive() ? 1 : 0);
            return playerWindow->isActive();
        };
        surface->setPaused(false);
        // The key has to act on a source the viewer is watching. The request is
        // asynchronous, so the state it acts on is observed before the key is sent.
        const bool playingBeforePauseKey = waitUntil([&] {
            const auto paused = surface->probeMpvProperty(QStringLiteral("pause"),
                                                          ProbePropertyKind::Flag);
            return paused && paused->kind == ProbePropertyValue::Kind::Flag && !paused->flag;
        }, 5000);
        std::fprintf(stderr, "[AnimeJanaiProbe] keyboard-precondition observed-playing=%d\n",
                     playingBeforePauseKey ? 1 : 0);
        const bool spaceAccepted = sendPlayerKey(Qt::Key_Space);
        const bool keyboardPauseObserved = waitUntil([&] {
            const auto paused = surface->probeMpvProperty(QStringLiteral("pause"),
                                                          ProbePropertyKind::Flag);
            return paused && paused->kind == ProbePropertyValue::Kind::Flag && paused->flag;
        }, 5000);
        if (!keyboardPauseObserved)
            std::fprintf(stderr,
                         "[AnimeJanaiProbe] Space key delivery was accepted=%d; the shell pauses only when the key it receives ends up with it\n",
                         spaceAccepted ? 1 : 0);
        result(playingBeforePauseKey && keyboardPauseObserved,
               "Quick player Space key paused the embedded source");
        if (!(playingBeforePauseKey && keyboardPauseObserved)) ++failures;
        // A playing source advances its own playhead, so the step is measured from a
        // parked one and has to survive while parked: only a key-handled seek does.
        bool pauseRequestedForSeek = false;
        const bool parkedForSeek = waitUntil([&] {
            const auto paused = surface->probeMpvProperty(QStringLiteral("pause"),
                                                          ProbePropertyKind::Flag);
            if (paused && paused->kind == ProbePropertyValue::Kind::Flag && paused->flag) return true;
            if (!pauseRequestedForSeek) {
                pauseRequestedForSeek = true;
                surface->setPaused(true);
            }
            return false;
        }, 3000);
        const double beforeSeek = surface->position();
        sendPlayerKey(Qt::Key_Right);
        seekObserved = parkedForSeek && waitUntil([&] {
            const auto paused = surface->probeMpvProperty(QStringLiteral("pause"),
                                                          ProbePropertyKind::Flag);
            return paused && paused->kind == ProbePropertyValue::Kind::Flag && paused->flag &&
                surface->position() >= beforeSeek + 4.0;
        }, 3000);
        std::fprintf(stderr,
                     "[AnimeJanaiProbe] right-key-seek parked=%d before=%.3f observed=%.3f\n",
                     parkedForSeek ? 1 : 0, beforeSeek, surface->position());
    } else {
        surface->setPaused(true);
        const double beforeSeek = surface->position();
        surface->seek(2.0);
        seekObserved = waitUntil([&] { return surface->position() > beforeSeek + 0.25; }, 5000);
    }
    result(seekObserved, parser.isSet(naturalOption)
        ? "Quick player Right key sought the observed source position"
        : "pause and seek changed the observed source position");
    if (!seekObserved) ++failures;
    surface->setVolume(37.0);
    surface->setMuted(true);
    const bool volumeObserved = waitUntil([&] {
        const auto volume = surface->probeMpvProperty(QStringLiteral("volume"), ProbePropertyKind::Number);
        return volume && volume->isNumeric() && std::abs(volume->asNumber() - 37.0) < 0.1;
    }, 5000);
    result(volumeObserved, "volume control reached the embedded mpv core (audio is muted during probe)");
    if (!volumeObserved) ++failures;
    surface->setMuted(false);
    surface->setPaused(false);
    const QImage frameA = surface->grabVideoFramebuffer();
    QThread::msleep(300);
    QCoreApplication::processEvents();
    const QImage frameB = surface->grabVideoFramebuffer();
    const bool moving = changed(frameA, frameB);
    result(moving, "moving video frames reached the actual OpenGL framebuffer");
    if (!moving) ++failures;

    const auto trackCount = numericProperty(surface, QStringLiteral("track-list/count"));
    bool trackInventoryKnown = trackCount && std::isfinite(*trackCount) &&
        *trackCount >= 0 && *trackCount <= std::numeric_limits<int>::max() &&
        std::floor(*trackCount) == *trackCount;
    int audioTrackCount = 0;
    int subtitleTrackCount = 0;
    if (trackInventoryKnown) {
        for (int index = 0; index < static_cast<int>(*trackCount); ++index) {
            const auto type = textProperty(
                surface, QStringLiteral("track-list/%1/type").arg(index));
            if (!type) {
                trackInventoryKnown = false;
                break;
            }
            if (*type == QLatin1String("audio")) ++audioTrackCount;
            if (*type == QLatin1String("sub")) ++subtitleTrackCount;
        }
    }
    if (!trackInventoryKnown) {
        std::fprintf(stderr,
                     "FAIL source track inventory is unavailable; optional track applicability "
                     "cannot be determined\n");
        ++failures;
    } else {
        std::fprintf(stderr, "[AnimeJanaiProbe] source-track-inventory audio=%d subtitle=%d\n",
                     audioTrackCount, subtitleTrackCount);
        if (audioTrackCount >= 2) {
            const auto audioId = surface->probeMpvProperty(
                QStringLiteral("aid"), ProbePropertyKind::Number);
            exerciseTrack(surface, QStringLiteral("aid"), audioId, "audio", &failures);
        } else {
            std::fprintf(stderr,
                         "NOT-APPLICABLE alternate audio track exercise: source has %d audio "
                         "track(s); two selected-track candidates are required; not exercised\n",
                         audioTrackCount);
        }
        if (subtitleTrackCount >= 2) {
            const auto subtitleId = surface->probeMpvProperty(
                QStringLiteral("sid"), ProbePropertyKind::Number);
            exerciseTrack(surface, QStringLiteral("sid"), subtitleId, "subtitle", &failures);
        } else {
            std::fprintf(stderr,
                         "NOT-APPLICABLE alternate subtitle track exercise: source has %d "
                         "subtitle track(s); two selected-track candidates are required; "
                         "not exercised\n",
                         subtitleTrackCount);
        }
    }

    reportPlaybackMetrics(surface, "baseline");
    const int baselinePtsChanges = observedPtsChanges(surface, 3000);
    const uint64_t baselineRenderedOutputFrames = observedRenderedOutputFrames(surface, 3000);
    const PlaybackDiagnostics baselineDiagnostics = surface->playbackDiagnostics();
    std::fprintf(stderr, "[AnimeJanaiProbe] baseline observed time-pos transitions/3s=%d (sampling evidence, not an FPS claim)\n",
                 baselinePtsChanges);
    std::fprintf(stderr, "[AnimeJanaiProbe] baseline successful mpv-rendered output-frame updates/3s=%llu\n",
                 static_cast<unsigned long long>(baselineRenderedOutputFrames));
    std::fprintf(stderr, "[AnimeJanaiProbe] baseline estimated-vf-fps=%s\n",
                 baselineDiagnostics.estimatedVfFps
                     ? QByteArray::number(*baselineDiagnostics.estimatedVfFps, 'f', 3).constData()
                     : "unavailable");
    if (playerController != nullptr) {
        playerWindow->requestActivate();
        QCoreApplication::processEvents();
        QTest::keyClick(playerWindow.data(), Qt::Key_J, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::processEvents();
        const bool ignoredLegacyKey = native::loadNativePreferences().enabled &&
                                      !surface->animeJanaiPlan().enabled;
        result(ignoredLegacyKey, "the retired native key neither toggled the stored request nor activated AnimeJaNai");
        result(!surface->animeJanaiProcessingObserved(),
               "no processing observation is claimed before an AnimeJaNai preset runs");
        if (surface->animeJanaiProcessingObserved()) ++failures;
        if (!ignoredLegacyKey) ++failures;
        if (selection.kind == native::BundleKind::Standard) {
            const auto filters =
                surface->probeMpvProperty(QStringLiteral("vf"), ProbePropertyKind::Text);
            const bool noPrivateFilter = filters &&
                !filters->text.contains(QStringLiteral("mikai_native"));
            result(noPrivateFilter,
                   "a stale private request left Standard playback free of the private filter");
            if (!noPrivateFilter) ++failures;
        }
    }
    native::AnimeJanaiPlan plan;
    bool rifePreset = false;
    if (parser.isSet(requireBuildOption) &&
        (!parser.isSet(naturalOption) || backend != native::Backend::TensorRT || !hasPreset)) {
        std::fprintf(stderr, "FAIL --require-engine-build requires --natural-player, --backend tensorrt, and a preset\n");
        ++failures;
    }
    const auto hwdecBeforeAnimeJanai =
        surface->probeMpvProperty(QStringLiteral("hwdec"), ProbePropertyKind::Text);
    if (hasPreset) {
        const QString artifactModelDir = QDir(actualNativeRoot).filePath(
            QStringLiteral("animejanai/models/") +
            (presetId.startsWith(QStringLiteral("rife:"))
                 ? QStringLiteral("rife") : QStringLiteral("spatial")));
        QMap<QString, QString> engineFilesBefore;
        QMap<QString, QString> buildLogsBefore;
        QString artifactSnapshotTimeUtc;
        if (parser.isSet(naturalOption) && parser.isSet(requireBuildOption)) {
            engineFilesBefore = engineSnapshot(artifactModelDir);
            buildLogsBefore = buildLogSnapshot(artifactModelDir);
            artifactSnapshotTimeUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
            std::fprintf(stderr,
                         "[AnimeJanaiProbe] request-artifact-before root=%s model-directory=%s utc=%s engines=%lld build-logs=%lld\n",
                         qPrintable(actualNativeRoot), qPrintable(artifactModelDir),
                         qPrintable(artifactSnapshotTimeUtc), static_cast<long long>(engineFilesBefore.size()),
                         static_cast<long long>(buildLogsBefore.size()));
            for (auto it = engineFilesBefore.cbegin(); it != engineFilesBefore.cend(); ++it)
                std::fprintf(stderr, "[AnimeJanaiProbe] request-artifact-before-engine path=%s sha256=%s\n",
                             qPrintable(it.key()), qPrintable(it.value()));
            for (auto it = buildLogsBefore.cbegin(); it != buildLogsBefore.cend(); ++it)
                std::fprintf(stderr, "[AnimeJanaiProbe] request-artifact-before-build-log path=%s sha256=%s\n",
                             qPrintable(it.key()), qPrintable(it.value()));
        }
        if (parser.isSet(naturalOption) && !closeDuringBuild) {
            for (const native::AnimeJanaiPreset& candidate : native::animeJanaiPresets()) {
                if (candidate.id == presetId) {
                    plan.presetId = candidate.id;
                    plan.slot = candidate.slot;
                    rifePreset = candidate.rife;
                    plan.backend = backend;
                    plan.enabled = candidate.supported;
                    plan.available = candidate.supported;
                    break;
                }
            }
        } else {
            plan = prepareOnWorker(presetId, backend);
            rifePreset = presetId.startsWith(QStringLiteral("rife:"));
        }
        if (!plan.enabled || !plan.available) {
            ajiInconclusive = true;
            std::fprintf(stderr, "SKIP missing AnimeJaNai prerequisite [%s]: %s\n",
                         qPrintable(plan.reasonKey), qPrintable(plan.reason));
        } else if (!native::isAnimeJanaiForkRuntime(selection)) {
            ajiInconclusive = true;
            std::fprintf(stderr, "SKIP incompatible core: the AnimeJaNai mpv fork is required; loaded %s %s\n",
                         qPrintable(native::bundleKindName(selection.kind)), qPrintable(selection.version));
        } else {
            std::fprintf(stderr, "[AnimeJanaiProbe] backend=%s preset=%s slot=%d\n",
                         backend == native::Backend::TensorRT ? "TensorRT/CUDA" : "DirectML/D3D11VA",
                         qPrintable(plan.presetId), plan.slot);
            const int requestLogStart = capturedLogs().size();
            const int priorFailureCount = animeJanaiFailures.size();
            const QDateTime buildRequestedAtUtc = QDateTime::currentDateTimeUtc();
            const QString buildRequestTimeUtc = buildRequestedAtUtc.toString(Qt::ISODateWithMs);
            if (parser.isSet(requireBuildOption))
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] fresh-build-request utc=%s before-snapshot-utc=%s root=%s model-directory=%s selected-preset=%s\n",
                             qPrintable(buildRequestTimeUtc), qPrintable(artifactSnapshotTimeUtc),
                             qPrintable(actualNativeRoot), qPrintable(artifactModelDir),
                             qPrintable(presetId));
            const quint64 priorPlanGeneration = playerController
                ? playerController->animeJanaiPlanGeneration() : 0;
            if (parser.isSet(naturalOption) && !closeDuringBuild) {
                const bool backendChosen = selectAnimeJanaiBackend(playerController, backendArg);
                if (parser.isSet(requireBuildOption))
                    buildPlayback.arm(surface, baselinePtsChanges >= 3 && moving);
                const bool presetChosen = backendChosen &&
                    submitAnimeJanaiRequest(playerController, presetId);
                result(presetChosen, "typed Quick controller selection submitted the preset without an activation hotkey");
                if (!presetChosen) {
                    playerController->requestClose();
                    return 1;
                }
            } else {
                // The production submission route, with no menu to walk and no
                // activation to request: the close-during-build scenario needs a
                // real build behind the typed Quick controller, not a foreground takeover.
                playerController->applyAnimeJanaiBackend(backendArg);
                playerController->applyAnimeJanaiRequest(presetId);
            }
            const auto requestedPlanMatches = [&] {
                if (playerController &&
                    playerController->animeJanaiPlanGeneration() <= priorPlanGeneration)
                    return false;
                const native::AnimeJanaiPlan live = surface->animeJanaiPlan();
                return live.enabled && live.presetId == plan.presetId &&
                       live.backend == backend && live.slot == plan.slot;
            };
            const auto requestedPlanIsLive = [&] {
                const native::AnimeJanaiPlan live = surface->animeJanaiPlan();
                if (!requestedPlanMatches() || !live.available ||
                    live.configPath.isEmpty() || !QFileInfo(live.configPath).isFile() ||
                    live.libraryPath.isEmpty() || !QFileInfo(live.libraryPath).isFile() ||
                    live.filterSpec.isEmpty())
                    return false;
                return parser.isSet(naturalOption) || samePreparedPlan(live, plan);
            };
            const auto requestedPlanFailed = [&] {
                return requestedPlanMatches() &&
                    (!surface->animeJanaiPlan().available ||
                     animeJanaiFailures.size() > priorFailureCount);
            };
            const auto requestedFilterIsLive = [&] {
                if (!requestedPlanIsLive()) return false;
                return hasSelectedFilterLabel(
                    surface->probeMpvProperty(QStringLiteral("vf"), ProbePropertyKind::Text));
            };
            QElapsedTimer buildClock;
            buildClock.start();
            int lastBuildNotice = -10000;
            const bool configured = waitUntil([&] {
                if (buildClock.elapsed() - lastBuildNotice >= 10000) {
                    lastBuildNotice = static_cast<int>(buildClock.elapsed());
                    std::fprintf(stderr, "[AnimeJanaiProbe] waiting for first engine/filter state (%lld s): %s\n",
                                 static_cast<long long>(buildClock.elapsed() / 1000),
                                 qPrintable(surface->animeJanaiStatus()));
                }
                return requestedPlanFailed() || requestedFilterIsLive();
            }, 600000);
            const bool accepted = configured && requestedFilterIsLive();
            if (!accepted) {
                const bool terminalFailure = requestedPlanFailed();
                std::fprintf(stderr, "%s AnimeJaNai setup: %s\n",
                             terminalFailure ? "FAIL" : "SKIP inconclusive",
                             qPrintable(surface->animeJanaiStatus()));
                if (terminalFailure || parser.isSet(requireBuildOption)) {
                    for (const QString& line : capturedLogsSince(requestLogStart))
                        std::fprintf(stderr, "[AnimeJanaiProbe] request-build-context: %s\n", qPrintable(line));
                }
                if (terminalFailure || parser.isSet(requireBuildOption)) ++failures;
                else ajiInconclusive = true;
            } else {
                std::fprintf(stderr, "[AnimeJanaiProbe] %s\n", qPrintable(surface->animeJanaiStatus()));
                QElapsedTimer coreStateClock;
                coreStateClock.start();
                int lastCoreNotice = -10000;
                const bool coreSettled = waitUntil([&] {
                    if (coreStateClock.elapsed() - lastCoreNotice >= 10000) {
                        lastCoreNotice = static_cast<int>(coreStateClock.elapsed());
                        std::fprintf(stderr, "[AnimeJanaiProbe] waiting for observed live vf membership (%lld s); status=%s\n",
                                     static_cast<long long>(coreStateClock.elapsed() / 1000),
                                     qPrintable(surface->animeJanaiStatus()));
                    }
                    return requestedFilterIsLive() || requestedPlanFailed();
                }, 300000);
                const bool coreAccepted = coreSettled && requestedFilterIsLive();
                const native::AnimeJanaiPlan livePlan = surface->animeJanaiPlan();
                const QString modelIdentity = selectedModelIdentity(livePlan);
                const QString successPrefix = QStringLiteral("Configured slot %1:").arg(plan.slot);
                QElapsedTimer engineUseClock;
                engineUseClock.start();
                int lastEngineUseNotice = -10000;
                const bool effectLogged = coreAccepted && waitUntil([&] {
                    if (engineUseClock.elapsed() - lastEngineUseNotice >= 10000) {
                        lastEngineUseNotice = static_cast<int>(engineUseClock.elapsed());
                        std::fprintf(stderr,
                                     "[AnimeJanaiProbe] waiting for observed configured engine use (%lld s); status=%s logs=%lld\n",
                                     static_cast<long long>(engineUseClock.elapsed() / 1000),
                                     qPrintable(surface->animeJanaiStatus()),
                                     static_cast<long long>(capturedLogsSince(requestLogStart).size()));
                    }
                    for (const QString& line : capturedLogsSince(requestLogStart))
                        if (selectedEngineUseLogLine(line, successPrefix, rifePreset)) return true;
                    return rifePreset && surface->animeJanaiProcessingObserved() &&
                        !selectedRifeStatsEvidence(livePlan).isEmpty();
                }, 300000);
                QStringList selectedEngineUseLogs;
                for (const QString& line : capturedLogsSince(requestLogStart))
                    if (selectedEngineUseLogLine(line, successPrefix, rifePreset))
                        selectedEngineUseLogs.append(line);
                for (const QString& line : selectedEngineUseLogs)
                    std::fprintf(stderr, "[AnimeJanaiProbe] selected-engine-use-log=%s\n",
                                 qPrintable(line));
                if (parser.isSet(requireBuildOption) && !effectLogged) {
                    std::fprintf(stderr, "[AnimeJanaiProbe] FAIL no request-bound selected-engine-use log matched the required spatial slot or RIFE active factor; request log follows\n");
                    for (const QString& line : capturedLogsSince(requestLogStart))
                        std::fprintf(stderr, "[AnimeJanaiProbe] request-build-context: %s\n", qPrintable(line));
                }
                if (parser.isSet(requireBuildOption)) {
                    const bool completionSettled = waitUntil([&] {
                        return buildPlayback.completed || requestedPlanFailed();
                    }, 10000);
                    const bool pauseProved = completionSettled && buildPlayback.proved() &&
                        !buildActive && effectLogged && buildCompletionVisible;
                    std::fprintf(stderr,
                                 "[engine-pause] summary started=%d original-playing=%d acknowledgement-ms=%lld held-ms=%lld pause-samples=%d framebuffer-samples=%d identity-confirmed=%d unobservable-identity-samples=%d framebuffer-mismatches=%d held=%d completion=%d successful=%d backend-processing-at-completion=%d held-image=%d source=%s\n",
                                 buildPlayback.started ? 1 : 0, buildPlayback.originallyPlaying ? 1 : 0,
                                 static_cast<long long>(buildPlayback.acknowledgedAt),
                                 static_cast<long long>(buildPlayback.lastHeldAt - buildPlayback.framebufferAt),
                                 buildPlayback.heldSamples, buildPlayback.framebufferSamples,
                                 buildPlayback.identityConfirmed ? 1 : 0,
                                 buildPlayback.unobservableIdentitySamples,
                                 buildPlayback.framebufferMismatches,
                                 buildPlayback.held ? 1 : 0, buildPlayback.completed ? 1 : 0,
                                 buildPlayback.succeeded ? 1 : 0,
                                 buildPlayback.completionObservedProcessing ? 1 : 0,
                                 buildPlayback.heldImageSaved ? 1 : 0, qPrintable(buildPlayback.corePath));
                    const QString heldImagePath = QDir(actualNativeRoot).filePath(
                        QStringLiteral("animejanai-probe-build-held.png"));
                    std::fprintf(stderr, "[engine-pause] held-frame-image=%s sha256=%s\n",
                                 qPrintable(heldImagePath), qPrintable(fileSha256(heldImagePath)));
                    result(pauseProved,
                           "real backend build held an originally playing mpv source paused with stable media time, source, and native framebuffer until successful visible completion");
                    if (!pauseProved) ++failures;
                    const bool resumedAfterCompletion = buildPlayback.completed &&
                        buildPlayback.succeeded && waitUntil([&] {
                            const auto pause = surface->probeMpvProperty(
                                QStringLiteral("pause"), ProbePropertyKind::Flag);
                            const auto time = numericProperty(surface, QStringLiteral("time-pos"));
                            const auto path = surface->probeMpvProperty(
                                QStringLiteral("path"), ProbePropertyKind::Text);
                            return pause && pause->kind == ProbePropertyValue::Kind::Flag &&
                                !pause->flag && time && std::isfinite(*time) && buildPlayback.heldTime &&
                                *time > *buildPlayback.heldTime + 0.05 &&
                                path && path->kind == ProbePropertyValue::Kind::Text &&
                                path->text == buildPlayback.corePath &&
                                surface->sourceEpoch() == buildPlayback.sourceEpoch &&
                                surface->sourceUrl() == buildPlayback.source;
                        }, 10000);
                    result(resumedAfterCompletion,
                           "the originally playing real source resumed automatically only after successful engine completion");
                    if (!resumedAfterCompletion) ++failures;
                }
                const uint64_t framesBeforeGeometrySettle =
                    surface->playbackDiagnostics().renderedOutputFrames;
                std::optional<uint64_t> framesAtExpectedGeometry;
                const bool outputGeometrySettled = waitUntil([&] {
                    const auto inputWidth = numericProperty(surface, QStringLiteral("video-params/w"));
                    const auto inputHeight = numericProperty(surface, QStringLiteral("video-params/h"));
                    const auto outputWidth = numericProperty(surface, QStringLiteral("video-out-params/w"));
                    const auto outputHeight = numericProperty(surface, QStringLiteral("video-out-params/h"));
                    if (!inputWidth || !inputHeight || !outputWidth || !outputHeight) {
                        framesAtExpectedGeometry.reset();
                        return false;
                    }
                    const bool expectedGeometry = rifePreset
                        ? *inputWidth == *outputWidth && *inputHeight == *outputHeight
                        : *outputWidth >= *inputWidth * 2.0 &&
                              *outputHeight >= *inputHeight * 2.0;
                    if (!expectedGeometry) {
                        framesAtExpectedGeometry.reset();
                        return false;
                    }
                    const uint64_t renderedFrames =
                        surface->playbackDiagnostics().renderedOutputFrames;
                    if (!framesAtExpectedGeometry) {
                        framesAtExpectedGeometry = renderedFrames;
                        return false;
                    }
                    return renderedFrames >= *framesAtExpectedGeometry + 3;
                }, 60000);
                const uint64_t framesAfterGeometrySettle =
                    surface->playbackDiagnostics().renderedOutputFrames;
                const uint64_t postGeometryFrameUpdates =
                    framesAtExpectedGeometry && framesAfterGeometrySettle >= *framesAtExpectedGeometry
                        ? framesAfterGeometrySettle - *framesAtExpectedGeometry
                        : framesAfterGeometrySettle >= framesBeforeGeometrySettle
                              ? framesAfterGeometrySettle - framesBeforeGeometrySettle : 0;
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] postfilter geometry-settled=%d new-rendered-output-frames=%llu within-60s=%d\n",
                             outputGeometrySettled ? 1 : 0,
                             static_cast<unsigned long long>(postGeometryFrameUpdates),
                             outputGeometrySettled ? 1 : 0);
                const auto inputW = numericProperty(surface, QStringLiteral("video-params/w"));
                const auto inputH = numericProperty(surface, QStringLiteral("video-params/h"));
                const auto outputW = numericProperty(surface, QStringLiteral("video-out-params/w"));
                const auto outputH = numericProperty(surface, QStringLiteral("video-out-params/h"));
                const auto hwdec = surface->probeMpvProperty(QStringLiteral("hwdec-current"),
                                                              ProbePropertyKind::Text);
                const auto vf = surface->probeMpvProperty(QStringLiteral("vf"),
                                                           ProbePropertyKind::Text);
                const bool vfContainsAnimeJanai = hasSelectedFilterLabel(vf);
                const bool membershipKnown = vf && vf->kind == ProbePropertyValue::Kind::Text;
                const int processedPtsChanges = observedPtsChanges(surface, 3000);
                const uint64_t processedRenderedOutputFrames =
                    observedRenderedOutputFrames(surface, 3000);
                const PlaybackDiagnostics processedDiagnostics = surface->playbackDiagnostics();
                const QImage processedFrame = surface->grabVideoFramebuffer();
                const QString imagePath = QDir(actualNativeRoot).filePath(
                    QStringLiteral("animejanai-probe-processed.png"));
                const bool imageSaved = processedFrame.save(imagePath, "PNG");
                const QString imageSha256 = imageSaved ? fileSha256(imagePath) : QString();
                if (parser.isSet(captureProcessedRawOption)) {
                    ProcessedRawCapture capture;
                    capture.surface = surface;
                    capture.window = playerWindow;
                    capture.nativeRoot = actualNativeRoot;
                    capture.plan = surface->animeJanaiPlan();
                    capture.requestedAt = captureAtSeconds;
                    capture.isolateSubtitles = parser.isSet(subtitleIsolationOption);
                    capture.captureGlTextures = parser.isSet(glTexturesOption);
                    if (!capture.run()) ++captureTripletFailures;
                }
                QString guiImagePath;
                bool guiImageSaved = false;
                if (parser.isSet(naturalOption) && playerController) {
                    const bool observedProcessing =
                        waitUntil([&] { return surface->animeJanaiProcessingObserved(); }, 5000);
                    result(observedProcessing,
                           "the HUD reports backend-observed processing for the selected plan");
                    if (!observedProcessing) ++failures;
                    QCoreApplication::processEvents();
                    const bool privateHudVisible = playerController->nativeHudVisible();
                    result(!privateHudVisible,
                           "the Standard Janai HUD contains no unrelated private Native status");
                    if (privateHudVisible) ++failures;
                    std::fprintf(stderr, "[AnimeJanaiProbe] observed-player-status=%s\n",
                                 qPrintable(surface->animeJanaiStatus()));
                    guiImagePath = QDir(actualNativeRoot).filePath(
                        QStringLiteral("animejanai-probe-player-dialog.png"));
                    guiImageSaved = playerWindow->grabWindow().save(guiImagePath, "PNG");
                }
                const QString guiImageSha256 = guiImageSaved ? fileSha256(guiImagePath) : QString();
                const QString statsSha256 = fileSha256(livePlan.statsPath);
                const QStringList rifeStatsEvidence = rifePreset
                    ? selectedRifeStatsEvidence(livePlan) : QStringList{};
                const QStringList rifeGraphEvidence = rifePreset
                    ? selectedRifeGraphEvidence(livePlan) : QStringList{};
                const QString selectedPlanModelDir =
                    rifePreset ? livePlan.rifeModelDir : livePlan.modelDir;
                const QString selectedGraphPath = rifePreset
                    ? (rifeGraphEvidence.isEmpty()
                           ? QString()
                           : rifeGraphEvidence.constFirst().section(QLatin1Char('|'), 0, 0))
                    : (modelIdentity.isEmpty()
                           ? QString()
                           : QDir(selectedPlanModelDir).filePath(modelIdentity + QStringLiteral(".onnx")));
                const QStringList freshEngines = parser.isSet(requireBuildOption)
                    ? freshEngineFiles(artifactModelDir, engineFilesBefore) : QStringList{};
                const QStringList selectedBuildLogs =
                    parser.isSet(requireBuildOption)
                        ? selectedBuildLogEvidence(artifactModelDir, buildLogsBefore, selectedGraphPath)
                        : QStringList{};
                const QStringList selectedFreshEngines =
                    selectedFreshEngineFiles(freshEngines, selectedBuildLogs);
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] live-config=%s model-family=%s model-directory=%s artifact-scan-directory=%s stats=%s\n",
                             qPrintable(livePlan.configPath),
                             modelIdentity.isEmpty() ? "unobserved" : qPrintable(modelIdentity),
                             qPrintable(selectedPlanModelDir), qPrintable(artifactModelDir),
                             qPrintable(livePlan.statsPath));
                std::fprintf(stderr, "[AnimeJanaiProbe] stats-file=%s sha256=%s\n",
                             qPrintable(livePlan.statsPath), qPrintable(statsSha256));
                if (rifePreset)
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] RIFE active factor plus request-bound model-family evidence; engine-to-active-model link is inferred from exact live config/fresh artifact because the core does not expose an engine identity event\n");
                if (livePlan.presetId.startsWith(QStringLiteral("builtin")))
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] builtin-selected-engine-identity-unavailable: "
                                 "observing requested slot, backend processing, output geometry, "
                                 "and framebuffer only; no active chain/model/engine identity is claimed\n");
                for (const QString& proof : rifeStatsEvidence)
                    std::fprintf(stderr, "[AnimeJanaiProbe] selected-rife-stats-log=%s\n",
                                 qPrintable(proof));
                for (const QString& proof : rifeGraphEvidence)
                    std::fprintf(stderr, "[AnimeJanaiProbe] selected-rife-pinned-graph=%s\n",
                                 qPrintable(proof));
                for (const QString& proof : selectedFreshEngines)
                    std::fprintf(stderr, "[AnimeJanaiProbe] selected-fresh-engine-file-bytes-sha256=%s\n",
                                 qPrintable(proof));
                for (const QString& proof : selectedBuildLogs)
                    std::fprintf(stderr, "[AnimeJanaiProbe] selected-build-log-evidence=%s\n",
                                 qPrintable(proof));
                const bool modelIdentityKnown = !modelIdentity.isEmpty();
                const bool selectedGraphMatched = !selectedGraphPath.isEmpty() &&
                    (rifePreset ? !rifeGraphEvidence.isEmpty()
                                : QFileInfo(selectedGraphPath).isFile() &&
                                      fileSha256(selectedGraphPath).compare(
                                          modelIdentity, Qt::CaseInsensitive) == 0);
                const bool modelDirectoryMatches = !selectedPlanModelDir.isEmpty() &&
                    QFileInfo(selectedPlanModelDir).absoluteFilePath() ==
                        QFileInfo(artifactModelDir).absoluteFilePath();
                const bool modelDirectoryExists = QFileInfo(artifactModelDir).isDir();
                const bool freshEngineMatched = !selectedFreshEngines.isEmpty();
                const bool passedBuildLogMatched = !selectedBuildLogs.isEmpty();
                const bool rifeStatsMatched = !rifePreset || !rifeStatsEvidence.isEmpty();
                const bool rifePinnedGraphMatched = !rifePreset || selectedGraphMatched;
                const bool dialogImageMatched = guiImageSaved && !guiImagePath.isEmpty();
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] request-bound-build-components model-identity=%d selected-graph-path-and-identity=%d plan-model-dir-match=%d scan-dir-exists=%d fresh-engine-with-bytes-sha256=%d changed-passed-build-log-with-exact-onnx-saveEngine=%d rife-live-model-stats=%d rife-pinned-graph=%d player-dialog-image=%d before-engine-count=%d before-log-count=%d\n",
                             modelIdentityKnown ? 1 : 0, selectedGraphMatched ? 1 : 0,
                             modelDirectoryMatches ? 1 : 0,
                             modelDirectoryExists ? 1 : 0, freshEngineMatched ? 1 : 0,
                             passedBuildLogMatched ? 1 : 0, rifeStatsMatched ? 1 : 0,
                             rifePinnedGraphMatched ? 1 : 0, dialogImageMatched ? 1 : 0,
                             static_cast<int>(engineFilesBefore.size()),
                             static_cast<int>(buildLogsBefore.size()));
                if (parser.isSet(requireBuildOption) &&
                    (!modelIdentityKnown || !selectedGraphMatched || !modelDirectoryMatches ||
                     !modelDirectoryExists || !freshEngineMatched || !passedBuildLogMatched ||
                     !rifeStatsMatched ||
                     !rifePinnedGraphMatched || !dialogImageMatched))
                    std::fprintf(stderr,
                                 "FAIL request-bound build evidence incomplete config=%s model-family=%s plan-model-directory=%s scan-directory=%s\n",
                                 qPrintable(livePlan.configPath), qPrintable(modelIdentity),
                                 qPrintable(selectedPlanModelDir), qPrintable(artifactModelDir));
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] live output=%s x %s decoder-input=%s x %s hwdec-current=%s vf-text=%s selected-filter-label=%s\n",
                             outputW ? QByteArray::number(*outputW).constData() : "unavailable",
                             outputH ? QByteArray::number(*outputH).constData() : "unavailable",
                             inputW ? QByteArray::number(*inputW).constData() : "unavailable",
                             inputH ? QByteArray::number(*inputH).constData() : "unavailable",
                             hwdec ? qPrintable(hwdec->text) : "unavailable",
                             vf ? qPrintable(vf->text) : "unavailable",
                             membershipKnown
                                 ? (vfContainsAnimeJanai ? "present" : "absent")
                                 : "unavailable");
                std::fprintf(stderr, "[AnimeJanaiProbe] processed observed time-pos transitions/3s=%d successful mpv-rendered output-frame updates/3s=%llu image=%s sha256=%s saved=%d nonblack=%d player-dialog-image=%s sha256=%s saved=%d\n",
                             processedPtsChanges,
                             static_cast<unsigned long long>(processedRenderedOutputFrames),
                             qPrintable(imagePath), qPrintable(imageSha256),
                             imageSaved ? 1 : 0, nonBlack(processedFrame) ? 1 : 0,
                             qPrintable(guiImagePath), qPrintable(guiImageSha256),
                             guiImageSaved ? 1 : 0);
                reportPlaybackMetrics(surface, "postfilter");
                const bool actualHwdec = compatibleHwdec(hwdec, backend);
                const bool liveMember = vfContainsAnimeJanai;
                const bool outputGeometryKnown = inputW && inputH && outputW && outputH;
                const bool renderedPostfilter = liveMember && actualHwdec &&
                    outputGeometrySettled && postGeometryFrameUpdates >= 3 &&
                    imageSaved && nonBlack(processedFrame) &&
                    observedFrameChanges(surface, 3000) >= 3;
                if (parser.isSet(requireBuildOption)) {
                    const bool progressProved = buildWindowVisible && buildIndeterminate &&
                        buildWindowAbovePlayer && buildElapsedAdvanced && buildScreenshot &&
                        buildCompletionVisible;
                    result(progressProved,
                           "a real fresh engine build shows an on-top indeterminate operation, advancing elapsed time, and visible completion");
                    if (!progressProved) ++failures;
                }
                const bool freshBuildProved = !parser.isSet(requireBuildOption) ||
                    (modelIdentityKnown && selectedGraphMatched && modelDirectoryMatches &&
                     modelDirectoryExists && freshEngineMatched && passedBuildLogMatched && rifeStatsMatched &&
                     rifePinnedGraphMatched && dialogImageMatched);
                const bool spatialUpscaleObserved = rifePreset || (inputW && inputH && outputW && outputH &&
                    *outputW >= *inputW * 2.0 && *outputH >= *inputH * 2.0);
                bool effectObserved = coreAccepted && effectLogged && liveMember && renderedPostfilter &&
                                     spatialUpscaleObserved && freshBuildProved;
                if (rifePreset) {
                    const bool cadenceProved = baselineRenderedOutputFrames >= 5 &&
                        processedRenderedOutputFrames >= 5 &&
                        processedRenderedOutputFrames * 2 >= baselineRenderedOutputFrames * 3 &&
                        inputW && inputH && outputW && outputH &&
                        *inputW == *outputW && *inputH == *outputH;
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] RIFE equal-resolution rendered-output cadence baseline-frames=%llu processed-frames=%llu over 3s (time-pos transitions baseline=%d processed=%d; raw estimated-vf-fps=%s) -> %s (minimum factor2 threshold=1.5x)\n",
                                 static_cast<unsigned long long>(baselineRenderedOutputFrames),
                                 static_cast<unsigned long long>(processedRenderedOutputFrames),
                                 baselinePtsChanges, processedPtsChanges,
                                 processedDiagnostics.estimatedVfFps
                                     ? QByteArray::number(*processedDiagnostics.estimatedVfFps, 'f', 3).constData()
                                     : "unavailable",
                                 cadenceProved ? "observed" : "not observed");
                    effectObserved = effectObserved && cadenceProved;
                }
                if (!membershipKnown || !outputGeometryKnown || !actualHwdec ||
                    (processedFrame.isNull() || !imageSaved)) {
                    ajiInconclusive = true;
                    std::fprintf(stderr, "SKIP requested AnimeJaNai proof is inconclusive: required core membership/geometry/hwdec/frame/cadence observation unavailable\n");
                } else if (!coreAccepted || !effectLogged || !liveMember || !renderedPostfilter ||
                           !effectObserved || !freshBuildProved) {
                    std::fprintf(stderr, "FAIL AnimeJaNai inference/render proof incomplete: core acceptance, live vf membership, observed output geometry/cadence, and changed nonblack framebuffer are required\n");
                    ++failures;
                } else {
                    result(true, "AnimeJaNai live filter membership and postfilter framebuffer/output effect observed; no FPS-improvement claim");
                }

                bool slotSwitchTested = false;
                // Only the shipped spatial presets share the builtins INI and
                // can exercise the retained-filter slot change in this probe.
                const bool builtinSpatialPlan = plan.presetId.startsWith(QLatin1String("builtin100"));
                std::fprintf(stderr,
                             "[AnimeJanaiProbe] post-effect checkpoint before builtin slot candidates "
                             "selected=%s slot=%d require-build=%d capture-processed-raw=%d\n",
                             qPrintable(plan.presetId), plan.slot,
                             parser.isSet(requireBuildOption) ? 1 : 0,
                             parser.isSet(captureProcessedRawOption) ? 1 : 0);
                for (const native::AnimeJanaiPreset& candidate : native::animeJanaiPresets()) {
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] builtin candidate id=%s slot=%d supported=%d rife=%d\n",
                                 qPrintable(candidate.id), candidate.slot,
                                 candidate.supported ? 1 : 0, candidate.rife ? 1 : 0);
                    if (!builtinSpatialPlan || parser.isSet(requireBuildOption) ||
                        parser.isSet(captureProcessedRawOption)) break;
                    if (!candidate.supported || candidate.slot == plan.slot ||
                        !candidate.id.startsWith(QLatin1String("builtin100"))) continue;
                    native::AnimeJanaiPlan alternate;
                    if (parser.isSet(naturalOption)) {
                        alternate.available = candidate.supported;
                        alternate.presetId = candidate.id;
                        alternate.slot = candidate.slot;
                        alternate.backend = backend;
                    } else {
                        alternate = prepareOnWorker(candidate.id, backend);
                    }
                    if (!alternate.available) continue;
                    slotSwitchTested = true;
                    const int priorAlternateFailureCount = animeJanaiFailures.size();
                    const quint64 priorAlternateGeneration = playerController
                        ? playerController->animeJanaiPlanGeneration() : 0;
                    if (parser.isSet(naturalOption)) {
                        std::fprintf(stderr,
                                     "[AnimeJanaiProbe] builtin slot request starting id=%s\n",
                                     qPrintable(candidate.id));
                        const bool selectedBuiltin =
                            submitAnimeJanaiRequest(playerController, candidate.id);
                        std::fprintf(stderr,
                                     "[AnimeJanaiProbe] builtin slot controller returned id=%s selected=%d\n",
                                     qPrintable(candidate.id), selectedBuiltin ? 1 : 0);
                        if (!selectedBuiltin) {
                            playerController->requestClose();
                            return 1;
                        }
                    } else {
                        playerController->applyAnimeJanaiRequest(candidate.id);
                    }
                    const auto alternateRequestMatches = [&] {
                        if (playerController &&
                            playerController->animeJanaiPlanGeneration() <= priorAlternateGeneration)
                            return false;
                        const native::AnimeJanaiPlan live = surface->animeJanaiPlan();
                        return live.enabled && live.presetId == candidate.id &&
                               live.backend == backend && live.slot == candidate.slot;
                    };
                    const auto alternatePlanIsLive = [&] {
                        const native::AnimeJanaiPlan live = surface->animeJanaiPlan();
                        if (!alternateRequestMatches() || !live.available ||
                            live.configPath.isEmpty() || live.filterSpec.isEmpty())
                            return false;
                        return parser.isSet(naturalOption) || samePreparedPlan(live, alternate);
                    };
                    const auto alternatePlanFailed = [&] {
                        return alternateRequestMatches() &&
                            (!surface->animeJanaiPlan().available ||
                             animeJanaiFailures.size() > priorAlternateFailureCount);
                    };
                    const auto switchedFilterIsLive = [&] {
                        return alternatePlanIsLive() &&
                            hasSelectedFilterLabel(surface->probeMpvProperty(
                                QStringLiteral("vf"), ProbePropertyKind::Text));
                    };
                    const bool switchSettled = waitUntil([&] {
                        return switchedFilterIsLive() || alternatePlanFailed();
                    }, 300000);
                    const bool switched = switchSettled && switchedFilterIsLive();
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] builtin slot settled=%d id=%s\n",
                                 switched ? 1 : 0, qPrintable(candidate.id));
                    result(switched, "compatible builtin AnimeJaNai slot switch completed on the retained filter");
                    if (!switched) ++failures;
                    break;
                }
                if (!slotSwitchTested) {
                    std::fprintf(stderr, !builtinSpatialPlan
                        ? "SKIP builtin slot switch: the active plan does not use the built-in spatial configuration\n"
                        : parser.isSet(captureProcessedRawOption)
                        ? "SKIP builtin slot switch: omitted for --capture-processed-raw so the captured filter chain, engine and decoder stay exactly as the diagnostic read them\n"
                        : parser.isSet(requireBuildOption)
                            ? "SKIP builtin slot switch: omitted from required-build proof to avoid a second expensive engine build\n"
                            : "SKIP builtin slot switch: no other supported installed spatial preset is available\n");
                }
                if (parser.isSet(naturalOption)) {
                    std::fprintf(stderr, "[AnimeJanaiProbe] post-effect checkpoint before typed Off request\n");
                    const bool selectedOff = submitAnimeJanaiRequest(playerController, QString());
                    std::fprintf(stderr,
                                 "[AnimeJanaiProbe] post-effect checkpoint after typed Off request selected=%d\n",
                                 selectedOff ? 1 : 0);
                    if (!selectedOff) {
                        playerController->requestClose();
                        return 1;
                    }
                } else {
                    native::AnimeJanaiPlan off;
                    playerController->applyAnimeJanaiRequest(QString());
                }
                const bool removed = waitUntil([&] {
                    const auto chain = surface->probeMpvProperty(QStringLiteral("vf"),
                                                                 ProbePropertyKind::Text);
                    const auto restoredHwdec =
                        surface->probeMpvProperty(QStringLiteral("hwdec"), ProbePropertyKind::Text);
                    const bool absent = chain && chain->kind == ProbePropertyValue::Kind::Text &&
                        !hasSelectedFilterLabel(chain);
                    const bool decoderRestored = hwdecBeforeAnimeJanai && restoredHwdec &&
                        restoredHwdec->kind == ProbePropertyValue::Kind::Text &&
                        restoredHwdec->text.compare(hwdecBeforeAnimeJanai->text,
                                                   Qt::CaseInsensitive) == 0;
                    return absent && decoderRestored;
                }, 300000);
                result(removed, "AnimeJaNai Off removed only its labelled filter and restored hwdec");
                if (!removed) ++failures;
                result(!surface->animeJanaiProcessingObserved(),
                       "Off clears the prior backend processing observation");
                if (surface->animeJanaiProcessingObserved()) ++failures;
            }
        }
    } else {
        std::fprintf(stderr, "PLAYBACK-ONLY: no AnimeJaNai preset supplied; no inference PASS is claimed\n");
    }

#ifdef Q_OS_WIN
    if (focusDuringBuild) {
        // The runner advances from timer ticks; a build that settled early stops
        // it, and this only waits until the focus evidence is final; the helper's
        // teardown after that mutates nothing.
        waitUntil([&] { return focusRunner.isNull() || focusRunner->evidenceReady(); }, 8000);
    }
#endif
    if (focusDuringBuild) {
        const double swapP50 = focusPercentileMs(focusBuild.activationToFirstSwapMs, 0.50);
        const double swapP95 = focusPercentileMs(focusBuild.activationToFirstSwapMs, 0.95);
        double swapMax = -1.0;
        for (const qint64 value : focusBuild.activationToFirstSwapMs)
            swapMax = std::max(swapMax, static_cast<double>(value));
        const double visibleP50 =
            focusPercentileMs(focusBuild.activationToVisibleCompositionMs, 0.50);
        const double visibleP95 =
            focusPercentileMs(focusBuild.activationToVisibleCompositionMs, 0.95);
        double visibleMax = -1.0;
        for (const qint64 value : focusBuild.activationToVisibleCompositionMs)
            visibleMax = std::max(visibleMax, static_cast<double>(value));
        const double lowerP95 =
            focusPercentileMs(focusBuild.activationToVisibleLowerBoundMs, 0.95);
        double lowerMax = -1.0;
        for (const qint64 value : focusBuild.activationToVisibleLowerBoundMs)
            lowerMax = std::max(lowerMax, static_cast<double>(value));
        const auto field = [](double value) {
            return value < 0.0 ? QByteArray("unavailable")
                               : QByteArray::number(value, 'f', 1);
        };
        std::fprintf(stderr,
                     "[focus-build] summary unavailable=%d reason=%s calibrated=%d peer=%d "
                     "crop=%d,%d,%d,%d baseline-luma=%.1f crop-placement=%s "
                     "cycles-requested=%d cycles-completed=%d cycles-abandoned=%d attempts=%d "
                     "away-verified=%d occlusion-verified=%d away-held-ms-min=%lld "
                     "away-held-ms-max=%lld visible-timeouts=%d "
                     "activation-to-visible-observed-p50-ms=%s p95-ms=%s max-ms=%s "
                     "activation-to-visible-p95-lower-bound-ms=%s max-lower-bound-ms=%s "
                     "activation-to-first-swap-p50-ms=%s p95-ms=%s max-ms=%s swaps=%d "
                     "attach-metric=%d counters=%d attach-calls-away=%llu "
                     "attach-counter-scope=%s "
                     "stacking-poll-active-away=%d stacking-poll-inactive-foreground=%d "
                     "away-stacking-stops=%llu context-generation-changes=%llu "
                     "initialize-gl-delta=%llu retained-frames-compared=%d "
                     "retained-frame-mismatches=%d retained-frame-unproven=%d "
                     "black-samples=%d black-samples-measured=%d "
                     "gpu-renderer=%s gpu-vendor=%s requested-backend=%s live-backend=%s "
                     "visible-latency-definition=%s swap-latency-definition=%s\n",
                     focusBuild.unavailable ? 1 : 0,
                     focusBuild.unavailableReason.isEmpty() ? "-"
                                                            : qPrintable(focusBuild.unavailableReason),
                     focusBuild.calibrated ? 1 : 0, focusBuild.peerStarted ? 1 : 0,
                     focusBuild.crop.x(), focusBuild.crop.y(), focusBuild.crop.width(),
                     focusBuild.crop.height(), focusBuild.baselineLuma,
                     focusBuild.cropPlacement.isEmpty() ? "-"
                                                         : qPrintable(focusBuild.cropPlacement),
                     focusBuild.cyclesRequested, focusBuild.cyclesCompleted,
                     focusBuild.cyclesAbandoned, focusBuild.attempts,
                     focusBuild.awayVerified, focusBuild.occlusionVerified,
                     static_cast<long long>(focusBuild.awayHeldMinMs),
                     static_cast<long long>(focusBuild.awayHeldMaxMs),
                     focusBuild.visibleTimeouts, field(visibleP50).constData(),
                     field(visibleP95).constData(), field(visibleMax).constData(),
                     field(lowerP95).constData(), field(lowerMax).constData(),
                     field(swapP50).constData(), field(swapP95).constData(),
                     field(swapMax).constData(),
                     static_cast<int>(focusBuild.activationToFirstSwapMs.size()),
                     focusBuild.attachMetricSupported ? 1 : 0,
                     focusBuild.countersEnabled ? 1 : 0,
                     static_cast<unsigned long long>(focusBuild.attachCallsAway),
                     "shipping-WindowRaisePolicy-only; probe-activation-borrow-excluded",
                     focusBuild.stackingPollActiveAway,
                     focusBuild.stackingPollInactiveForeground,
                     static_cast<unsigned long long>(focusBuild.awayStackingStops),
                     static_cast<unsigned long long>(focusBuild.contextGenerationChanges),
                     static_cast<unsigned long long>(focusBuild.initializeGlCalls),
                     focusBuild.retainedFramesCompared, focusBuild.retainedFrameMismatches,
                     focusBuild.retainedFrameUnproven, focusBuild.blackSamples,
                     focusBuild.blackSamplesMeasured, qPrintable(focusBuild.gpuRenderer),
                     qPrintable(focusBuild.gpuVendor),
                     backend == native::Backend::TensorRT ? "tensorrt" : "directml",
                     plan.backend == native::Backend::TensorRT ? "tensorrt" : "directml",
                     "owned activation (GetForegroundWindow is this dialog) to the first desktop "
                     "screen-crop sample whose brightness matches the pre-switch picture after a "
                     "verified occluding peer; composited pixels, not scanout",
                     "QQuickWindow::frameSwapped after the same activation; swap completion, "
                     "not physical present");
        if (focusBuild.unavailable) {
            std::fprintf(stderr, "FAIL [focus-build] unavailable: %s\n",
                         qPrintable(focusBuild.unavailableReason));
            ++failures;
        }
        // Ten completed valid cycles is the claim. A retained third-process steal
        // that made an attempt abandoned is reported in cycles-abandoned, and a
        // visible-composition timeout stays a completed cycle whose deadline lower
        // bound feeds the latency assertion; neither replaces the cycle count.
        const bool cyclesProved = !focusBuild.unavailable &&
            focusBuild.cyclesCompleted == focusBuild.cyclesRequested &&
            focusBuild.awayVerified >= focusBuild.cyclesRequested &&
            focusBuild.occlusionVerified >= focusBuild.cyclesRequested;
        result(cyclesProved,
               "10 native away/back focus cycles completed while the real engine build was "
               "active, each with verified peer foreground and verified occlusion of the "
               "calibrated bright band");
        if (!cyclesProved) ++failures;
        const bool latencyProved = cyclesProved && lowerP95 >= 0.0 &&
            lowerP95 < kFocusVisibleLatencyTargetMs;
        result(latencyProved,
               "owned activation to the first visible composited picture p95 is below 300 ms, "
               "with timeouts kept as deadline lower bounds instead of dropped cycles");
        if (!latencyProved) ++failures;
        const bool attachProved = focusBuild.attachMetricSupported &&
            focusBuild.countersEnabled && focusBuild.attachCallsAway == 0 &&
            focusBuild.awayVerified > 0;
        result(attachProved,
               "the shipping raise policy made zero thread-input attaches across every verified "
               "peer-foreground interval");
        if (!attachProved) ++failures;
        const bool stackingProved = focusBuild.cyclesCompleted > 0 &&
            focusBuild.stackingPollActiveAway == focusBuild.cyclesCompleted &&
            focusBuild.stackingPollInactiveForeground == 0;
        result(stackingProved,
               "the real processing overlay's stacking poll stayed active during "
               "foreground and peer-foreground intervals");
        if (!stackingProved) ++failures;
        const bool continuityProved = focusBuild.contextGenerationChanges == 0 &&
            focusBuild.retainedFrameMismatches == 0 &&
            focusBuild.retainedFramesCompared >= focusBuild.cyclesCompleted &&
            focusBuild.retainedFramesCompared > 0;
        result(continuityProved,
               "no render-context generation change and the retained paused frame stayed "
               "identical across every measured focus switch");
        if (!continuityProved) ++failures;
        const bool blackProved = focusBuild.blackSamples == 0 &&
            focusBuild.blackSamplesMeasured >= focusBuild.cyclesCompleted &&
            focusBuild.blackSamplesMeasured > 0;
        result(blackProved,
               "no black composed frame was sampled while the player was expected visible; the "
               "peer's own black window was never sampled as the player's picture");
        if (!blackProved) ++failures;
    }

    if (parser.isSet(requireBuildOption) && buildFailureObserved) {
        const bool sampledFailure = waitUntil([&] { return buildFailureTimerSampled; }, 2000);
        const bool stoppedOnFailure = sampledFailure && buildFailureTimerStopped;
        result(stoppedOnFailure,
               "the real failed engine operation stayed visible with stopped elapsed timer and non-animated failure bar");
        if (!stoppedOnFailure) ++failures;
    }

    if (playerController && selection.kind == native::BundleKind::Standard) {
        for (const QString& failure : privateNativeFailures)
            std::fprintf(stderr, "[private-native processing failure] %s\n", qPrintable(failure));
        result(privateNativeFailures.isEmpty(),
               "stale private-native settings caused no processing error during Standard-runtime Quick playback");
        if (!privateNativeFailures.isEmpty()) ++failures;
    }

    const uint64_t sourceEpochBeforeRetry = surface->sourceEpoch();
    playerController->retryPlayback();
    const bool changedSource = waitUntil([&] {
        return surface->sourceEpoch() != sourceEpochBeforeRetry && surface->hasVideo();
    }, 15000);
    result(changedSource, "source change reopened the same real media source without an external player or IPC");
    if (!changedSource) ++failures;
    result(!surface->animeJanaiProcessingObserved(),
           "a reopened Original source does not inherit the prior processing observation");
    if (surface->animeJanaiProcessingObserved()) ++failures;
    const bool acceptedClose = playerController->requestClose();
    const bool stoppedAndHidden = acceptedClose && waitUntil([&] {
        return !playerController->isWindowVisible() && !surface->hasVideo();
    }, 5000);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    delete playerController;
    const bool shutdownCompleted = controllerGuard.isNull() && playerWindow.isNull();
    result(stoppedAndHidden && shutdownCompleted,
           "PlayerController accepted shutdown, stopped playback, and destroyed its Quick window and session");
    if (!stoppedAndHidden || !shutdownCompleted) ++failures;
    QCoreApplication::processEvents();

    if (parser.isSet(captureProcessedRawOption) && captureTripletFailures == 0 && !hasPreset) {
        std::fprintf(stderr,
                     "FAIL --capture-processed-raw was requested but no AnimeJaNai preset was "
                     "supplied, so the diagnostic captured nothing\n");
        ++captureTripletFailures;
    }
    failures += captureTripletFailures;

    if (failures != 0) {
        std::fprintf(stderr, "FAIL AnimeJaNai GUI probe: %d assertion(s) failed\n", failures);
        return 1;
    }
    if (ajiInconclusive) {
        std::fprintf(stderr, "SKIP requested AnimeJaNai proof is inconclusive; exit 77\n");
        return 77;
    }
    if (!hasPreset) {
        std::fprintf(stderr, "PASS playback-only probe; requested AnimeJaNai processing was not tested\n");
        return 0;
    }
    std::fprintf(stderr, "PASS AnimeJaNai proof completed\n");
    return 0;
}
