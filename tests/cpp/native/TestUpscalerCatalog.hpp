#pragma once

#include <QtTest/QTest>

class TestUpscalerCatalog : public QObject {
    Q_OBJECT

private slots:
    void theCataloguePinsFourGraphsWithExactDigests();
    void everyRowResolvesByIdFileNameAndStem();
    void everyRowResolvesByItsOwnDigestAndNoOther();
    void theScaleAndPrecisionMatchThePublishedGraphs();
    void theUrlsStayOnTheirPinnedHosts();
    void anUnknownIdentifierResolvesNothing();
    void onlyThePinnedBytesVerify();
    void aTruncatedOrForeignDownloadIsRefusedByName();
    void anUpscalerSelectionIsNotTreatedAsAPreset();
    void modelPublisherHostsAreExplicitAndHttpsOnly();
    void modelCopyReadsBoundedChunksAndStopsAtThePin();
    void aModelFileIsPublishedWithoutConsumingItsSource();
    void installedUpscalersDistinguishVerificationCorruptionAndAbsence();
    void concurrentAndQueuedRequestsReuseOneUpscalerTransfer();
    void upscalerCancellationBelongsToEachSubscriber_data();
    void upscalerCancellationBelongsToEachSubscriber();
    void invalidModelFilesLeaveNoPublishedGraphOrPartial();
    void cancellingWhileStagingAModelRemovesOnlyTheNewCopy();
    void spatialFilePublicationRejectsWrongPinsAndCancellation();
};
