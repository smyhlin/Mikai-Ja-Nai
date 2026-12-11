#include "TestPlaybackSelection.hpp"

#include "app/support/PlaybackSelection.hpp"

#include <QtTest/QTest>

namespace {

using namespace mikai::app::selection;
using mikai::backend::Episode;
using mikai::backend::Release;
using mikai::backend::Source;
using mikai::backend::Team;

Release makeRelease(const QString& id, const QString& teamSlug, const QString& teamName,
                    const QString& provider, const QStringList& episodes) {
  Release r;
  r.id = id;
  r.kind = QStringLiteral("voice");
  if (!teamSlug.isEmpty()) {
    r.teams.push_back(Team{1, teamSlug, teamName});
  }
  for (const QString& ep : episodes) {
    Episode e;
    e.number = ep;
    e.sources.push_back(Source{provider, QStringLiteral("https://example.test/") + ep});
    r.episodes.push_back(e);
  }
  return r;
}

}  // namespace

void TestPlaybackSelection::emptyReleasesReturnsInvalid() {
  const SelectionResult res = resolve(SelectionInput{});
  QVERIFY(!res.valid);
  QCOMPARE(res.reason, SelectionReason::None);
}

void TestPlaybackSelection::sharedLinkOverridesFavouriteAndDefault() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("2")}),
      makeRelease(QStringLiteral("r2"), QStringLiteral("team-b"), QStringLiteral("Team B"),
                  QStringLiteral("ashdi"), {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")}),
  };
  in.defaultProvider = QStringLiteral("moon");
  in.favouriteProvider = QStringLiteral("moon");
  in.favouriteTeamSlug = QStringLiteral("team-a");
  in.sharedProvider = QStringLiteral("ashdi");
  in.sharedTeamSlug = QStringLiteral("team-b");
  in.sharedEpisode = QStringLiteral("3");
  in.sharedTimeSec = 142;

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.reason, SelectionReason::SharedLink);
  QCOMPARE(res.releaseIndex, 1);
  QCOMPARE(res.provider, QStringLiteral("ashdi"));
  QCOMPARE(res.teamSlug, QStringLiteral("team-b"));
  QCOMPARE(res.episodeNumber, QStringLiteral("3"));
  QCOMPARE(res.startTimeSec, std::optional<int>(142));
}

void TestPlaybackSelection::sharedReleaseMustMatchExactly() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("solo"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("ashdi"), {QStringLiteral("7"), QStringLiteral("8")}),
      makeRelease(QStringLiteral("collaboration"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("ashdi"), {QStringLiteral("7")}),
  };
  in.releases[1].teams.push_back(Team{2, QStringLiteral("team-b"), QStringLiteral("Team B")});
  in.releases[0].episodes[0].sources.push_back(
      Source{QStringLiteral("moon"), QStringLiteral("https://example.test/moon/7")});
  in.sharedProvider = QStringLiteral("ashdi");
  in.sharedTeamSlug = QStringLiteral("team-a");
  in.sharedEpisode = QStringLiteral("7");
  in.sharedTimeSec = 96;
  QCOMPARE(resolve(in).releaseIndex, 0);

  in.sharedReleaseId = QStringLiteral("collaboration");
  const SelectionResult result = resolve(in);
  QVERIFY(result.valid);
  QCOMPARE(result.releaseIndex, 1);
  QCOMPARE(result.episodeNumber, QStringLiteral("7"));
  QCOMPARE(result.startTimeSec, std::optional<int>(96));

  in.sharedEpisode = QStringLiteral("8");
  QVERIFY(!resolve(in).valid);
  in.sharedEpisode = QStringLiteral("7");
  in.sharedProvider = QStringLiteral("moon");
  QVERIFY(!resolve(in).valid);
  in.sharedProvider = QStringLiteral("ashdi");
  in.sharedReleaseId = QStringLiteral("missing");
  QVERIFY(!resolve(in).valid);
}

