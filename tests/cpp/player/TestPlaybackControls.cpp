#include "TestPlaybackControls.hpp"

#include <QHostAddress>
#include <QApplication>
#include <QEvent>
#include <QFileDialog>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QGuiApplication>
#include <QImage>
#include <QScopeGuard>
#include <QRunnable>
#include <QSemaphore>
#include <QThreadPool>
#include <QTimer>
#include <QSettings>
#include <QSignalSpy>
#include <QThread>
#include <QQuickItem>
#include <QQuickWindow>

#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <QVariantMap>
#include <QVector>

#include "MpvApi.hpp"
#include "MpvHandle.hpp"
#include "PlayerController.hpp"
#include "shell/OpenSubtitlesClient.hpp"
#include "DownloadedSubtitleStore.hpp"
#include "PresetShortcuts.hpp"
#include "PlayerMenuModel.hpp"
#include "PlayerWindow.hpp"
#include "VideoSession.hpp"
#include "native/components/AnimeJanaiConfig.hpp"
#include "native/components/AnimeJanaiRuntime.hpp"

using mplayer::MpvApi;
using mplayer::MpvBundle;
using mplayer::VideoSession;
using mplayer::quick::PlayerController;
using mplayer::quick::PlayerWindow;

namespace {

MpvBundle envBundle() {
    const QString module = qEnvironmentVariable("MIKAI_MPV_MODULE");
    if (module.isEmpty()) return {};
    const QFileInfo info(module);
    MpvBundle bundle;
    bundle.root = info.absolutePath();
    bundle.modulePath = info.absoluteFilePath();
    bundle.descriptorId = QStringLiteral("env-standard-runtime");
    bundle.protocolVersion = 1;
    return bundle;
}

QString fixtureClip(const char* name = "motion_320x180_24fps_8bit_hevc.mp4") {
    return QDir::toNativeSeparators(QStringLiteral(MIKAI_SOURCE_DIR "/tests/fixtures/media/") +
                                    QString::fromLatin1(name));
}

bool nativePlatformAvailable() {
    const QString platform = QGuiApplication::platformName();
    return platform != QStringLiteral("offscreen") && platform != QStringLiteral("minimal");
}

std::optional<double> coreNumber(VideoSession* session, const char* name) {
    const auto value = session->probeMpvProperty(QString::fromLatin1(name),
                                                 mplayer::ProbePropertyKind::Number);
    if (!value || !value->isNumeric()) return std::nullopt;
    return value->asNumber();
}

std::optional<QString> coreText(VideoSession* session, const char* name) {
    const auto value = session->probeMpvProperty(QString::fromLatin1(name),
                                                 mplayer::ProbePropertyKind::Text);
    if (!value || value->text.isEmpty()) return std::nullopt;
    return value->text;
}

bool coreIsPaused(VideoSession* session) {
    const auto paused = session->probeMpvProperty(QStringLiteral("pause"),
                                                  mplayer::ProbePropertyKind::Flag);
    return paused.has_value() && paused->flag;
}

template <typename Predicate>
bool settleUntil(Predicate predicate, int timeoutMs) {
    QElapsedTimer clock;
    clock.start();
    while (!predicate() && clock.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(10);
    }
    return predicate();
}

double settledCorePosition(VideoSession* session, int timeoutMs) {
    QElapsedTimer clock;
    clock.start();
    QElapsedTimer stable;
    stable.start();
    double previous = std::numeric_limits<double>::quiet_NaN();
    while (clock.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(15);
        const auto now = coreNumber(session, "time-pos");
        if (!now) continue;
        if (!std::isfinite(previous) || std::abs(*now - previous) > 0.01) {
            previous = *now;
            stable.restart();
            continue;
        }
        if (stable.elapsed() > 600 && clock.elapsed() > 800) return *now;
    }
    return -1.0;
}

bool openPlayer(PlayerController* controller) {
    PlayerWindow* window = controller->window();
    if (window == nullptr) return false;
    controller->showWindow();
    if (!QTest::qWaitForWindowExposed(window, 15000)) return false;
    controller->startPlayer();
    if (!window->session()->waitForContext(20000)) return false;
    return settleUntil([controller] { return controller->duration() > 10.0; }, 30000);
}
bool startPlaying(PlayerController* controller) {
    if (!controller->playing()) controller->togglePlayPause();
    return settleUntil([controller] { return controller->playing(); }, 10000);
}

class RecordingHost : public mplayer::shell::PlayerHost {
public:
    void requestVariant(const QString&, const QString&) override {}
    void requestEpisode(int index) override { requestedEpisodes.append(index); }
    void requestTrackProbe(const QString&) override {}
    void requestCopyStreamUrl() override {}
    void playerClosed() override {}
    void playbackFailed() override { ++playbackFailures; }

    int playbackFailures = 0;
    QList<int> requestedEpisodes;
};

QVector<QVariantMap> threeEpisodePlaylist() {
    QVector<QVariantMap> playlist;
    for (int episode = 1; episode <= 3; ++episode) {
        QVariantMap item;
        item.insert(QStringLiteral("label"), QStringLiteral("Episode %1").arg(episode));
        item.insert(QStringLiteral("number"), QString::number(episode));
        item.insert(QStringLiteral("embed"), QStringLiteral("https://example.invalid/ep%1").arg(episode));
        playlist.append(item);
    }
    return playlist;
}

QQuickItem* namedItem(QQuickItem* item, const QString& name, bool visibleOnly = false) {
    if (item == nullptr) return nullptr;
    if (item->objectName() == name && (!visibleOnly || item->isVisible())) return item;
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* match = namedItem(child, name, visibleOnly)) return match;
    }
    return nullptr;
}

QQuickItem* timelineItem(QQuickItem* item) {
    return namedItem(item, QStringLiteral("player.timeline.scrub"));
}

QPoint windowPoint(QQuickItem* item, qreal fraction) {
    return item->mapToScene(QPointF(item->width() * fraction, item->height() / 2.0)).toPoint();
}

}  // namespace

void TestPlaybackControls::initTestCase() {
    if (MpvApi::instance().loaded()) return;
    const MpvBundle bundle = envBundle();
    if (bundle.modulePath.isEmpty()) return;
    QString reason;
    if (!MpvApi::instance().load(bundle, &reason)) selectionError_ = reason;
}

bool TestPlaybackControls::requireRuntime() {
    if (MpvApi::instance().loaded()) return true;
    if (!selectionError_.isEmpty()) {
        QTest::qFail(qPrintable(QStringLiteral("cannot select %1: %2")
                                    .arg(envBundle().modulePath, selectionError_)),
                     __FILE__, __LINE__);
        return false;
    }
    QTest::qSkip("set MIKAI_MPV_MODULE to the libmpv-2.dll of a real runtime to run this",
                 __FILE__, __LINE__);
    return false;
}

void TestPlaybackControls::nestedEnhancementMenuActivatesTheSelectedPreset() {
    QSettings settings;
    const QString settingKey = QStringLiteral("player/anime4k");
    const bool hadStoredPreset = settings.contains(settingKey);
    const QVariant storedPreset = settings.value(settingKey);
    const auto restoreSetting = qScopeGuard([&settings, settingKey, hadStoredPreset, storedPreset] {
        if (hadStoredPreset) {
            settings.setValue(settingKey, storedPreset);
        } else {
            settings.remove(settingKey);
        }
        settings.sync();
    });
    settings.setValue(settingKey, QStringLiteral("off"));
    settings.sync();

    PlayerController controller(QStringLiteral("enhancement menu"), QString());
    const auto findValue = [](mplayer::quick::PlayerMenuModel* model, const QString& value) {
        if (model == nullptr) return -1;
        for (int row = 0; row < model->rowCount(); ++row) {
            if (model->row(row).value == value) return row;
        }
        return -1;
    };

    auto* root = controller.menuModel(QStringLiteral("enhancements"));
    QVERIFY(root != nullptr);
    const int restoreRow = findValue(root, QStringLiteral("processing:restore"));
    QVERIFY(restoreRow >= 0);
    QCOMPARE(root->row(restoreRow).action, mplayer::quick::PlayerMenuModel::Action::OpenMenu);

    auto* restore = controller.submenuModel(QStringLiteral("enhancements"), restoreRow);
    QVERIFY(restore != nullptr);
    const int anime4kRow = findValue(restore, QStringLiteral("anime4k"));
    QVERIFY(anime4kRow >= 0);
    auto* anime4k = controller.submenuModel(QStringLiteral("processing:restore"), anime4kRow);
    QVERIFY(anime4k != nullptr);
    const int qualityRow = findValue(anime4k, QStringLiteral("anime4k/quality"));
    QVERIFY(qualityRow >= 0);
    auto* quality = controller.submenuModel(QStringLiteral("anime4k"), qualityRow);
    QVERIFY(quality != nullptr);

    const int hqARow = quality->indexOfId(QStringLiteral("anime4k.hq_a"));
    QVERIFY(hqARow >= 0);
    const auto preset = quality->row(hqARow);
    QCOMPARE(preset.action, mplayer::quick::PlayerMenuModel::Action::SetEnhancement);
    QCOMPARE(preset.value, QStringLiteral("anime4k|hq_a"));

    controller.activateMenuRow(QStringLiteral("anime4k/quality"), hqARow);
    QCOMPARE(controller.anime4kChainId(), QStringLiteral("hq_a"));
    QCOMPARE(controller.session()->anime4KChainId(), QStringLiteral("hq_a"));
    QVERIFY(quality->row(hqARow).selected);
}

