#pragma once

#include <QtTest/QTest>

class TestPublicApiUi : public QObject {
  Q_OBJECT

 private slots:
  void titleMetadataPreservesUnknownCountsBadgesAndFutureAiring();
  void aWatchedFractionalEpisodeKeepsItsClassificationBadge();
  void licensedTitleShowsLegalInformation();
  void anUnlicensedTitleShowsNoLegalInformation();
  void catalogueFiltersRetainCanonicalSelectionsAndReset();
  void catalogueFilterSearchNarrowsChoices();
  void catalogueCheckboxIndicatorRowAndSpaceToggleOnce();
  void dictionaryRetryRefreshesTheOpenDialogAndPreservesDraft();
  void teamSortAndOrderKeepTheTeamScope();
  void licenseHolderChipUsesStructuredCatalogueFilters();
  void cancellingSearchLeavesAnActionableStateAndIgnoresItsLateReply();
  void teamBrowsingAndFilteringKeepSelectionsConsistent();
  void gridReturnRevealsSelectedCardAfterReflow();
  void teamLinksShowServiceNamesAndOpenOnlyOnActivation();
  void homeAndEscapeReturnFromTeamAndSearch();
  void escapeCancelsPendingTeamNavigationAtHome();
  void titleHomeSkipsHistoryAndEscapeUnwindsDetailsAndHistory();
  void explicitTitleAsksBeforePlaybackUnlessAllowed();
  void liveCoverShadingChangesWithoutResizing();
  void headerLogoTracksLightAndDarkAppearance();
  void invalidSelectedPosterFallsBackToHint();
  void decodedPosterScalesAfterExifRotation();
  void oversizedPosterDimensionsAreRefusedBeforeDecode();
  void titleSectionHeadersLetTheGradientThrough();
  void gradientPreviewKeepsItsLatestColorAndCancelRestoresIt();
  void aComponentsTabOutlivesTheProvisionerItsWindowOwns();
  void nativeMaintenanceDefersAutomaticSetupUntilFreshInventory();
  void filePlayerDefersOnlyAnExplicitSetupRequestDuringMaintenance();
  void directWindowDestructionKeepsTitleDependenciesAlive();
  void providerPreferenceLeadsMoonAndFallsBackDeterministically();
  void moonLeadsTheProviderTabsAndReleaseChips();
  void aTitleWithoutMoonKeepsItsFirstProvider();
  void anExplicitProviderChoiceOutlivesTheReleaseRebuild();
  void theReleaseEmbedResolvesToTheMoonSource();
  void aViewerChoiceLeadsTheProgrammaticWatchEmbed();
  void actionRowsShareOneControlHeightAndEqualWidths();
  void wrappedScoreLinesFillTheirTextColumn();
  void componentCardsKeepASingleLineBadgeAndASeparateCountLine();
  void componentUpscalerProgressKeepsPrecisionVariantNames();
  void componentsVerifyOptionalUpscalersBeforeAndAfterJoinedAcquisition();
  void theUpscalersPageListsEveryPinnedModel();
  void settingsPagesFitTheDialogMinimum();
  // P0-03: the OpenSubtitles key lives in the credential store, never in
  // plaintext QSettings.
  void openSubtitlesApiKeyMigratesOutOfQSettings();
  void openSubtitlesSaveFailureKeepsDialogEditable();
  void managerActionRowsShareOneWidth();
  void quickResumeIsOfferedOncePerEpisodeToken();
  void staleQuickResumeAnswerCannotAffectTheNextEpisode();
};

int runTestPublicApiUi(int argc, char** argv);
