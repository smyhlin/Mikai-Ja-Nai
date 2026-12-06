#include "backend/UpdateCheck.hpp"
#include "backend/UpdateInstallerScripts.hpp"
#include "CrashLog.hpp"
#include "I18n.hpp"
#include "WindowRaisePolicy.hpp"
#include "pages/MainWindow.hpp"
#include "state/AppearanceStore.hpp"
#include "support/PlaybackLink.hpp"
#include "state/WatchHistory.hpp"
#include "theme/AntialiasedStyle.hpp"
#include "theme/Theme.hpp"
#include "workers/Runner.hpp"

#include <ShellTheme.hpp>
#include <cast/CastDialog.hpp>
#include <cast/ProgressiveEncoder.hpp>
#include <VideoSession.hpp>
#include <MpvHandle.hpp>

#include <backend/Cancellation.hpp>
#include <backend/MikaiClient.hpp>
#include <native/bundle/NativeDiagnostics.hpp>
#include <native/bundle/NativePaths.hpp>
#include <native/bundle/NativeRuntimeSelection.hpp>
#include <native/components/AnimeJanaiRuntimeStore.hpp>
#include <native/components/NativeInstallRecovery.hpp>

#include <QApplication>
#include <QDebug>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QPointer>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSettings>
#include <QSurfaceFormat>
#include <QStringList>
#include <QTimer>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

#include <cstdio>
#include <memory>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#include <shellapi.h>
#endif

namespace {

QStringList launchArguments(int argc, char** argv) {
#ifdef Q_OS_WIN
    // The CRT's narrow argv loses non-ASCII Explorer filenames. Read Windows'
    // actual Unicode command line before QApplication consumes any Qt options.
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (arguments != nullptr) {
        QStringList result;
        result.reserve(count);
        for (int i = 0; i < count; ++i) result.append(QString::fromWCharArray(arguments[i]));
        LocalFree(arguments);
        return result;
    }
#endif
    QStringList result;
    result.reserve(argc);
    for (int i = 0; i < argc; ++i) result.append(QFile::decodeName(argv[i]));
    return result;
}

struct LaunchRequest {
    QString video;
    QString error;
    QString frameTimingLog;
};

LaunchRequest parseLaunchRequest(const QStringList& arguments) {
    LaunchRequest request;
    bool positionalOnly = false;
    bool supplied = false;
    bool frameTimingLogSupplied = false;
    for (qsizetype index = 1; index < arguments.size(); ++index) {
        const QString& argument = arguments[index];
        if (!positionalOnly && argument == QStringLiteral("--")) {
            positionalOnly = true;
            continue;
        }
        QString path;
        if (!positionalOnly && argument == QStringLiteral("--open-video")) {
            if (++index == arguments.size()) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "The --open-video option requires a local file path.");
                return request;
            }
            // Consume exactly one literal argument. A filename that starts with
            // '-' is a filename here, never another application or Qt option.
            path = arguments[index];
        } else if (!positionalOnly && argument == QStringLiteral("--frame-timing-log")) {
            if (frameTimingLogSupplied) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "Specify --frame-timing-log only once.");
                return request;
            }
            if (++index == arguments.size()) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "The --frame-timing-log option requires a file path.");
                return request;
            }
            if (arguments[index].isEmpty()) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "The frame timing log path cannot be empty.");
                return request;
            }
            request.frameTimingLog = QFileInfo(arguments[index]).absoluteFilePath();
            frameTimingLogSupplied = true;
            continue;
        } else if (!positionalOnly && argument.startsWith(QLatin1Char('-'))) {
            request.error = QCoreApplication::translate(
                "CommandLine", "Unknown command-line option: %1").arg(argument);
            return request;
        } else {
            path = argument;
        }
        if (supplied) {
            request.error = QCoreApplication::translate(
                "CommandLine", "Specify only one video file per launch.");
            return request;
        }
        supplied = true;
        if (path.isEmpty()) {
            request.error = QCoreApplication::translate(
                "CommandLine", "The video file path cannot be empty.");
            return request;
        }
        // A stream URL is passed through; anything else is a local path and is
        // made absolute. QUrl::fromUserInput is not usable here: it reads the
        // first segment of "tests/fixtures/clip.mp4" as a host and turns a
        // relative path into "http://tests/...". A written scheme is the only
        // thing that distinguishes the two on a command line.
        // P1-08 (rung 6): a URL is passed through only when its scheme is
        // allowlisted (http/https/file). A single-letter scheme is a Windows
        // drive letter ("C:..."), not a URL scheme. Anything else with a
        // scheme — javascript:, data:, ms-msdt: — is a CLI error, like the
        // other malformed launches above (showLaunchError, exit code 2).
        const QUrl url(path);
        const QString scheme = url.scheme().toLower();
        const bool isDriveLetter =
            scheme.size() == 1 && path.size() > 1 && path.at(1) == QLatin1Char(':');
        if (!scheme.isEmpty() && !isDriveLetter && scheme != QLatin1String("http") &&
            scheme != QLatin1String("https") && scheme != QLatin1String("file") &&
            scheme != QLatin1String("mikai-janai")) {
            request.error = QCoreApplication::translate(
                "CommandLine", "The video URL scheme is not allowed: %1").arg(scheme);
            return request;
        }
        if (scheme == QLatin1String("mikai-janai")) {
            QString linkErr;
            if (!mikai::app::parsePlaybackLink(path, &linkErr).has_value()) {
                request.error = linkErr;
                return request;
            }
            request.video = path.trimmed();
        } else if (scheme == QLatin1String("file")) {
            const QString localPath = url.toLocalFile();
            if (localPath.isEmpty()) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "The video file path cannot be empty.");
                return request;
            }
            request.video = QFileInfo(localPath).absoluteFilePath();
        } else if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
            if (!url.isValid() || url.host().isEmpty()) {
                request.error = QCoreApplication::translate(
                    "CommandLine", "The video file path cannot be empty.");
                return request;
            }
            request.video = url.toString(QUrl::FullyEncoded);
        } else {
            // mpv checks readability asynchronously; a UNC stat could block startup.
            request.video = QFileInfo(path).absoluteFilePath();
        }
    }
    return request;
}

