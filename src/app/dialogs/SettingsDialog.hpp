#pragma once

#include "theme/Appearance.hpp"

#include <dialogs/NativeAssetsPanel.hpp>
#include <native/bundle/NativePrefs.hpp>
#include <player/shaders/Anime4K.hpp>
#include <player/shaders/PresetShortcuts.hpp>
#include <player/shell/ProcessingSettingsIntent.hpp>

#include <QDialog>
#include <QElapsedTimer>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QEvent;
class QFrame;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QAbstractButton;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QShowEvent;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QVBoxLayout;
class QTableWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace mikai::backend {
class MikaiClient;
}  // namespace mikai::backend

namespace mikai::app {
// Forward-declared: only held as pointers (NativeAssetsPanel*,
// NativeRifeControls*, QPointer<NativeComponentProvisioner>) or passed by
// pointer; the includes live in SettingsDialog.cpp.
class NativeAssetsPanel;
class NativeComponentProvisioner;
class NativeRifeControls;
}  // namespace mikai::app

namespace mikai::app {

class SwatchButton;

class Runner;
class AnimeJanaiManagerPanel;
class ComponentStoreTab;

/// API key, live quota readout, the home-page feed switches, Anime4K preset
/// hotkeys, runtime choice and private Native processing preferences, in tabs.
/// Standard exposes the AnimeJaNai manager; Native exposes its separate recipe
/// and preparation workflow.
///
/// Preset and native bindings are only written once every binding validates, so
/// a reserved, duplicated or cross-space key cannot half-apply. Only native
/// fields the user actually changed are written, so an untouched block - or one
/// this build does not read - survives a General save.
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    /// `adoptedComponents` is the app-owned Components tab. The dialog shows it
    /// and gives it back, still running, when the dialog closes. Null builds a
    /// tab this dialog owns and destroys, which is what probes use.
    SettingsDialog(backend::MikaiClient& client, Runner& runner, QWidget* parent = nullptr,
                   ComponentStoreTab* adoptedComponents = nullptr);
    ~SettingsDialog() override;
    void done(int result) override;

    /// True when the feed selection now differs from what was stored when the
    /// dialog opened. The caller refreshes the home feeds only then, so a native
    /// or language preference change never resets the feed state or the cache.
    bool feedsChanged() const;

    /// Brings one navigation entry into view by its stable id
    /// (`customization/general`, `customization/appearance`, `access`,
    /// `shortcuts`, `processing`, `components`, `benchmark`). False when no such
    /// entry exists.
    bool showPage(const QString& id);
    QString currentPageId() const;
    QStringList pageIds() const;

    /// The Processing tab, brought into view. A remedy that only wants the
    /// existing surface seen reaches this and nothing else: no preparation is
    /// armed, no request is issued and no private store is read.
    void showProcessingTab();

    /// The Processing tab with the backend choice focused when the private
    /// Native workflow is visible, or the runtime choice otherwise. It changes
    /// nothing; Save remains the only writer of the request.
    void focusNativeProviderChoice();

    /// The Processing tab with the preparation command invoked once when the
    /// private Native workflow is visible. Otherwise it focuses the runtime
    /// choice so a Standard user can deliberately select Native first.
    void triggerNativePrepare();

    /// Routes a typed remedy to the surface that answers it. Prepare runs only
    /// in the visible Native workflow; otherwise it focuses runtime selection.
    /// Providers focuses the private backend when visible, or runtime selection.
    void applyProcessingIntent(mplayer::shell::ProcessingSettingsIntent intent);

    /// The backend a preparation job should align the core to: the panel's
    /// UNSAVED provider selection when one is made, otherwise the stored
    /// preference. Never the effective plan's provider - the desired backend may
    /// differ from whatever is currently admitted.
    mplayer::native::Backend nativePreparationDesiredBackend() const;
    void setNativePreparationDesiredBackend(
        std::function<mplayer::native::Backend()> provider);

    /// The live source-context provider the preparation panel pulls at readiness
    /// and click time: the active playback core's observed geometry and device,
    /// or nothing when nothing has been observed. The application owner installs
    /// it from the running player; probes may install their own. Until one is
    /// installed, preparation refuses by name rather than guessing.
    void setNativePreparationContextProvider(NativePreparationContextProvider provider);