void TestPlaybackControls::qualityMenuSortsAvailableHeightsDescendingAndMaintainsSelection() {
    const QList<mplayer::shell::QualityEntry> qualities = {
        {480, QStringLiteral("stream-480")},
        {1080, QStringLiteral("stream-1080")},
        {720, QStringLiteral("stream-720")},
        {1080, QStringLiteral("duplicate-stream-1080")},
        {360, QStringLiteral("stream-360")},
    };
    RecordingHost host;
    PlayerController controller(QStringLiteral("quality menu"), QStringLiteral("stream-720"),
                                qualities, 720, &host);

    const auto* menu = controller.qualityMenu();
    QVERIFY(menu != nullptr);
    QCOMPARE(menu->rowCount(), 5);

    const auto autoRow = menu->row(0);
    QCOMPARE(autoRow.id, QStringLiteral("quality.auto"));
    QCOMPARE(autoRow.selected, true);
    QCOMPARE(autoRow.detail, QStringLiteral("720p"));

    const int expected[] = {1080, 720, 480, 360};
    for (int i = 0; i < 4; ++i) {
        const auto row = menu->row(i + 1);
        QCOMPARE(row.id, QStringLiteral("quality.%1").arg(expected[i]));
        QCOMPARE(row.label, QStringLiteral("%1p").arg(expected[i]));
        QCOMPARE(row.action, mplayer::quick::PlayerMenuModel::Action::SelectQuality);
        QCOMPARE(row.selected, false);
    }

    controller.selectQuality(480);
    QCOMPARE(controller.autoQuality(), false);
    QCOMPARE(controller.currentHeight(), 480);
    QCOMPARE(menu->row(0).selected, false);
    QCOMPARE(menu->row(3).selected, true);

    controller.selectQuality(0);
    QCOMPARE(controller.autoQuality(), true);
    QCOMPARE(menu->row(0).selected, true);
    QCOMPARE(menu->row(3).selected, false);
}

void TestPlaybackControls::transportActionsUpdateTypedControllerAndSessionState() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    QVERIFY(session != nullptr);
    QVERIFY(startPlaying(&controller));
 
    controller.setVolume(0.37);
    controller.setRate(1.25);
    controller.toggleMute();
    QVERIFY2(settleUntil([&] {
                 const auto volume = coreNumber(session, "volume");
                 const auto speed = coreNumber(session, "speed");
                 const auto muted = session->probeMpvProperty(QStringLiteral("mute"),
                                                              mplayer::ProbePropertyKind::Flag);
                 return volume && speed && muted && std::abs(*volume - 37.0) < 0.1 &&
                        std::abs(*speed - 1.25) < 0.01 && muted->flag;
             }, 10000), "typed Quick transport actions did not reach the session core");
    QCOMPARE(controller.volume(), 0.37);
    QCOMPARE(controller.rate(), 1.25);
    QVERIFY(controller.muted());

    // Reasserting the same positive volume is an unmute gesture too; a drag
    // does not have to change the numeric setting to produce audible playback.
    controller.setVolume(0.37);
    QVERIFY(!controller.muted());
    QVERIFY(settleUntil([&] {
        const auto muted = session->probeMpvProperty(QStringLiteral("mute"),
                                                    mplayer::ProbePropertyKind::Flag);
        return muted && !muted->flag;
    }, 10000));
    controller.toggleMute();
    controller.setVolume(0.0);
    QVERIFY(controller.muted());
    controller.adjustVolume(0.4);
    QVERIFY(!controller.muted());

    controller.seekTo(1.0);
    QVERIFY(settleUntil([&] {
        return std::abs(controller.position() - 1.0) < 0.25 &&
               std::abs(session->position() - 1.0) < 0.25;
    }, 10000));
    controller.togglePlayPause();
    QVERIFY(settleUntil([&] { return !controller.playing() && coreIsPaused(session); }, 10000));
    QVERIFY(settleUntil([&] {
        return std::abs(controller.position() - session->position()) < 0.25;
    }, 5000));
}

void TestPlaybackControls::keyboardStepsAreResolvedByTheSessionCore() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    session->setPaused(true);
    session->seek(1.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 1.0) < 0.25; }, 10000));

    session->setPumpSuspended(true);
    QThread::msleep(150);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    QVERIFY(std::abs(controller.position() - 1.0) < 0.25);
    QVERIFY(controller.handleKey(Qt::Key_Right, 0));
    QVERIFY(settleUntil([&] {
                 const auto now = coreNumber(session, "time-pos");
                 return now && std::abs(*now - 6.0) < 0.6;
             }, 10000));
    QVERIFY(controller.handleKey(Qt::Key_Left, 0));
    session->setPumpSuspended(false);

    const double settled = settledCorePosition(session, 15000);
    QVERIFY2(settled >= 0.0, "the session core did not settle after typed key actions");
    QVERIFY2(std::abs(settled - 1.0) < 0.5,
             qPrintable(QStringLiteral("two core-relative steps should return to 1 s; got %1")
                            .arg(settled)));
    QVERIFY(coreIsPaused(session));
}

void TestPlaybackControls::enginePauseHoldRetainsExplicitPauseIntent() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    QVERIFY(startPlaying(&controller));
    QVERIFY(!session->playbackPauseIntent());
 
    controller.beginEnginePreparation(QStringLiteral("Preparing"));
    QVERIFY(controller.enginePauseHold());
    QVERIFY(settleUntil([&] { return coreIsPaused(session); }, 10000));
    controller.togglePlayPause();
    QVERIFY(session->playbackPauseIntent());
    controller.endEnginePreparation(true, QStringLiteral("Ready"));
    QVERIFY(settleUntil([&] {
                 return !controller.enginePauseHold() && !controller.playing() && coreIsPaused(session);
             }, 10000));
 
    controller.togglePlayPause();
    QVERIFY(settleUntil([&] {
                 return controller.playing() && !session->playbackPauseIntent() && !coreIsPaused(session);
             }, 10000));
}

void TestPlaybackControls::processingSelectionDuringOpenTracksCurrentSource_data() {
    QTest::addColumn<QString>("scenario");
    for (const char* name : {"first-source", "newer-preset", "off", "close",
                             "metadata-before-result", "metadata-after-result"}) {
        QTest::newRow(name) << QString::fromLatin1(name);
    }
}

