#pragma once

#include <QtTest/QTest>

class TestUpdateCheck : public QObject {
    Q_OBJECT
private slots:
    void comparesNumericVersionComponents();
    void rejectsMalformedAndUnsafeResponses();
    void ignoresPrereleaseAndDrafts();
  void parsesReleaseAssetsAndSha256Sums();
  void parsesNightlyPrereleaseAndChannelSwitch();
    void portablePackageRootRequiresSafePackageLayout();
    void portableUpdaterPublishesVersionedPackageAndPreservesUserFiles();
    void portableUpdaterRefusesRunningApplication();
    void portableUpdaterRejectsMalformedArchiveAndPayload_data();
    void portableUpdaterRejectsMalformedArchiveAndPayload();
    void portableUpdaterLeavesOriginalOnCopyFailure();
    void portableUpdaterDoesNotFollowDestinationLinks();
    void portableUpdaterPreservesPreviousOnPublishFailure_data();
    void portableUpdaterPreservesPreviousOnPublishFailure();
    void appImageUpdaterStagesBeforeReplacingOriginal();
    void windowsUpdaterRollsBackUnlaunchableExecutable();


};

int runTestUpdateCheck(int argc, char** argv);
