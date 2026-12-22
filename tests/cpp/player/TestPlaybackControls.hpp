// Consumer-visible transport and source-transition regressions for the native
// Qt Quick player. Runtime cases use the explicitly selected real libmpv module.

#pragma once

#include <QtCore/QString>
#include <QtTest/QTest>

class TestPlaybackControls : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void subtitleDownloadsUseOnlyDocumentedHttpsHosts();

    void transportActionsUpdateTypedControllerAndSessionState();
    void nestedEnhancementMenuActivatesTheSelectedPreset();
    void qualityMenuSortsAvailableHeightsDescendingAndMaintainsSelection();
    void keyboardStepsAreResolvedByTheSessionCore();
    void enginePauseHoldRetainsExplicitPauseIntent();
    void processingSelectionDuringOpenTracksCurrentSource_data();
    void processingSelectionDuringOpenTracksCurrentSource();
    void compactPipKeepsTheSameWindowAndSession();
    void quickTimelinePointerSeeksAndTimeLabelsFormat();
    void variantTransitionPreservesPositionPauseRateAndFirstReport();
    void episodeRestartRetainsExplicitPauseIntent();
    void refreshedStreamAndRetryPreservePositionAndPause();
    void streamRecoveryIsScopedToEachOpenAttempt();
    void keyboardEpisodeAndFullscreenShortcutsReachScene();
    void speedSliderTracksPresetsAndTabOrder();
    void pendingResumeSurvivesPartialDurationAndSuppressesProgress();
    void unknownDurationKeepsClockAndDoesNotRewindOnKeyboardSeek();
    void skipAndResumeIgnoreStalePositionReports();
    void explicitStartBypassesHistoryAtZeroAndShortOffsets();
    void droppedSidecarsPreserveSourceAndPlaybackLinksRouteToApp_data();
    void droppedSidecarsPreserveSourceAndPlaybackLinksRouteToApp();
    void queuedDroppedTracksAreRetiredBeforeDeferredReplacement_data();
    void queuedDroppedTracksAreRetiredBeforeDeferredReplacement();
    void sidecarPickersExposeDropFormats_data();
    void sidecarPickersExposeDropFormats();
    void subtitleCriteriaEditsRetireResultsAndQueuedReplies_data();
    void subtitleCriteriaEditsRetireResultsAndQueuedReplies();
    void downloadedSubtitlesRemainAvailableUntilStoreDestruction();
    void skipForwardUsesEightyFiveSecondsWhenReachable();
    void skipAtEndDoesNotRestartTheSource();
    void eofEmitsFinishedOnceWithoutSteppingTheHost();
    void asynchronousUnfilteredCaptureUsesTheSessionCallback();
    void droppedNonMediaFilesAreIgnoredAndExtensionlessVideoLoads();
    void unreachableStartSettlesAndNonSeekableBlocksSeek();

private:
    bool requireRuntime();
    QString selectionError_;
};