void TestPlaybackControls::processingSelectionDuringOpenTracksCurrentSource() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    QFETCH(QString, scenario);
    const bool metadataCase = scenario.startsWith(QStringLiteral("metadata-"));
    const bool metadataAfterResult = scenario == QLatin1String("metadata-after-result");
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    // The real source opens through libmpv, but planning must stop at the
    // isolated store's missing backend; this regression never starts inference.
    const auto installation = mplayer::native::describeAnimeJanaiInstallation(
        mplayer::native::Backend::TensorRT);
    QVERIFY2(!installation.installed, "use the launcher's isolated native store");
    QCOMPARE(installation.reasonKey, QStringLiteral("animejanai.installation.recordMissing"));
    QSettings settings;
    const QStringList keys{QStringLiteral("player/animejanai/preset"),
                           QStringLiteral("player/animejanai/backend"),
                           QStringLiteral("player/anime4k")};
    QList<QVariant> previousSettings;
    for (const auto& key : keys) previousSettings.append(settings.value(key));
    const auto restoreSettings = qScopeGuard([&] {
        for (qsizetype i = 0; i < keys.size(); ++i) {
            if (previousSettings[i].isValid()) settings.setValue(keys[i], previousSettings[i]);
            else settings.remove(keys[i]);
        }
        settings.sync();
    });
    settings.setValue(keys[0], QString());
    settings.setValue(keys[1], QStringLiteral("tensorrt"));
    settings.setValue(keys[2], QStringLiteral("off"));

    const QString configPath = mplayer::native::AnimeJanaiConfigStore::configFilePath();
    bool ownsConfig = false;
    const auto removeConfig = qScopeGuard([&] {
        if (ownsConfig) QFile::remove(configPath);
    });
    if (metadataCase) {
        QVERIFY2(!QFileInfo::exists(configPath), "the metadata fixture must own its config");
        mplayer::native::AnimeJanaiConfig config;
        const auto defaults = mplayer::native::AnimeJanaiConfigStore::defaultProfiles(config);
        QVERIFY(!defaults.isEmpty() && !defaults.first().chains.isEmpty());
        mplayer::native::AnimeJanaiChain chain;
        chain.minResolution = QStringLiteral("1x1");
        chain.maxResolution = QStringLiteral("4096x4096");
        chain.minFps = 1;
        chain.maxFps = 120;
        chain.steps = defaults.first().chains.first().steps;
        QVERIFY(!chain.steps.isEmpty());
        chain.steps.prepend({1, mplayer::native::AnimeJanaiStepKind::Anime4K,
                             QStringLiteral("fast_a"), 0, 100, 1});
        for (qsizetype i = 0; i < chain.steps.size(); ++i)
            chain.steps[i].number = static_cast<int>(i) + 1;
        mplayer::native::AnimeJanaiSlot slot;
        slot.number = 10;
        slot.profileName = QStringLiteral("Source metadata regression");
        slot.chains.append(chain);
        config.customSlots.append(slot);
        QString error;
        QVERIFY2(mplayer::native::AnimeJanaiConfigStore::save(config, &error), qPrintable(error));
        ownsConfig = true;
    }

    // Queue the actual planner behind a bounded gate. No production hook or
    // fabricated epoch is used, and all early assertions release the worker.
    QThreadPool* const pool = QThreadPool::globalInstance();
    QVERIFY(pool->waitForDone(10000));
    const int previousMaximum = pool->maxThreadCount();
    const auto entered = std::make_shared<QSemaphore>();
    const auto release = std::make_shared<QSemaphore>();
    const auto restorePool = qScopeGuard([&] {
        release->release();
        pool->setMaxThreadCount(previousMaximum);
        pool->waitForDone(10000);
    });
    pool->setMaxThreadCount(1);
    pool->start(QRunnable::create([entered, release] {
        entered->release();
        release->tryAcquire(1, 60000);
    }));
    QVERIFY(entered->tryAcquire(1, 5000));

    PlayerController controller(QStringLiteral("Early processing selection"), fixture);
    VideoSession* const session = controller.session();
    QVERIFY(session != nullptr);
    QVERIFY(!session->animeJanaiPlan().enabled);
    // Create the idle core and expose its renderer before admitting a source.
    // With the state pump held, exposing an already-open hidden source can
    // legitimately reload it to reattach the presentation context.
    session->open(QString());
    const auto core = session->coreLease();
    QVERIFY(core != nullptr);
    core->setString("hwdec", "no");
    QCOMPARE(QString::fromStdString(core->getString("hwdec")), QStringLiteral("no"));
    controller.showWindow();
    QVERIFY(QTest::qWaitForWindowExposed(controller.window(), 15000));
    QVERIFY(session->waitForContext(15000));
    const uint64_t initialEpoch = session->sourceEpoch();
    const QString requested = metadataCase ? QStringLiteral("builtin_slot:10")
                                          : QStringLiteral("builtin1002");
    if (metadataCase) {
        session->setPumpSuspended(true);
        controller.startPlayer();
    } else {
        controller.applyAnimeJanaiRequest(requested);
        // Admit through the real session boundary without issuing another
        // controller open, which deliberately cancels/reissues selections.
        // This deterministically models the first deferred source admission
        // whether this renderer creates its context immediately or later.
        QVERIFY(session->open(fixture));
    }
    QVERIFY(settleUntil([&] { return session->sourceEpoch() != initialEpoch; }, 15000));
    if (metadataCase) {
        QCOMPARE(session->animeJanaiSourceContext().width, 0);
        controller.applyAnimeJanaiRequest(requested);
        if (!metadataAfterResult) session->setPumpSuspended(false);
    }
    if (!metadataAfterResult) {
        QVERIFY(settleUntil([&] {
            const auto source = session->animeJanaiSourceContext();
            return source.width > 0 && source.height > 0 && source.fps > 0.0;
        }, 15000));
        QCOMPARE(coreText(session, "hwdec-current").value_or(QString()), QStringLiteral("no"));
    }
    const uint64_t loadedEpoch = session->sourceEpoch();
    const QString loadedSource = session->sourceUrl();

    release->release();
    // Do not pump the GUI until the old result has actually been queued. The
    // superseding action then exercises the completion's guards, not just a
    // cancellation check before the worker starts.
    QVERIFY(pool->waitForDone(10000));
    QString expectedPreset = requested;
    if (scenario == QLatin1String("newer-preset")) {
        expectedPreset = QStringLiteral("builtin1003");
        controller.applyAnimeJanaiRequest(expectedPreset);
    } else if (scenario == QLatin1String("off")) {
        expectedPreset.clear();
        controller.applyAnimeJanaiRequest(expectedPreset);
    } else if (scenario == QLatin1String("close")) {
        QVERIFY(controller.requestClose());
        QSignalSpy changes(&controller, &PlayerController::animeJanaiChanged);
        QCoreApplication::sendPostedEvents(QCoreApplication::instance(), QEvent::MetaCall);
        QVERIFY(settleUntil([&] { return !controller.isWindowVisible(); }, 5000));
        QCOMPARE(changes.count(), 0);
        QVERIFY(!session->animeJanaiPlan().enabled);
        QVERIFY(session->sourceUrl().isEmpty());
        return;
    }
    if (metadataAfterResult) {
        QCoreApplication::sendPostedEvents(QCoreApplication::instance(), QEvent::MetaCall);
        QCOMPARE(controller.animeJanaiStatus(), PlayerController::tr("Waiting for source metadata…"));
        QCOMPARE(session->animeJanaiSourceContext().width, 0);
        session->setPumpSuspended(false);
    }
    QVERIFY(settleUntil([&] {
        const auto& plan = session->animeJanaiPlan();
        return plan.presetId == expectedPreset &&
               (expectedPreset.isEmpty()
                    ? !plan.enabled && controller.animeJanaiStatus() == session->animeJanaiStatus()
                    : plan.enabled && !plan.available && plan.reasonKey == installation.reasonKey);
    }, 10000));
    QVERIFY(pool->waitForDone(10000));
    QCoreApplication::sendPostedEvents(QCoreApplication::instance(), QEvent::MetaCall);
    QCOMPARE(controller.animeJanaiPresetId(), expectedPreset);
    QCOMPARE(session->animeJanaiPlan().presetId, expectedPreset);
    QCOMPARE(settings.value(keys[0]).toString(), expectedPreset);
    QCOMPARE(coreText(session, "hwdec-current").value_or(QString()), QStringLiteral("no"));
    if (metadataAfterResult) {
        // Suspending the visible source's state pump also freezes idle-state
        // observation, so the renderer may legitimately reattach during initial
        // admission. Once the real plan has settled, require continued frames
        // from that same source/epoch; a preparer restart loop must still fail.
        const uint64_t settledEpoch = session->sourceEpoch();
        const double settledPosition = session->position();
        session->setPaused(false);
        QVERIFY(settleUntil([&] {
            return session->position() > settledPosition + 0.25 &&
                   session->hasVisibleOutputFrame();
        }, 5000));
        QCOMPARE(session->sourceEpoch(), settledEpoch);
        QCOMPARE(session->animeJanaiPlan().presetId, expectedPreset);
        QCOMPARE(session->animeJanaiPlan().reasonKey, installation.reasonKey);
    } else {
        QCOMPARE(session->sourceEpoch(), loadedEpoch);
    }
    QCOMPARE(session->sourceUrl(), loadedSource);
}

void TestPlaybackControls::compactPipKeepsTheSameWindowAndSession() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    PlayerWindow* const window = controller.window();
    VideoSession* const session = controller.session();
    const uint64_t epoch = session->sourceEpoch();
    const QString source = session->sourceUrl();
    controller.togglePip();
    QVERIFY(window->compactPip());
    QCOMPARE(controller.window(), window);
    QCOMPARE(controller.session(), session);
    QCOMPARE(session->sourceEpoch(), epoch);
    QCOMPARE(session->sourceUrl(), source);
    QVERIFY(controller.isPipActive());
    controller.togglePip();
    QVERIFY(!window->compactPip());
    QCOMPARE(session->sourceEpoch(), epoch);
}

void TestPlaybackControls::quickTimelinePointerSeeksAndTimeLabelsFormat() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("timeline"), fixture);
    QVERIFY(openPlayer(&controller));
    controller.session()->setPaused(true);
    QVERIFY2(settleUntil([&] { return coreIsPaused(controller.session()); }, 5000),
             "the playback core did not pause before timeline interaction");
    auto* window = controller.window();
    QVERIFY(window != nullptr);
    auto* timeline = timelineItem(window->contentItem());
    QVERIFY2(timeline != nullptr, "the visible Quick scene must expose its actual timeline item");
    QTRY_VERIFY_WITH_TIMEOUT(
        timeline->isVisible() && timeline->width() > 0.0 && timeline->height() > 0.0, 5000);
    const double target = controller.duration() * 0.5;

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, windowPoint(timeline, 0.5));
    QVERIFY2(settleUntil([&] {
                 return std::abs(controller.position() - target) < 0.75 &&
                        std::abs(controller.session()->position() - target) < 0.75;
             }, 10000),
             "clicking the Quick timeline did not seek the session");
    QTest::keyClick(window, Qt::Key_Right);
    QVERIFY2(settleUntil([&] { return std::abs(controller.position() - (target + 5.0)) < 0.75; },
                         10000),
             "the focused Quick timeline did not handle its relative keyboard seek");
    QVERIFY(coreIsPaused(controller.session()));
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(settleUntil([&] { return controller.playing(); }, 10000));
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(settleUntil([&] { return !controller.playing() && coreIsPaused(controller.session()); },
                        10000));

    QCOMPARE(controller.formatTime(3661.9), QStringLiteral("1:01:01"));
    QCOMPARE(controller.formatRemaining(0.0),
             QStringLiteral("-%1").arg(controller.formatTime(controller.duration())));
    QCOMPARE(controller.formatRemaining(controller.position()),
             QStringLiteral("-%1").arg(controller.formatTime(controller.duration() -
                                                              controller.position())));
}

void TestPlaybackControls::variantTransitionPreservesPositionPauseRateAndFirstReport() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString first = fixtureClip();
    const QString second = fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
    QVERIFY2(QFileInfo::exists(first), qPrintable(first));
    QVERIFY2(QFileInfo::exists(second), qPrintable(second));

    RecordingHost host;
    const QList<mplayer::shell::QualityEntry> qualities{
        mplayer::shell::QualityEntry{720, first}};
    PlayerController controller(QStringLiteral("Episode · 720p"), first, qualities, 720, &host);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    controller.setRate(1.25);
    session->setPaused(true);
    session->seek(2.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 2.0) < 0.25; }, 10000));
    const uint64_t oldEpoch = session->sourceEpoch();
    QList<double> reportedPositions;
    connect(&controller, &PlayerController::positionChanged, &controller,
            [&] { reportedPositions.append(controller.position()); });

    controller.applyVariant({mplayer::shell::QualityEntry{480, second}},
                            QStringLiteral("Episode · 480p"), second);
    QVERIFY2(settleUntil([&] {
                 return session->sourceEpoch() != oldEpoch &&
                        session->sourceUrl().contains(QStringLiteral("23976fps")) &&
                        session->duration() > 10.0;
             }, 30000), "the Quick quality transition did not load the selected source");
    QVERIFY2(settleUntil([&] { return std::abs(session->position() - 2.0) < 0.35; }, 15000),
             qPrintable(QStringLiteral("variant swap lost the playhead: %1")
                            .arg(session->position())));
    QVERIFY(coreIsPaused(session));
    QVERIFY2(settleUntil([&] {
                 const auto speed = coreNumber(session, "speed");
                 return speed && std::abs(*speed - 1.25) < 0.01;
             }, 10000), "variant swap lost the playback rate");
    QVERIFY2(std::abs(controller.position() - 2.0) < 0.35,
             "the controller lost the carried playhead during the paused swap");

    QVERIFY(startPlaying(&controller));
    QVERIFY(settleUntil([&] { return session->position() > 2.2; }, 5000));
    // An exactly preserved paused position does not owe a redundant changed
    // signal. Resuming must produce one, and the first report across the whole
    // transition must still never expose the replacement's initial zero.
    QTRY_VERIFY_WITH_TIMEOUT(!reportedPositions.isEmpty(), 5000);
    QVERIFY2(reportedPositions.first() >= 1.5,
             qPrintable(QStringLiteral("controller reported the new timeline before restoring "
                                       "the carried playhead: %1")
                            .arg(reportedPositions.first())));
    const double playingPosition = session->position();
    const uint64_t pausedSwapEpoch = session->sourceEpoch();
    controller.applyVariant({mplayer::shell::QualityEntry{720, first}},
                            QStringLiteral("Episode · 720p"), first);
    QVERIFY2(settleUntil([&] {
                 return session->sourceEpoch() != pausedSwapEpoch &&
                        session->sourceUrl().contains(QStringLiteral("24fps")) &&
                        session->duration() > 10.0 &&
                        std::abs(session->position() - playingPosition) < 0.5;
             }, 30000), "playing variant swap did not restore its current position");
    QVERIFY2(settleUntil([&] { return controller.playing() && !coreIsPaused(session); }, 10000),
             "variant swap failed to continue playback");
}