    /// The TensorRT component provisioner the Processing tab's assets panel
    /// drives. Optional and null-safe; forwarded to the panel after construction.
    void setComponentProvisioner(NativeComponentProvisioner* provisioner);

    /// Brings the Components tab into view: the downloadable backend elements,
    /// their install state and the manual Verify. Changes nothing by itself.
    void showComponentsTab();
    /// Starts the Components tab's recommended download without a confirmation.
    void installRecommended();


    /// Asks the in-flight engine build to stop. False when nothing was running.
    /// The request reaches the worker's own cancellation gate; the GUI thread
    /// never waits for it.
    bool cancelNativePreparation();

    /// True when an actual playing or paused video surface exists that a
    /// preparation job may probe and capture from. The application owner wires
    /// it; it is what lets Prepare be armed before any device fact is observed.
    void setNativePreparationSourcePresence(NativePreparationSourcePresence presence);

    /// Asks the application to arm the live core's native probe for the current
    /// preparation job and deliver the observed context asynchronously. The panel
    /// calls it only after a Prepare click, never on opening settings.
    void setNativePreparationContextRequest(NativePreparationContextRequest request);

    /// Asks the application to capture one actual decoded frame for the current
    /// preparation job. The panel calls it only after a Prepare click.
    void setNativePreparationFrameRequest(NativePreparationFrameRequest request);

    /// The application's push answer to one probe request: the context the live
    /// core observed, or a named refusal. Forwarded to the panel and matched to
    /// the current job by its generation.
    void deliverNativePreparationContext(const mplayer::native::NativePreparationContext& context);
    void failNativePreparationContext(const QString& reasonKey, const QString& reason);

    /// The application's push answer to one capture request: the actual decoded
    /// frame the core observed, or a named refusal. Forwarded to the panel and
    /// matched to the frame index the job is waiting for.
    void deliverNativePreparationFrame(int frameIndex, const mplayer::native::FrameFixture& frame,
                                       quint64 sourceEpoch, double observedPosition);
    void failNativePreparationFrame(int frameIndex, const QString& reasonKey,
                                    const QString& reason);

signals:
    /// The viewer navigated to the Components tab.
    void componentsTabOpened(SettingsDialog* dialog);
    /// The viewer changed the release channel (stable <-> nightly) and confirmed.
    void updateChannelChanged(const QString& channel);
    /// The viewer clicked Save and all settings were committed to QSettings.
    void settingsSaved();

    /// The engine build the Processing tab started, forwarded so a surface that
    /// outlives this dialog - the player's preparation window - can follow it.
    /// The dialog owns no build of its own; these are the panel's own events.
    void nativePreparationStarted();
    void nativePreparationProgress(int stageIndex, int stageCount, const QString& phase,
                                   const QString& detail);
    void nativePreparationFinished(bool ok);

private:
    /// One editable preset binding: the stable catalogue id the shortcut is
    /// stored under, the label shown to the user, and the editor holding it.
    struct PresetRow {
        QString id;
        /// The catalogue label, refreshed from `mode` on a LanguageChange: the
        /// preset name is translated catalogue text, so keeping the copy the row
        /// was built with would leave the page in the language it opened in.
        QString label;
        QString category;
        QKeySequenceEdit* edit = nullptr;
        QLabel* name = nullptr;
        QWidget* container = nullptr;
        /// The catalogue entry behind the row. The label and the hint are read
        /// back from it rather than stored, so one catalogue lookup serves both
        /// and neither can go stale.
        mplayer::anime4k::Mode mode = mplayer::anime4k::Mode::Off;
    };

    struct PresetGroupHeading {
        QString category;
        QLabel* label = nullptr;
    };

    QWidget* buildGeneralTab();
    QWidget* buildPresetsTab();
    QWidget* buildProcessingTab();
    QWidget* buildComponentsTab();
    QWidget* buildBenchmarkTab();
    QWidget* buildUpscalersTab();
    QWidget* buildCustomizationGeneralTab();
    QWidget* buildAppearanceTab();

