#pragma once

#include <QDialog>
#include <QRgb>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

#include "CompareLayout.hpp"
#include "PlayerPopups.hpp"
#include "VideoSession.hpp"

class QAction;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFrame;
class QKeyEvent;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QToolButton;
class TestComparePipeline;

namespace mplayer::native {
class AnimeJanaiCatalogWatcher;
}

namespace mplayer::shell {

struct AjiPreparationTask;
class CompareRenderer;
class CompareCanvas;
class CompareGrid;
class CompareGifExport;
class CompareClipExport;

// Each candidate renders in an isolated core from one immutable source PNG.
class CompareWindow : public QDialog {
    Q_OBJECT

public:
    CompareWindow(mplayer::VideoSession* session, const QString& currentCandidateId,
                  QWidget* parent = nullptr,
                  native::Backend ajiBackend = native::Backend::TensorRT);
    ~CompareWindow() override;

    QImage frozenFrame() const { return isolatedOriginal_; }
    std::optional<double> frozenPlaybackTimestamp() const { return frozenPlaybackTimestamp_; }
    uint64_t frozenSourceEpoch() const { return frozenSourceEpoch_; }
    QImage renderedSideA() const { return renderedA_; }
    QImage renderedSideB() const { return renderedB_; }
    bool comparisonPending() const {
        return rendering_ || captureFrameActive_ || pendingAjiPreparation_ ||
               !pendingAjiId_.isEmpty() || playbackReleasePending_ || playbackNeedsRecapture_;
    }
    /// True only while the frame capture is running. The show path captures
    /// synchronously and finishes with either a frozen frame or a named
    /// refusal, so a caller reads this to tell those two apart instead of
    /// guessing from a delay.
    bool captureInProgress() const { return captureFrameActive_; }
    /// Whether the window still owns the playback hold it took for its frozen
    /// frame. A capture can succeed and still lose the hold, which is a
    /// different fault from a refusal and must be named separately.
    bool playbackHeld() const { return playbackHoldActive_; }
    bool isPinned() const { return pinned_; }
    /// The stable id a side shows, empty before the pair is chosen. A catalogue
    /// refresh never moves it: an id the catalogue no longer offers stays here
    /// and is reported as unavailable instead of being replaced by a fallback.
    QString selectedCandidateId(int side) const;
    /// Every id the current catalogue offers for selection. Ids that a side
    /// still shows but the catalogue dropped are deliberately absent.
    QStringList candidateIds() const { return candidates_; }
    bool candidateAvailable(const QString& id) const { return candidates_.contains(id); }
    /// The named reason a candidate cannot render: its engine failure, or why
    /// the catalogue no longer offers it.
    QString candidateError(const QString& id) const;
    /// True while a catalogue change waits for an in-flight render to unwind.
    bool catalogueRefreshPending() const { return catalogueRefreshPending_; }
    QString captureError() const { return captureError_; }
    QString lockError() const { return lockError_; }
    int queuedNativeChanges() const {
        return session_ != nullptr ? session_->queuedNativeTransitions() : 0;
    }
    /// Explicit Recapture, including retrying previous render failures.
    void captureNow();
    void setAjiBackend(native::Backend backend);
    void setCurrentCandidateId(const QString& candidateId);

private slots:
    void onModeChanged(int index);
    void onSplitChanged(double value);
    void onFlickerChanged(int value);
    void onGainChanged(int value);
    void onFlickerTimeout();
    void exportComparison();
    void onCandidateChosen(int side, const QString& id);
    void onHoverPixel(int x, int y, bool valid, QRgb rgb);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    friend class ::TestComparePipeline;

    /// The app-owned words of the last settled build. Kept typed, never as
    /// display text, so a language switch can restate the summary in place.
    enum class BuildSummaryKind { None, Ready, Failed, Cancelled };

    void buildUi();
    void populateCandidates();
    void rebuildCandidates();
    void chooseDefaultSelection();
    void publishCandidateChoices();
    void refreshCandidates();
    void onCatalogChanged();
    void applyCatalogueRefresh();
    void scheduleCatalogueRefresh();
    void invalidateAjiCatalogueCache();
    QString unavailableReason(const QString& id) const;
    void retranslateUi();
    void refreshHoverText();
    void finishIsolatedBuild(BuildSummaryKind kind, const QString& detail = QString());
    QString buildSummaryText() const;
    void togglePin(bool pinned);
#ifdef Q_OS_WIN
    /// Moves the native window's topmost band to match `pinned_` without
    /// recreating the window, touching the Qt flag or replaying a show.
    void applyNativeTopmost();
#endif
    void toggleFullscreen();
    void syncFullscreenButton();
    void swapSides();
    void acquirePlaybackHold();
    bool playbackHoldOwned() const;
    void requestPlaybackHoldRelease();
    void finishDeferredPlaybackHoldRelease();
    void onPlaybackStateChanged(bool playing);
    void maintainPlaybackHold();
    void tryRecaptureAfterPause();
    void invalidateFrozenPlayback(const QString& reason);
    void clearGridPanes();
    void flushDeferredGridClear();
    void captureCurrentFrame();
    void captureFrame();
    QImage grabSettledFrame();
    std::optional<double> readPlaybackTimestamp();
    void render();
    void renderOnce();
    QImage renderIsolated(const QString& id);
    void abandonIsolatedRenderer();
    void finishIsolatedRetry();
    void dismissCandidateMenus();
    void updateInfo();
    void updateCanvasImages();
    void updateFlickerTimer();
    void updateExport();
    bool ensurePlanLock();
    void releasePlanLock();
    void onNativeStatusSettled();
    QString sideA() const;
    QString sideB() const;
    QString labelFor(const QString& id) const;

