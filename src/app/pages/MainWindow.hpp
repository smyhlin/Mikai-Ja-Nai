#pragma once

#include <QList>
#include <QMetaObject>
#include <utility>
#include <QPointer>
#include <QString>
#include <QWidget>
#include <optional>
#include <atomic>
#include <memory>
#include <player/shell/ProcessingSettingsIntent.hpp>

#include <native/bundle/NativeRuntimeSelection.hpp>
#include <support/PlaybackLink.hpp>

class QDialog;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;

namespace mikai::backend {
class MikaiClient;
}

namespace mplayer::quick {
class PlayerController;
}

namespace mikai::gui {
class VideoDropTarget;
}

namespace mikai::app {

class CompanionSession;
class SettingsDialog;
class ComponentStoreTab;
class NativeComponentProvisioner;
class QualityCache;
class Runner;
class SearchPage;
class TitlePage;

/// The application shell: a `QStackedWidget` holding one `SearchPage` and at
/// most one `TitlePage`.
///
/// Opening a title disposes the previous one, which saves the quality cache and
/// closes every player it opened. A related title pushes onto a small history
/// so "back" walks the chain instead of dropping to the search page.
class MainWindow : public QWidget {
    Q_OBJECT

public:
    enum class StartupMode { Application, FilePlayer };

    explicit MainWindow(backend::MikaiClient& client,
                        StartupMode startupMode = StartupMode::Application,
                        QWidget* parent = nullptr);
    ~MainWindow() override;

    /// The standalone native player currently owned by the page, or nullptr.
    /// Media probes address the stream they just opened through this accessor.
    mplayer::quick::PlayerController* currentMediaPlayer() const;

    /// Opens `source` through the same standalone-player route used by the file
    /// picker and video drops. Keeps the current player if its native stop has
    /// not settled; runtime resolution remains asynchronous.
    bool openMedia(const QString& source);

    /// The first-run TensorRT component check. A no-op unless the Native runtime
    /// is selected and the bundle does not carry the builder resource this GPU
    /// needs; a machine whose bundle already fits downloads nothing. The named
    /// refusal is logged when nothing is needed.
    void ensureNativeComponents();

    /// Re-check the component inventory after background installation recovery.
    /// The component tab owns the worker; open settings keep their draft values.
    void refreshComponentInventory();

    /// Suppress optional setup prompts until startup recovery has settled.
    /// Clearing the gate requests a new inventory before setup is reconsidered.
    void setNativeMaintenancePending(bool pending);

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    /// Restates this window's own chrome in place after a LanguageChange: the
    /// window title and the acquisition bar's two actions. The bar's status line
    /// is the component catalogue's own wording and is left to its source.
    void retranslateUi();
    /// The app's own words on the engine-build window. Both the connects that
    /// send them and a retranslate pass take them from here, so the two cannot
    /// drift apart.
    QString enginePreparationTitle() const;
    QString enginePreparationSummary(bool ok) const;
    /// Re-sends the app's own words to a build window that is already up. The
    /// dialog's setters are state-guarded and restart nothing: a running build
    /// keeps its elapsed clock, its stage and its progress, and a settled one
    /// keeps its own dismiss timer.
    void restateEnginePreparation();