    /// One navigation entry: the stable id, the group it belongs under, the page
    /// it shows and the button that selects it.
    struct NavEntry {
        QString id;
        QString group;
        QWidget* page = nullptr;
        QPushButton* button = nullptr;
    };
    /// Adds one entry to the sidebar under `group`, creating the group caption on
    /// first use. Returns the button so the caller can keep it for retranslation.
    QPushButton* addNavigationEntry(const QString& id, const QString& group, QWidget* page);
    void buildNavigation();
    void selectPage(QWidget* page);
    void retranslateNavigation();

    /// Re-reads the appearance page's controls from `appearanceDraft_` without
    /// feeding their change handlers, so a reset or a retranslation cannot
    /// recursively edit the draft.
    void refreshAppearanceControls();
    /// Paint-only edits never repolish the widget tree. Only theme, accent and
    /// radius changes replace the application and dialog stylesheets.
    void applyAppearancePreview();
    void applyAppearanceStyles();
    /// Restores the appearance the dialog opened with when it closes without a
    /// committed Save.
    void restoreOpeningAppearance();
    /// The accent and gradient captions beside the swatch rows.
    void refreshAppearanceCaptions();
    void retranslateCustomizationTabs();
    void runBenchmark();
    void refreshBenchmarkEngineChoice();
    void resetBenchmarkControls();
    void filterPresetRows(const QString& query);
    /// Resolves one benchmark clip name against the layout of the running
    /// executable: the `benchmarks` folder beside it, the installation prefix's
    /// `share/mikai/benchmarks`, and the source tree of a development build.
    /// Empty when the clip is nowhere to be found; no substitute media and no
    /// working-directory lookup are involved.
    static QString locateBenchmarkClip(const QString& name);
    /// Repopulates the grouped benchmark model tree from the live Anime4K,
    /// AnimeJaNai, spatial and RIFE catalogues. Called when the tab is built and
    /// whenever it is re-shown, so a newly acquired model appears immediately.
    void refreshBenchmarkCatalogue();
    /// The catalogue id carried by a checkable benchmark model row.
    QString benchmarkModelId(const QTreeWidgetItem* item) const;
    /// The clip file name behind one clip checkbox.
    QString benchmarkClipName(const QCheckBox* checkbox) const;
    void updateBenchmarkSelectionSummary();
    void filterBenchmarkModels(const QString& query);

    /// Detaches an adopted Components tab before this dialog deletes its children.
    void releaseAdoptedComponentsTab();
    void testToken();
    void refreshQuota();

    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    /// Each showing starts from the language and stored preference that are
    /// live at that moment. A dialog can be exec()d again after Save or Cancel,
    /// so neither a committed choice nor a rolled-back preview may become the
    /// baseline of the next round.
    void showEvent(QShowEvent* event) override;
    /// Installs the language the selector now names into every open window.
    /// The preference is not written here: only Save commits it, so Escape, the
    /// window button and destruction leave the stored choice untouched.
    void previewInterfaceLanguage(int index);
    /// Puts back the language that was active when this showing began when the
    /// dialog closes without a committed Save. A no-op after a successful Save.
    void restoreOpeningLanguage();
    /// Re-reads every static caption in place after a LanguageChange: window
    /// and tab titles, buttons, headings, hints, row labels, combo items (by
    /// stable data, never by index), placeholders, tooltips and accessible
    /// names. Edits, checks, stable ids, exact factor/threshold values, the
    /// current tab, scrollbar positions and focus survive; no store is
    /// re-read or written merely to translate. Dynamic result texts (token
    /// check, shortcut conflicts, store reasons) keep their verdict until the
    /// next action produces them in the new language.
    void retranslateUi();
    void retranslateGeneralTab();
    QFrame* buildSystemIntegrationCard(QWidget* parent);
    void refreshSystemIntegrationControls();
    void retranslateSystemIntegration();
    bool saveSystemIntegrations();
    void showSystemIntegrationError(const QString& message);
    void retranslatePresetsTab();
    void retranslateProcessingTab();
    void retranslateBenchmarkTab();

    /// The bindings every current row holds, minus the field named by `exclude`.
    QMap<QString, mplayer::shell::ShortcutClaim> shortcutClaims(
        const QKeySequenceEdit* exclude) const;

    /// Collects the preset bindings and reports the first one that must not be
    /// saved: a reserved player key or a combination another binding already
    /// holds. Empty on success, in which case `presets` holds every non-empty
    /// binding keyed by the preset id.
    QString collectPresetShortcuts(QMap<QString, QString>* presets) const;