void showLaunchError(const QString& error, QWidget* parent = nullptr) {
    qCritical().noquote() << "mikai: cannot open command-line video:" << error;
    // P2-06: a stack dialog. Both callers pass no parent, so nothing can
    // delete it mid-exec; the heap allocation + manual delete bought nothing.
    QMessageBox message(QMessageBox::Critical,
        QCoreApplication::translate("CommandLine", "Cannot open video"),
        error, QMessageBox::Ok, parent);
    message.setTextFormat(Qt::PlainText);
    message.exec();
}

// Cold runtime selection is the launch's one expensive step: describing the
// packaged module hashes ~100MB, and doing that on the GUI thread is what froze
// the first frames. It runs on a Runner worker, and only the commit - loading
// the one module this process pins - runs on the GUI thread.
//
// A player that opens while this is still hashing must not report a missing
// runtime: the resolution is in flight, `runtimeResolutionPending()` says so,
// and the player's own surface shows the pending line instead of a refusal.
// Nothing here reserves a second core: a commit that arrives from another owner
// resolves to the same module or to a recorded refusal, so a second module can
// never be loaded and a hot swap never happens.
void startRuntimeResolution(mikai::app::Runner& runner, mikai::app::MainWindow* window) {
    if (window == nullptr) return;
    const mplayer::native::ResolutionLease lease = mplayer::native::beginResolution();
    if (!lease) {
        // Another owner already has the one resolution, or a module is pinned.
        // Startup stays quiet rather than competing for it: the recorded
        // selection and the pending line already are the truth.
        return;
    }
    // The window is alive in this frame, but the worker finishes after it may
    // have gone, so every GUI body re-checks its guard before touching it, and
    // the dispatch closure is copied before any of it can disappear.
    const QPointer<mikai::app::MainWindow> target(window);
    runner.run(
        [lease] {
            // Resolution validates installed bytes; it neither loads nor
            // downloads, and it is the only half that hashes.
            return QVariant::fromValue(mplayer::native::resolveStoredRuntime());
        },
        [lease, target](const QVariant& result) {
            // The terminal state is published first, and the resolution is
            // released after it: a waiter asks for the settled outcome, and a
            // stale lease must not be able to clear a newer owner's work.
            const mplayer::native::RuntimeSelection selection = mplayer::native::commitRuntime(
                result.value<mplayer::native::RuntimeSelection>());
            mplayer::native::endResolution(lease);
            if (target.isNull()) return;
            if (selection.loaded) {
                qInfo().noquote() << "mikai: player runtime"
                                  << mplayer::native::runtimeStatusText();
            }
            if (selection.nativeNotApplied) {
                qWarning().noquote() << "mikai: native runtime not applied:" << selection.reason;
            }
            if (selection.restartRequired) {
                qInfo().noquote() << "mikai: runtime choice pending" << selection.reason;
            }
            if (!selection.loaded) {
                qWarning().noquote() << "mikai: mpv runtime unavailable:" << selection.reason;
            }
        },
        [lease, target](const mikai::backend::Failure& failure) {
            // A worker that threw never resolved a module: the runtime is still
            // absent, so the reason is named as one and the resolution ends.
            mplayer::native::endResolution(lease);
            if (target.isNull()) return;
            qWarning().noquote() << "mikai: mpv runtime unavailable:"
                                 << mikai::backend::failureLine(failure);
        });
}

