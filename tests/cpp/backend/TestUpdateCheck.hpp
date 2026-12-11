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
    void selectsNewestCompleteVersionedNightly();
    void gatesManualAndAutomaticOffersByInstallFormat();
    void refusesAnOpenOfferAfterChannelChange();
    void keepsTheOfferedAssetsAfterPublication();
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
#ifdef Q_OS_LINUX
    void linuxUpdaterRollsBackUnlaunchableReplacement_data();
    void linuxUpdaterRollsBackUnlaunchableReplacement();
    void linuxUpdaterRefusesConcurrentTransaction();
    void linuxUpdaterPreservesBackupWithoutStartupReceipt();
    void linuxUpdaterRetainsOnlyOneConfirmedBackup();
#endif
    void windowsUpdaterRollsBackUnlaunchableExecutable();


};

int runTestUpdateCheck(int argc, char** argv);
