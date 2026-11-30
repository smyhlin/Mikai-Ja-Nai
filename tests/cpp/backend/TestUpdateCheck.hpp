#pragma once

#include <QtTest/QTest>

class TestUpdateCheck : public QObject {
    Q_OBJECT
private slots:
    void comparesNumericVersionComponents();
    void rejectsMalformedAndUnsafeResponses();
    void ignoresPrereleaseAndDrafts();
  void parsesReleaseAssetsAndSha256Sums();
    void selectsExactlyOneChecksummedPlatformPackage();
    void parsesNightlyPrereleaseAndChannelSwitch();
    void portablePackageRootRequiresSafePackageLayout();
    void portableUpdaterPublishesVersionedPackageAndPreservesUserFiles();
    void portableUpdaterResolvesVersionedLauncher();
    void portableUpdaterRejectsEscapingLauncher_data();
    void portableUpdaterRejectsEscapingLauncher();
    void portableUpdaterRejectsArchiveLinkTraversal();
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