    void showPresetError(const QString& message);
    void showNativeError(const QString& message);
    /// A refusal that belongs to the General page - the token, the feeds or the
    /// interface language. It names what stayed unchanged and returns the dialog
    /// there, so the message is read next to the control it is about.
    void showGeneralError(const QString& message);
    void refreshNativeStatus();
    void refreshRuntimeStatus();

    /// The availability this dialog may show, derived from the live core's own
    /// factory observation when the installed context provider carries one and
    /// from the cold no-observation default otherwise. The provider is read, not
    /// probed: opening settings never arms a probe or invents a source.
    mplayer::native::NativeAvailability currentSourceAvailability() const;

    /// The owned model rows the assets panel last read, as the catalogue the RIFE
    /// surface resolves its pinned variants against. The panel is the only
    /// reader of the store; this hands its rows over rather than re-reading.
    mplayer::native::CatalogView ownedModelCatalog() const;

    /// Pushes `ownedModelCatalog()` at the RIFE surface and re-reads the note, so
    /// a freshly imported pinned graph becomes visible without reopening settings.
    void refreshRifeCatalog();

    /// What the pending choice costs, stated in the dialog itself: a module is
    /// pinned once per launch, so a choice that differs from the loaded one is
    /// saved and applied after a restart rather than swapped in place.
    void refreshRuntimeHint();

    /// Rebuilds the recipe choices from the current availability snapshot and
    /// selects `selection`. The stored request is not written here: only Save
    /// patches it, and Cancel leaves it exactly as it was.
    void populateRecipeChoices(const QString& selection);

    /// A recipe the user just registered in the assets panel. Re-reads what the
    /// catalogue now offers and selects the new id in the combo; the id reaches
    /// `NativePreferences` only through the existing Save patch.
    void applyRequestedRecipe(const QString& recipeId);

    void save();

    backend::MikaiClient& client_;
    Runner& runner_;
    QLineEdit* token_ = nullptr;
    QLineEdit* openSubtitlesKey_ = nullptr;
    bool openSubtitlesKeyUnreadable_ = false;
    bool openSubtitlesKeyEdited_ = false;
    QLabel* diagHeadingLabel_ = nullptr;
    QLabel* diagHintLabel_ = nullptr;
    quint64 tokenTestSeq_ = 0;
    QLabel* openSubtitlesTitle_ = nullptr;
    QLabel* openSubtitlesHint_ = nullptr;
    QLabel* openSubtitlesLink_ = nullptr;
    QComboBox* language_ = nullptr;
    // ── HDR playback (T-101/T-104) ───────────────────────────────────────
    QLabel* playbackTitle_ = nullptr;
    QLabel* playbackHint_ = nullptr;
    QLabel* playbackOptionsTitle_ = nullptr;
    QLabel* playbackOptionsHint_ = nullptr;
    QLabel* updatesTitle_ = nullptr;
    QComboBox* hdrPolicy_ = nullptr;
    QLabel* debandCaption_ = nullptr;
    QComboBox* debandPreset_ = nullptr;
    QCheckBox* nativeHdrOverride_ = nullptr;
    QLabel* nativeHdrOverrideHint_ = nullptr;
    // P0-08: auto-advance to the next episode on EOF (default ON).
    QCheckBox* autoAdvance_ = nullptr;
    // ── Video scaling (GOAL-H2) ──────────────────────────────────────────
    QLabel* scalingTitle_ = nullptr;
    QLabel* scalingHint_ = nullptr;
    QLabel* scalingComparisonHint_ = nullptr;
    QComboBox* scalingMode_ = nullptr;
    QSpinBox* scalingZoom_ = nullptr;
    QLabel* scalingZoomCaption_ = nullptr;
    QLabel* scalingUpscalerCaption_ = nullptr;
    QLabel* scalingDownscalerCaption_ = nullptr;
    QComboBox* scalingUpscaler_ = nullptr;
    QComboBox* scalingDownscaler_ = nullptr;
    QCheckBox* systemStartup_ = nullptr;
    QCheckBox* systemContextMenu_ = nullptr;
    QLabel* systemIntegrationTitle_ = nullptr;
    QLabel* systemIntegrationHint_ = nullptr;
    QLabel* systemStartupHint_ = nullptr;
    QLabel* systemContextMenuHint_ = nullptr;
    QLabel* systemIntegrationError_ = nullptr;
    bool initialSystemStartup_ = false;
    bool initialSystemContextMenu_ = false;
    bool systemContextMenuWriteFailed_ = false;
    QLabel* quota_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* testButton_ = nullptr;
    QMap<QString, QCheckBox*> feedBoxes_;
    QTimer* quotaTimer_ = nullptr;
    QStackedWidget* navStack_ = nullptr;
    QWidget* navPanel_ = nullptr;
    QVBoxLayout* navLayout_ = nullptr;
    QVector<NavEntry> navEntries_;
    /// Group captions keyed by their stable group id, re-worded in place.
    QMap<QString, QLabel*> navGroupLabels_;