    QPointer<mplayer::VideoSession> session_;
    CompareCanvas* canvas_ = nullptr;
    CompareGrid* grid_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QComboBox* modeBox_ = nullptr;
    QComboBox* filterBox_ = nullptr;
    QPushButton* swapButton_ = nullptr;
    QPushButton* recaptureButton_ = nullptr;
    QPushButton* pinButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    QPushButton* exportButton_ = nullptr;
    QPointer<CompareGifExport> gifExport_;
    QPointer<CompareClipExport> clipExport_;
    bool exportDialogActive_ = false;
    QToolButton* fullscreenButton_ = nullptr;
    QAction* fullscreenAction_ = nullptr;
    QFrame* modeDivider_ = nullptr;
    QLabel* modeCaption_ = nullptr;
    QLabel* filterCaption_ = nullptr;
    QToolButton* fitButton_ = nullptr;
    QLabel* splitLabel_ = nullptr;
    QLabel* flickerLabel_ = nullptr;
    QLabel* gainLabel_ = nullptr;
    QSlider* splitSlider_ = nullptr;
    QSlider* flickerSlider_ = nullptr;
    QSlider* gainSlider_ = nullptr;
    QDoubleSpinBox* split_ = nullptr;
    QSpinBox* flicker_ = nullptr;
    QSpinBox* gain_ = nullptr;
    QWidget* modeControls_ = nullptr;
    QLabel* info_ = nullptr;
    QLabel* hover_ = nullptr;
    QLabel* hoverSwatch_ = nullptr;
    QLabel* zoom_ = nullptr;
    QTimer* flickerTimer_ = nullptr;
    ProcessingOverlay* processingOverlay_ = nullptr;
    bool buildOperationActive_ = false;
    BuildSummaryKind buildSummaryKind_ = BuildSummaryKind::None;
    QString buildFailureDetail_;
    native::AnimeJanaiCatalogWatcher* catalogWatcher_ = nullptr;
    bool catalogueRefreshPending_ = false;
    bool catalogueRefreshScheduled_ = false;
    bool pinned_ = false;
    bool togglingPin_ = false;
    bool presentationTransition_ = false;
    bool fullscreenRestoreMaximized_ = false;
    QRect fullscreenRestoreGeometry_;

    // Exact live pixels are retained only to guard main playback preservation;
    // canonical comparison input comes from the isolated unprocessed core.
    QImage frame_;
    std::shared_ptr<CompareRenderer> isolatedRenderer_;
    QImage isolatedOriginal_;
    uint64_t frozenSourceEpoch_ = 0;
    QString frozenSource_;
    std::optional<double> frozenPlaybackTimestamp_;
    QImage renderedA_;
    QImage renderedB_;
    QString renderedAId_;
    QString renderedBId_;
    native::Backend renderedBackend_ = native::Backend::TensorRT;
    QString captureError_;
    int zoomPercent_ = 100;
    int hoverX_ = 0;
    int hoverY_ = 0;
    QRgb hoverRgb_ = 0;
    bool hoverValid_ = false;
    quint64 positionEpoch_ = 0;
    quint64 seekEpoch_ = 0;
    QStringList candidates_;
    QVector<ChoiceEntry> choices_;
    /// Each offered id's catalogue label without the synthetic "unavailable"
    /// suffix, so a side whose model is dropped keeps its real name across
    /// refreshes instead of accumulating suffixes.
    QHash<QString, QString> choiceBaseLabels_;
    QHash<QString, native::Backend> ajiBackends_;
    /// Presets whose chain interpolates frames, decided from the preset and its
    /// activation ranges rather than from an id prefix.
    QHash<QString, bool> presetTemporal_;
    // Cached render attempts, independent of availability in the catalogue.
    QHash<QString, QString> renderErrors_;
    QStringList selection_;
    QString currentCandidateId_;
    native::Backend ajiBackend_ = native::Backend::TensorRT;
    CompareMode mode_ = CompareMode::SideBySide;
    bool flickerShowA_ = true;

    std::optional<mplayer::VideoSession::NativePlanLock> nativeLock_;
    /// Held while the window owns the captured picture: the panes must be
    /// comparable whatever display mode the viewer saved (GOAL-H2).
    std::optional<mplayer::VideoScaleFitLock> scaleFitLock_;
    QString lockError_;
    bool lockRetryArmed_ = false;
    bool rendering_ = false;
    bool renderQueued_ = false;
    bool playbackHoldActive_ = false;
    bool playbackHoldOriginalPlaying_ = false;
    bool playbackHoldMutation_ = false;
    bool playbackReleasePending_ = false;
    bool deferredPlanLockRelease_ = false;
    bool playbackHoldFailed_ = false;
    bool playbackNeedsRecapture_ = false;
    bool captureFrameActive_ = false;
    bool playbackHoldRetryScheduled_ = false;
    int playbackHoldRetryCount_ = 0;
    uint64_t playbackHoldSourceEpoch_ = 0;
    quint64 playbackHoldGeneration_ = 0;
    quint64 selectionGeneration_ = 0;
    quint64 activeRenderGeneration_ = 0;
    QString pendingAjiId_;
    bool pendingAjiPreparation_ = false;
    std::shared_ptr<AjiPreparationTask> preparationTask_;
    int menuActivationDepth_ = 0;
    bool gridTeardownDeferred_ = false;
};

}  // namespace mplayer::shell
