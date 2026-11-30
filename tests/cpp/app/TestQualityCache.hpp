// The quality cache: signed HLS URLs, and the rules about how long they live.

#pragma once

#include <QtTest/QTest>

class TestQualityCache : public QObject {
  Q_OBJECT

 private slots:
  void init();
  void cleanup();

  void remembersAndReadsBackAQualityMap();
  void anUnknownEmbedHasNoQualities();
  void anEntryOlderThanTheTtlIsTreatedAsMissing();
  void anExpiredEntryIsPrunedRatherThanFlushed();
  void anEntryJustInsideTheTtlSurvives();
  void anEntryWithAnEmptyMapIsNotRemembered();
  void anEntryWithoutAnEmbedIsNotRemembered();
  void evictsTheOldestBeyondTheEntryCap();
  void staysAtTheCapAfterManyInserts();
  void clearDropsEveryEntry();
  void freshEntriesSurviveAFlushAndReload();
  void loadingPrunesExpiredEntriesBeforePersisting();
  void loadingEnforcesTheEntryCap();
  void loadingDoesNotDiscardPendingChanges();

  void noSourceIsRemembered();
  void noSourceExpiresAndSuccessClearsIt();
  void noSourceEntriesAreBounded();
  void noSourceIsNotWrittenToDisk();

  void forgetDropsBothTheEntryAndTheNegativeMark();
  void forgetSurvivesAFlushAndReload();
  void forgettingAnUnknownEmbedIsHarmless();

  void theTtlIsThirtyMinutes();
  void theEntryCapIsTwoHundredAndForty();

  // P0-06 §5 checks.
  void capsThreeHundredEntriesAtTwoHundredAndForty();
  void aCorruptBlobWarnsInsteadOfSilentlyDropping();
  void fetchedAtRoundTripsToTheMillisecond();
  void anOldDoubleSecondsBlobStillLoads();
};