    // Customization: content display and appearance.
    QWidget* customizationGeneralPage_ = nullptr;
    QWidget* appearancePage_ = nullptr;
    QScrollArea* customizationGeneralScroll_ = nullptr;
    QScrollArea* appearanceScroll_ = nullptr;
    QLabel* customizationHeading_ = nullptr;
    QLabel* customizationDescription_ = nullptr;
    QLabel* siteThemeLabel_ = nullptr;
    QComboBox* siteTheme_ = nullptr;
    QLabel* titleLanguageLabel_ = nullptr;
    QComboBox* titleLanguage_ = nullptr;
    QLabel* nameLanguageLabel_ = nullptr;
    QComboBox* nameLanguage_ = nullptr;
    QAbstractButton* coverGradientSwitch_ = nullptr;
    QLabel* coverGradientLabel_ = nullptr;
    QLabel* coverGradientHint_ = nullptr;
    QAbstractButton* adultContentSwitch_ = nullptr;
    QLabel* adultContentLabel_ = nullptr;
    QLabel* adultContentHint_ = nullptr;

    QLabel* appearanceHeading_ = nullptr;
    QLabel* appearanceDescription_ = nullptr;
    QPushButton* resetAppearanceButton_ = nullptr;
    QLabel* accentSectionLabel_ = nullptr;
    QLabel* accentSectionHint_ = nullptr;
    QVector<QPair<QString, SwatchButton*>> accentSwatches_;
    SwatchButton* customAccentButton_ = nullptr;
    QLabel* accentValueLabel_ = nullptr;
    QLabel* radiusSectionLabel_ = nullptr;
    QLabel* radiusSectionHint_ = nullptr;
    QVector<QPushButton*> radiusButtons_;
    QLabel* backgroundGradientLabel_ = nullptr;
    QLabel* backgroundGradientHint_ = nullptr;
    QAbstractButton* backgroundGradientSwitch_ = nullptr;
    QLabel* intensityLabel_ = nullptr;
    QSlider* intensitySlider_ = nullptr;
    QLabel* intensityValueLabel_ = nullptr;
    QLabel* heightLabel_ = nullptr;
    QSlider* heightSlider_ = nullptr;
    QLabel* heightValueLabel_ = nullptr;
    QLabel* gradientModeLabel_ = nullptr;
    QComboBox* gradientMode_ = nullptr;
    QLabel* gradientColorLabel_ = nullptr;
    QVector<QPair<QString, SwatchButton*>> gradientSwatches_;
    SwatchButton* customGradientButton_ = nullptr;
    QLabel* gradientValueLabel_ = nullptr;

    /// The appearance the dialog is editing, and the one it opened with. The
    /// draft reaches the live application as a preview; only Save writes it, so
    /// Cancel restores the opening look exactly as it restores the language.
    theme::Appearance appearanceDraft_;
    theme::Appearance openingAppearance_;
    theme::Appearance styledAppearance_;
    QTimer* appearanceStyleTimer_ = nullptr;
    bool appearanceCommitted_ = false;
    QLineEdit* presetFilterEdit_ = nullptr;
    QPushButton* clearAllPresetsButton_ = nullptr;
    QLabel* presetError_ = nullptr;
    QVector<PresetRow> presetRows_;
    QVector<PresetGroupHeading> presetGroupHeadings_;

