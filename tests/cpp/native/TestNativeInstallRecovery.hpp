#pragma once

#include <QtTest/QTest>

// Transaction tests use a tiny deterministic validator; AJI/RIFE suites cover
// their production validators separately. No runtime library is executed here.
class TestNativeInstallRecovery : public QObject {
    Q_OBJECT
private slots:
    void restoresUniqueBackupAndIsIdempotent();
    void quarantinesInvalidCanonicalBeforeRestoring();
    void preservesAmbiguousOrInvalidCandidates_data();
    void preservesAmbiguousOrInvalidCandidates();
    void validCanonicalRemovesOnlyVerifiedBackups();
    void rejectsRedirectedTargetsAndBackupMembers();
    void cancellationDuringValidationLeavesTreesUntouched();
    void failedRecoveryPreservesEverySurvivingCopy_data();
    void failedRecoveryPreservesEverySurvivingCopy();
    void invalidStageCannotReplaceTheCanonical();
    void failedPublicationRollsBackOrKeepsThePreviousCopy_data();
    void failedPublicationRollsBackOrKeepsThePreviousCopy();
    void publicationPreservesAnUnverifiedPreviousTree();
    void competingTransactionsCannotAcquireTheSameLock();
    void pruningSkipsStagesProtectedByInstallLocks();
};