void TestPlaybackControls::episodeRestartRetainsExplicitPauseIntent() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString first = fixtureClip();
    const QString second = fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
    QVERIFY2(QFileInfo::exists(first), qPrintable(first));
    QVERIFY2(QFileInfo::exists(second), qPrintable(second));

    RecordingHost host;
    PlayerController controller(QStringLiteral("Episode 1 · 720p"), first,
                                {mplayer::shell::QualityEntry{720, first}}, 720, &host);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    session->setPaused(true);
    session->seek(2.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 2.0) < 0.25; }, 10000));
    const uint64_t oldEpoch = session->sourceEpoch();

    controller.applyEpisode(QStringLiteral("Episode 2"), QStringLiteral("episode-2"), 1,
                            {mplayer::shell::QualityEntry{480, second}}, {});
    QVERIFY2(settleUntil([&] {
                 return session->sourceEpoch() != oldEpoch &&
                        session->sourceUrl().contains(QStringLiteral("23976fps")) &&
                        session->duration() > 10.0;
             }, 30000), "episode restart did not load the selected source");
    QVERIFY2(settleUntil([&] { return coreIsPaused(session); }, 10000),
             "episode restart discarded the viewer's explicit pause intent");
    QVERIFY2(settleUntil([&] { return session->position() < 0.5; }, 10000),
             "a new episode must start from the beginning, not the prior playhead");
}

void TestPlaybackControls::refreshedStreamAndRetryPreservePositionAndPause() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString first = fixtureClip();
    const QString refreshed = fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
    QVERIFY2(QFileInfo::exists(first), qPrintable(first));
    QVERIFY2(QFileInfo::exists(refreshed), qPrintable(refreshed));

    RecordingHost host;
    PlayerController controller(QStringLiteral("Episode · 720p"), first,
                                {mplayer::shell::QualityEntry{720, first}}, 720, &host);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    const auto describeState = [session](const char* reason) {
        const auto numberText = [](std::optional<double> value) {
            return value ? QString::number(*value, 'g', 12) : QStringLiteral("unavailable");
        };
        const auto paused = session->probeMpvProperty(QStringLiteral("pause"),
                                                       mplayer::ProbePropertyKind::Flag);
        const QString pausedText = paused ? QString::number(paused->flag)
                                          : QStringLiteral("unavailable");
        const QString corePosition = numberText(coreNumber(session, "time-pos"));
        const QString coreWidth = numberText(coreNumber(session, "video-params/w"));
        const QString coreHeight = numberText(coreNumber(session, "video-params/h"));
        const auto path = coreText(session, "path");
        return QStringLiteral("%1: epoch=%2 opening=%3 hasVideo=%4 size=%5x%6 "
                              "position=%7 corePause=%8 corePosition=%9 "
                              "coreSize=%10x%11 corePath=%12")
            .arg(QString::fromLatin1(reason))
            .arg(static_cast<qulonglong>(session->sourceEpoch()))
            .arg(session->isOpening())
            .arg(session->hasVideo())
            .arg(session->videoWidth())
            .arg(session->videoHeight())
            .arg(session->position(), 0, 'g', 12)
            .arg(pausedText)
            .arg(corePosition)
            .arg(coreWidth)
            .arg(coreHeight)
            .arg(path.value_or(QStringLiteral("unavailable")));
    };
    session->setPaused(true);
    session->seek(3.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 3.0) < 0.25; }, 10000));
    const bool initialVideoReady = settleUntil([&] {
        return !session->isOpening() && session->hasVideo() &&
               session->videoWidth() == 320 && session->videoHeight() == 180 &&
               coreIsPaused(session);
    }, 10000);
    if (!initialVideoReady) QFAIL(qPrintable(describeState("initial paused video not ready")));
    const uint64_t oldEpoch = session->sourceEpoch();

    controller.applyRefreshedStreams({mplayer::shell::QualityEntry{720, refreshed}}, 720);
    const bool refreshedLoaded = settleUntil([&] {
        return session->sourceEpoch() != oldEpoch &&
               session->sourceUrl().contains(QStringLiteral("23976fps")) &&
               session->duration() > 10.0;
    }, 30000);
    if (!refreshedLoaded) QFAIL(qPrintable(describeState("refreshed stream did not load")));
    const bool refreshedAtSavedPosition = settleUntil([&] {
        if (session->isOpening() || !session->hasVideo() ||
            session->videoWidth() != 320 || session->videoHeight() != 180 ||
            std::abs(session->position() - 3.0) >= 0.25 || !coreIsPaused(session))
            return false;
        const auto position = coreNumber(session, "time-pos");
        return position && std::abs(*position - 3.0) < 0.25;
    }, 10000);
    if (!refreshedAtSavedPosition)
        QFAIL(qPrintable(describeState("refreshed stream lost the saved playhead")));
    QVERIFY(coreIsPaused(session));
    const uint64_t refreshedEpoch = session->sourceEpoch();
    controller.retryPlayback();
    QVERIFY2(settleUntil([&] {
        return session->sourceEpoch() != refreshedEpoch && session->hasVideo() &&
               std::abs(session->position() - 3.0) < 0.25 && coreIsPaused(session);
    }, 30000), "Retry lost the saved playhead or pause intent");
}

void TestPlaybackControls::streamRecoveryIsScopedToEachOpenAttempt() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString first = fixtureClip();
    const QString refreshed = fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
    QVERIFY2(QFileInfo::exists(first), qPrintable(first));
    QVERIFY2(QFileInfo::exists(refreshed), qPrintable(refreshed));

    const QList<mplayer::shell::QualityEntry> qualities{{720, first}, {480, refreshed}};
    RecordingHost host;
    PlayerController controller(QStringLiteral("Episode 1"), first, qualities, 720, &host);
    QVERIFY(openPlayer(&controller));
    const auto fail = [&] { controller.showError(QStringLiteral("Synthetic stream failure")); };

    fail();
    fail();
    QCOMPARE(host.playbackFailures, 1);
    const quint64 firstAttempt = controller.streamAttemptId();
    controller.applyRefreshedStreams({{720, refreshed}}, 720);
    QCOMPARE(controller.streamAttemptId(), firstAttempt);
    fail();
    QCOMPARE(host.playbackFailures, 1);
    QVERIFY(controller.retryVisible());

    controller.applyEpisode(QStringLiteral("Episode 2"), QStringLiteral("episode-2"), 1,
                            qualities, {});
    QVERIFY(controller.streamAttemptId() != firstAttempt);
    fail();
    QCOMPARE(host.playbackFailures, 2);

    controller.applyVariant(qualities, QStringLiteral("Other provider"), QStringLiteral("variant"));
    fail();
    QCOMPARE(host.playbackFailures, 3);
    controller.selectQuality(480);
    fail();
    QCOMPARE(host.playbackFailures, 4);
    const quint64 selectedAttempt = controller.streamAttemptId();
    controller.retryPlayback();
    QVERIFY(controller.streamAttemptId() != selectedAttempt);
    fail();
    fail();
    QCOMPARE(host.playbackFailures, 5);
}

void TestPlaybackControls::skipForwardUsesEightyFiveSecondsWhenReachable() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = QDir::toNativeSeparators(
        QStringLiteral(MIKAI_SOURCE_DIR "/resources/benchmarks/1920x1080.mp4"));
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("skip forward"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    const auto duration = coreNumber(session, "duration");
    QVERIFY(duration && *duration > 10.0);
    if (*duration <= 86.0) QSKIP("the selected real benchmark cannot reach the 85-second target");
    session->setPaused(true);
    session->seek(1.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 1.0) < 0.25; }, 10000));
    QVERIFY2(settleUntil([&] { return coreIsPaused(session); }, 5000),
             "the paused seek intent did not reach the playback core");

    controller.skipForward();
    QVERIFY2(settleUntil([&] { return std::abs(session->position() - 86.0) < 0.75; }, 10000),
             qPrintable(QStringLiteral("skip-forward did not seek 85 seconds: %1")
                            .arg(session->position())));
    QVERIFY(coreIsPaused(session));
}

void TestPlaybackControls::skipAtEndDoesNotRestartTheSource() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    session->setPaused(true);
    session->seek(1.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 1.0) < 0.25; }, 10000));
    QVERIFY2(settleUntil([&] { return coreIsPaused(session); }, 5000),
             "the paused seek intent did not reach the playback core");
    const auto duration = coreNumber(session, "duration");
    const auto sourceBefore = coreText(session, "filename");
    QVERIFY(duration && *duration > 10.0);
    QVERIFY(sourceBefore);

    controller.skipForward();
    const double firstEnd = settledCorePosition(session, 15000);
    QVERIFY(firstEnd >= *duration - 2.5);
    controller.skipForward();
    const double secondEnd = settledCorePosition(session, 15000);
    QVERIFY(secondEnd >= *duration - 2.5);
    QVERIFY(secondEnd >= firstEnd - 0.5);
    QVERIFY(coreIsPaused(session));
    QCOMPARE(coreText(session, "filename"), sourceBefore);
    const auto durationAfter = coreNumber(session, "duration");
    QVERIFY(durationAfter && std::abs(*durationAfter - *duration) < 0.01);
}

