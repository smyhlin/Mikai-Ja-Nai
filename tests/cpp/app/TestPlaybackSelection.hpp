#pragma once

#include <QObject>

class TestPlaybackSelection : public QObject {
  Q_OBJECT

 private slots:
  void watchedRunsAndLabelOnlySpecialsResolveExactly();
  void aVariantPlaylistKeepsItsReleaseProviderAndMissingEpisodes();
  void emptyReleasesReturnsInvalid();
  void sharedLinkOverridesFavouriteAndDefault();
  void sharedReleaseMustMatchExactly();
  void favouriteTeamWinsOverDefaultProvider();
  void missingFavouriteProviderFallsBackCleanly();
  void watchesAdvanceToNextNumericOrSpecialEpisode();
  void episodeOrderingHandlesDecimalsAndOva();
  void teamlessSharedLinkResolvesAcrossTeamBackedReleases();
  void moonAnimeAliasMatchesMoonSources();
};