    void checkForUpdates(bool manual, bool forceChannelSwitch = false);
    void showUpdateResult(const QString& status, const QString& version,
                          const QUrl& releaseUrl, bool manual,
                          const QString& detail = {});
    void startUpdateDownload(const QString& version, const QUrl& releaseUrl,
                             bool forceChannelSwitch = false);
    void openSettings();
    void openCompanion();
    /// Opens Settings on the Components tab, landing on the element the startup
    /// prompt warned about. Plain dialog, no intent: nothing is armed.
    void openComponentSettings();
    /// Settings on the Access page, where the API key and its quota live.
    void openAccessSettings();
    /// Leaves the title page for the catalogue, filtered by one genre chip.
    void openGenreSearch(const QString& genre);
    /// Settings on the Upscalers page, the surface that downloads the optional
    /// ONNX graphs the player menu lists.
    void openUpscalerSettings();
    /// The processing-failure remedy surface. `intent` is what the viewer
    /// actually asked for: an explicit Prepare runs the existing preparation
    /// command once the live context callbacks are installed, Providers only
    /// focuses the existing choice. Opening settings plain starts nothing.
    void openSettingsForIntent(mplayer::shell::ProcessingSettingsIntent intent,
                               QPointer<mplayer::quick::PlayerController> core);
    /// Offers the AnimeJaNai component setup once while it is recommended, on
    /// the next event-loop turn. The ask runs a nested modal loop and is never
    /// entered from inside a player's or the catalogue tab's own signal
    /// emission, so destroying either one while the ask is up cannot resume a
    /// suspended frame on a deleted object. Whether Settings is open is read
    /// when the turn runs, not when the offer is made.
    void offerAnimeJanaiSetup();
    void showAnimeJanaiSetupPrompt(SettingsDialog* settings);
    /// Pauses the player that is actually playing, once, for a component prompt.
    /// `releaseAnimeJanai` turns AnimeJaNai off when the prompt is finished so
    /// playback can continue on a shader while the packs are still downloading.
    /// A prompt that finds nothing playing and does not release AnimeJaNai
    /// records nothing.
    void pausePlaybackForComponentAsk(bool releaseAnimeJanai);
    /// Undoes `pausePlaybackForComponentAsk` on the player it paused. A player
    /// that is already playing is left playing. Safe to call when no prompt held
    /// anything.
    void resumePlaybackAfterComponentAsk();
    /// Shows aggregate acquisition activity on the main window; the first tick
    /// also closes Settings so its catalogue stays clickable while packs download.
    void noteComponentAcquisition(const QString& status, bool started, int percent);
    /// Hides Settings without cancelling its download. Queued so a download
    /// that begins before `exec()` still closes the dialog on the first turn
    /// of that loop, instead of being shown again by it.
    void releaseSettingsForAcquisition();
    void noteComponentAcquisitionIdle();
    /// The one settings surface. `intent` is present only when the viewer
    /// pressed a processing-failure remedy, and `preferredCore` then names the
    /// dialog that raised it; it is consulted only while it still owns a
    /// stream, so preparation facts are never read off a dead core.
    /// `showComponentsFirst` lands on the Components tab for the startup
    /// prompt; it changes nothing else about the dialog.
    void openSettingsImpl(std::optional<mplayer::shell::ProcessingSettingsIntent> intent,
                          QPointer<mplayer::quick::PlayerController> preferredCore,
                          bool showComponentsFirst = false,
                          bool installAnimeJanaiRecommended = false,
                          const QString& initialPage = QString());
    void chooseMediaFile();
    void chooseMediaUrl();
    /// Closes the media player, honouring its own close barrier. False when the
    /// player refused because native work is still stopping: nothing is deleted
    /// and `mediaPlayer_` is kept so the close can be retried. `forced` is the
    /// destructor path, where destruction cannot be refused; it names the forced
    /// stop and still takes the player through its acknowledged close first, so
    /// the session is settled before the native window releases its render item.
    bool closeMedia(bool forced = false);
    void requestMediaRuntime();
    /// False only when the previous page's own shutdown was refused, in which
    /// case the page is kept and the navigation does not happen.
    bool openTitle(const QString& ref, const QString& poster, bool preserveHistory = false,
                   std::optional<PlaybackLink> pendingLink = std::nullopt);
    void openRelated(const QString& ref, const QString& poster);
    void goSearch();
    void goHome();
    /// Disposes the title page and every player it owns. False when a player
    /// refused its close: the page and its sessions are kept for a retry.
    bool disposeTitle();
    /// The runtime wait this window's standalone player is on, answered on the
    /// GUI thread once the app's resolution has published its terminal state.
    /// Registered against this window, so a window that goes away takes its
    /// waiters with it instead of touching a dialog that is gone.
    void answerRuntimeWhenSettled();
    /// Runs the resolution the standalone player is waiting on and reports its
    /// terminal state: plays, or names the reason playback is not possible.
    void runMediaRuntimeResolution();
    /// Releases the resolution this window holds when its last waiter is gone or
    /// the wait was superseded. A stale release never clears a newer owner's
    /// resolution.
    void releaseRuntimeResolution();
    /// The GUI-thread answer to a wait this window joined: play the source that
    /// is still open, or name the terminal reason on the dialog that is still
    /// current. Runs once, after the resolution has published its outcome.
    void answerMediaRuntimeResolved();