    // Retranslation handles: every static caption the dialog paints, so a
    // LanguageChange updates them without rebuilding the dialog. Dynamic
    // result labels (presetError_, nativeError_, status_) are intentionally
    // absent: they are re-issued by the next validation in the new language.
    QDialogButtonBox* buttonBox_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* saveButton_ = nullptr;
    /// Holds the short "Saved" acknowledgment; Save commits without closing.
    QTimer* saveFeedbackTimer_ = nullptr;
    QWidget* generalTab_ = nullptr;
    QWidget* presetsTab_ = nullptr;
    QWidget* processingTab_ = nullptr;
    QWidget* componentsTab_ = nullptr;
    QWidget* benchmarkTab_ = nullptr;
    QWidget* upscalersTab_ = nullptr;
    QScrollArea* benchmarkScroll_ = nullptr;
    QVector<QCheckBox*> benchmarkClipChecks_;
    QLineEdit* benchmarkModelSearch_ = nullptr;
    QTreeWidget* benchmarkModelTree_ = nullptr;
    QCheckBox* benchmarkRawBox_ = nullptr;
    QPushButton* benchmarkRunButton_ = nullptr;
    QPushButton* benchmarkSelectAllClips_ = nullptr;
    QPushButton* benchmarkSelectAllModels_ = nullptr;
    QProgressBar* benchmarkProgress_ = nullptr;
    QProgressBar* benchmarkEngineProgress_ = nullptr;
    QTimer* benchmarkEngineTimer_ = nullptr;
    QElapsedTimer benchmarkEngineBuildElapsed_;
    QStackedWidget* benchmarkResultStack_ = nullptr;
    QTableWidget* benchmarkResults_ = nullptr;
    QLabel* benchmarkEmptyState_ = nullptr;
    QLabel* benchmarkActivity_ = nullptr;
    QLabel* benchmarkEngineElapsedLabel_ = nullptr;
    QLabel* benchmarkNote_ = nullptr;
    QLabel* benchmarkHeading_ = nullptr;
    QLabel* benchmarkDescription_ = nullptr;
    QLabel* benchmarkVideoTitle_ = nullptr;
    QLabel* benchmarkModelTitle_ = nullptr;
    QLabel* benchmarkClipCount_ = nullptr;
    QLabel* benchmarkModelCount_ = nullptr;
    QLabel* benchmarkRunSummary_ = nullptr;
    /// The engine the next run will use: the Components selection, named in the
    /// footer so a run never silently measures something else.
    QLabel* benchmarkEngineChoice_ = nullptr;
    QLabel* benchmarkRunStatus_ = nullptr;
    QLabel* benchmarkResultsTitle_ = nullptr;
    QLabel* benchmarkResultDetail_ = nullptr;
    bool benchmarkSelectionUpdating_ = false;
    bool benchmarkRunning_ = false;
    std::shared_ptr<std::atomic<bool>> benchmarkCancellation_;
    QScrollArea* generalScroll_ = nullptr;
    QScrollArea* presetsScroll_ = nullptr;
    QScrollArea* processingScroll_ = nullptr;
    QScrollArea* componentsScroll_ = nullptr;
    QLabel* tokenHeading_ = nullptr;
    QLabel* tokenDescription_ = nullptr;
    QLabel* tokenLink_ = nullptr;
    QLabel* quotaTitle_ = nullptr;
    QLabel* feedsTitle_ = nullptr;
    QLabel* feedsHint_ = nullptr;
    QLabel* languageTitle_ = nullptr;
    QLabel* languageHint_ = nullptr;
    QCheckBox* updateNotifications_ = nullptr;
    QCheckBox* updateAutoDownload_ = nullptr;
    QLabel* updateChannelLabel_ = nullptr;
    QComboBox* updateChannel_ = nullptr;
    QLabel* updateNotificationsHint_ = nullptr;
    QLabel* presetsHeading_ = nullptr;
    QLabel* presetsDescription_ = nullptr;
    QLabel* nativeHeading_ = nullptr;
    QLabel* nativeDescription_ = nullptr;
    QLabel* backendRowLabel_ = nullptr;
    QLabel* recipeRowLabel_ = nullptr;
    QLabel* runtimeModuleRowLabel_ = nullptr;
    QLabel* rifeHeading_ = nullptr;
    QFrame* animeJanaiManagerCard_ = nullptr;
    QFrame* nativeConfigCard_ = nullptr;
    QFrame* nativeAssetsCard_ = nullptr;
    QFrame* nativeRifeCard_ = nullptr;
    /// The stable id the recipe combo was given for the synthetic
    /// "not available" entry, so a retranslation can restate that one entry's
    /// caption without rebuilding the list and losing the user's selection.
    QString unavailableRecipeId_;
    /// True only for the duration of a retranslate pass. It is what stops the
    /// status refreshes the pass calls from re-reading the owned stores: a
    /// language switch changes words, and redrawing the same rows from the same
    /// facts would drop an in-flight job's visible state for nothing.
    bool retranslating_ = false;
    /// The resolved language that was live when this showing began, separate
    /// from the preference in the store: a preview must hand the user back the
    /// language they arrived in, and the store was never touched to produce it.
    QString openingLanguageCode_;
    /// The preference the selector showed when this showing began. It is what a
    /// rollback puts back, so a preference changed elsewhere meanwhile cannot
    /// masquerade as the one the user arrived with.
    QString openingLanguagePreference_;
    /// The preference whose preview is currently installed. It is what the
    /// selector falls back to when a replacement catalog is refused, and what
    /// Save knows the live language already corresponds to.
    QString previewLanguagePreference_;
    /// True once Save has written the choice or a rollback has run. A second
    /// done()/destruction must not repeat either.
    bool languageCommitted_ = false;
    /// True between done() and the next showing. A hide()/show() of the same
    /// round leaves the preview and its baseline alone; only a dialog that was
    /// finished and is being exec()d again starts a new baseline.
    bool roundDone_ = false;
    /// False while the selector's initial item is being chosen, so the preview
    /// handler never fires for construction or a retranslation.
    bool languageSelectorReady_ = false;