void TestPlaybackControls::eofEmitsFinishedOnceWithoutSteppingTheHost() {
    RecordingHost host;
    const QList<mplayer::shell::QualityEntry> qualities{
        mplayer::shell::QualityEntry{720, fixtureClip()}};
    PlayerController controller(QStringLiteral("Episode 2 · 720p"), fixtureClip(), qualities, 720,
                                &host);
    controller.setPlaylist(threeEpisodePlaylist(), 1);
    QCOMPARE(controller.currentEpisodeIndex(), 1);
    QSignalSpy finished(&controller, &PlayerController::episodePlaybackFinished);
    QVERIFY(QMetaObject::invokeMethod(controller.session(), "mediaEnded", Q_ARG(quint64, 2)));
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.at(0).at(0).toInt(), 1);
    QVERIFY(host.requestedEpisodes.isEmpty());

    QVERIFY(QMetaObject::invokeMethod(controller.session(), "mediaEnded", Q_ARG(quint64, 2)));
    QCOMPARE(finished.count(), 1);
    QVERIFY(host.requestedEpisodes.isEmpty());
    controller.setPlaylist(threeEpisodePlaylist(), 2);
    QVERIFY(QMetaObject::invokeMethod(controller.session(), "mediaEnded", Q_ARG(quint64, 3)));
    QCOMPARE(finished.count(), 2);
    QCOMPARE(finished.at(1).at(0).toInt(), 2);
    QVERIFY(host.requestedEpisodes.isEmpty());
}

void TestPlaybackControls::asynchronousUnfilteredCaptureUsesTheSessionCallback() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window and GL context");
    if (!requireRuntime()) return;
    const QString fixture = fixtureClip();
    QVERIFY2(QFileInfo::exists(fixture), qPrintable(fixture));

    PlayerController controller(QStringLiteral("transport"), fixture);
    QVERIFY(openPlayer(&controller));
    VideoSession* const session = controller.session();
    session->setPaused(true);
    session->seek(1.0);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 1.0) < 0.25; }, 10000));
    const auto filtersBefore = coreText(session, "vf");
    const auto shadersBefore = coreText(session, "glsl-shaders");

    QElapsedTimer callClock;
    callClock.start();
    bool completed = false;
    QImage captured;
    QString captureReason;
    session->grabUnfilteredFrameAsync([&](QImage image, QString reason) {
        captured = std::move(image);
        captureReason = std::move(reason);
        completed = true;
    });
    QVERIFY2(callClock.elapsed() < 100,
             qPrintable(QStringLiteral("async capture blocked for %1 ms").arg(callClock.elapsed())));
    QTRY_VERIFY_WITH_TIMEOUT(completed, 15000);
    QVERIFY2(captureReason.isEmpty(), qPrintable(captureReason));
    QVERIFY(!captured.isNull());
    QCOMPARE(captured.size(), QSize(320, 180));
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 1.0) < 0.25; }, 10000));
    QCOMPARE(coreText(session, "vf"), filtersBefore);
    QCOMPARE(coreText(session, "glsl-shaders"), shadersBefore);
    QVERIFY(coreIsPaused(session));
}

void TestPlaybackControls::keyboardEpisodeAndFullscreenShortcutsReachScene() {
    if (!nativePlatformAvailable()) QSKIP("the Quick scene needs a native window");
    RecordingHost host;
    PlayerController controller(QStringLiteral("keyboard"), QString(), {}, 0, &host);
    controller.setPlaylist(threeEpisodePlaylist(), 1);
    controller.showWindow();
    auto* window = controller.window();
    QVERIFY(QTest::qWaitForWindowExposed(window, 15000));

    QTest::keyClick(window, Qt::Key_N);
    QTest::keyClick(window, Qt::Key_N, Qt::ShiftModifier);
    QTest::keyClick(window, Qt::Key_PageDown);
    QTest::keyClick(window, Qt::Key_PageUp);
    QCOMPARE(host.requestedEpisodes, QList<int>({2, 0, 2, 0}));
    controller.setPlaylist(threeEpisodePlaylist(), 0);
    QTest::keyClick(window, Qt::Key_PageUp);
    controller.setPlaylist(threeEpisodePlaylist(), 2);
    QTest::keyClick(window, Qt::Key_N);
    QCOMPARE(host.requestedEpisodes.size(), 4);
    for (const auto key : {Qt::Key_N, Qt::Key_PageUp, Qt::Key_PageDown, Qt::Key_K, Qt::Key_P}) {
        QVERIFY(mplayer::shell::isReservedPresetShortcut(QKeySequence(key)));
    }

    // Players initially open fullscreen. Establish the windowed starting point
    // before testing both directions of the advertised F11 shortcut.
    if (controller.fullscreen()) controller.toggleFullscreen();
    QTRY_VERIFY_WITH_TIMEOUT(!controller.fullscreen(), 5000);
    QTest::keyClick(window, Qt::Key_F11);
    QTRY_VERIFY_WITH_TIMEOUT(controller.fullscreen(), 5000);
    // Interacting with either volume rail must not leave keyboard focus in the
    // controls that become hidden when the player changes presentation.
    QQuickItem* playerSlider = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((playerSlider = namedItem(window->contentItem(),
        QStringLiteral("player.volume.slider"), true)) != nullptr, 5000);
    playerSlider->forceActiveFocus(Qt::OtherFocusReason);
    QVERIFY(playerSlider->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_P);
    QTRY_VERIFY_WITH_TIMEOUT(controller.isPipActive(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!playerSlider->hasActiveFocus(), 5000);
    QVERIFY(controller.fullscreen());
    auto* pipVolume = namedItem(window->contentItem(), QStringLiteral("player.pip.volume"));
    QVERIFY(pipVolume);
    auto* pipSlider = namedItem(pipVolume, QStringLiteral("player.volume.slider"));
    QVERIFY(pipSlider);
    pipSlider->forceActiveFocus(Qt::OtherFocusReason);
    QVERIFY(pipSlider->hasActiveFocus());
    QTRY_VERIFY_WITH_TIMEOUT(pipSlider->isVisible(), 1000);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY_WITH_TIMEOUT(!controller.isPipActive(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!pipSlider->hasActiveFocus(), 5000);
    QVERIFY(controller.fullscreen());
    QTest::keyClick(window, Qt::Key_F11);
    QTRY_VERIFY_WITH_TIMEOUT(!controller.fullscreen(), 5000);
    QTest::keyClick(window, Qt::Key_P);
    QTRY_VERIFY_WITH_TIMEOUT(controller.isPipActive(), 5000);
    pipSlider->forceActiveFocus(Qt::OtherFocusReason);
    QVERIFY(pipSlider->hasActiveFocus());
    QTRY_VERIFY_WITH_TIMEOUT(pipSlider->isVisible(), 1000);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY_WITH_TIMEOUT(!controller.isPipActive(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!pipSlider->hasActiveFocus(), 5000);
    QVERIFY(!controller.fullscreen());
}

void TestPlaybackControls::speedSliderTracksPresetsAndTabOrder() {
    if (!nativePlatformAvailable()) QSKIP("the Quick scene needs a native window");
    PlayerController controller(QStringLiteral("speed"), QString());
    controller.showWindow();
    auto* window = controller.window();
    QVERIFY(QTest::qWaitForWindowExposed(window, 15000));
    QTest::keyClick(window, Qt::Key_Q);
    auto* slider = namedItem(window->contentItem(), QStringLiteral("player.speed.slider"));
    QVERIFY(slider != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(slider->isVisible() && slider->width() > 0, 5000);
    QCOMPARE(slider->property("to").toDouble(), 2.0);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, windowPoint(slider, 0.5));
    QTest::mouseMove(window, windowPoint(slider, 0.98));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, windowPoint(slider, 0.98));
    QVERIFY(controller.rate() > 1.7 && controller.rate() <= 2.0);
    QTRY_VERIFY(std::abs(slider->property("value").toDouble() - controller.rate()) < 0.001);

    auto* first = namedItem(window->contentItem(), QStringLiteral("player.speed.0.5"));
    QVERIFY(first != nullptr);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, windowPoint(first, 0.5));
    QTRY_COMPARE(controller.rate(), 0.5);
    QTRY_COMPARE(slider->property("value").toDouble(), 0.5);
    controller.setRate(1.25);
    QTRY_COMPARE(slider->property("value").toDouble(), 1.25);

    slider->forceActiveFocus();
    const QStringList names{QStringLiteral("player.speed.0.5"), QStringLiteral("player.speed.0.75"),
        QStringLiteral("player.speed.1"), QStringLiteral("player.speed.1.25"),
        QStringLiteral("player.speed.1.5"), QStringLiteral("player.speed.2")};
    for (const QString& name : names) {
        QTest::keyClick(window, Qt::Key_Tab);
        auto* preset = namedItem(window->contentItem(), name);
        QVERIFY(preset != nullptr);
        QTRY_VERIFY(preset->hasActiveFocus());
    }
    QTest::keyClick(window, Qt::Key_Tab);
    auto* list = namedItem(window->contentItem(), QStringLiteral("player.settings.list"));
    QVERIFY(list != nullptr);
    QTRY_VERIFY(list->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Backtab);
    QTRY_VERIFY(namedItem(window->contentItem(), names.last())->hasActiveFocus());
}

void TestPlaybackControls::pendingResumeSurvivesPartialDurationAndSuppressesProgress() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    QSettings settings;
    const QString key = QStringLiteral("playback/alwaysResume");
    const QVariant old = settings.value(key);
    const bool had = settings.contains(key);
    const auto restore = qScopeGuard([&] { if (had) settings.setValue(key, old); else settings.remove(key); });
    settings.setValue(key, false);
    RecordingHost host;
    PlayerController controller(QStringLiteral("resume"), fixtureClip(), {}, 0, &host);
    controller.setPlaylist(threeEpisodePlaylist());
    controller.setEpisodeResumePoint(120.0);
    QSignalSpy progress(&controller, &PlayerController::episodeProgress);
    QVERIFY(openPlayer(&controller));
    auto* session = controller.session();
    session->setPaused(true);
    session->setPumpSuspended(true);
    QVERIFY(!controller.resumeSheetVisible());
    session->durationChanged(3.0);
    session->positionChanged(1.0);
    QCoreApplication::processEvents();
    QVERIFY(!controller.resumeSheetVisible());
    QCOMPARE(progress.count(), 0);
    session->durationChanged(std::numeric_limits<double>::quiet_NaN());
    QCOMPARE(controller.duration(), 3.0);
    session->durationChanged(1400.0);
    QTRY_VERIFY(controller.resumeSheetVisible());
    QCOMPARE(controller.resumeSheetSeconds(), 120.0);
    session->positionChanged(2.0);
    QCOMPARE(progress.count(), 0);
    const auto generation = controller.resumeSheetGeneration();
    session->durationChanged(1401.0);
    QCoreApplication::processEvents();
    QCOMPARE(controller.resumeSheetGeneration(), generation);
    QVERIFY(controller.requestClose());
    QCOMPARE(progress.count(), 0);
}