    backend::MikaiClient& client_;
    CompanionSession* companion_ = nullptr;
    /// Native teardown may process queued calls before QObject disconnects us.
    bool destroying_ = false;
    gui::VideoDropTarget* videoDrop_ = nullptr;
    Runner* runner_ = nullptr;
    NativeComponentProvisioner* componentProvisioner_ = nullptr;
    /// Outlives Settings. Closing the dialog gives this tab back instead of
    /// destroying it, so a download the viewer started keeps running.
    ComponentStoreTab* componentsTab_ = nullptr;
    /// The settings dialog `openSettingsImpl` is inside, when one is open.
    /// A second open raises this one instead of nesting another modal loop.
    QPointer<SettingsDialog> settingsDialog_;
    /// The two component prompts while their nested `exec()` loops are running.
    /// Both are heap dialogs with no QObject owner: this window's frame owns
    /// them and deletes them after the loop, so neither a player they name as
    /// their native owner nor this window being destroyed can delete the dialog
    /// out from under its own `exec()`. The close event still refuses to tear
    /// the shell's players down underneath one.
    QPointer<QDialog> setupPrompt_;
    QPointer<QDialog> componentPrompt_;
    /// True between scheduling a setup offer and the turn that presents it, so
    /// two inventory results cannot queue two asks.
    bool setupPromptScheduled_ = false;
    bool nativeMaintenancePending_ = false;
    /// An explicit setup request during recovery waits for fresh inventory.
    /// It does not turn ordinary file-player launches into automatic prompts.
    bool deferredSetupRequested_ = false;
    std::shared_ptr<std::atomic<bool>> updateCheckAlive_ = std::make_shared<std::atomic<bool>>(true);
    bool updateCheckInFlight_ = false;
    bool updateCheckManualRequested_ = false;
    QWidget* acquisitionBar_ = nullptr;
    QProgressBar* acquisitionProgress_ = nullptr;
    QLabel* acquisitionStatus_ = nullptr;
    QPushButton* acquisitionDetails_ = nullptr;
    QPushButton* acquisitionCancel_ = nullptr;
    QualityCache* qualityCache_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    SearchPage* search_ = nullptr;
    TitlePage* title_ = nullptr;
    QPointer<mplayer::quick::PlayerController> mediaPlayer_;
    /// One runtime request at a time for the standalone player. `runtimeSeq_`
    /// is bumped whenever that dialog goes away, so a completion belonging to a
    /// superseded dialog is dropped instead of starting the new one.
    int runtimeSeq_ = 0;
    /// True from the moment the standalone player asks for a runtime until the
    /// wait has been answered. A request that arrives while the app's own
    /// startup resolution is still running joins that resolution instead of
    /// starting a second one, so the dialog shows the pending line and plays as
    /// soon as the module is pinned rather than reporting it as missing.
    bool runtimePending_ = false;
    /// The resolution this window owns, valid only while the standalone player
    /// is waiting on it. A stale owner can never release the resolution that
    /// replaced it, so a discarded player cannot unlock a newer wait.
    mplayer::native::ResolutionLease runtimeResolution_;
    /// Whether this window is holding the resolution lease, which is what keeps
    /// the lease from being released twice.
    bool runtimeResolutionHeld_ = false;
    /// File-player launches never offer setup automatically. Explicit Settings
    /// and player actions use the same setup surface regardless of this policy.
    const bool automaticSetupAllowed_;
    bool setupDeclined_ = false;
    bool setupPromptOffered_ = false;
    bool updateCheckPendingChannelSwitch_ = false;
    /// The player a component prompt paused, and whether that prompt must turn
    /// AnimeJaNai off when it finishes. Cleared by the matching resume.
    QPointer<mplayer::quick::PlayerController> componentAskPlayer_;
    QString componentAskMediaPath_;
    quint64 componentAskSourceEpoch_ = 0;
    bool componentAskHeld_ = false;
    bool componentAskPausedPlayback_ = false;
    bool componentAskReleaseAnimeJanai_ = false;
    /// The app-owned engine-build words currently on screen. The overlay
    /// re-emits a caller's words verbatim, so a language switch has to re-send
    /// them; the player window it belongs to is the only surface they reach.
    bool enginePreparationStarted_ = false;
    bool enginePreparationSettled_ = false;
    bool enginePreparationOk_ = false;
    QMetaObject::Connection enginePreparationVisibilityConnection_;
    QPointer<mplayer::quick::PlayerController> enginePreparationCore_;
    QString titleRef_;
    QString titlePoster_;
    QList<std::pair<QString, QString>> titleHistory_;
};

}  // namespace mikai::app