    // Native processing. The request is loaded once; backend and recipe widgets
    // start from it, and the availability snapshot is what the status explains.
    mplayer::native::NativePreferences nativePreferences_;
    mplayer::native::NativeAvailability nativeAvailability_;
    QComboBox* nativeBackend_ = nullptr;
    QComboBox* nativeRecipe_ = nullptr;
    NativeRifeControls* nativeRife_ = nullptr;
    QComboBox* runtimeChoice_ = nullptr;
    QLabel* runtimeHint_ = nullptr;
    QLabel* nativeStatus_ = nullptr;
    QLabel* nativeError_ = nullptr;

    AnimeJanaiManagerPanel* animeJanaiPanel_ = nullptr;

    /// The assets panel this dialog owns. The preparation providers are
    /// forwarded to it live, so one installed after construction still takes.
    NativeAssetsPanel* assetsPanel_ = nullptr;
    /// Borrowed from the window, which owns it for the process and may tear it
    /// down before this dialog's own teardown completes.
    QPointer<NativeComponentProvisioner> componentProvisioner_;
    ComponentStoreTab* componentStoreTab_ = nullptr;
    /// The Components tab handed in at construction, when this dialog is showing
    /// the app-owned one instead of a tab it created.
    ComponentStoreTab* adoptedComponents_ = nullptr;
    /// Parent that tab returns to. Kept separately so a release still happens
    /// when that parent is the main window; a QPointer because the home can go
    /// away while the dialog is open, and reparenting onto freed memory is a
    /// use-after-free.
    QPointer<QWidget> adoptedComponentsHome_;
    bool adoptedComponentsTab_ = false;
    NativePreparationContextProvider preparationContextProvider_;
    NativePreparationSourcePresence preparationSourcePresence_;
    NativePreparationContextRequest preparationContextRequest_;
    std::function<mplayer::native::Backend()> preparationDesiredBackendProvider_;
    NativePreparationFrameRequest preparationFrameRequest_;

    /// The feed selection as loaded, so `feedsChanged()` compares against what
    /// the user actually saw rather than the widget defaults.
    QSet<QString> initialFeeds_;
    /// Thread-safe liveness flag flipped in ~SettingsDialog() so worker-thread
    /// closures never hold or destroy a QPointer<SettingsDialog> off the GUI thread.
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

}  // namespace mikai::app