void TestPlaybackSelection::favouriteTeamWinsOverDefaultProvider() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("2")}),
      makeRelease(QStringLiteral("r2"), QStringLiteral("team-b"), QStringLiteral("Team B"),
                  QStringLiteral("tortuga"), {QStringLiteral("1"), QStringLiteral("2")}),
  };
  in.defaultProvider = QStringLiteral("moon");
  in.favouriteProvider = QStringLiteral("tortuga");
  in.favouriteTeamSlug = QStringLiteral("team-b");

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.reason, SelectionReason::FavouriteTeam);
  QCOMPARE(res.releaseIndex, 1);
  QCOMPARE(res.provider, QStringLiteral("tortuga"));
  QCOMPARE(res.teamSlug, QStringLiteral("team-b"));
}

void TestPlaybackSelection::missingFavouriteProviderFallsBackCleanly() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("2")}),
  };
  in.defaultProvider = QStringLiteral("moon");
  in.favouriteProvider = QStringLiteral("vanished-provider");
  in.favouriteTeamSlug = QStringLiteral("vanished-team");

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.reason, SelectionReason::PreferredProvider);
  QCOMPARE(res.releaseIndex, 0);
  QCOMPARE(res.provider, QStringLiteral("moon"));
}

void TestPlaybackSelection::watchesAdvanceToNextNumericOrSpecialEpisode() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("moon"),
                  {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("2.5"), QStringLiteral("OVA")}),
  };
  in.defaultProvider = QStringLiteral("moon");
  in.currentEpisode = QStringLiteral("2");
  in.watchedEpisodes = {QStringLiteral("1"), QStringLiteral("2")};

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.episodeNumber, QStringLiteral("2.5"));
}

void TestPlaybackSelection::episodeOrderingHandlesDecimalsAndOva() {
  QVERIFY(compareEpisodeNumbers(QStringLiteral("2"), QStringLiteral("10")) < 0);
  QVERIFY(compareEpisodeNumbers(QStringLiteral("12"), QStringLiteral("12.5")) < 0);
  QVERIFY(compareEpisodeNumbers(QStringLiteral("12.5"), QStringLiteral("13")) < 0);
  QVERIFY(compareEpisodeNumbers(QStringLiteral("13"), QStringLiteral("OVA")) < 0);
}

void TestPlaybackSelection::teamlessSharedLinkResolvesAcrossTeamBackedReleases() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("team-a"), QStringLiteral("Team A"),
                  QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("2")}),
      makeRelease(QStringLiteral("r2"), QStringLiteral("team-b"), QStringLiteral("Team B"),
                  QStringLiteral("ashdi"), {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")}),
  };
  in.defaultProvider = QStringLiteral("moon");
  in.sharedProvider = QStringLiteral("ashdi");
  in.sharedEpisode = QStringLiteral("3");
  in.sharedTimeSec = 95;

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.reason, SelectionReason::SharedLink);
  QCOMPARE(res.releaseIndex, 1);
  QCOMPARE(res.provider, QStringLiteral("ashdi"));
  QCOMPARE(res.teamSlug, QStringLiteral("team-b"));
  QCOMPARE(res.episodeNumber, QStringLiteral("3"));
  QCOMPARE(res.startTimeSec, std::optional<int>(95));
}

void TestPlaybackSelection::moonAnimeAliasMatchesMoonSources() {
  SelectionInput in;
  in.releases = {
      makeRelease(QStringLiteral("r1"), QStringLiteral("fanvoxua"), QStringLiteral("FanVoxUA"),
                  QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("12.5")}),
  };
  in.defaultProvider = QStringLiteral("ashdi");
  in.sharedProvider = QStringLiteral("MoonAnime");
  in.sharedTeamSlug = QStringLiteral("fanvoxua");
  in.sharedEpisode = QStringLiteral("12.5");
  in.sharedTimeSec = 754;

  const SelectionResult res = resolve(in);
  QVERIFY(res.valid);
  QCOMPARE(res.reason, SelectionReason::SharedLink);
  QCOMPARE(res.releaseIndex, 0);
  QCOMPARE(res.provider, QStringLiteral("moon"));
  QCOMPARE(res.teamSlug, QStringLiteral("fanvoxua"));
  QCOMPARE(res.episodeNumber, QStringLiteral("12.5"));
  QCOMPARE(res.startTimeSec, std::optional<int>(754));
}