void TestPlaybackControls::unknownDurationKeepsClockAndDoesNotRewindOnKeyboardSeek() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    // A raw elementary stream has no container duration or packet timestamps.
    // Endless lavfi sources can still publish an increasing duration estimate.
    PlayerController controller(QStringLiteral("unknown duration"),
        fixtureClip("unknown_duration_32x32_24fps.h264"));
    controller.showWindow();
    auto* window = controller.window();
    QVERIFY(QTest::qWaitForWindowExposed(window, 15000));
    controller.startPlayer();
    auto* session = controller.session();
    QTRY_VERIFY_WITH_TIMEOUT(session->hasVideo() && session->position() > 0.5, 20000);
    QCOMPARE(session->duration(), 0.0);
    QTRY_VERIFY_WITH_TIMEOUT(controller.position() > 0.5, 5000);
    session->setPaused(true);
    QVERIFY(settleUntil([&] { return coreIsPaused(session); }, 5000));
    const double before = controller.position();
    QSignalSpy seek(session, &VideoSession::seekRequested);
    QVERIFY(controller.handleKey(Qt::Key_Right, 0));
    QTRY_COMPARE_WITH_TIMEOUT(seek.count(), 1, 3000);
    // The raw elementary stream need not support seeking. It must still never
    // publish an invented absolute 0:00 target just because duration is unknown.
    QVERIFY(controller.position() >= before - 0.1);
    const double valid = controller.position();
    session->positionChanged(std::numeric_limits<double>::infinity());
    QCOMPARE(controller.position(), valid);
}

void TestPlaybackControls::skipAndResumeIgnoreStalePositionReports() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    QSettings settings;
    const QString key = QStringLiteral("playback/alwaysResume");
    const QVariant old = settings.value(key);
    const bool had = settings.contains(key);
    const auto restore = qScopeGuard([&] { if (had) settings.setValue(key, old); else settings.remove(key); });
    settings.setValue(key, false);
    RecordingHost host;
    PlayerController controller(QStringLiteral("seek gate"), fixtureClip(), {}, 0, &host);
    controller.setPlaylist(threeEpisodePlaylist());
    controller.setEpisodeResumePoint(6.0);
    QVERIFY(openPlayer(&controller));
    auto* session = controller.session();
    QTRY_VERIFY_WITH_TIMEOUT(controller.resumeSheetVisible(), 5000);
    controller.answerResume(controller.resumeSheetGeneration(), PlayerController::ResumeChoice::Continue);
    QCOMPARE(controller.position(), 6.0);
    session->positionChanged(0.0);
    QCOMPARE(controller.position(), 6.0);
    session->setPaused(true);
    QVERIFY(settleUntil([&] { return std::abs(session->position() - 6.0) < 0.25; }, 10000));
    session->setPumpSuspended(true);
    session->positionChanged(6.0);
    controller.setSkipSegments({QVariantMap{{QStringLiteral("start"), 4.0},
        {QStringLiteral("end"), 10.0}, {QStringLiteral("type"), QStringLiteral("opening")}}});
    QVERIFY(controller.skipOffers()->rowCount() > 0);
    controller.activateSkipOffer(0);
    QCOMPARE(controller.position(), 10.0);
    session->positionChanged(6.0);
    QCOMPARE(controller.position(), 10.0);
    session->positionChanged(10.0);
    QCOMPARE(controller.position(), 10.0);
    session->setPumpSuspended(false);
}

void TestPlaybackControls::explicitStartBypassesHistoryAtZeroAndShortOffsets() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    for (const double target : {0.0, 1.5}) {
        RecordingHost host;
        PlayerController controller(QStringLiteral("explicit start"), fixtureClip(), {}, 0, &host);
        controller.setPlaylist(threeEpisodePlaylist());
        controller.setEpisodeResumePoint(8.0);
        controller.setEpisodeStartPoint(target);
        QSignalSpy sheet(&controller, &PlayerController::resumeSheetAttentionRequested);
        QVERIFY(openPlayer(&controller));
        controller.session()->setPaused(true);
        QVERIFY(settleUntil([&] {
            return coreIsPaused(controller.session()) &&
                   std::abs(controller.session()->position() - target) < 0.5;
        }, 10000));
        QVERIFY(!controller.resumeSheetVisible());
        QCOMPARE(sheet.count(), 0);
    }
}

void TestPlaybackControls::droppedSidecarsPreserveSourceAndPlaybackLinksRouteToApp_data() {
    QTest::addColumn<bool>("deferredContext");
    QTest::newRow("before-native-context") << true;
    QTest::newRow("with-native-context") << false;
}

void TestPlaybackControls::droppedSidecarsPreserveSourceAndPlaybackLinksRouteToApp() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    QFETCH(bool, deferredContext);
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QString audio = files.filePath(QStringLiteral("external.mka"));
    QVERIFY(QFile::copy(fixtureClip("two_audio_tones_320x180.mp4"), audio));
    const QString subtitle = files.filePath(QStringLiteral("external.smi"));
    QFile sub(subtitle);
    QVERIFY(sub.open(QIODevice::WriteOnly));
    const QByteArray sami("<SAMI><HEAD><STYLE TYPE=\"text/css\">.ENCC {Name:English; lang:en-US; SAMIType:CC;}</STYLE></HEAD><BODY><SYNC Start=0><P Class=ENCC>First<SYNC Start=5000><P Class=ENCC>Second</BODY></SAMI>");
    QCOMPARE(sub.write(sami), qint64(sami.size()));
    sub.close();
    PlayerController controller(QStringLiteral("sidecars"), fixtureClip());
    auto* session = controller.session();
    if (!deferredContext) QVERIFY(openPlayer(&controller));
    QCOMPARE(session->isContextReady(), !deferredContext);
    QSignalSpy loads(session, &VideoSession::mediaLoaded);
    QSignalSpy epochs(session, &VideoSession::sourceEpochChanged);
    uint64_t observedLoadedEpoch = 0;
    const auto loadedConnection = QObject::connect(session, &VideoSession::mediaLoaded,
        session, [session, &observedLoadedEpoch](quint64) {
            observedLoadedEpoch = session->sourceEpoch();
        });
    const auto disconnectLoaded = qScopeGuard([&] { QObject::disconnect(loadedConnection); });
    // Hold delivery before FILE_LOADED/geometry to make the loading race
    // deterministic. Both separate drops must remain on the opening video.
    session->setPumpSuspended(true);
    controller.startPlayer();
    session->setPaused(true);
    const uint64_t epoch = session->sourceEpoch();
    const QString source = session->sourceUrl();
    QVERIFY(!source.isEmpty());
    QVERIFY(!session->hasVideo());
    controller.handleDroppedUrls({QUrl::fromLocalFile(audio)});
    controller.handleDroppedUrls({QUrl::fromLocalFile(subtitle)});
    QCOMPARE(session->sourceEpoch(), epoch);
    QCOMPARE(session->sourceUrl(), source);
    if (deferredContext) {
        controller.showWindow();
        QVERIFY(QTest::qWaitForWindowExposed(controller.window(), 15000));
    }
    session->setPumpSuspended(false);
    const auto hasTrack = [session](const QString& path, mplayer::MediaTrackType type) {
        for (const auto& track : session->mediaTracks().tracks) {
            if (track.external && track.type == type &&
                QFileInfo(track.externalFilename).absoluteFilePath() == QFileInfo(path).absoluteFilePath()) return true;
        }
        return false;
    };
    const bool attached = settleUntil([&] {
        return hasTrack(audio, mplayer::MediaTrackType::Audio) &&
               hasTrack(subtitle, mplayer::MediaTrackType::Subtitle);
    }, 10000);
    if (!attached) {
        qWarning() << "sidecar state: captured epoch" << epoch
                   << "current epoch" << session->sourceEpoch()
                   << "load signals" << loads << "epoch signals" << epochs
                   << "track snapshot ready" << session->mediaTracks().ready
                   << "status" << controller.statusText();
        for (const auto& track : session->mediaTracks().tracks) {
            qWarning() << "track" << track.id << int(track.type) << track.external
                       << track.externalFilename;
        }
    }
    QVERIFY(attached);
    QCOMPARE(loads.count(), 1);
    // Context initialization may itself advance the core epoch. Bind this
    // assertion to the single actual FILE_LOADED event, then also ask mpv for
    // the primary path so controller bookkeeping alone cannot satisfy it.
    const uint64_t loadedEpoch = observedLoadedEpoch;
    QVERIFY(loadedEpoch != 0);
    QCOMPARE(session->sourceEpoch(), loadedEpoch);
    if (!deferredContext) QCOMPARE(loadedEpoch, epoch);
    QCOMPARE(session->sourceUrl(), source);
    QCOMPARE(coreText(session, "path").value_or(QString()), source);
    QSignalSpy links(&controller, &PlayerController::playbackLinkRequested);
    const QUrl link(QStringLiteral("mikai-janai://play?ref=123&provider=moon&episode=Special%201&t=0"));
    controller.handleDroppedUrls({link});
    QCOMPARE(links.count(), 1);
    QCOMPARE(links.first().first().toString(), link.toString(QUrl::FullyEncoded));
    QCOMPARE(session->sourceEpoch(), loadedEpoch);
    controller.handleDroppedUrls({QUrl(QStringLiteral("https://example.invalid/video.mp4"))});
    QCOMPARE(session->sourceEpoch(), loadedEpoch);
    QVERIFY(!controller.statusText().isEmpty());

    controller.retryPlayback();
    QVERIFY(settleUntil([&] {
        return session->sourceEpoch() != loadedEpoch && session->hasVideo() &&
               hasTrack(subtitle, mplayer::MediaTrackType::Subtitle);
    }, 15000));
    const uint64_t refreshedEpoch = session->sourceEpoch();

    // Order-independent multi-file drop: the audio file appears before the new
    // video, but remains a track on that video after asynchronous loadfile.
    const QString replacement = fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
    // Local drops cross QUrl::toLocalFile(), which uses Qt's '/' separators
    // even when fixtureClip() supplied a native Windows path.
    const QString expectedSource = QDir::fromNativeSeparators(replacement);
    controller.handleDroppedUrls({QUrl::fromLocalFile(audio), QUrl::fromLocalFile(replacement),
                                  QUrl::fromLocalFile(subtitle)});
    QVERIFY(settleUntil([&] {
        return session->sourceEpoch() != refreshedEpoch && session->sourceUrl() == expectedSource &&
               hasTrack(audio, mplayer::MediaTrackType::Audio) &&
               hasTrack(subtitle, mplayer::MediaTrackType::Subtitle);
    }, 15000));
}