// Recovery can verify large native payloads. It shares the cancellable transfer
// pool, while basic mpv resolution runs independently on the ordinary pool.
// No widget, QPointer or UI state is created or consulted by the worker.
void startNativeMaintenance(mikai::app::Runner& runner, mikai::app::MainWindow* window) {
    if (window == nullptr) return;
    const QPointer<mikai::app::MainWindow> target(window);
    runner.runTransfer(
        [] {
            const auto report = mplayer::native::recoverNativeInstallations();
            QVariantMap result{
                {QStringLiteral("recovered"), report.recovered},
                {QStringLiteral("preserved"), report.preserved},
                {QStringLiteral("errors"), report.errors}};
            if (!report.cancelled &&
                !mikai::backend::WorkCancellationScope::cancellationRequested()) {
                result.insert(QStringLiteral("nativePruned"),
                              mplayer::native::pruneNativeStore().size());
                if (!mikai::backend::WorkCancellationScope::cancellationRequested()) {
                    result.insert(QStringLiteral("updatesPruned"),
                                  mikai::backend::pruneStagedUpdates().size());
                }
            }
            return result;
        },
        [target](const QVariant& value) {
            const QVariantMap result = value.toMap();
            const QStringList recovered = result.value(QStringLiteral("recovered")).toStringList();
            const QStringList preserved = result.value(QStringLiteral("preserved")).toStringList();
            const QStringList errors = result.value(QStringLiteral("errors")).toStringList();
            if (!recovered.isEmpty()) {
                qInfo("mikai: recovered %lld interrupted native installation(s)",
                      static_cast<long long>(recovered.size()));
            }
            if (!preserved.isEmpty()) {
                qWarning("mikai: retained %lld native recovery candidate(s) for inspection",
                         static_cast<long long>(preserved.size()));
            }
            for (const QString& error : errors) {
                qWarning().noquote() << "mikai: native recovery:"
                    << mplayer::native::redactNativeDiagnosticText(error);
            }
            const qlonglong nativePruned = result.value(QStringLiteral("nativePruned")).toLongLong();
            const qlonglong updatesPruned = result.value(QStringLiteral("updatesPruned")).toLongLong();
            if (nativePruned > 0)
                qInfo("mikai: removed %lld abandoned native entries", nativePruned);
            if (updatesPruned > 0)
                qInfo("mikai: pruned %lld stale staged update(s)", updatesPruned);
            if (!target.isNull()) target->setNativeMaintenancePending(false);
        },
        [target](const mikai::backend::Failure& failure) {
            qWarning().noquote() << "mikai: native maintenance:"
                << mplayer::native::redactNativeDiagnosticText(mikai::backend::failureLine(failure));
            if (!target.isNull()) target->setNativeMaintenancePending(false);
        });
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && QByteArrayView(argv[1]) == mplayer::cast::kProgressiveEncoderFlag) {
        int helperArgc = 1;
        char* helperArgv[] = {argv[0], nullptr};
        QCoreApplication helper(helperArgc, helperArgv);
        return mplayer::cast::runProgressiveEncoderHelper();
    }