void TestPlaybackSelection::watchedRunsAndLabelOnlySpecialsResolveExactly() {
  SelectionInput in;
  in.releases = {makeRelease(QStringLiteral("r1"), {}, {}, QStringLiteral("moon"),
                            {QStringLiteral("1"), QStringLiteral("2"),
                             QStringLiteral("3"), QStringLiteral("4")})};
  in.currentEpisode = QStringLiteral("2");
  in.watchedEpisodes = {QStringLiteral("2"), QStringLiteral("3")};
  QCOMPARE(resolve(in).episodeNumber, QStringLiteral("4"));
  in.watchedEpisodes.insert(QStringLiteral("4"));
  QCOMPARE(resolve(in).episodeNumber, QStringLiteral("2"));
  in.watchedEpisodes.remove(QStringLiteral("2"));
  QCOMPARE(resolve(in).episodeNumber, QStringLiteral("2"));
  Episode special;
  special.label = QStringLiteral("Special 1 & OVA");
  special.sources.push_back(Source{QStringLiteral("moon"), QStringLiteral("https://example.test/special")});
  in.releases[0].episodes.append(special);
  in.sharedProvider = QStringLiteral("moon");
  in.sharedEpisode = special.label;
  in.sharedTimeSec = 60;
  const auto selected = resolve(in);
  QCOMPARE(selected.reason, SelectionReason::SharedLink);
  QCOMPARE(selected.episodeNumber, special.label);
  QCOMPARE(selected.startTimeSec, std::optional<int>(60));
}

void TestPlaybackSelection::aVariantPlaylistKeepsItsReleaseProviderAndMissingEpisodes() {
  auto original = makeRelease(QStringLiteral("original"), QStringLiteral("a"), {},
                              QStringLiteral("moon"), {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")});
  auto chosen = makeRelease(QStringLiteral("chosen"), QStringLiteral("b"), {},
                            QStringLiteral("ashdi"), {QStringLiteral("3"), QStringLiteral("1")});
  for (auto& episode : chosen.episodes) {
    const QString number = episode.number.toString();
    episode.sources[0].embed_url = QStringLiteral("https://chosen.example/") + number;
    episode.sources.append(Source{QStringLiteral("moon"), QStringLiteral("https://other.example/") + number});
  }
  const auto resolved = sourcePlaylist({original, chosen}, QStringLiteral("https://chosen.example/1"),
                                      QStringLiteral("1"));
  QCOMPARE(resolved.releaseIndex, 1);
  QCOMPARE(resolved.provider, QStringLiteral("ashdi"));
  QCOMPARE(resolved.currentIndex, 0);
  QCOMPARE(resolved.items.size(), 2);
  QCOMPARE(resolved.items.at(0).episodeNumber, QStringLiteral("1"));
  QCOMPARE(resolved.items.at(1).episodeNumber, QStringLiteral("3"));
  QCOMPARE(resolved.items.at(1).embedUrl, QStringLiteral("https://chosen.example/3"));
  const auto withGap = sourcePlaylist({original, chosen}, QStringLiteral("https://chosen.example/1"),
                                     QStringLiteral("1"), {QStringLiteral("1"), QStringLiteral("2"),
                                                            QStringLiteral("3")});
  QCOMPARE(withGap.items.size(), 3);
  QCOMPARE(withGap.items.at(1).episodeNumber, QStringLiteral("2"));
  QVERIFY(withGap.items.at(1).embedUrl.isEmpty());
  QCOMPARE(withGap.items.at(2).embedUrl, QStringLiteral("https://chosen.example/3"));
  QVERIFY(sourcePlaylist({original, chosen}, QStringLiteral("https://missing.example/1"),
                         QStringLiteral("1")).items.isEmpty());
}
