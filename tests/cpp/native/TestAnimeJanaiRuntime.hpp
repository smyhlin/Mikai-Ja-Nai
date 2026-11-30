#pragma once

#include <QtTest/QTest>

class TestAnimeJanaiRuntime : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase();
  void init();
  void cleanup();
  void cleanupTestCase();
  void directRunRefusesExistingNativeTreeWithoutMutation();
  void directRunRefusesNativeRootOverrideWithoutMutation();
  void archiveListingValidatesTarMembersAndLinks();
  void interruptedRuntimeRecoversWithoutLoadingItsLibraries();
  void interruptedRuntimeRefusesUnverifiedClosure_data();
  void interruptedRuntimeRefusesUnverifiedClosure();
  void interruptedRuntimePreservesAmbiguousVerifiedBackups();
  void linuxRejectsDirectMlBeforeAcquisition();
  void linuxRejectsWindowsRuntimeAndPeDisguisedAsElf();
  void linuxImportsAbiExportingElfClosure();
  void tensorRtPlanCarriesTheBackendLoaderDir();
  void shellSafeLibDirAvoidsASplitLibraryPath();
  void linuxOfficialPairRequiresBothPinnedDigests();
  void missingInstallIsNotReady();
  void rtxRuntimeClosureAndPlatformContract();
  void missingRequiredBackendDependencyIsNotReady();
  void storedFailedRequestReprobesAfterDependencyInstall();
  void backendMismatchIsNotReady();
  void sizeAndDigestCorruptionAreRejected();
  void badPeAndUnsafeRecordPathAreRejected();
  void wrongArchitectureIsRejected();
  void reparseDependencyIsRejected();
  void cancelledImportDoesNotPublish();
  void cancelledReplacementPreservesPriorInstall();
  void unsupportedDispatcherIsNotReady();
  void unknownModelAndDefaultPlanRemainPure();
  void customOnnxImportIsAtomicAndRemovable();
  void customModelsPrepareAndStagePinnedContent();
  void externalModelsRequireExplicitPinAndRepin();
  void malformedOnnxModelIsRejected();
  void managerConfigParsesAndSerializesMultiChainSlotsAndTrtSettings();
  void invalidConfigFilesReportErrorsWithoutReplacingStoredSettings();
  void mixedConfigStepsRoundTripAndRejectInvalidData();
  void mixedAnime4KPlanUsesSourceSelectionWithoutAji();
  void stageCacheLeasesRefuseOverlapAndReleaseAtTerminal();
  void catalogWatcherReportsPastedRenamedAndRemovedModels();
  void catalogWatcherRearmsAfterAtomicReplacementAndInPlaceEdit();
  void catalogWatcherTracksMissingCreatedAndRecreatedDirectory();
  void catalogWatcherSwitchesOverrideWithoutWatchingOldDirectory();
  void catalogWatcherKeepsExternalPinsExplicit();
  void catalogWatcherObservesCompleteCatalogueBeyondLegacyLimits();
  void boundedMetadataReadAllowsAtomicRegistryReplacement();
  void metadataPublicationSerializesWithConcurrentBoundedRead();
  void pastedOwnedModelRequiresExplicitRegistration();
  void nativeKernelsHeldFramesTemporalFixAndEnhancedSceneRoundTrip();

 private:
  bool ownsFixture_ = false;
  bool ownsAnimeJanai_ = false;
};
