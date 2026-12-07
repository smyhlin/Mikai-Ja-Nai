#pragma once

#include <QtTest/QTest>

class TestWatchHistory : public QObject {
  Q_OBJECT

 private slots:
  void rewindingToTheBeginningClearsAnExistingResumePoint();
  void init();
  void cleanup();
  void persistsCurrentAndWatchedAcrossInstances();
  void isolatesTitlesFromEachOther();
  void keepsSpecialIdentifiersDistinctFromNumbers();
  void recordingCurrentLeavesWatchedAlone();
  void markingWatchedKeepsTheCurrentEpisode();
  void interleavedWritersPreserveUnrelatedProgress();
  void batchMarkingPreservesUnrelatedProgressAndPersists();
  void coalescedUpdatesFromSeparateInstancesKeepTheLatestMergedState();
  void writesAfterAFlushRemainDurable();
  void workerChangesAreSharedAndOnlyPersistAtFlush();
  void anExternalSettingsRemovalIsNotShadowedByAnOldSnapshot();
  void clearingHistoryRemovesThePersistedAndPendingSnapshot();
  void aCorruptedBlobReadsAsEmpty();
  void storesAOffsetAndResumesFromIt();
  void shortEpisodeCompletesBeforeTheResumeFloor();
  void finishingAnEpisodeWatchedClearsItsOffset();
  void aBarelyStartedEpisodeIsNotResumed();
  // P0-04 §5: two threads hammering one shared store must not lose a write.
  void twoThreadsMarkingDistinctEpisodesLoseNothing();
};