#ifdef Q_OS_LINUX
    if (argc >= 3 && QByteArrayView(argv[1]) == mikai::backend::kLinuxUpdateHelperFlag) {
        const QStringList arguments = launchArguments(argc, argv);
        int helperArgc = 1;
        char* helperArgv[] = {argv[0], nullptr};
        QCoreApplication helper(helperArgc, helperArgv);
        const auto kind = arguments.at(2) == QLatin1String("tarball")
            ? mikai::backend::InstallKind::LinuxTarball
            : arguments.at(2) == QLatin1String("image") ? mikai::backend::InstallKind::LinuxAppImage
                                                       : mikai::backend::InstallKind::Unknown;
        return mikai::backend::runLinuxUpdateHelper(kind, arguments.mid(3),
                                                   QProcessEnvironment::systemEnvironment());
    }
#endif
    // A build that cannot name itself cannot be told apart from the one it
    // replaced. Printed before a QApplication exists, so it works over ssh and
    // answers "did my update apply" without a session.
    for (int index = 1; index < argc; ++index) {
        const char* argument = argv[index];
        if (argument == nullptr) continue;
        const QByteArrayView flag(argument);
        if (flag == "--") break;
        if (flag == "--open-video") {
            ++index;  // The next argument is a literal media path.
            continue;
        }
        if (flag == "--version" || flag == "-V") {
            std::printf("mikai %s (%s, built %s)\n", MIKAI_PROJECT_VERSION,
                        MIKAI_BUILD_REVISION, MIKAI_BUILD_STAMP);
#ifdef Q_OS_LINUX
            if (argc == 3 && index == 1 && QByteArrayView(argv[2]) == mikai::backend::kLinuxUpdateProtocolFlag)
                std::puts(mikai::backend::kLinuxUpdateReadyProtocol);
#endif
            return 0;
        }
    }
    // Before anything else, so a failure during startup still leaves a trace.
    // The log and any crash report land in the folder this exe runs from.
    mikai::app::installCrashLog();
    const QStringList arguments = launchArguments(argc, argv);
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
    // AA_UseDesktopOpenGL alone does not decide the EGL/GLX context the video
    // widget gets: on a Wayland session Qt still asked EGL for an OpenGL ES
    // context, and mpv then ran its render API on GLES 3.2. Anime4K's chains are
    // desktop GLSL and corrupt colour there (an hq_* chain pulled the red
    // channel from 121 to 51 mean on a test frame) while the same chain is exact
    // on desktop GL. Ask for the desktop context explicitly.
    {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setRenderableType(QSurfaceFormat::OpenGL);
        format.setProfile(QSurfaceFormat::CoreProfile);
        format.setVersion(3, 3);
        QSurfaceFormat::setDefaultFormat(format);
    }
    // The Quick player presents through the same mpv OpenGL render context the
    // surface does. Left to the platform default, the RHI picks D3D11 on Windows
    // and the render API has no GL context to bind, so the API is fixed here:
    // process-wide, and read once when the first Quick window initialises.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    // Only the Basic style is shipped; left to the platform default, a Controls
    // or Dialog fallback asks for a style module the payload does not contain.
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Application file arguments belong to our parser, not QApplication. In
    // particular, a video named "-platform" must never select a Qt plugin.
    // Normal launch and the autorun command supply no application arguments.
    int qtArgc = 1;
    char* qtArgv[] = {argv[0], nullptr};
    QApplication app(qtArgc, qtArgv);
    if (!mplayer::ensureMpvNumericLocale()) {
        qCritical("mikai: cannot set LC_NUMERIC to C; libmpv playback is unavailable");
        return 1;
    }
    // Identity must precede every QSettings/QStandardPaths lookup and native-root cache.
    app.setOrganizationName(QStringLiteral("Mikai"));
    app.setApplicationName(QStringLiteral("Mikai Wrapper"));
    app.setApplicationDisplayName(QStringLiteral("Mikai Ja Nai"));
    app.setApplicationVersion(QStringLiteral("%1 (%2)").arg(QStringLiteral(MIKAI_PROJECT_VERSION),
                                                            QStringLiteral(MIKAI_BUILD_REVISION)));
    qInfo("mikai: build %s (%s, %s)", MIKAI_PROJECT_VERSION, MIKAI_BUILD_REVISION,
          MIKAI_BUILD_STAMP);
    app.setWindowIcon(QIcon(QStringLiteral(":/app/mikai.png")));
    app.setDesktopFileName(QStringLiteral("mikai"));

    // After the identity, which the preference and catalog paths resolve through,
    // and before the runtime selection whose log lines go through these
    // translators. The manager owns them for the life of the application.
    if (!mikai::app::applyInterfaceLanguage(mikai::app::languagePreference())) {
        qWarning("mikai: continuing in English; the requested interface language is unavailable");
    }

    // The sheet styles the controls, but Fusion still paints the combo arrow and
    // the checkbox tick from rasters; the settings pages are made of both, so the
    // small primitives are drawn antialiased instead.
    app.setStyle(new mikai::app::theme::AntialiasedStyle(QStringLiteral("Fusion")));
    mikai::app::theme::applyPalette(mikai::app::currentAppearance());
    mplayer::shell::setAccent(mikai::app::theme::accentColor(mikai::app::currentAppearance()));
    mplayer::shell::setCornerRadius(
        mikai::app::theme::radiusSmall(mikai::app::currentAppearance()));
    app.setStyleSheet(
        mikai::app::theme::buildStylesheet(mikai::app::currentAppearance()));

    const LaunchRequest launch = parseLaunchRequest(arguments);
    if (!launch.error.isEmpty()) {
        showLaunchError(launch.error);
        return 2;
    }

    // The process-wide playback policies are read before any surface exists so
    // every engine is created with them already in place (T-101/T-104): the HDR
    // tone-mapping policy and the native-on-HDR override. The Settings dialog
    // applies changes live later; this is only the startup truth.
    {
        QSettings settings;
        using HdrPolicy = mplayer::VideoSession::HdrToneMappingPolicy;
        const int storedPolicy = settings.value(
            QString::fromLatin1(mplayer::VideoSession::kHdrToneMappingSettingKey),
            static_cast<int>(HdrPolicy::Auto)).toInt();
        switch (storedPolicy) {
            case 1: mplayer::VideoSession::setHdrToneMappingPolicy(HdrPolicy::Stable); break;
            case 2: mplayer::VideoSession::setHdrToneMappingPolicy(HdrPolicy::Vivid); break;
            default: mplayer::VideoSession::setHdrToneMappingPolicy(HdrPolicy::Auto); break;
        }
        mplayer::VideoSession::setAnimeJanaiHdrOverride(
            settings.value(
                QString::fromLatin1(mplayer::VideoSession::kAnimeJanaiHdrOverrideSettingKey),
                false).toBool());
        // The display scaling is read through the same production reader every
        // other consumer uses: the first engine must be created in the mode the
        // viewer saved, not default to Fit and jump once a surface pumps.
        mplayer::VideoSession::setVideoScalePolicy(
            mplayer::videoScalePolicyFromSettings(settings));
        using DebandPreset = mplayer::VideoSession::DebandPreset;
        const int storedDeband = settings.value(
            QString::fromLatin1(mplayer::VideoSession::kDebandPresetSettingKey),
            static_cast<int>(DebandPreset::Off)).toInt();
        if (storedDeband >= static_cast<int>(DebandPreset::Off) &&
            storedDeband <= static_cast<int>(DebandPreset::Strong)) {
            mplayer::VideoSession::setDebandPreset(static_cast<DebandPreset>(storedDeband));
        }
    }
    if (!launch.frameTimingLog.isEmpty()) {
        // P1-08 (rung 6): the parent directory must exist and be writable
        // before the path is handed to the surface. A bad path logs a warning
        // and startup continues without timing logging; it never aborts startup.
        const QFileInfo parentInfo(QFileInfo(launch.frameTimingLog).absolutePath());
        if (!parentInfo.isDir() || !parentInfo.isWritable()) {
            qWarning().noquote() << "mikai: frame timing log disabled: parent directory is "
                                    "missing or not writable:"
                                 << parentInfo.absoluteFilePath();
        } else {
            mplayer::VideoSession::setFrameTimingLogPath(launch.frameTimingLog);
            qInfo().noquote() << "mikai: frame timing log:" << launch.frameTimingLog;
        }
    }

    // After the application object exists (the policy installs an event filter
    // on it) and before any window is shown, so the first window - the shell -
    // already behaves like every window that follows it: a newly opened player,
    // settings or cover arrives above the app's other windows and is usable
    // immediately. The deliberately non-activating windows (the engine build
    // overlay, a parked PiP float) keep their behaviour; see the policy's own
    // exemption list.
    mikai::app::WindowRaisePolicy::install();

    // The drain runs while the event loop is still alive, never after it: the
    // completion shutdownAll() reports is delivered to the GUI thread, so a call
    // made once exec() has returned would queue a callback nothing ever runs.
    // It is therefore requested when the window closes, while the loop is still
    // accepting posted events, and the quit the completion triggers is the quit
    // that ends the loop, so the drain completes *inside* it.
    //
    // The window's own close is what starts this, so the shell's implicit
    // last-window quit is suppressed: Qt::quitOnLastWindowClosed would otherwise
    // tear the loop down with a worker's last task still running, which is the
    // race the drain exists to close.

    // The startup Runner owns no widget and outlives the window it works for, so
    // the cold runtime resolution can still finish after the window is gone
    // without touching anything the window owned. Its pools are the app's last
    // users of the backend client, which is what makes the drain the right place
    // to end the client's life.
    mikai::app::Runner startupRunner;

    app.setQuitOnLastWindowClosed(false);
    QTimer storageQuitGate;
    storageQuitGate.setInterval(100);
    QObject::connect(&storageQuitGate, &QTimer::timeout, &app, [&] {
        if (mplayer::native::animeJanaiRuntimeRelocationInProgress() ||
            mplayer::cast::CastDialog::hasPendingPreparations()) return;
        storageQuitGate.stop();
        app.quit();
    });
    QObject::connect(&app, &QGuiApplication::lastWindowClosed, &app, [&] {
        mplayer::cast::CastDialog::cancelPendingPreparations();
        mikai::app::Runner::shutdownAll([&] {
            if (mplayer::native::animeJanaiRuntimeRelocationInProgress() ||
                mplayer::cast::CastDialog::hasPendingPreparations())
                storageQuitGate.start();
            else
                app.quit();
        });
    });

    {
        mikai::backend::MikaiClient client;
        const auto startupMode = launch.video.isEmpty()
            ? mikai::app::MainWindow::StartupMode::Application
            : mikai::app::MainWindow::StartupMode::FilePlayer;
        mikai::app::MainWindow window(client, startupMode);
        // The initial component scan can finish before recovery. Do not offer
        // missing-component downloads from that transient inventory.
        window.setNativeMaintenancePending(true);
        window.show();
#ifdef Q_OS_LINUX
        QTimer::singleShot(0, &window, &mikai::backend::confirmLinuxUpdateStartup);
#endif
        // After the first paint: the runtime is resolved on a worker rather than
        // blocking show(), and the app is fully usable without a runtime - home,
        // search and settings never touch mpv.
        startRuntimeResolution(startupRunner, &window);
        startNativeMaintenance(startupRunner, &window);
        if (!launch.video.isEmpty()) {
            // Establish the app's resolution lease first, then use the exact
            // picker/drop route. The player's existing wait joins that lease;
            // no synchronous hashing or processing-preset override is added.
            QTimer::singleShot(0, &window, [&window, video = launch.video] {
                if (!window.openMedia(video)) {
                    showLaunchError(QCoreApplication::translate(
                        "CommandLine", "The video player could not be opened."), &window);
                }
            });
        }
        app.exec();
        // The window is still open here only when the loop ended another way, so
        // its own teardown ran before anything a worker may still referenced.
        // Anything the loop left in flight is retired HERE, while the borrowed
        // client and the window are both still alive: shutdownAll's completion is
        // posted to the GUI thread, so a call made after this scope would both
        // answer a client that no longer exists and wait for a loop that has
        // already returned.
        mplayer::cast::CastDialog::cancelPendingPreparations();
        const auto workerDrainDone = std::make_shared<bool>(false);
        mikai::app::Runner::shutdownAll([workerDrainDone] { *workerDrainDone = true; });
        // Runner bounds each worker drain itself. A shorter outer deadline
        // would retire the borrowed client and callback state too early.
        // Media children must also be reaped before QApplication is destroyed.
        while (!*workerDrainDone || mplayer::cast::CastDialog::hasPendingPreparations() ||
               mplayer::native::animeJanaiRuntimeRelocationInProgress()) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(5);
        }
        // Pending history writes belong to the same lifetime: they read state the
        // window owns, so they are flushed before that scope goes.
        mikai::app::WatchHistory::flushHistoryWrites();
        // The client stays alive until it leaves this scope, after every pool has
        // retired.
    }

    return 0;
}
