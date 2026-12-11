#include "TestFavouriteTeams.hpp"

#include "app/state/FavouriteTeams.hpp"

#include <QSettings>
#include <QtTest/QTest>

using namespace mikai::app;

void TestFavouriteTeams::saveLoadCheckAndClearFavouriteTeam() {
  const QString testKey = QStringLiteral("test/favouriteTeamsUnit");
  QSettings().remove(testKey);

  FavouriteTeams store(testKey);
  QVERIFY(!store.favourite(QStringLiteral("7428")).has_value());

  store.setFavourite(QStringLiteral("7428"), QStringLiteral("MoonAnime"),
                     QStringLiteral("fanvoxua"), QStringLiteral("rel-1"));
  QVERIFY(store.isFavourite(QStringLiteral("7428"), QStringLiteral("moonanime"),
                            QStringLiteral("fanvoxua")));
  QVERIFY(store.isFavourite(QStringLiteral("7428"), QStringLiteral("moon"),
                            QStringLiteral("FanVoxUA")));

  const auto loaded = store.favourite(QStringLiteral("7428"));
  QVERIFY(loaded.has_value());
  QCOMPARE(loaded->provider, QStringLiteral("moonanime"));
  QCOMPARE(loaded->teamSlug, QStringLiteral("fanvoxua"));
  QCOMPARE(loaded->releaseId, QStringLiteral("rel-1"));

  store.clearFavourite(QStringLiteral("7428"));
  QVERIFY(!store.favourite(QStringLiteral("7428")).has_value());
  QSettings().remove(testKey);
}

void TestFavouriteTeams::migratesAliasesToCanonicalIdentity() {
  const QString key = QStringLiteral("test/favouriteAliasMigration");
  QSettings().remove(key);
  FavouriteTeams store(key);
  const QVariantMap ids{{QStringLiteral("mikai"), 7428},
                        {QStringLiteral("mal"), 1051},
                        {QStringLiteral("slug"), QStringLiteral("fixture-title")}};

  store.setFavourite(QStringLiteral("mal:1051"), QStringLiteral("moon"), QStringLiteral("team-b"));
  store.setFavourite(QStringLiteral("other-title"), QStringLiteral("moon"), QStringLiteral("other-team"));
  QCOMPARE(store.canonicalize(QStringLiteral("7428"), QStringLiteral("fixture-title"), ids), QStringLiteral("7428"));
  QVERIFY(store.isFavourite(QStringLiteral("7428"), QStringLiteral("moon"), QStringLiteral("team-b")));
  QVERIFY(!store.favourite(QStringLiteral("mal:1051")).has_value());

  store.setFavourite(QStringLiteral("fixture-title"), QStringLiteral("moon"), QStringLiteral("conflicting-team"));
  store.canonicalize(QStringLiteral("mal:1051"), QStringLiteral("fixture-title"), ids);
  QVERIFY(store.isFavourite(QStringLiteral("7428"), QStringLiteral("moon"), QStringLiteral("team-b")));
  store.clearFavourite(QStringLiteral("7428"));
  store.canonicalize(QStringLiteral("mal:1051"), QStringLiteral("fixture-title"), ids);
  QVERIFY(!store.favourite(QStringLiteral("7428")).has_value());
  QVERIFY(store.favourite(QStringLiteral("other-title")).has_value());
  QSettings().remove(key);
}