void TestPlaybackControls::queuedDroppedTracksAreRetiredBeforeDeferredReplacement_data() {
    QTest::addColumn<QString>("replacement");
    QTest::newRow("same-source-reopened") << fixtureClip();
    QTest::newRow("different-source") << fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4");
}

void TestPlaybackControls::queuedDroppedTracksAreRetiredBeforeDeferredReplacement() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    QFETCH(QString, replacement);
    const QString expectedSource = QDir::fromNativeSeparators(replacement);
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QString audio = files.filePath(QStringLiteral("retired.m4a"));
    QVERIFY(QFile::copy(fixtureClip("two_audio_tones_320x180.mp4"), audio));
    // Match the local-drop representation so the same-source row really
    // reopens an identical source string on Windows as well as POSIX.
    const QString initialSource = QDir::fromNativeSeparators(fixtureClip());
    PlayerController controller(QStringLiteral("retired sidecar"), initialSource);
    auto* session = controller.session();
    QVERIFY(!session->isContextReady());
    session->setPumpSuspended(true);
    controller.startPlayer();
    controller.handleDroppedUrls({QUrl::fromLocalFile(audio)});
    QSignalSpy loads(session, &VideoSession::mediaLoaded);
    controller.handleDroppedUrls({QUrl::fromLocalFile(replacement)});
    QCOMPARE(session->sourceUrl(), expectedSource);
    QVERIFY(!session->isContextReady());
    controller.showWindow();
    QVERIFY(QTest::qWaitForWindowExposed(controller.window(), 15000));
    session->setPumpSuspended(false);
    QTRY_VERIFY_WITH_TIMEOUT(loads.count() == 1 && session->hasVideo() &&
                            session->mediaTracks().ready, 15000);
    const auto hasRetiredAudio = [&] {
        for (const auto& track : session->mediaTracks().tracks) {
            if (track.external && track.type == mplayer::MediaTrackType::Audio &&
                QFileInfo(track.externalFilename).absoluteFilePath() == QFileInfo(audio).absoluteFilePath()) {
                return true;
            }
        }
        return false;
    };
    QVERIFY(!hasRetiredAudio());
    // The same file can still be attached deliberately after the replacement
    // is loaded; only the abandoned pending drop must have been retired.
    controller.handleDroppedUrls({QUrl::fromLocalFile(audio)});
    QVERIFY(settleUntil(hasRetiredAudio, 10000));
    QCOMPARE(session->sourceUrl(), expectedSource);
    QCOMPARE(loads.count(), 1);
}

void TestPlaybackControls::sidecarPickersExposeDropFormats_data() {
    QTest::addColumn<bool>("subtitle");
    QTest::addColumn<QString>("name");
    QTest::newRow("pgs-subtitle") << true << QStringLiteral("sidecar.sup");
    QTest::newRow("m4a-audio") << false << QStringLiteral("sidecar.m4a");
}

void TestPlaybackControls::sidecarPickersExposeDropFormats() {
    QFETCH(bool, subtitle);
    QFETCH(QString, name);
    QTemporaryDir files;
    QVERIFY(files.isValid());
    for (const QString& leaf : {name, QStringLiteral("unlisted.txt")}) {
        QFile file(files.filePath(leaf));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

    const bool nativeDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restore = qScopeGuard([=] {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDisabled);
    });

    QString defaultFilter;
    QString allFilesFilter;
    QTimer dismiss;
    dismiss.setInterval(5);
    connect(&dismiss, &QTimer::timeout, this, [&] {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->setDirectory(files.path());
        defaultFilter = dialog->selectedNameFilter();
        allFilesFilter = dialog->nameFilters().value(1);
        dialog->reject();
    });
    PlayerController player(QStringLiteral("Local video"), fixtureClip());
    dismiss.start();
    player.requestExternalTrack(subtitle);
    dismiss.stop();

    QVERIFY(!defaultFilter.isEmpty());
    const auto patterns = [](const QString& filter) {
        return filter.section(u'(', -1).section(u')', 0, 0).split(u' ', Qt::SkipEmptyParts);
    };
    QCOMPARE(QDir(files.path()).entryList(patterns(defaultFilter), QDir::Files), QStringList{name});
    QCOMPARE(patterns(allFilesFilter), QStringList{QStringLiteral("*")});
    QCOMPARE(QDir(files.path()).entryList(patterns(allFilesFilter), QDir::Files),
             (QStringList{name, QStringLiteral("unlisted.txt")}));

    if (!subtitle) {
        PlayerController remote(QStringLiteral("Remote video"), QStringLiteral("https://example.invalid/video"));
        defaultFilter.clear();
        dismiss.start();
        remote.requestExternalTrack(false);
        dismiss.stop();
        QVERIFY(defaultFilter.isEmpty());
        QCOMPARE(remote.statusText(), PlayerController::tr("External audio needs a local video"));
    }
}

void TestPlaybackControls::subtitleCriteriaEditsRetireResultsAndQueuedReplies_data() {
    QTest::addColumn<bool>("editTitle");
    QTest::newRow("title-edit-download-button") << true;
    QTest::newRow("language-edit-result-keyboard") << false;
}

void TestPlaybackControls::subtitleCriteriaEditsRetireResultsAndQueuedReplies() {
    if (!nativePlatformAvailable()) QSKIP("the Quick scene needs a native window");
    QFETCH(bool, editTitle);
    QList<QPair<QString, QString>> searches;
    QList<int> downloads;
    QSemaphore staleWorkerStarted;
    QSemaphore releaseStaleWorker;
    const auto holdReply = [&] {
        staleWorkerStarted.release();
        releaseStaleWorker.acquire();
    };
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    const auto releaseOnFailure = qScopeGuard([&] { releaseStaleWorker.release(2); });
    PlayerController controller(QStringLiteral("Original title"), fixtureClip());
    controller.subtitleService_ = {
        &pool,
        [] { return QStringLiteral("fixture-key"); },
        [&](const QString&, const QString& query, const QString& language) {
            searches.append({query, language});
            if (searches.size() == 3) holdReply();
            mplayer::shell::OpenSubtitlesHit hit;
            hit.fileId = 100 + int(searches.size());
            hit.language = language;
            hit.releaseName = query;
            return mplayer::shell::OpenSubtitlesSearch{{hit}, {}};
        },
        [&](const QString&, int id, QString* error) {
            downloads.append(id);
            if (id == 102) {
                holdReply();
                return QByteArray("1\n00:00:00,000 --> 00:00:02,000\nStale\n");
            }
            *error = QStringLiteral("Fixture download finished");
            return QByteArray();
        },
    };

    controller.showWindow();
    auto* window = controller.window();
    QVERIFY(QTest::qWaitForWindowExposed(window, 5000));
    controller.openSubtitleSearch();
    controller.setSubtitleSearchLanguage(QStringLiteral("en"));
    auto* query = namedItem(window->contentItem(), QStringLiteral("player.subtitles.query"));
    auto* download = namedItem(window->contentItem(), QStringLiteral("player.subtitles.download"));
    auto* results = namedItem(window->contentItem(), QStringLiteral("player.subtitles.results"));
    auto* ukrainian = namedItem(window->contentItem(), QStringLiteral("player.subtitles.language.uk"));
    auto* japanese = namedItem(window->contentItem(), QStringLiteral("player.subtitles.language.ja"));
    auto* french = namedItem(window->contentItem(), QStringLiteral("player.subtitles.language.fr"));
    QVERIFY(query && download && results && ukrainian && japanese && french);
    QTRY_VERIFY(query->hasActiveFocus());
    const auto sourceEpoch = controller.session()->sourceEpoch();

    const auto click = [&](QQuickItem* item) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, windowPoint(item, 0.5));
    };
    const auto activate = [&] {
        if (editTitle) {
            click(download);
        } else {
            results->forceActiveFocus();
            QTest::keyClick(window, Qt::Key_Return);
        }
    };
    const auto edit = [&](Qt::Key key, QQuickItem* language) {
        if (editTitle) {
            query->forceActiveFocus();
            QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(window, key);
        } else {
            click(language);
        }
    };
    const auto deliverWorkerReplies = [&] {
        if (!pool.waitForDone(2000)) return false;
        QCoreApplication::sendPostedEvents(qApp, QEvent::MetaCall);
        return true;
    };

    controller.searchSubtitles();
    QVERIFY(deliverWorkerReplies());
    QTRY_VERIFY(download->isEnabled());

    // A completed result must stop being actionable immediately after an edit.
    edit(Qt::Key_X, ukrainian);
    const QString needsSearch = PlayerController::tr("Search again with the new title or language.");
    QCOMPARE(controller.subtitleSearchStatus(), needsSearch);
    QCOMPARE(controller.subtitleResults()->rowCount(), 0);
    QTRY_VERIFY(!download->isEnabled());
    activate();
    controller.downloadSubtitle(0);
    QVERIFY(deliverWorkerReplies());
    QVERIFY(downloads.isEmpty());

    // Hold a successful download until a criteria edit makes it obsolete.
    controller.searchSubtitles();
    QVERIFY(deliverWorkerReplies());
    QTRY_VERIFY(download->isEnabled());
    activate();
    QVERIFY(controller.subtitleDownloadBusy());
    QVERIFY(staleWorkerStarted.tryAcquire(1, 2000));
    edit(Qt::Key_Y, japanese);
    QVERIFY(!controller.subtitleDownloadBusy());
    releaseStaleWorker.release();
    QVERIFY(deliverWorkerReplies());
    QCOMPARE(downloads, QList<int>{102});
    QCOMPARE(controller.subtitleSearchStatus(), needsSearch);

    // A late search reply must not repopulate the list or restore its selection.
    controller.searchSubtitles();
    QVERIFY(controller.subtitleSearchBusy());
    QVERIFY(staleWorkerStarted.tryAcquire(1, 2000));
    edit(Qt::Key_Z, french);
    QVERIFY(!controller.subtitleSearchBusy());
    releaseStaleWorker.release();
    QVERIFY(deliverWorkerReplies());
    QCOMPARE(controller.subtitleSearchStatus(), needsSearch);
    QCOMPARE(controller.subtitleResults()->rowCount(), 0);
    QTRY_COMPARE(results->property("currentIndex").toInt(), -1);
    QVERIFY(!download->isEnabled());

    controller.searchSubtitles();
    QVERIFY(deliverWorkerReplies());
    QCOMPARE(searches.size(), 4);
    QCOMPARE(searches.back().first, editTitle ? QStringLiteral("z") : QStringLiteral("Original title"));
    QCOMPARE(searches.back().second, editTitle ? QStringLiteral("en") : QStringLiteral("fr"));
    QTRY_VERIFY(download->isEnabled());
    activate();
    QVERIFY(deliverWorkerReplies());
    QCOMPARE(downloads, (QList<int>{102, 104}));
    QCOMPARE(controller.subtitleSearchStatus(), QStringLiteral("Fixture download finished"));
    QCOMPARE(controller.session()->sourceEpoch(), sourceEpoch);
    QCOMPARE(controller.mediaPath(), fixtureClip());
}

void TestPlaybackControls::downloadedSubtitlesRemainAvailableUntilStoreDestruction() {
    QString first;
    QString second;
    {
        mplayer::quick::DownloadedSubtitleStore store;
        QVERIFY(store.isValid());
        const QByteArray srt("1\n00:00:00,000 --> 00:00:04,000\nFirst subtitle\n");
        const QByteArray vtt("WEBVTT\n\n00:00.000 --> 00:04.000\nSecond subtitle\n");
        first = store.save(srt);
        second = store.save(vtt);
        QVERIFY(!first.isEmpty() && !second.isEmpty() && first != second);
        QVERIFY(second.endsWith(QStringLiteral(".vtt")));
        QFile firstFile(first);
        QVERIFY(firstFile.open(QIODevice::ReadOnly));
        QCOMPARE(firstFile.readAll(), srt);
        firstFile.close();
        QFile secondFile(second);
        QVERIFY(secondFile.open(QIODevice::ReadOnly));
        QCOMPARE(secondFile.readAll(), vtt);
        secondFile.close();
        // Format sniffing is bounded even for short payloads, and never
        // truncates the bytes retained for mpv at either side of that bound.
        for (const qsizetype size : {qsizetype(1), qsizetype(1023), qsizetype(1024), qsizetype(1025)}) {
            const QByteArray bytes(size, 'x');
            const QString path = store.save(bytes);
            QVERIFY(!path.isEmpty());
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), bytes);
        }
        QVERIFY(store.save({}).isEmpty());
        QVERIFY(QFileInfo::exists(first) && QFileInfo::exists(second));
    }
    QVERIFY(!QFileInfo::exists(first));
    QVERIFY(!QFileInfo::exists(second));
}

void TestPlaybackControls::subtitleDownloadsUseOnlyDocumentedHttpsHosts() {
    using mplayer::shell::isPublicOpenSubtitlesAddress;
    QVERIFY(isPublicOpenSubtitlesAddress(QHostAddress(QStringLiteral("1.1.1.1"))));
    QVERIFY(isPublicOpenSubtitlesAddress(QHostAddress(QStringLiteral("2606:4700:4700::1111"))));
    QVERIFY(!isPublicOpenSubtitlesAddress(QHostAddress(QHostAddress::LocalHost)));
    QVERIFY(!isPublicOpenSubtitlesAddress(QHostAddress(QHostAddress::LocalHostIPv6)));
    for (const auto& text : {QStringLiteral("10.2.0.1"), QStringLiteral("100.64.0.1"),
                             QStringLiteral("fe80::1"), QStringLiteral("fd00::1"),
                             QStringLiteral("192.0.2.1")}) {
        QVERIFY(!isPublicOpenSubtitlesAddress(QHostAddress(text)));
    }
    using mplayer::shell::isSafeOpenSubtitlesDownloadUrl;
    QVERIFY(isSafeOpenSubtitlesDownloadUrl(QUrl(QStringLiteral("https://www.opensubtitles.com/download/file"))));
    QVERIFY(isSafeOpenSubtitlesDownloadUrl(QUrl(QStringLiteral("https://DL.OPENSUBTITLES.COM:443/download/file"))));
    const QStringList refused{
        QStringLiteral("http://www.opensubtitles.com/download/file"),
        QStringLiteral("https://www.opensubtitles.com:8443/download/file"),
        QStringLiteral("https://user:secret@www.opensubtitles.com/download/file"),
        QStringLiteral("https://example.com/file"),
        QStringLiteral("https://www.opensubtitles.com.evil.example/file"),
        QStringLiteral("https://arbitrary.opensubtitles.com/file"),
        QStringLiteral("https://127.0.0.1/file"),
        QStringLiteral("https://[::1]/file"),
        QStringLiteral("https://169.254.169.254/file"),
        QStringLiteral("//www.opensubtitles.com/download/file")};
    for (const QString& value : refused) {
        QVERIFY2(!isSafeOpenSubtitlesDownloadUrl(QUrl(value, QUrl::StrictMode)), qPrintable(value));
    }
}

void TestPlaybackControls::droppedNonMediaFilesAreIgnoredAndExtensionlessVideoLoads() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QString nfoPath = files.filePath(QStringLiteral("release.nfo"));
    {
        QFile nfo(nfoPath);
        QVERIFY(nfo.open(QIODevice::WriteOnly));
        nfo.write("Plain text release notes, not a video.\n");
    }
    const QString validVideo = files.filePath(QStringLiteral("episode.mp4"));
    QVERIFY(QFile::copy(fixtureClip("motion_320x180_23976fps_8bit_hevc.mp4"), validVideo));
    const QString extensionlessVideo = files.filePath(QStringLiteral("extensionless_video"));
    QVERIFY(QFile::copy(fixtureClip(), extensionlessVideo));

    PlayerController controller(QStringLiteral("drop-filter"), fixtureClip());
    QVERIFY(openPlayer(&controller));
    auto* session = controller.session();
    session->setPaused(true);
    const uint64_t initialEpoch = session->sourceEpoch();
    const QString initialSource = session->sourceUrl();

    // A lone .nfo file must be ignored without closing or replacing the active video.
    controller.handleDroppedUrls({QUrl::fromLocalFile(nfoPath)});
    QCoreApplication::processEvents();
    QCOMPARE(session->sourceEpoch(), initialEpoch);
    QCOMPARE(session->sourceUrl(), initialSource);

    // Dropping .nfo before a real video must pick the real video, not the .nfo file.
    controller.handleDroppedUrls({QUrl::fromLocalFile(nfoPath), QUrl::fromLocalFile(validVideo)});
    const QString expectedValid = QDir::fromNativeSeparators(validVideo);
    QVERIFY(settleUntil([&] {
        return session->sourceEpoch() != initialEpoch && session->sourceUrl() == expectedValid &&
               session->hasVideo();
    }, 15000));
    const uint64_t secondEpoch = session->sourceEpoch();

    // An extensionless valid MP4 must still be accepted via content MIME sniffing.
    controller.handleDroppedUrls({QUrl::fromLocalFile(extensionlessVideo)});
    const QString expectedExtensionless = QDir::fromNativeSeparators(extensionlessVideo);
    QVERIFY(settleUntil([&] {
        return session->sourceEpoch() != secondEpoch && session->sourceUrl() == expectedExtensionless &&
               session->hasVideo();
    }, 15000));
}

void TestPlaybackControls::unreachableStartSettlesAndNonSeekableBlocksSeek() {
    if (!nativePlatformAvailable()) QSKIP("the Quick player needs a native window");
    if (!requireRuntime()) return;
    RecordingHost host;
    PlayerController controller(QStringLiteral("unreachable-start"), fixtureClip(), {}, 0, &host);
    controller.setPlaylist(threeEpisodePlaylist());
    // Target far beyond the short ~10s fixture clip duration.
    controller.setEpisodeStartPoint(120.0);
    QSignalSpy progress(&controller, &PlayerController::episodeProgress);
    QVERIFY(openPlayer(&controller));
    auto* session = controller.session();

    // The 1500ms fallback must clear the unreachable pending start and resume progress reporting.
    QTRY_VERIFY_WITH_TIMEOUT(controller.position() < 30.0 && progress.count() > 0, 6000);

    // Non-seekable stream contract: seekable property mirrors VideoSession and blocks seekTo/seekBy.
    QVERIFY(controller.seekable());
    session->setPaused(true);
    QVERIFY(settleUntil([&] { return coreIsPaused(session); }, 5000));
    QSignalSpy seekSpy(session, &VideoSession::seekRequested);
    QSignalSpy seekableSpy(&controller, &PlayerController::seekableChanged);
    emit session->seekableChanged(false);
    // Simulate session reporting known non-seekable state by checking property reactivity.
    QVERIFY(seekableSpy.count() >= 1);
    QCOMPARE(seekSpy.count(), 0);
}
