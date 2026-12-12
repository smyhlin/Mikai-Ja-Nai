#include <QToolButton>
#include "TestFeedRender.hpp"

#include <backend/MikaiClient.hpp>
#include <dialogs/ComponentStoreTab.hpp>
#include <dialogs/SettingsDialog.hpp>
#include <native/components/AnimeJanaiBuildLog.hpp>
#include <native/components/AnimeJanaiConfig.hpp>
#include <pages/MainWindow.hpp>
#include <pages/SearchPage.hpp>
#include <pages/SearchPageInternal.hpp>
#include <pages/TitlePage.hpp>
#include <player/quick/PlayerController.hpp>
#include <player/quick/PlayerMenuModel.hpp>
#include <player/quick/PlayerWindow.hpp>
#include <state/QualityCache.hpp>
#include <state/WatchHistory.hpp>
#include <support/I18n.hpp>
#include <theme/Metrics.hpp>
#include <widgets/FailureView.hpp>
#include <widgets/RangePager.hpp>
#include <widgets/RateLimitLabel.hpp>
#include <widgets/TitleCard.hpp>
#include <workers/Runner.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QPair>
#include <QtCore/QPointer>
#include <QtCore/QScopeGuard>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QStringList>
#include <QtCore/QPointer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTemporaryFile>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QContextMenuEvent>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkProxy>
#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#endif
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <algorithm>
#include <limits>
#include <cstdio>

#include <QtGui/QGuiApplication>
#include <QtQuick/QQuickItem>
#include <QtTest/QSignalSpy>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QWidget>

using mikai::app::ComponentStoreTab;
using mikai::app::FailureView;
using mikai::app::MainWindow;
using mikai::app::QualityCache;
using mikai::app::RangePager;
using mikai::app::Runner;
using mikai::app::SettingsDialog;
using mikai::app::SearchPage;
using mikai::app::TitleCard;
using mikai::app::TitlePage;
using mikai::app::WatchHistory;
using mikai::backend::SearchResult;
using mikai::backend::MikaiClient;
using mplayer::native::AnimeJanaiBuildGate;
using mplayer::native::AnimeJanaiBuildLogEvent;
using mplayer::native::Backend;
using mplayer::native::classifyAnimeJanaiBuildLog;

namespace {

/// How many titles the canned /anime answers with, and how many episodes the
/// canned release carries. The assertions count exactly these.
constexpr int kCards = 6;
constexpr int kEpisodes = 12;
constexpr int kRef = 7428;

/// A 1x1 PNG, so artwork loads over the same loopback socket instead of leaving
/// the machine. Nothing in this file resolves a public name.
QByteArray onePixelPng() {
  static const unsigned char bytes[] = {
      0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
      0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4,
      0x89, 0x00, 0x00, 0x00, 0x0a, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x00, 0x01, 0x00, 0x00,
      0x05, 0x00, 0x01, 0x0d, 0x0a, 0x2d, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae,
      0x42, 0x60, 0x82};
  return QByteArray(reinterpret_cast<const char*>(bytes), static_cast<int>(sizeof(bytes)));
}

QJsonObject imageVariant(const QString& url) {
  QJsonObject variant;
  variant.insert(QStringLiteral("webp"), url);
  variant.insert(QStringLiteral("jpg"), url);
  return variant;
}

QJsonObject posterSet(const QString& url) {
  QJsonObject posters;
  posters.insert(QStringLiteral("big"), imageVariant(url));
  posters.insert(QStringLiteral("medium"), imageVariant(url));
  posters.insert(QStringLiteral("small"), imageVariant(url));
  return posters;
}

QJsonObject titles(const QString& ua, const QString& english, const QString& original) {
  QJsonObject out;
  out.insert(QStringLiteral("ua"), ua);
  out.insert(QStringLiteral("english"), english);
  out.insert(QStringLiteral("original"), original);
  return out;
}

QJsonObject summary(int id, const QString& name, const QString& poster, const QString& format) {
  QJsonObject ids;
  ids.insert(QStringLiteral("mikai"), id);

  QJsonObject images;
  images.insert(QStringLiteral("poster"), posterSet(poster));

  QJsonObject entry;
  entry.insert(QStringLiteral("ids"), ids);
  entry.insert(QStringLiteral("titles"), titles(name, name, name));
  entry.insert(QStringLiteral("year"), 2026);
  entry.insert(QStringLiteral("format"), format);
  entry.insert(QStringLiteral("status"), QStringLiteral("ongoing"));
  entry.insert(QStringLiteral("episodes"), kEpisodes);
  entry.insert(QStringLiteral("images"), images);
  return entry;
}

/// The values one query parameter carried, so a canned answer can react to a
/// filter the way the real API does.
QStringList queryValue(const QString& target, const QString& key) {
  const int query = target.indexOf(QLatin1Char('?'));
  if (query < 0) {
    return {};
  }
  const QStringList pairs = target.mid(query + 1).split(QLatin1Char('&'));
  for (const QString& pair : pairs) {
    const int eq = pair.indexOf(QLatin1Char('='));
    if (eq > 0 && pair.left(eq) == key) {
      return pair.mid(eq + 1).split(QLatin1Char(','));
    }
  }
  return {};
}

/// The title page's description, long enough to be truncated behind its
/// "Read more" action. It is API data, so both language switches must show the
/// same bytes: only the app's own caption next to it is translated.
QString cannedDescription() {
  return QStringLiteral(
             "Опис для тесту. Ця сторінка перевіряє, що дані, які повернув сервер, "
             "залишаються незмінними, коли мова інтерфейсу перемикається. "
             "Текст опису не є підписом застосунку, тому його не можна перекладати "
             "чи скорочувати без дії читача. ")
      + QStringLiteral(
             "Довгий опис також перевіряє, що кнопка розгортання не зникає під час "
             "зміни мови, а вже відкритий текст не згортається назад у попередній стан.");
}

/// A synopsis that is genuinely several screens long, for the case that has to
/// prove the expand action is reachable. The shared fixture is deliberately
/// shorter: how far it wraps depends on the platform's font and on the width of
/// the column, so a case that asserts a collapsed preview brings its own text
/// instead of inheriting whatever a font happens to fit in three lines.
QString longCannedDescription() {
  return QStringLiteral(
             "Перший абзац довгого опису. Він описує події, які відбуваються на "
             "початку історії, і навмисно не вміщується у три рядки попереднього "
             "перегляду, щоб кнопка розгортання мала що показати читачеві. ")
      + QStringLiteral(
             "Другий абзац продовжує розповідь: герої вирушають у подорож, "
             "зустрічають нових союзників, втрачають старі зв'язки й поступово "
             "розуміють, що причина подій глибша, ніж здавалося спочатку. ")
      + QStringLiteral(
             "Третій абзац додає контекст про світ: правила, які тут діють, не "
             "пояснюються прямо, і читач має збирати їх із деталей, розкиданих по "
             "всьому тексту, разом із натяками на минуле окремих персонажів. ")
      + QStringLiteral(
             "Четвертий абзац завершує опис і наголошує, що повний текст не можна "
             "скорочувати без дії читача: попередній перегляд лише ховає решту за "
             "кнопкою, а самі дані сервера залишаються незмінними.");
}

QJsonObject detail(int id, const QString& name, const QString& poster, bool longTitle = false,
                   bool discovery = false) {
  QJsonObject out = summary(id, name, poster, QStringLiteral("tv"));
  out.insert(QStringLiteral("description"), cannedDescription());
  out.insert(QStringLiteral("startDate"), QStringLiteral("2026-01-04"));
  out.insert(QStringLiteral("source"), QStringLiteral("manga"));
  out.insert(QStringLiteral("studio"), QStringLiteral("Test Studio"));
  out.insert(QStringLiteral("country"), QStringLiteral("JP"));
  out.insert(QStringLiteral("ageRating"), QStringLiteral("PG-13"));
  if (longTitle) {
    out.insert(QStringLiteral("titles"),
               titles(QStringLiteral("Надзвичайно довга українська назва серіалу для перевірки "
                                    "перенесення заголовка на вузькому екрані"),
                      QStringLiteral("A deliberately long English title for responsive layout"),
                      QStringLiteral("Original long title")));
  }
  if (discovery) {
    QJsonArray relations;
    QJsonObject relation;
    relation.insert(QStringLiteral("kind"), QStringLiteral("prequel"));
    relation.insert(QStringLiteral("anime"),
                    summary(9001, QStringLiteral("Related fixture"), poster, QStringLiteral("tv")));
    relations.append(relation);
    out.insert(QStringLiteral("relations"), relations);
    QJsonArray similar;
    similar.append(summary(9002, QStringLiteral("Similar fixture"), poster, QStringLiteral("tv")));
    out.insert(QStringLiteral("similar"), similar);
  }

  QJsonObject episodes;
  episodes.insert(QStringLiteral("total"), kEpisodes);
  episodes.insert(QStringLiteral("aired"), kEpisodes);
  out.insert(QStringLiteral("episodes"), episodes);

  QJsonObject scores;
  scores.insert(QStringLiteral("average"), 8.5);
  scores.insert(QStringLiteral("count"), 1234);
  out.insert(QStringLiteral("scores"), scores);
  return out;
}

QJsonObject release(const QString& kind, const QString& teamName, const QString& embedBase,
                    int episodeCount = kEpisodes, bool specials = false) {
  QJsonObject team;
  team.insert(QStringLiteral("id"), 1);
  team.insert(QStringLiteral("slug"), QStringLiteral("test-team"));
  team.insert(QStringLiteral("name"), teamName);

  QJsonArray teams;
  teams.append(team);

  QJsonArray episodes;
  for (int number = 1; number <= episodeCount; ++number) {
    QJsonObject source;
    source.insert(QStringLiteral("provider"), QStringLiteral("ashdi"));
    source.insert(QStringLiteral("embedUrl"), embedBase + QStringLiteral("/%1").arg(number));

    QJsonArray sources;
    sources.append(source);

    QJsonObject episode;
    episode.insert(QStringLiteral("number"),
                   specials ? QJsonValue(QStringLiteral("OVA %1").arg(number))
                            : QJsonValue(number));
    episode.insert(QStringLiteral("label"),
                   specials ? QStringLiteral("OVA %1").arg(number)
                            : QStringLiteral("Episode %1").arg(number));
    episode.insert(QStringLiteral("sources"), sources);
    episodes.append(episode);
  }

  QJsonObject out;
  out.insert(QStringLiteral("id"), QStringLiteral("release-") + kind);
  out.insert(QStringLiteral("kind"), kind);
  out.insert(QStringLiteral("isCollab"), false);
  out.insert(QStringLiteral("teams"), teams);
  out.insert(QStringLiteral("episodesCount"), episodeCount);
  out.insert(QStringLiteral("episodes"), episodes);
  return out;
}

/// A loopback endpoint that answers the API routes the two pages use, from
/// canned payloads, or fails every request the way a dead origin does.
class CannedApi : public QObject {
 public:
  enum class Mode { Answers, Fails };

  explicit CannedApi(QObject* parent = nullptr) : QObject(parent) {}
  ~CannedApi() override {
    if (proxyInstalled_) QNetworkProxy::setApplicationProxy(previousProxy_);
    for (QTcpSocket* socket : sockets_) {
      socket->abort();
      socket->deleteLater();
    }
    server_.close();
  }

  bool start(QString* error) {
    if (!server_.listen(QHostAddress::LocalHost, 0)) {
      if (error != nullptr) {
        *error = server_.errorString();
      }
      return false;
    }
    connect(&server_, &QTcpServer::newConnection, this, &CannedApi::onNewConnection);
    previousProxy_ = QNetworkProxy::applicationProxy();
    QNetworkProxy::setApplicationProxy(
        QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), server_.serverPort()));
    proxyInstalled_ = true;
    return true;
  }

  QString baseUrl() const {
    return QStringLiteral("http://127.0.0.1:%1/public/v1").arg(server_.serverPort());
  }

  quint16 port() const { return server_.serverPort(); }

  void setMode(Mode mode) { mode_ = mode; }
  void setEmptyFeeds(bool enabled) { emptyFeeds_ = enabled; }
  void setFeedDelayMs(int delay) { feedDelayMs_ = delay; }

  /// How many episodes each canned release carries. The default is the twelve
  /// the render tests count; a test that needs a second episode page raises it.
  void setReleaseEpisodeCount(int count) { releaseEpisodeCount_ = qMax(1, count); }

  /// Advertised numeric range independent of the small set of actual sources.
  void setDeclaredEpisodeCount(int count) { declaredEpisodeCount_ = count; }

  /// Uses canonical provider URLs for test episodes; the scoped HTTP proxy
  /// routes them back to this fixture. Off by default.
  void setEmbedMarkers(bool enabled) { embedMarkers_ = enabled; }

  /// Makes marked embed URLs return a small playable HLS fixture.
  void setSuccessfulEmbedResponses(bool enabled) { successfulEmbedResponses_ = enabled; }

  /// Delays one episode's embed response so a test can switch releases while
  /// its extraction is still in flight.
  void setDelayedEmbedEpisode(int episode, int delayMs) {
    delayedEmbedEpisode_ = episode;
    embedDelayMs_ = qMax(0, delayMs);
  }

  /// Numbers the canned episodes with special identifiers instead of counting
  /// them, the way a release carrying OVAs or a half-numbered episode does.
  void setSpecialEpisodes(bool enabled) { specialEpisodes_ = enabled; }
  void setPopularDelayMs(int delayMs) { popularDelayMs_ = qMax(0, delayMs); }
  void setLongTitleFixture(bool enabled) { longTitleFixture_ = enabled; }
  void setLongTeamFixture(bool enabled) { longTeamFixture_ = enabled; }
  void setDiscoveryFixture(bool enabled) { discoveryFixture_ = enabled; }

  /// Replaces the canned description for one case. Empty keeps the shared
  /// fixture, so a case that needs a genuinely long synopsis asks for one
  /// instead of relying on how a particular font happens to wrap the default.
  void setDescription(const QString& text) { descriptionOverride_ = text; }

  int requestCount() const {
    QMutexLocker locker(&mutex_);
    return requests_;
  }

  QStringList requestedPaths() const {
    QMutexLocker locker(&mutex_);
    return paths_;
  }

 private:
  void onNewConnection() {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
      sockets_.append(socket);
      connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
      connect(socket, &QTcpSocket::disconnected, socket, [this, socket] {
        sockets_.removeOne(socket);
        socket->deleteLater();
      });
    }
  }

  void onReadyRead(QTcpSocket* socket) {
    // QNetworkAccessManager pipelines and reuses connections, so one readyRead
    // can hold several requests and one response must not eat the next
    // request's bytes. Every complete head is answered in turn; the connection
    // stays open until the test tears the server down.
    buffers_[socket].append(socket->readAll());
    for (;;) {
      QByteArray& buffered = buffers_[socket];
      const int end = buffered.indexOf("\r\n\r\n");
      if (end < 0) {
        return;
      }
      const QByteArray requestLine = buffered.left(buffered.indexOf("\r\n"));
      buffered = buffered.mid(end + 4);

      const QList<QByteArray> parts = requestLine.split(' ');
      const QUrl requestUrl(QString::fromLatin1(parts.value(1)));
      const QString target = requestUrl.isValid() && !requestUrl.scheme().isEmpty()
                                 ? (requestUrl.host().endsWith(QStringLiteral("ashdi.vip"))
                                        ? QStringLiteral("/") + requestUrl.host() +
                                              requestUrl.path(QUrl::FullyEncoded)
                                        : requestUrl.path(QUrl::FullyEncoded)) +
                                       (requestUrl.query().isEmpty()
                                            ? QString()
                                            : QStringLiteral("?") + requestUrl.query())
                                 : QString::fromLatin1(parts.value(1));
      {
        QMutexLocker locker(&mutex_);
        ++requests_;
        paths_.append(target);
      }
      answer(socket, target);
    }
  }

  void answer(QTcpSocket* socket, const QString& target, bool allowFeedDelay = true) {
    if (allowFeedDelay && feedDelayMs_ > 0 &&
        (target == QLatin1String("/public/v1/schedule") ||
         target.startsWith(QLatin1String("/public/v1/updates?")))) {
      const QPointer<QTcpSocket> guardedSocket(socket);
      QTimer::singleShot(feedDelayMs_, this, [this, guardedSocket, target] {
        if (guardedSocket) answer(guardedSocket, target, false);
      });
      return;
    }
    if (embedDelayMs_ > 0 && delayedEmbedEpisode_ > 0 &&
        target.startsWith(QStringLiteral("/ashdi.vip/vod/")) &&
        target.endsWith(QStringLiteral("/%1").arg(delayedEmbedEpisode_)) &&
        !delayedEmbedRequests_.contains(target)) {
      delayedEmbedRequests_.insert(target);
      const QPointer<QTcpSocket> guardedSocket(socket);
      QTimer::singleShot(embedDelayMs_, this, [this, guardedSocket, target] {
        if (guardedSocket) {
          answer(guardedSocket, target);
        }
      });
      return;
    }
    if (popularDelayMs_ > 0 && target.startsWith(QStringLiteral("/public/v1/anime?"))
        && target.contains(QStringLiteral("sort=views")) &&
        !delayedPopularRequests_.contains(target)) {
      delayedPopularRequests_.insert(target);
      const QPointer<QTcpSocket> guardedSocket(socket);
      QTimer::singleShot(popularDelayMs_, this, [this, guardedSocket, target] {
        if (guardedSocket) {
          answer(guardedSocket, target);
        }
      });
      return;
    }
    if (mode_ == Mode::Fails) {
      send(socket, 522, QStringLiteral("text/plain"), QByteArrayLiteral("error code: 522"));
      return;
    }

    const QByteArray body = bodyFor(target);
    if (body.isEmpty()) {
      send(socket, 404, QStringLiteral("application/json"),
           QByteArrayLiteral("{\"ok\":false,\"error\":{\"errorCode\":\"not_found\","
                             "\"code\":\"not_found\",\"message\":\"no canned route\"}}"));
      return;
    }
    send(socket, 200, QStringLiteral("application/json"), body);
  }

  QByteArray bodyFor(const QString& target) const {
    const int query = target.indexOf(QLatin1Char('?'));
    const QString path = query >= 0 ? target.left(query) : target;
    const QString prefix = QStringLiteral("/public/v1");
    const QString rest = path.startsWith(prefix) ? path.mid(prefix.size()) : path;

    if (successfulEmbedResponses_ && rest.startsWith(QStringLiteral("/ashdi.vip/vod/"))) {
      return QStringLiteral("<script>file: 'http://127.0.0.1:%1/hls/master.m3u8';</script>")
          .arg(server_.serverPort())
          .toUtf8();
    }
    if (successfulEmbedResponses_ && rest == QLatin1String("/hls/master.m3u8")) {
      return QStringLiteral("#EXTM3U\n"
                            "#EXT-X-STREAM-INF:BANDWIDTH=5000000,RESOLUTION=1920x1080\n"
                            "http://127.0.0.1:%1/hls/1080.m3u8\n"
                            "#EXT-X-STREAM-INF:BANDWIDTH=1000000,RESOLUTION=1280x720\n"
                            "http://127.0.0.1:%1/hls/720.m3u8\n")
          .arg(server_.serverPort())
          .toUtf8();
    }
    if (successfulEmbedResponses_ &&
        (rest == QLatin1String("/hls/720.m3u8") ||
         rest == QLatin1String("/hls/1080.m3u8"))) {
      return QByteArrayLiteral("#EXTM3U\n#EXT-X-TARGETDURATION:4\n"
                               "#EXT-X-MEDIA-SEQUENCE:0\n#EXTINF:4,\n"
                               "http://127.0.0.1/segment.ts\n#EXT-X-ENDLIST\n");
    }
    if (rest.startsWith(QStringLiteral("/img/"))) {
      return onePixelPng();
    }
    if (rest == QStringLiteral("/anime")) {
      // The canned rows are half TV and half MOVIE, so a `formats` filter is
      // answerable the way the real API answers it: half the set, and a page
      // count that counts the filtered set rather than everything.
      const QStringList fmt = queryValue(target, QStringLiteral("formats"));
      const bool filtered = !fmt.isEmpty() && fmt.constFirst() == QLatin1String("movie");
      // The page-state test asks for a set tall enough to have a real scroll
      // range; the ordinary fixtures keep the six rows every other slot counts.
      const int rows = queryValue(target, QStringLiteral("search"))
                               .contains(QStringLiteral("canned-many"))
                           ? 30
                           : kCards;
      const int served = filtered ? rows / 2 : rows;
      QJsonArray items;
      for (int index = 0; index < served; ++index) {
        // The unfiltered set is half TV and half MOVIE, so the format bar has a
        // second tab to offer; a filtered answer carries only the format asked
        // for, the way the real endpoint does.
        const QString format = filtered
                                   ? QStringLiteral("movie")
                                   : (index % 2 == 0 ? QStringLiteral("tv")
                                                     : QStringLiteral("movie"));
        items.append(summary(kRef + index, QStringLiteral("Canned %1").arg(index + 1), imageUrl(),
                             format));
      }
      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), items);
      const bool pagedMovie = filtered && rows == 30;
      payload.insert(QStringLiteral("total"), pagedMovie ? 21 : served);
      payload.insert(QStringLiteral("page"), 1);
      payload.insert(QStringLiteral("pages"), pagedMovie ? 2 : served == 0 ? 0 : 1);
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    if (rest == QStringLiteral("/updates")) {
      if (emptyFeeds_) return QByteArrayLiteral(R"({"ok":true,"result":[],"total":0})");
      QJsonObject entry;
      entry.insert(QStringLiteral("anime"),
                   summary(kRef, QStringLiteral("Canned 1"), imageUrl(), QStringLiteral("tv")));
      entry.insert(QStringLiteral("teamName"), QStringLiteral("Test Team"));
      entry.insert(QStringLiteral("kind"), QStringLiteral("voice"));
      entry.insert(QStringLiteral("provider"), QStringLiteral("ashdi"));
      entry.insert(QStringLiteral("episode"), 3);
      entry.insert(QStringLiteral("publishedAt"), QStringLiteral("2026-01-04T12:00:00Z"));

      QJsonArray items;
      items.append(entry);

      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), items);
      payload.insert(QStringLiteral("total"), items.size());
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    if (rest == QStringLiteral("/schedule")) {
      if (emptyFeeds_) return QByteArrayLiteral(R"({"ok":true,"result":{}})");
      QJsonObject airing;
      airing.insert(QStringLiteral("anime"),
                   summary(kRef, QStringLiteral("Canned 1"), imageUrl(), QStringLiteral("tv")));
      airing.insert(QStringLiteral("episode"), 3);
      airing.insert(QStringLiteral("airing"), QStringLiteral("2026-01-04T12:00:00Z"));
      airing.insert(QStringLiteral("finished"), false);

      QJsonArray monday;
      monday.append(airing);

      QJsonObject result;
      result.insert(QStringLiteral("monday"), monday);

      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), result);
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    if (rest == QStringLiteral("/meta")) {
      QJsonObject result;
      result.insert(QStringLiteral("version"), QStringLiteral("test"));
      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), result);
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    if (rest.endsWith(QStringLiteral("/player"))) {
      const QString dub = longTeamFixture_
                              ? QStringLiteral("Надзвичайно довга українська назва команди "
                                               "озвучення з додатковим контекстом")
                              : QStringLiteral("Test Dub");
      const QString sub = longTeamFixture_
                              ? QStringLiteral("Надзвичайно довга українська назва команди "
                                               "субтитрування з додатковим контекстом")
                              : QStringLiteral("Test Sub");
      QJsonArray releases;
      // Distinct path prefixes per release: the request path is the only
      // provider identity visible without opening a player.
      releases.append(release(QStringLiteral("voice"), dub,
                              releaseEmbedBase() + QStringLiteral("/voice"),
                              releaseEpisodeCount_, specialEpisodes_));
      releases.append(release(QStringLiteral("sub"), sub,
                              releaseEmbedBase() + QStringLiteral("/sub"),
                              releaseEpisodeCount_, specialEpisodes_));

      QJsonObject result;
      result.insert(QStringLiteral("licensed"), false);
      result.insert(QStringLiteral("releases"), releases);

      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), result);
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    if (rest.startsWith(QStringLiteral("/anime/"))) {
      const QString ref = rest.mid(QStringLiteral("/anime/").size());
      QJsonObject entry = detail(ref.toInt(), QStringLiteral("Canned 1"), imageUrl(),
                                 longTitleFixture_, discoveryFixture_);
      if (declaredEpisodeCount_ > 0) {
        QJsonObject episodes = entry.value(QStringLiteral("episodes")).toObject();
        episodes.insert(QStringLiteral("total"), declaredEpisodeCount_);
        entry.insert(QStringLiteral("episodes"), episodes);
      }
      if (!descriptionOverride_.isEmpty()) {
        entry.insert(QStringLiteral("description"), descriptionOverride_);
      }
      QJsonObject payload;
      payload.insert(QStringLiteral("ok"), true);
      payload.insert(QStringLiteral("result"), entry);
      return QJsonDocument(payload).toJson(QJsonDocument::Compact);
    }
    return {};
  }

  QString imageUrl() const {
    return QStringLiteral("http://127.0.0.1:%1/img/poster.png").arg(server_.serverPort());
  }

  QString embedBase() const {
    return QStringLiteral("http://127.0.0.1:%1/embed").arg(server_.serverPort());
  }

  /// Canonical provider host and path; the fixture's scoped HTTP proxy routes
  /// the request back to this server without relaxing production URL checks.
  QString releaseEmbedBase() const {
    return embedMarkers_ ? QStringLiteral("http://ashdi.vip:%1/vod").arg(server_.serverPort())
                         : embedBase();
  }

  void send(QTcpSocket* socket, int status, const QString& contentType, const QByteArray& body) {
    QByteArray head = QByteArrayLiteral("HTTP/1.1 ");
    head += QByteArray::number(status);
    head += QByteArrayLiteral(" OK\r\nContent-Type: ");
    head += contentType.toLatin1();
    head += QByteArrayLiteral("\r\nContent-Length: ");
    head += QByteArray::number(body.size());
    head += QByteArrayLiteral("\r\nConnection: keep-alive\r\n\r\n");
    socket->write(head);
    socket->write(body);
    socket->flush();
  }

  QNetworkProxy previousProxy_;
  bool proxyInstalled_ = false;
  QTcpServer server_;
  QList<QTcpSocket*> sockets_;
  QHash<QTcpSocket*, QByteArray> buffers_;
  Mode mode_ = Mode::Answers;
  bool emptyFeeds_ = false;
  int feedDelayMs_ = 0;
  int releaseEpisodeCount_ = kEpisodes;
  int declaredEpisodeCount_ = 0;
  bool embedMarkers_ = false;
  bool specialEpisodes_ = false;
  bool successfulEmbedResponses_ = false;
  int popularDelayMs_ = 0;
  int delayedEmbedEpisode_ = 0;
  int embedDelayMs_ = 0;
  bool longTitleFixture_ = false;
  bool longTeamFixture_ = false;
  bool discoveryFixture_ = false;
  QString descriptionOverride_;
  QSet<QString> delayedPopularRequests_;
  QSet<QString> delayedEmbedRequests_;
  mutable QMutex mutex_;
  int requests_ = 0;
  QStringList paths_;
};

/// The carousel's own failure affordance: the "Retry" button a FailureView keeps
/// hidden until a load fails.
///
/// It is found through the view that owns it, not through a caption: FailureView
/// translates that caption under its own context, so a lookup built from this
/// page's context reads "Retry" in English but "Retry" again in Ukrainian while
/// the button itself reads "Повторити" - a visible affordance the slot would
/// miss depending on the language a previous slot happened to leave active. The
/// updates and schedule rows reuse FailureView with its retry suppressed, so a
/// visible view with a visible retry action is exactly a carousel failure.
int visibleCarouselRetries(const SearchPage& page) {
  int visible = 0;
  for (FailureView* view : page.findChildren<FailureView*>()) {
    if (!view->isVisible()) {
      continue;
    }
    for (QPushButton* button : view->findChildren<QPushButton*>()) {
      if (button->isVisible() && button->objectName() == QLatin1String("failureRetryAction")) {
        ++visible;
      }
    }
  }
  return visible;
}

/// The visible code chip inside a page's failure surface: what names the cause
/// ("HTTP 522"), as opposed to the line that says something failed.
QString visibleFailureCode(const QWidget& page) {
  for (QLabel* label : page.findChildren<QLabel*>(QStringLiteral("failureCode"))) {
    if (label->isVisible() && !label->text().isEmpty()) {
      return label->text();
    }
  }
  return {};
}

/// What a failing feed assertion needs to say: what every visible block state
/// label reads, and what the page actually asked the backend for.
QString describeBlockStates(const SearchPage& page) {
  QStringList parts;
  for (QLabel* label : page.findChildren<QLabel*>(QStringLiteral("muted"))) {
    if (label->isVisible() && !label->text().isEmpty()) {
      parts.append(label->text());
    }
  }
  return parts.join(QStringLiteral(" | "));
}

QStringList benchmarkModelIds(const QTreeWidget& tree) {
  QStringList ids;
  for (int groupIndex = 0; groupIndex < tree.topLevelItemCount(); ++groupIndex) {
    const QTreeWidgetItem* group = tree.topLevelItem(groupIndex);
    for (int index = 0; index < group->childCount(); ++index) {
      ids.append(group->child(index)->data(0, Qt::UserRole + 1).toString());
    }
  }
  return ids;
}

QStringList visibleBenchmarkModelIds(const QTreeWidget& tree) {
  QStringList ids;
  for (int groupIndex = 0; groupIndex < tree.topLevelItemCount(); ++groupIndex) {
    const QTreeWidgetItem* group = tree.topLevelItem(groupIndex);
    if (group->isHidden()) continue;
    for (int index = 0; index < group->childCount(); ++index) {
      const QTreeWidgetItem* model = group->child(index);
      if (model->isHidden()) continue;
      ids.append(model->data(0, Qt::UserRole + 1).toString());
    }
  }
  return ids;
}

bool benchmarkGroupVisible(const QTreeWidget& tree, const QString& key) {
  for (int groupIndex = 0; groupIndex < tree.topLevelItemCount(); ++groupIndex) {
    const QTreeWidgetItem* group = tree.topLevelItem(groupIndex);
    if (group->data(0, Qt::UserRole).toString() == key) return !group->isHidden();
  }
  return false;
}

QStringList checkedBenchmarkModelIds(const QTreeWidget& tree) {
  QStringList ids;
  for (int groupIndex = 0; groupIndex < tree.topLevelItemCount(); ++groupIndex) {
    const QTreeWidgetItem* group = tree.topLevelItem(groupIndex);
    for (int index = 0; index < group->childCount(); ++index) {
      const QTreeWidgetItem* model = group->child(index);
      if (model->checkState(0) == Qt::Checked) {
        ids.append(model->data(0, Qt::UserRole + 1).toString());
      }
    }
  }
  return ids;
}

// The real lrelease output, never a stand-in: CMake defines its exact path and
// the same file also lands beside the test executable. The page tests prime the
// catalog independently so they pass alone and in any order.
QString builtCatalogPath() {
  QStringList candidates;
#ifdef MIKAI_UK_CATALOG_PATH
  candidates << QString::fromUtf8(MIKAI_UK_CATALOG_PATH);
#endif
  const QString applicationDirectory = QCoreApplication::applicationDirPath();
  if (!applicationDirectory.isEmpty()) {
    candidates << applicationDirectory + QStringLiteral("/mikai_uk.qm");
  }
  for (const QString& candidate : candidates) {
    if (QFileInfo::exists(candidate)) {
      return QFileInfo(candidate).absoluteFilePath();
    }
  }
  return candidates.isEmpty() ? QString() : candidates.first();
}

/// Load the real Ukrainian catalog and return to English, so the manager retains
/// an explicit replacement for the rest of the test.
bool primeBuiltCatalogForSwitching() {
  const QString catalog = builtCatalogPath();
  if (!QFileInfo::exists(catalog)) {
    return false;
  }
  return mikai::app::applyInterfaceLanguage(QStringLiteral("uk"), catalog) &&
         mikai::app::applyInterfaceLanguage(QStringLiteral("en"));
}

/// How many requests the canned server has answered once its current burst has
/// drained. A language switch must not move this number: the pages relabel what
/// they hold instead of asking the backend again.
int quietRequestCount(CannedApi& api) {
  QTest::qWait(250);
  int stable = api.requestCount();
  int quietWindows = 0;
  for (int poll = 0; poll < 60 && quietWindows < 3; ++poll) {
    QTest::qWait(50);
    const int current = api.requestCount();
    if (current == stable) {
      ++quietWindows;
    } else {
      stable = current;
      quietWindows = 0;
    }
  }
  return stable;
}

bool hasVisibleLabelContainingText(const QWidget& root, const QString& text) {
  for (QLabel* label : root.findChildren<QLabel*>()) {
    if (label->isVisible() && label->text().contains(text)) {
      return true;
    }
  }
  return false;
}

QPushButton* episodePill(QWidget& tabPage, const QString& text) {
  for (QPushButton* pill : tabPage.findChildren<QPushButton*>(QStringLiteral("episodeButton"))) {
    if (pill->isVisible() && pill->text() == text) {
      return pill;
    }
  }
  return nullptr;
}

bool episodeWatchedMarkShown(QPushButton* pill) {
  if (pill == nullptr) {
    return false;
  }
  QWidget* mark = pill->findChild<QWidget*>(QStringLiteral("episodeWatchedMark"));
  return mark != nullptr && mark->isVisible();
}

void clearEpisodeHistory() {
  WatchHistory history;
  history.clear();
  WatchHistory::flushHistoryWrites();
}
struct ContextMenuActionResult {
  bool found = false;
  bool enabled = false;
};

ContextMenuActionResult activateEpisodeContextAction(QPushButton* pill, const QString& name) {
  ContextMenuActionResult result;
  if (pill == nullptr) {
    return result;
  }

  int attempts = 0;
  auto* poll = new QTimer(pill);
  poll->setInterval(10);
  QObject::connect(poll, &QTimer::timeout, pill, [poll, pill, name, &result, &attempts] {
    auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
    if (menu == nullptr) {
      if (++attempts < 100) {
        return;
      }
      poll->stop();
      poll->deleteLater();
      return;
    }

    if (menu->objectName() != QStringLiteral("episodeContextMenu")) {
      return;
    }
    QAction* selected = nullptr;
    for (QAction* action : menu->actions()) {
      if (action->objectName() == name) {
        selected = action;
        break;
      }
    }
    result.found = selected != nullptr;
    result.enabled = selected != nullptr && selected->isEnabled();
    if (result.enabled) {
      menu->setActiveAction(selected);
      QTest::keyClick(menu, Qt::Key_Return);
    } else {
      menu->close();
    }
    poll->stop();
    poll->deleteLater();
  });

  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, pill, [] {
    for (QWidget* widget : QApplication::allWidgets()) {
      if (auto* menu = qobject_cast<QMenu*>(widget); menu != nullptr && menu->isVisible()) {
        menu->close();
      }
    }
  });
  watchdog.start(2500);
  poll->start();

  const QPoint local = pill->rect().center();
  QContextMenuEvent event(QContextMenuEvent::Mouse, local, pill->mapToGlobal(local));
  QCoreApplication::sendEvent(pill, &event);
  poll->stop();
  watchdog.stop();
  poll->deleteLater();
  return result;
}

/// The disclosure actions by role: the non-checkable text action and the
/// checkable details action, whatever their current caption.
QPushButton* disclosureAction(const QWidget& root, bool details) {
  return root.findChild<QPushButton*>(
      details ? QStringLiteral("titleDetailsToggle") : QStringLiteral("titleSynopsisToggle"));
}

/// The paging arrow for a role ("first", "previous", "next", "last"). The arrows
/// are theme-drawn icons with no caption text, so they are selected by the
/// language-independent role property the pager gives each one.
QPushButton* pagerArrow(const QWidget& pager, const char* role) {
  const QString wanted = QString::fromLatin1(role);
  for (QPushButton* button : pager.findChildren<QPushButton*>()) {
    if (button->property("pagerRole").toString() == wanted) {
      return button;
    }
  }
  return nullptr;
}

/// The tab carrying the API's own filter value, or -1. Read from the public tab
/// data so an assertion never depends on the caption the active language uses.
int tabIndexWithData(const QTabBar& bar, const QString& data) {
  for (int index = 0; index < bar.count(); ++index) {
    if (bar.tabData(index).toString() == data) {
      return index;
    }
  }
  return -1;
}

/// Cancels a fixture's workers and waits for them while the borrowed client they
/// dereference is still alive. A local Runner's destructor never waits, so
/// without this a pool task could still reach the client's limiter after this
/// frame has dropped it.
auto drainWorkersBeforeClientDies(Runner& runner, const char* failure) {
  return qScopeGuard([&runner, failure] {
    runner.cancel();
    if (!runner.waitForDone(10000)) qFatal("%s", failure);
  });
}

}  // namespace

void TestFeedRender::theFormatFilterIsAskedOfTheServer() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());

  mikai::backend::AnimeQuery query;
  query.search = QStringLiteral("canned");
  const SearchResult everything = client.search(query);
  QCOMPARE(everything.total.value_or(-1), kCards);
  QCOMPARE(static_cast<int>(everything.items.size()), kCards);

  query.formats = {QStringLiteral("movie")};
  const SearchResult filtered = client.search(query);
  QCOMPARE(filtered.total.value_or(-1), kCards / 2);
  QCOMPARE(static_cast<int>(filtered.items.size()), kCards / 2);
  QCOMPARE(filtered.pages.value_or(-1), 1);
  for (const mikai::backend::AnimeSummary& item : filtered.items) {
    QCOMPARE(item.format, QStringLiteral("movie"));
  }
}

void TestFeedRender::thePagerTrustsTheServersOwnPageCount() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());

  mikai::backend::AnimeQuery query;
  query.search = QStringLiteral("canned");
  query.limit = 50;
  const SearchResult first = client.search(query);
  QVERIFY2(first.pages.has_value(), "the payload carried no page count to trust");
  QCOMPARE(first.pages.value_or(-1), 1);

  query.page = first.pages.value_or(1);
  const SearchResult served = client.search(query);
  QCOMPARE(served.page.value_or(-1), first.pages.value_or(1));
}

void TestFeedRender::theEngineBuildGateWithholdsMeasurementUntilTheSlotIsConfigured() {
  constexpr int kPlanSlot = 1001;

  AnimeJanaiBuildGate gate;
  QVERIFY(!gate.readyToMeasure());
  QVERIFY(!gate.buildActive());
  QVERIFY(!gate.failed());

  // Build time must not contribute to the measured throughput window.
  const QString buildStart = QStringLiteral("building TensorRT engine for rife:v4.14");
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("vfi"), buildStart, Backend::TensorRT,
                                      kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QCOMPARE(gate.observeLog(QStringLiteral("vfi"), buildStart, Backend::TensorRT, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.readyToMeasure());

  QCOMPARE(gate.observeLog(QStringLiteral("vfi"), QStringLiteral("loading model graph"),
                           Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::None);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.readyToMeasure());

  const QString configured = QStringLiteral("configured slot %1: 1920x1080 -> 3840x2160")
                                .arg(kPlanSlot);
  QCOMPARE(gate.observeLog(QStringLiteral("aji"), configured, Backend::DirectML, kPlanSlot),
           AnimeJanaiBuildLogEvent::None);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.readyToMeasure());
  QCOMPARE(gate.observeLog(QStringLiteral("aji"), configured, Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::SlotConfigured);
  QVERIFY(gate.readyToMeasure());
  QVERIFY(!gate.buildActive());

  // A second build-start on the same core revokes it: a new engine is being
  // built for a different chain, and measuring now would time the compiler.
  QCOMPARE(gate.observeLog(QStringLiteral("aji"),
                           QStringLiteral("background engine build: spanf3 balanced"),
                           Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QVERIFY(!gate.readyToMeasure());
  QVERIFY(gate.buildActive());
  QCOMPARE(gate.observeLog(QStringLiteral("aji"), configured, Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::None);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.readyToMeasure());
  gate.observeLog(QStringLiteral("animejanai"),
                  QStringLiteral("background engine build finished; reconfiguring"),
                  Backend::TensorRT, kPlanSlot);
  QCOMPARE(gate.observeLog(QStringLiteral("aji"), configured, Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::SlotConfigured);
  QVERIFY(gate.readyToMeasure());

  // Once a build fails, later configuration messages cannot authorize a run.
  gate.fail();
  QVERIFY(gate.failed());
  QVERIFY(!gate.readyToMeasure());
  QVERIFY(!gate.buildActive());
  QCOMPARE(gate.observeLog(QStringLiteral("aji"), configured, Backend::TensorRT, kPlanSlot),
            AnimeJanaiBuildLogEvent::None);
  QVERIFY(gate.failed());
  QVERIFY(!gate.readyToMeasure());

  // TensorRT-RTX shares the same gate and slot protocol, but names its own
  // engine work. Its in-process builder logs both a build start and a separate
  // warm-up; a warm-up failure is evidence to keep, not a verdict.
  AnimeJanaiBuildGate rtx;
  const QString rtxBuild = QStringLiteral("Building TensorRT-RTX engine for spatial");
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"), rtxBuild,
                                      Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QCOMPARE(rtx.observeLog(QStringLiteral("aji"), rtxBuild, Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QVERIFY(rtx.buildActive());
  const QString rtxPrep = QStringLiteral("Preparing TensorRT-RTX engine for rife:v4.14");
  QCOMPARE(rtx.observeLog(QStringLiteral("aji"), rtxPrep, Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtEnginePrepStarted);
  QVERIFY(rtx.buildActive());
  const QString rtxEngine =
      QDir(QDir::tempPath()).filePath(QStringLiteral("aji-spatial.rtxengine"));
  const QString warmupFailure =
      QStringLiteral("background engine warm-up failed: %1 (see .warm.log)").arg(rtxEngine);
  QCOMPARE(rtx.observeLog(QStringLiteral("aji"), warmupFailure, Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtEngineWarmupFailed);
  QCOMPARE(rtx.warmupLogPath(), rtxEngine + QStringLiteral(".warm.log"));
  QVERIFY(!rtx.failed());
  QVERIFY(rtx.buildActive());
  QCOMPARE(rtx.observeLog(QStringLiteral("aji"), configured, Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::SlotConfigured);
  QVERIFY(rtx.readyToMeasure());

  AnimeJanaiBuildGate cached;
  const QString warmup = QStringLiteral("[aji] background engine warm-up: %1").arg(rtxEngine);
  QCOMPARE(cached.observeLog(QStringLiteral("animejanai"), warmup, Backend::TensorRTRTX, kPlanSlot),
           AnimeJanaiBuildLogEvent::TensorRtEnginePrepStarted);
  QVERIFY(cached.buildActive());
  QCOMPARE(cached.observeLog(QStringLiteral("animejanai"), configured, Backend::TensorRTRTX,
                             kPlanSlot), AnimeJanaiBuildLogEvent::None);
  QVERIFY(!cached.readyToMeasure());
  cached.observeLog(QStringLiteral("animejanai"),
                    QStringLiteral("background engine build finished; reconfiguring"),
                    Backend::TensorRTRTX, kPlanSlot);
  QCOMPARE(cached.observeLog(QStringLiteral("animejanai"), configured, Backend::TensorRTRTX,
                             kPlanSlot), AnimeJanaiBuildLogEvent::SlotConfigured);
  QVERIFY(cached.readyToMeasure());

  // The upstream dispatcher substituting classic TensorRT is a named failure of
  // the requested RTX backend, never an RTX success, and it has no build log to
  // read. Classic TensorRT must not reinterpret the same line, and DirectML is
  // never offered a TensorRT-family build event.
  const QString substituted =
      QStringLiteral("TensorRT-RTX failed (create: aji_trtrtx could not start); "
                     "using TensorRT instead");
  AnimeJanaiBuildGate replaced;
  QCOMPARE(replaced.observeLog(QStringLiteral("aji"), substituted, Backend::TensorRTRTX,
                               kPlanSlot),
           AnimeJanaiBuildLogEvent::BackendSubstituted);
  QVERIFY(replaced.failed());
  QVERIFY(replaced.backendSubstituted());
  QVERIFY(replaced.failureLogPath().isEmpty());
  QVERIFY(animeJanaiBuildFailureEvent(AnimeJanaiBuildLogEvent::BackendSubstituted));
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"), substituted, Backend::TensorRT,
                                      kPlanSlot),
           AnimeJanaiBuildLogEvent::None);
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"), rtxBuild, Backend::DirectML,
                                      kPlanSlot),
           AnimeJanaiBuildLogEvent::None);
}

void TestFeedRender::anAuthoritativeBackgroundBuildFailureSurfacesItsBoundedLogTail() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString enginePath =
      QDir(directory.path()).filePath(QStringLiteral("aji-71de4197.trt.engine"));
  const QString buildLogPath = enginePath + QStringLiteral(".build.log");
  QFile file(buildLogPath);
  QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
  const QByteArray log =
      "[10/18/2026-14:28:57] [E] Static model does not take explicit shapes since the shape of inference tensors "
      "will be determined by the model itself\n"
      "[10/18/2026-14:28:57] [E] Network And Config setup failed\n"
      "[10/18/2026-14:28:57] [E] Building engine failed\n"
      "[10/18/2026-14:28:57] [E] Building engine failed\n"
      "[10/18/2026-14:28:57] [E] Unable to create a tactic for node 42\n"
      "[aji] build process exit code: 1 (0x1)\n";
  QCOMPARE(file.write(log), static_cast<qint64>(log.size()));
  file.close();

  constexpr int slot = 1001;
  AnimeJanaiBuildGate gate;
  const auto observe = [&gate](const QString& prefix, const QString& line) {
    return gate.observeLog(prefix, line, Backend::TensorRT, slot);
  };
  QCOMPARE(observe(QStringLiteral("aji"), QStringLiteral("background engine build: spatial")),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QCOMPARE(observe(QStringLiteral("ffmpeg"), QStringLiteral("error while selecting stream")),
           AnimeJanaiBuildLogEvent::None);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.failed());

  const QString failure =
      QStringLiteral("[aji] background engine build failed: %1 (see .build.log)").arg(enginePath);
  QCOMPARE(observe(QStringLiteral("animejanai"), failure),
           AnimeJanaiBuildLogEvent::TensorRtBuildFailed);
  QVERIFY(gate.failed());
  QVERIFY(!gate.buildActive());
  QCOMPARE(gate.failureLogPath(), buildLogPath);

  const QStringList tail =
      mplayer::native::readAnimeJanaiBuildLogTail(gate.failureLogPath(), directory.path());
  QCOMPARE(tail.size(), 2);
  QCOMPARE(tail.at(0),
           QStringLiteral("[E] Static model does not take explicit shapes since the shape of "
                          "inference tensors will be determined by the model itself"));
  QCOMPARE(tail.at(1), QStringLiteral("[E] Unable to create a tactic for node 42"));
  QCOMPARE(tail.count(QStringLiteral("[E] Building engine failed")), 0);
  QVERIFY(mplayer::native::readAnimeJanaiBuildLogTail(
              gate.failureLogPath(), QDir(directory.path()).filePath(QStringLiteral("elsewhere")))
              .isEmpty());

  AnimeJanaiBuildGate diagnosticOnly;
  QCOMPARE(diagnosticOnly.observeLog(
               QStringLiteral("aji"), QStringLiteral("error: transient cplayer message"),
               Backend::TensorRT, slot),
           AnimeJanaiBuildLogEvent::None);
  QVERIFY(!diagnosticOnly.failed());

  // An RTX in-process build reports its own engine and log suffix; the same
  // failure marker must name that log, not be rejected for lacking ".engine".
  const QString rtxEnginePath = QDir(directory.path()).filePath(
      QStringLiteral("aji-71de4197.trtrtx-1.7.0.gpu-nvidia-rtx-4090-sm8.rtxengine"));
  const QString rtxBuildLogPath = rtxEnginePath + QStringLiteral(".build.log");
  QFile rtxFile(rtxBuildLogPath);
  QVERIFY(rtxFile.open(QIODevice::WriteOnly | QIODevice::Text));
  const QByteArray rtxLog =
      "[11/05/2026-10:14:03] [E] Error[2]: out of memory while building the RTX engine\n";
  QCOMPARE(rtxFile.write(rtxLog), static_cast<qint64>(rtxLog.size()));
  rtxFile.close();
  const QString rtxFailure =
      QStringLiteral("[aji] background engine build failed: %1 (see .build.log)")
          .arg(rtxEnginePath);
  QCOMPARE(mplayer::native::animeJanaiBuildFailureEnginePath(QStringLiteral("aji"), rtxFailure),
           rtxEnginePath);
  AnimeJanaiBuildGate rtxGate;
  QCOMPARE(rtxGate.observeLog(QStringLiteral("aji"), rtxFailure, Backend::TensorRTRTX, slot),
           AnimeJanaiBuildLogEvent::TensorRtBuildFailed);
  QVERIFY(rtxGate.failed());
  QCOMPARE(rtxGate.failureLogPath(), rtxBuildLogPath);
  const QStringList rtxTail =
      mplayer::native::readAnimeJanaiBuildLogTail(rtxGate.failureLogPath(), directory.path());
  QCOMPARE(rtxTail.size(), 1);
  QVERIFY(rtxTail.at(0).contains(QStringLiteral("out of memory")));
}

void TestFeedRender::theNewestEngineBuildLogOwnsAnOutOfMemoryAttribution() {
  const QByteArray starved =
      "[11/01/2026-09:12:02] [I] Engine built in 2.77963 sec.\n"
      "[11/01/2026-09:12:02] [E] Error[1]: [defaultAllocator.cpp::allocate::62] Error Code 1: Cuda "
      "Runtime (In allocate at /_src/common/dispatch/defaultAllocator.cpp:62 (cudaError 2: out of "
      "memory))\n"
      "[11/01/2026-09:12:02] [E] Error[10]: IBuilder::buildSerializedNetworkToStream: Error Code 10: "
      "Internal Error (Could not find any implementation for node {ForeignNode[/Pad_50]}.)\n"
      "[11/01/2026-09:12:02] [E] Assertion failure: false && \"Attempting to access an empty "
      "engine!\"\n";
  const auto writeLog = [](const QString& directory, const QString& name, const QByteArray& body) {
    QDir().mkpath(directory);
    QFile file(directory + QLatin1Char('/') + name);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    return file.write(body) == body.size();
  };

  QTemporaryDir alone;
  QVERIFY(alone.isValid());
  const QString starvedOnly = alone.path() + QStringLiteral("/spatial");
  QVERIFY(writeLog(starvedOnly, QStringLiteral("aji-1f13ce41.trt.engine.build.log"), starved));

  const QString evidence =
      mplayer::native::animeJanaiOutOfMemoryEngineBuildEvidence(starvedOnly, alone.path());
  QVERIFY(evidence.contains(QStringLiteral("out of memory")));
  QVERIFY(evidence.contains(QStringLiteral("Error[1]")));

  // The engine that was built most recently owns the failure; an older build's
  // memory error is history and must not be blamed for a later one.
  QTemporaryDir shared;
  QVERIFY(shared.isValid());
  const QString models = shared.path() + QStringLiteral("/spatial");
  QVERIFY(writeLog(models, QStringLiteral("aji-1f13ce41.trt.engine.build.log"), starved));
  QTest::qWait(5);  // modification time resolves to milliseconds
  QVERIFY(writeLog(models, QStringLiteral("aji-ac41ab87.trt.engine.build.log"),
                   QByteArray("&&&& PASSED TensorRT.trtexec [TensorRT v110300]\n")));
  QVERIFY(mplayer::native::animeJanaiOutOfMemoryEngineBuildEvidence(models, shared.path())
              .isEmpty());

  // A model directory outside the owned store is not evidence, however it reads.
  QVERIFY(mplayer::native::animeJanaiOutOfMemoryEngineBuildEvidence(
              starvedOnly, QDir(alone.path()).filePath(QStringLiteral("elsewhere")))
              .isEmpty());

  // An RTX in-process build writes ".rtxengine.build.log"; that log owns the
  // attribution exactly like the classic one, and mixing the two suffixes still
  // consults only the newest.
  QTemporaryDir rtx;
  QVERIFY(rtx.isValid());
  const QString rtxModels = rtx.path() + QStringLiteral("/spatial");
  QVERIFY(writeLog(rtxModels,
                   QStringLiteral("aji-1f13ce41.trtrtx-1.7.0.gpu-sm8.rtxengine.build.log"),
                   starved));
  const QString rtxEvidence =
      mplayer::native::animeJanaiOutOfMemoryEngineBuildEvidence(rtxModels, rtx.path());
  QVERIFY(rtxEvidence.contains(QStringLiteral("out of memory")));
  QTest::qWait(5);
  QVERIFY(writeLog(rtxModels,
                   QStringLiteral("aji-ac41ab87.trtrtx-1.7.0.gpu-sm8.rtxengine.build.log"),
                   QByteArray("&&&& PASSED TensorRT.trtexec [TensorRT v110300]\n")));
  QVERIFY(mplayer::native::animeJanaiOutOfMemoryEngineBuildEvidence(rtxModels, rtx.path())
              .isEmpty());
}

void TestFeedRender::interpolationOnlyRunsWaitForTheirSelectedSlot_data() {
  QTest::addColumn<bool>("coldBuild");
  QTest::newRow("cached-engine") << false;
  QTest::newRow("background-build") << true;
}

void TestFeedRender::interpolationOnlyRunsWaitForTheirSelectedSlot() {
  QFETCH(bool, coldBuild);
  constexpr int slot = 2101;
  AnimeJanaiBuildGate gate;
  const auto observe = [&gate](const QString& line, Backend backend = Backend::TensorRT) {
    return gate.observeLog(QStringLiteral("aji"), line, backend, slot);
  };
  const QString building = QStringLiteral("background engine build: rife_v4.7.onnx");
  const QString active = QStringLiteral("RIFE active: 2/1 interpolation");
  const QString selected =
      QStringLiteral("No chain active for 1280x720@23.976 slot 2101 (passthrough)");

  if (coldBuild) {
    observe(building);
    observe(active);
    observe(selected);
    QVERIFY(!gate.readyToMeasure());
  }
  observe(selected);
  observe(QStringLiteral("background engine build finished; reconfiguring"));
  QVERIFY(!gate.readyToMeasure());
  QCOMPARE(gate.buildActive(), coldBuild);

  observe(active, Backend::DirectML);
  observe(selected);
  QVERIFY(!gate.readyToMeasure());

  observe(active);
  observe(QStringLiteral("No chain active for 1280x720@23.976 slot 2102 (passthrough)"));
  QVERIFY(!gate.readyToMeasure());
  QCOMPARE(observe(selected), AnimeJanaiBuildLogEvent::SlotConfigured);
  QVERIFY(gate.readyToMeasure());
  QVERIFY(!gate.buildActive());

  observe(building);
  observe(active);
  observe(selected);
  QVERIFY(gate.buildActive());
  QVERIFY(!gate.readyToMeasure());
  observe(QStringLiteral("background engine build finished; reconfiguring"));
  observe(selected);
  QVERIFY(!gate.readyToMeasure());
  observe(active);
  observe(selected);
  QVERIFY(gate.readyToMeasure());

  gate.fail();
  observe(active);
  observe(selected);
  QVERIFY(gate.failed());
  QVERIFY(!gate.readyToMeasure());
}

void TestFeedRender::benchmarkTabKeepsGroupedModelAndClipSelectionsConsistent() {
  MikaiClient client(QString(), QStringLiteral("http://127.0.0.1:1"));
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Settings dialog workers did not stop");
  SettingsDialog dialog(client, runner);

  QVERIFY(dialog.showPage(QStringLiteral("benchmark")));
  auto* tree = dialog.findChild<QTreeWidget*>(QStringLiteral("benchmarkModelTree"));
  QVERIFY(tree != nullptr);

  QCheckBox* firstClip = nullptr;
  for (QCheckBox* check :
       dialog.findChildren<QCheckBox*>(QStringLiteral("benchmarkClipCheck"))) {
    if (check->property("benchmarkClipName").toString() == QStringLiteral("480x360.mp4")) {
      firstClip = check;
      break;
    }
  }
  QVERIFY(firstClip != nullptr);
  QVERIFY(firstClip->isChecked());

  QTRY_COMPARE(tree->topLevelItemCount(), 3);
  int selectableModels = 0;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount(); ++groupIndex) {
    const QTreeWidgetItem* group = tree->topLevelItem(groupIndex);
    for (int index = 0; index < group->childCount(); ++index) {
      const QTreeWidgetItem* model = group->child(index);
      selectableModels += (model->flags() & Qt::ItemIsUserCheckable) ? 1 : 0;
    }
  }
  QVERIFY(selectableModels > 0);
  const QStringList ids = benchmarkModelIds(*tree);
  QVERIFY(std::any_of(ids.cbegin(), ids.cend(), [](const QString& id) {
    return id.startsWith(QLatin1String("anime4k:"));
  }));
  QVERIFY(!ids.contains(QStringLiteral("anime4k:off")));

  QTreeWidgetItem* upscale = nullptr;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount(); ++groupIndex) {
    QTreeWidgetItem* group = tree->topLevelItem(groupIndex);
    if (group->data(0, Qt::UserRole).toString() ==
        QStringLiteral("processing:upscale")) {
      upscale = group;
      break;
    }
  }
  QVERIFY(upscale != nullptr);
  upscale->setCheckState(0, Qt::Checked);
  QTreeWidgetItem* selectableUpscaleModel = nullptr;
  for (int index = 0; index < upscale->childCount(); ++index) {
    QTreeWidgetItem* model = upscale->child(index);
    if (model->flags() & Qt::ItemIsUserCheckable) {
      selectableUpscaleModel = model;
      QCOMPARE(model->checkState(0), Qt::Checked);
    }
  }
  QCOMPARE(upscale->checkState(0), Qt::Checked);

  QVERIFY(selectableUpscaleModel != nullptr);
  selectableUpscaleModel->setCheckState(0, Qt::Unchecked);
  QCOMPARE(upscale->checkState(0), Qt::PartiallyChecked);

  QPushButton* selectAllModels = nullptr;
  QPushButton* selectAllClips = nullptr;
  QPushButton* run = nullptr;
  for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
    const QString control = button->property("benchmarkSelectionControl").toString();
    if (control == QLatin1String("models")) selectAllModels = button;
    if (control == QLatin1String("clips")) selectAllClips = button;
    if (button->property("benchmarkRunAction").toBool()) run = button;
  }
  QVERIFY(selectAllModels != nullptr);
  QVERIFY(selectAllClips != nullptr);

  selectAllModels->click();
  int allModelsChecked = 0;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount(); ++groupIndex) {
    QTreeWidgetItem* group = tree->topLevelItem(groupIndex);
    QCOMPARE(group->checkState(0), Qt::Checked);
    for (int index = 0; index < group->childCount(); ++index) {
      const QTreeWidgetItem* model = group->child(index);
      if (model->flags() & Qt::ItemIsUserCheckable) {
        allModelsChecked += model->checkState(0) == Qt::Checked ? 1 : 0;
      }
    }
  }
  QCOMPARE(allModelsChecked, selectableModels);

  selectAllModels->click();
  int noModelsChecked = 0;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount(); ++groupIndex) {
    QTreeWidgetItem* group = tree->topLevelItem(groupIndex);
    QCOMPARE(group->checkState(0), Qt::Unchecked);
    for (int index = 0; index < group->childCount(); ++index) {
      const QTreeWidgetItem* model = group->child(index);
      if (model->flags() & Qt::ItemIsUserCheckable) {
        noModelsChecked += model->checkState(0) == Qt::Checked ? 1 : 0;
      }
    }
  }
  QCOMPARE(noModelsChecked, 0);

  QCheckBox* raw = dialog.findChild<QCheckBox*>(QStringLiteral("benchmarkRawBox"));
  QVERIFY(raw != nullptr);
  QVERIFY(run != nullptr);
  QVERIFY(raw->isChecked());
  QVERIFY(run->isEnabled());

  selectAllClips->click();
  int checkedClips = 0;
  for (QCheckBox* clip : dialog.findChildren<QCheckBox*>(QStringLiteral("benchmarkClipCheck"))) {
    checkedClips += clip->isChecked() ? 1 : 0;
  }
  QCOMPARE(checkedClips, 0);
  QVERIFY(!run->isEnabled());

  selectAllClips->click();
  raw->setChecked(false);
  QVERIFY(!run->isEnabled());
  raw->setChecked(true);
  QVERIFY(run->isEnabled());
}

void TestFeedRender::benchmarkModelSearchFiltersRowsAndRestoresSelections() {
  const QString configPath = mplayer::native::AnimeJanaiConfigStore::configFilePath();
  QFile configFile(configPath);
  const bool hadConfigFile = configFile.exists();
  QByteArray originalConfigContents;
  if (hadConfigFile) {
    QVERIFY2(configFile.open(QIODevice::ReadOnly), qPrintable(configFile.errorString()));
    originalConfigContents = configFile.readAll();
    configFile.close();
  }
  const mplayer::native::AnimeJanaiConfig originalConfig =
      mplayer::native::AnimeJanaiConfigStore::load();
  const auto restoreConfig = qScopeGuard([configPath, hadConfigFile, originalConfigContents] {
    if (!hadConfigFile) {
      QFile::remove(configPath);
      return;
    }
    QSaveFile restoreFile(configPath);
    if (!restoreFile.open(QIODevice::WriteOnly) ||
        restoreFile.write(originalConfigContents) != originalConfigContents.size() ||
        !restoreFile.commit()) {
      qWarning() << "Could not restore benchmark test AnimeJaNai config:" << configPath
                 << restoreFile.errorString();
    }
  });
  mplayer::native::AnimeJanaiConfig testConfig = originalConfig;
  mplayer::native::AnimeJanaiSlot mixedProfile;
  mixedProfile.number = 10;
  mixedProfile.profileName = QStringLiteral("Mixed RIFE profile");
  mplayer::native::AnimeJanaiChain mixedChain;
  mixedChain.rifeEnabled = true;
  mixedChain.steps = {
      {1, mplayer::native::AnimeJanaiStepKind::Anime4K, QStringLiteral("fast_a"), 0, 100, 1}};
  mixedProfile.chains = {mixedChain};
  testConfig.customSlots.erase(
      std::remove_if(testConfig.customSlots.begin(), testConfig.customSlots.end(),
                     [](const mplayer::native::AnimeJanaiSlot& slot) {
                       return slot.number == 10;
                     }),
      testConfig.customSlots.end());
  testConfig.customSlots.append(mixedProfile);
  QString configError;
  QVERIFY2(mplayer::native::AnimeJanaiConfigStore::save(testConfig, &configError),
           qPrintable(configError));

  MikaiClient client(QString(), QStringLiteral("http://127.0.0.1:1"));
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Settings dialog workers did not stop");
  SettingsDialog dialog(client, runner);

  QVERIFY(dialog.showPage(QStringLiteral("benchmark")));
  auto* tree = dialog.findChild<QTreeWidget*>(QStringLiteral("benchmarkModelTree"));
  auto* search = dialog.findChild<QLineEdit*>(QStringLiteral("benchmarkModelSearch"));
  QVERIFY(tree != nullptr);
  QVERIFY2(search != nullptr, "the benchmark models card carries no search box to filter by");

  QTRY_COMPARE(tree->topLevelItemCount(), 3);

  const QStringList allIds = benchmarkModelIds(*tree);
  const QStringList defaultChecked = checkedBenchmarkModelIds(*tree);
  QVERIFY2(defaultChecked.contains(QStringLiteral("builtin1001")),
           qPrintable(QStringLiteral("the built-in defaults read: %1")
                          .arg(defaultChecked.join(QLatin1Char('|')))));

  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:restore")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:upscale")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:interpolation")));
  QCOMPARE(visibleBenchmarkModelIds(*tree), allIds);

  // A group name filters by group and keeps its whole contents, including the
  // supported mixed profile whose label belongs to the RIFE group.
  search->setText(QStringLiteral("rife"));
  const QStringList rifeIds = visibleBenchmarkModelIds(*tree);
  QVERIFY(rifeIds.contains(QStringLiteral("builtin_slot:10")));
  QVERIFY(!rifeIds.isEmpty());
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:restore")));
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:upscale")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:interpolation")));

  // Case-insensitive: the same query in the other case must keep those rows.
  search->setText(QStringLiteral("RIFE"));
  QCOMPARE(visibleBenchmarkModelIds(*tree), rifeIds);

  // A model name filters by model rather than by group, and may match rows in
  // more than one group. Every row the spatial catalogue offers carries
  // "AnimeJaNai" in its own file name, as do the AnimeJaNai built-ins, so this
  // query must keep matching AnimeJaNai and Spatial rows without unrelated rows.
  search->setText(QStringLiteral("ANIMEJANAI"));
  const QStringList animeJaNaiIds = visibleBenchmarkModelIds(*tree);
  QVERIFY(!animeJaNaiIds.isEmpty());
  for (const QString& id : animeJaNaiIds) {
    QVERIFY2(id.startsWith(QLatin1String("builtin")) || id.startsWith(QLatin1String("spatial:")),
             qPrintable(QStringLiteral("a non-AnimeJaNai row survived: %1").arg(id)));
  }
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:restore")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:upscale")));
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:interpolation")));

  // A query matching nothing hides every group without dropping the catalogue
  // underneath.
  search->setText(QStringLiteral("zzzz-no-such-model"));
  QVERIFY(visibleBenchmarkModelIds(*tree).isEmpty());
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:restore")));
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:upscale")));
  QVERIFY(!benchmarkGroupVisible(*tree, QStringLiteral("processing:interpolation")));
  QCOMPARE(benchmarkModelIds(*tree), allIds);

  // Ticking a row a filter had hidden is the other half of the contract: a
  // selection made under a filter must survive having the filter removed, so
  // the run that follows measures what the viewer picked, not what is showing.
  search->setText(QStringLiteral("rife"));
  QTreeWidgetItem* rifeGroup = nullptr;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount(); ++groupIndex) {
    QTreeWidgetItem* group = tree->topLevelItem(groupIndex);
    if (group->data(0, Qt::UserRole).toString() ==
        QStringLiteral("processing:interpolation")) {
      rifeGroup = group;
      break;
    }
  }
  QVERIFY(rifeGroup != nullptr);
  QVERIFY(!rifeGroup->isHidden());
  const QString pickedUnderFilter = QStringLiteral("builtin_slot:10");
  QTreeWidgetItem* pickedRow = nullptr;
  for (int index = 0; index < rifeGroup->childCount(); ++index) {
    if (rifeGroup->child(index)->data(0, Qt::UserRole + 1).toString() == pickedUnderFilter) {
      pickedRow = rifeGroup->child(index);
      break;
    }
  }
  QVERIFY2(pickedRow != nullptr,
           qPrintable(QStringLiteral("the RIFE catalogue carries no %1 row").arg(pickedUnderFilter)));
  pickedRow->setCheckState(0, Qt::Checked);
  QVERIFY(checkedBenchmarkModelIds(*tree).contains(pickedUnderFilter));

  search->clear();
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:restore")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:upscale")));
  QVERIFY(benchmarkGroupVisible(*tree, QStringLiteral("processing:interpolation")));
  QCOMPARE(visibleBenchmarkModelIds(*tree), allIds);
  const QStringList restored = checkedBenchmarkModelIds(*tree);
  QVERIFY(restored.size() >= defaultChecked.size());
  for (const QString& id : defaultChecked) {
    QVERIFY2(restored.contains(id),
             qPrintable(QStringLiteral("clearing the search lost the %1 selection").arg(id)));
  }
  QVERIFY2(restored.contains(pickedUnderFilter),
           qPrintable(QStringLiteral("clearing the search lost a row ticked under a filter: %1")
                          .arg(restored.join(QLatin1Char('|')))));
}

void TestFeedRender::buildLogDetectionDistinguishesCompilationFromOtherBackendWork() {
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("vfi"),
                                      QStringLiteral("building tensorrt engine for "
                                                    "2x_AnimeJaNai_HD_V3.1_Balanced"),
                                      Backend::TensorRT, 1001),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"),
                                      QStringLiteral("building engine: spanf3 balanced"),
                                      Backend::TensorRT, 1001),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"),
                                      QStringLiteral("background engine build: rife v4.14"),
                                      Backend::TensorRT, 1001),
           AnimeJanaiBuildLogEvent::TensorRtBuildStarted);

  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"),
                                      QStringLiteral("building engine: spanf3 balanced"),
                                      Backend::DirectML, 1001),
           AnimeJanaiBuildLogEvent::None);
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"),
                                      QStringLiteral("background engine build: rife v4.14"),
                                      Backend::DirectML, 1001),
           AnimeJanaiBuildLogEvent::None);

  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("vfi"),
                                      QStringLiteral("estimated-frame-number: 120"),
                                      Backend::TensorRT, 1001),
           AnimeJanaiBuildLogEvent::None);
  QCOMPARE(classifyAnimeJanaiBuildLog(QStringLiteral("aji"),
                                      QStringLiteral("engine loaded from cache"),
                                      Backend::TensorRT, 1001),
           AnimeJanaiBuildLogEvent::None);
}

void TestFeedRender::settingsClosingDuringAcquisitionRestoresMainWindowInput() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  MainWindow window(client);
  // The window owns its Runner and drops its registry entry on destruction, so
  // the drain has to run while the window and its borrowed client are both
  // still alive.
  auto* windowRunner = window.findChild<Runner*>();
  QVERIFY(windowRunner != nullptr);
  const auto drainBeforeClientDestruction = qScopeGuard([windowRunner] {
    windowRunner->cancel();
    if (!windowRunner->waitForDone(10000)) qFatal("Main window workers did not stop");
  });
  QTimer dismissSetupPrompt;
  dismissSetupPrompt.setInterval(10);
  connect(&dismissSetupPrompt, &QTimer::timeout, &window, [&window] {
    QDialog* modal = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    if (modal != nullptr && qobject_cast<SettingsDialog*>(modal) == nullptr) modal->reject();
  });
  dismissSetupPrompt.start();
  window.resize(900, 700);
  window.show();
  QApplication::processEvents();

  QAbstractButton* settingsButton = nullptr;
  for (QAbstractButton* button : window.findChildren<QAbstractButton*>(QStringLiteral("settingsChip"))) {
    if (button->accessibleName() == QStringLiteral("Settings") ||
        button->accessibleName() == QStringLiteral("API token settings")) {
      settingsButton = button;
      break;
    }
  }
  QVERIFY(settingsButton != nullptr);
  // The shortcuts overlay steals focus and never closes itself. Open it first
  // so the regression covers the real stuck state: Settings opening and closing
  // over a live overlay.
  QAbstractButton* keysButton = nullptr;
  for (QAbstractButton* button : window.findChildren<QAbstractButton*>(QStringLiteral("settingsChip"))) {
    if (button->accessibleName() == QStringLiteral("Keyboard shortcuts")) {
      keysButton = button;
      break;
    }
  }
  QVERIFY(keysButton != nullptr);
  QTest::mouseClick(keysButton, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(
      window.findChild<QWidget*>(QStringLiteral("playerKeyHints")) != nullptr, 5000);
  QPointer<SettingsDialog> settings;
  bool acquisitionStarted = false;
  bool settingsStayedOpen = false;
  QTimer::singleShot(100, &window,
                     [&window, &settings, &acquisitionStarted, &settingsStayedOpen] {
                       settings = window.findChild<SettingsDialog*>();
                       auto* components = window.findChild<ComponentStoreTab*>();
                       acquisitionStarted = !settings.isNull() && components != nullptr;
                       if (acquisitionStarted) {
                         QMetaObject::invokeMethod(
                             components, "acquisitionProgress", Qt::DirectConnection,
                             Q_ARG(QString, QStringLiteral("Downloading test pack")),
                             Q_ARG(bool, true), Q_ARG(int, 42));
                         // Starting a component download must keep Settings open so the user can
                         // monitor progress or queue additional items without the dialog vanishing.
                         QTimer::singleShot(50, &window, [&settings, &settingsStayedOpen] {
                           settingsStayedOpen = !settings.isNull() && settings->isVisible();
                           if (!settings.isNull()) settings->reject();
                         });
                       }
                     });
  QTest::mouseClick(settingsButton, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(acquisitionStarted, 5000);
  QVERIFY2(settingsStayedOpen,
           "starting a component download must not auto-close the Settings dialog");
  QTRY_VERIFY_WITH_TIMEOUT(settings.isNull(), 5000);
  dismissSetupPrompt.stop();
  auto* acquisitionBar = window.findChild<QWidget*>(QStringLiteral("componentAcquisitionBar"));
  QVERIFY(acquisitionBar != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(acquisitionBar->isVisible(), 5000);
  QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeModalWidget() == nullptr, 5000);
  // A download must read as activity: the bar carries a moving line beside the
  // text, never a static sentence that could be a stuck run.
  auto* acquisitionProgress =
      acquisitionBar->findChild<QProgressBar*>(QStringLiteral("componentAcquisitionProgress"));
  QVERIFY(acquisitionProgress != nullptr);
  QCOMPARE(acquisitionProgress->maximum(), 100);
  QCOMPARE(acquisitionProgress->value(), 42);
  auto* acquisitionStatus = acquisitionBar->findChild<QLabel*>(QStringLiteral("status"));
  QVERIFY(acquisitionStatus != nullptr);
  QVERIFY(acquisitionStatus->wordWrap());
  QVERIFY(acquisitionBar->findChild<QPushButton*>(
              QStringLiteral("componentAcquisitionDetails")) != nullptr);
  QVERIFY(acquisitionBar->findChild<QPushButton*>(
              QStringLiteral("componentAcquisitionCancel")) != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(window.findChild<SettingsDialog*>() == nullptr, 5000);
  if (QWidget* hints = window.findChild<QWidget*>(QStringLiteral("playerKeyHints"))) {
    QVERIFY(!hints->isVisible());
  }
  QTest::qWait(50);
  QVERIFY(window.isEnabled());
  QVERIFY(window.findChild<QWidget*>(QStringLiteral("componentAcquisitionBar")) != nullptr);
  QVERIFY(settingsButton->isEnabled());
#ifdef Q_OS_WIN
  // A real HWND only exists on the windows platform. Under offscreen/minimal
  // winId() is not a real window and IsWindowEnabled on it is meaningless, so
  // the native check runs only where the handle is real. The Qt-level
  // isEnabled plus the search interaction below already prove input works.
  if (QGuiApplication::platformName() == QStringLiteral("windows")) {
    const HWND windowHandle = reinterpret_cast<HWND>(window.winId());
    QVERIFY(windowHandle != nullptr);
    QVERIFY2(IsWindowEnabled(windowHandle) != FALSE,
             "closing Settings left the native MainWindow disabled");
  }
#endif

  auto* query = window.findChild<QLineEdit*>();
  QVERIFY(query != nullptr);
  QTest::mouseClick(query, Qt::LeftButton);
  QTest::keyClicks(query, QStringLiteral("interactive"));
  QTest::keyClick(query, Qt::Key_Return);
  QTRY_VERIFY_WITH_TIMEOUT(api.requestedPaths().join(QLatin1Char('|')).contains(
                               QStringLiteral("search")),
                           5000);
}

void TestFeedRender::theHomeFeedRendersItsCards() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Search page workers did not stop");
  SearchPage page(runner, client);
  page.resize(1280, 900);
  page.show();

  // The feed fans out over the client's rate limiter, so this is a real wait for
  // the pool, not a single event turn.
  QTRY_VERIFY_WITH_TIMEOUT(page.findChildren<TitleCard*>().size() >= kCards, 30000);
  QVERIFY2(api.requestCount() > 0, "the page never asked the backend for anything");
  QVERIFY2(visibleCarouselRetries(page) == 0,
           qPrintable(QStringLiteral("a carousel is still offering its retry; block states: %1; "
                                     "requested: %2")
                          .arg(describeBlockStates(page),
                               api.requestedPaths().join(QLatin1Char('|')))));
}

void TestFeedRender::scheduleOrdersAndCapsByLocalDay() {
  using mikai::app::search_page_detail::orderedSchedule;
  mikai::backend::ScheduleResult schedule;
  const auto add = [&schedule](const char* bucket, const char* ref, const char* time,
                               bool finished = false) {
    mikai::backend::AiringEntry entry;
    entry.anime.ref = QLatin1String(ref);
    entry.airing = QLatin1String(time);
    entry.finished = finished;
    schedule.days[QLatin1String(bucket)].append(entry);
  };
  add("monday", "negative offset", "2026-12-06T22:30:00Z");
  add("sunday", "positive offset", "2026-12-06T16:30:00Z");
  add("tuesday", "Tuesday", "2026-12-08T12:00:00Z");
  add("wednesday", "Wednesday", "2026-12-09T12:00:00Z");
  add("monday", "Monday", "2026-12-07T12:00:00Z");
  add("thursday", "Thursday", "2026-12-10T12:00:00Z");
  add("sunday", "finished", "2026-12-06T20:00:00Z", true);
  add("sunday", "invalid", "2026-12-06T20:00:00");
  add("sunday", "", "2026-12-06T20:00:00Z");

  const auto west = orderedSchedule(schedule, QTimeZone::fromSecondsAheadOfUtc(-8 * 3600),
                                    QDate(2026, 12, 6));
  QCOMPARE(west.size(), 5);
  QCOMPARE(west.at(1).entry.anime.ref, QStringLiteral("negative offset"));
  QCOMPARE(west.at(1).time.date(), QDate(2026, 12, 6));
  QCOMPARE(west.at(1).time.time(), QTime(14, 30));
  QCOMPARE(west.last().entry.anime.ref, QStringLiteral("Wednesday"));

  const auto east = orderedSchedule(schedule, QTimeZone::fromSecondsAheadOfUtc(9 * 3600),
                                    QDate(2026, 12, 7));
  QCOMPARE(east.size(), 5);
  QCOMPARE(east.first().entry.anime.ref, QStringLiteral("positive offset"));
  QCOMPARE(east.first().time.date(), QDate(2026, 12, 7));
  QCOMPARE(east.first().time.time(), QTime(1, 30));

  schedule.days.remove(QStringLiteral("tuesday"));
  schedule.days.remove(QStringLiteral("wednesday"));
  schedule.days.remove(QStringLiteral("thursday"));
  add("sunday", "missing", "");
  const auto uncapped = orderedSchedule(schedule, QTimeZone::utc(), QDate(2026, 12, 7));
  QCOMPARE(uncapped.size(), 5);
  QCOMPARE(uncapped.first().entry.anime.ref, QStringLiteral("Monday"));
  QVERIFY(!uncapped.at(3).time.isValid());
  QVERIFY(!uncapped.at(4).time.isValid());
}

void TestFeedRender::feedRefreshKeepsRowsAndReplacesOldError_data() {
  QTest::addColumn<bool>("empty");
  QTest::newRow("cached rows") << false;
  QTest::newRow("empty cache") << true;
}

void TestFeedRender::feedRefreshKeepsRowsAndReplacesOldError() {
  QFETCH(bool, empty);
  QSettings settings;
  const auto key = mikai::app::feeds::settingsKey();
  const QVariant previous = settings.value(key);
  settings.setValue(key, QStringLiteral("schedule,updates"));
  const auto restoreSettings = qScopeGuard([&] {
    if (previous.isValid()) settings.setValue(key, previous);
    else settings.remove(key);
  });

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setEmptyFeeds(empty);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Search page workers did not stop");
  SearchPage page(runner, client);
  page.resize(1280, 900);
  page.show();

  struct FeedWidgets {
    bool schedule = false;
    QWidget* block = nullptr;
    QPushButton* refresh = nullptr;
    QLabel* state = nullptr;
    FailureView* failure = nullptr;

    QPushButton* row() const {
      return block->findChild<QPushButton*>(QStringLiteral("homeFeedTitle"));
    }
  };
  QList<FeedWidgets> feeds;
  for (const bool schedule : {true, false}) {
    const QString name = schedule ? SearchPage::tr("Release schedule") : SearchPage::tr("Latest updates");
    QWidget* block = nullptr;
    for (auto* heading : page.findChildren<QLabel*>(QStringLiteral("sectionHeading"))) {
      if (heading->text() == name) {
        block = heading->parentWidget();
        break;
      }
    }
    QVERIFY2(block, qPrintable(name));
    feeds.append({schedule, block,
                  block->findChild<QPushButton*>(QStringLiteral("feedRetryAction")),
                  block->findChild<QLabel*>(QStringLiteral("muted")),
                  block->findChild<FailureView*>()});
  }
  for (const FeedWidgets& feed : feeds) {
    QVERIFY(feed.refresh && feed.state && feed.failure);
    if (empty) {
      const QString emptyText = feed.schedule ? SearchPage::tr("No airings in the schedule yet.")
                                              : SearchPage::tr("No updates yet.");
      QTRY_COMPARE_WITH_TIMEOUT(feed.state->text(), emptyText, 10000);
    } else {
      QTRY_VERIFY_WITH_TIMEOUT(feed.row() && feed.row()->isVisible(), 10000);
    }
    QVERIFY(feed.refresh->isEnabled());
  }
  for (const FeedWidgets& feed : feeds) {
    const auto [schedule, block, refresh, state, failure] = feed;
    QPointer<QPushButton> original(feed.row());
    QCOMPARE(static_cast<bool>(original), !empty);
    if (original) QVERIFY(original->isVisible());

    api.setMode(CannedApi::Mode::Fails);
    refresh->click();
    QTRY_VERIFY_WITH_TIMEOUT(failure->isVisible() && refresh->isEnabled(), 10000);
    QCOMPARE(state->isVisible(), !empty);
    if (original) {
      QVERIFY(original->isVisible());
      QCOMPARE(state->text(), schedule ? SearchPage::tr("Showing last known schedule")
                                       : SearchPage::tr("Showing last known updates"));
    }

    api.setMode(CannedApi::Mode::Answers);
    api.setEmptyFeeds(false);
    api.setFeedDelayMs(600);
    refresh->click();
    QVERIFY(!refresh->isEnabled());
    QVERIFY(!failure->isVisible());
    QVERIFY(state->isVisible());
    QCOMPARE(state->text(), schedule ? SearchPage::tr("Loading schedule…")
                                     : SearchPage::tr("Loading new episodes…"));
    if (original) QVERIFY(original->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(refresh->isEnabled() && feed.row() && feed.row()->isVisible(), 10000);
    QVERIFY(!failure->isVisible());
    QVERIFY(!state->isVisible());
  }
}

void TestFeedRender::theTitlePageRendersItsEpisodes() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1280, 900);
  page.show();

  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* body = page.findChild<QWidget*>(QStringLiteral("titleBody"));
  auto* heading = page.findChild<QLabel*>(QStringLiteral("titleHeading"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(overview != nullptr && body != nullptr && heading != nullptr && tabs != nullptr,
           "the title page does not expose its body scroll, heading or provider tabs");
  QCOMPARE(page.objectName(), QStringLiteral("titlePage"));
  QVERIFY(overview->widget() == body);
  QVERIFY2(body->isAncestorOf(tabs),
           "the episode tabs are outside the page's one body scroll");

  // One release tab carries every episode of the canned release, and the page
  // paints a pill per episode.
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() >= kEpisodes, 30000);
  QTRY_COMPARE_WITH_TIMEOUT(heading->text(), QStringLiteral("Canned 1"), 30000);

  // The pills must be the release's, not an artefact of a leftover state: every
  // canned episode number has exactly one button.
  const QList<QWidget*> buttons = page.findChildren<QWidget*>(QStringLiteral("episodeButton"));
  QSet<QString> labels;
  for (QWidget* button : buttons) {
    const auto* push = qobject_cast<QPushButton*>(button);
    QVERIFY(push != nullptr);
    labels.insert(push->text());
    // A pill is a real tap target inside the provider tabs, not a leftover.
    QVERIFY2(tabs->isAncestorOf(push), "an episode pill lives outside the provider tabs");
    QVERIFY2(push->height() >= mikai::app::theme::kTitleEpisodeButtonHeight, "an episode pill is shorter than button height");
    QVERIFY2(push->width() >= mikai::app::theme::kTitleEpisodeButtonHeight, "an episode pill is narrower than button height");
    QVERIFY2(push->mapTo(tabs, QPoint(0, push->height())).y() <= tabs->height(),
             qPrintable(QStringLiteral("episode pill %1 is clipped below episodeTabs (%2 > %3)")
                            .arg(push->text())
                            .arg(push->mapTo(tabs, QPoint(0, push->height())).y())
                            .arg(tabs->height())));
  }
  QCOMPARE(labels.size(), kEpisodes);
}

void TestFeedRender::titlePagePrioritizesPlaybackAndAnchorsWithoutChangingSelection() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  Q_UNUSED(clearHistory);

  CannedApi api;
  api.setReleaseEpisodeCount(300);
  api.setPopularDelayMs(2500);
  api.setDiscoveryFixture(true);
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1080, 760);
  page.show();

  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* body = page.findChild<QWidget*>(QStringLiteral("titleBody"));
  auto* episodes = page.findChild<QWidget*>(QStringLiteral("titleEpisodes"));
  auto* discovery = page.findChild<QWidget*>(QStringLiteral("titleDiscoverySection"));
  auto* detailsToggle = page.findChild<QPushButton*>(QStringLiteral("titleDetailsToggle"));
  auto* detailsOverlay = page.findChild<QWidget*>(QStringLiteral("titleDetailsOverlay"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(overview != nullptr && body != nullptr && episodes != nullptr &&
          discovery != nullptr && detailsToggle != nullptr && detailsOverlay != nullptr &&
          tabs != nullptr);
  QVERIFY(page.findChild<QPushButton*>(QStringLiteral("titleEpisodesAnchor")) == nullptr);

  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() > 0, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QPushButton*>(QStringLiteral("titleDiscoveryToggle")).size() == 1, 10000);
  const QRect episodesRect(episodes->mapTo(body, QPoint(0, 0)), episodes->size());
  const QRect discoveryRect(discovery->mapTo(body, QPoint(0, 0)), discovery->size());
  QVERIFY2(episodesRect.top() < discoveryRect.top(),
           "playback workspace must precede discovery in the one page scroll");

  auto* discoveryToggle =
      page.findChild<QPushButton*>(QStringLiteral("titleDiscoveryToggle"));
  QVERIFY(discoveryToggle != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(api.requestedPaths().filter(QStringLiteral("sort=views")).size() > 0,
                           5000);
  QTRY_VERIFY_WITH_TIMEOUT(page.findChildren<QPushButton*>(
                               QStringLiteral("animeCard")).size() >= 2,
                           10000);
  QVERIFY(discoveryToggle->isVisible());
  QTest::mouseClick(discoveryToggle, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(!page.findChild<QWidget*>(QStringLiteral("titleRelated"))->isVisible(),
                           5000);
  QScrollBar* scroll = overview->verticalScrollBar();
  // Collapsing the related row can leave this 1080x760 page with nothing to
  // scroll. The arrival must not move a position the viewer set, so create
  // that position instead of assuming this height still overflows.
  while (scroll->maximum() < 96 && page.height() > 420) {
    page.resize(page.width(), page.height() - 40);
    QCoreApplication::processEvents();
  }
  scroll->setValue(qMin(96, scroll->maximum()));
  const int scrollBeforeArrival = scroll->value();
  QVERIFY2(scrollBeforeArrival > 0,
           qPrintable(QStringLiteral("overview maximum=%1 page=%2x%3")
                          .arg(scroll->maximum())
                          .arg(page.width())
                          .arg(page.height())));
  QTRY_VERIFY_WITH_TIMEOUT(page.findChildren<QPushButton*>(
                               QStringLiteral("animeCard")).size() >= 3,
                           10000);
  QCOMPARE(scroll->value(), scrollBeforeArrival);
  QVERIFY(discoveryToggle->isVisible());
  QVERIFY(!page.findChild<QWidget*>(QStringLiteral("titleRelated"))->isVisible());

  const QList<QPushButton*> releases =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(releases.size(), 2);
  QTest::mouseClick(releases.at(1), Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(releases.at(1)->isChecked(), 5000);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 5000);
  auto* pager = tabs->currentWidget()->findChild<RangePager*>();
  QVERIFY(pager != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(pager->pages() > 1, 5000);
  const int releaseIndex = 1;
  QString historyCurrent;
  const int selectedProviderIndex = tabs->currentIndex();
  QWidget* selectedProvider = tabs->currentWidget();
  {
    WatchHistory history;
    historyCurrent = history.current(QString::number(kRef));
  }
  QPushButton* nextPage = pagerArrow(*pager, "next");
  QVERIFY(nextPage != nullptr);
  QTest::mouseClick(nextPage, Qt::LeftButton);
  QTRY_COMPARE_WITH_TIMEOUT(pager->page(), 2, 5000);
  QTRY_VERIFY_WITH_TIMEOUT(detailsToggle->isVisible() && detailsToggle->isEnabled(), 5000);
  QTest::mouseClick(detailsToggle, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(detailsOverlay->isVisible(), 5000);
  auto* episodesAction =
      detailsOverlay->findChild<QPushButton*>(QStringLiteral("titleDetailsAction"));
  QVERIFY(episodesAction != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(episodesAction->isVisible(), 5000);
  QTest::mouseClick(episodesAction, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(!detailsOverlay->isVisible(), 5000);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(
      qobject_cast<QPushButton*>(QApplication::focusWidget()) != nullptr &&
          QApplication::focusWidget()->objectName() == QLatin1String("episodeButton"),
      5000);
  auto* focusedPill = qobject_cast<QPushButton*>(QApplication::focusWidget());
  QVERIFY(tabs->isAncestorOf(focusedPill));
  QVERIFY(overview->viewport()->rect().intersects(
      QRect(focusedPill->mapTo(overview->viewport(), QPoint(0, 0)), focusedPill->size())));
  QCOMPARE(releases.at(releaseIndex)->isChecked(), true);
  QCOMPARE(tabs->currentIndex(), selectedProviderIndex);
  QCOMPARE(tabs->currentWidget(), selectedProvider);
  QCOMPARE(pager->page(), 2);
  WatchHistory history;
  QCOMPARE(history.current(QString::number(kRef)), historyCurrent);
}

void TestFeedRender::titlePageKeepsLongControlsReachableAtDesktopMinimum() {
  CannedApi api;
  api.setLongTitleFixture(true);
  api.setLongTeamFixture(true);
  api.setReleaseEpisodeCount(300);
  // The synopsis has to be long in this case's own terms, not merely longer than
  // a font happens to fit: the expand action below is only meaningful while the
  // preview really is truncated at both desktop widths.
  api.setDescription(longCannedDescription());
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(860, 620);
  page.show();

  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* heading = page.findChild<QLabel*>(QStringLiteral("titleHeading"));
  auto* heroWatch = page.findChild<QPushButton*>(QStringLiteral("titleHeroWatchButton"));
  auto* watch = page.findChild<QPushButton*>(QStringLiteral("titleWatchButton"));
  auto* watched = page.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(overview != nullptr && heading != nullptr && heroWatch != nullptr && watch != nullptr &&
          watched != nullptr && tabs != nullptr);

  QTRY_VERIFY_WITH_TIMEOUT(heroWatch->isEnabled(), 30000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() > 0, 30000);
  QVERIFY(heading->text().size() > 24);
  const QList<QPushButton*> releases =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(releases.size(), 2);
  for (int width : {860, 1080}) {
    page.resize(width, width == 860 ? 620 : 760);
    QCoreApplication::processEvents();
    QCOMPARE(page.width(), width);
    QVERIFY(heroWatch->isEnabled());
    if (width == 860) {
      const QRect initialHeroWatch(heroWatch->mapTo(overview->viewport(), QPoint(0, 0)),
                                   heroWatch->size());
      QVERIFY(overview->viewport()->rect().contains(initialHeroWatch));
    }
    overview->ensureWidgetVisible(heroWatch, 0, 0);
    QCoreApplication::processEvents();
    QVERIFY(overview->viewport()->rect().intersects(
        QRect(heroWatch->mapTo(overview->viewport(), QPoint(0, 0)), heroWatch->size())));
    QVERIFY(releases.at(0)->isVisible());
    QVERIFY(releases.at(0)->accessibleName().size() > 0);
    QTest::mouseClick(releases.at(1), Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(releases.at(1)->isChecked(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 5000);
    const QList<QPushButton*> pills =
        tabs->currentWidget()->findChildren<QPushButton*>(QStringLiteral("episodeButton"));
    QVERIFY(!pills.isEmpty());
    QVERIFY(pills.first()->isEnabled());
    overview->ensureWidgetVisible(pills.first(), 0, 0);
    QCoreApplication::processEvents();
    QVERIFY(overview->viewport()->rect().intersects(
        QRect(pills.first()->mapTo(overview->viewport(), QPoint(0, 0)),
              pills.first()->size())));
    QVERIFY(watch->isEnabled());
    QVERIFY(watched->isEnabled());
    const QString fullTeamName =
        QStringLiteral("Надзвичайно довга українська назва команди озвучення з додатковим контекстом");
    QVERIFY(releases.at(0)->text().contains(fullTeamName) ||
            releases.at(0)->toolTip().contains(fullTeamName) ||
            releases.at(0)->accessibleName().contains(fullTeamName));
    // The shown page owns real keyboard focus: Tab from the grid moves focus on
    // to another control inside the page instead of dropping it.
    QTest::keyClick(pills.first(), Qt::Key_Tab);
    QCoreApplication::processEvents();
    QWidget* focused = QApplication::focusWidget();
    QVERIFY2(focused != nullptr, "Tab from the episode grid left no focus widget");
    QVERIFY2(page.isAncestorOf(focused), "Tab moved focus outside the title page");
    // The persisted watched flag outlives the first pass, so the action is read
    // as a toggle from wherever it starts rather than from one assumed state.
    const bool watchedBeforeClick = watched->isChecked();
    QTest::mouseClick(watched, Qt::LeftButton);
    QVERIFY2(watched->isChecked() != watchedBeforeClick,
             "clicking the watched action did not change the mark");
    const bool watchedAfterClick = watched->isChecked();
    QTest::keyClick(watched, Qt::Key_Space);
    QCoreApplication::processEvents();
    QVERIFY2(watched->isChecked() != watchedAfterClick,
             "Space did not operate the watched action");
    QTest::keyClick(watched, Qt::Key_Space);
    QCoreApplication::processEvents();
    QVERIFY2(watched->isChecked() == watchedAfterClick,
             "Space did not restore the watched action");
    // The column scrolls vertically only: neither it nor the first pill may stick
    // out of the page's left or right edge at either desktop minimum.
    auto* body = page.findChild<QWidget*>(QStringLiteral("titleBody"));
    QVERIFY2(body != nullptr, "the page does not expose its content column");
    const QRect bodyRect(body->mapTo(&page, QPoint(0, 0)), body->size());
    QVERIFY2(bodyRect.left() >= page.rect().left() && bodyRect.right() <= page.rect().right(),
             qPrintable(QStringLiteral("the content column spans %1..%2 on a %3px page")
                            .arg(bodyRect.left())
                            .arg(bodyRect.right())
                            .arg(page.width())));
    const QRect pillRect(pills.first()->mapTo(&page, QPoint(0, 0)), pills.first()->size());
    QVERIFY2(pillRect.left() >= page.rect().left() && pillRect.right() <= page.rect().right(),
             qPrintable(QStringLiteral("the first episode pill spans %1..%2 on a %3px page")
                            .arg(pillRect.left())
                            .arg(pillRect.right())
                            .arg(page.width())));
    if (tabs->count() > 1) {
      tabs->setCurrentIndex((tabs->currentIndex() + 1) % tabs->count());
      QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 5000);
      QVERIFY(!tabs->currentWidget()
                   ->findChildren<QPushButton*>(QStringLiteral("episodeButton")).isEmpty());
    }
  }

  auto* description = page.findChild<QLabel*>(QStringLiteral("titleDescription"));
  auto* synopsisToggle =
      page.findChild<QPushButton*>(QStringLiteral("titleSynopsisToggle"));
  auto* detailsToggle =
      page.findChild<QPushButton*>(QStringLiteral("titleDetailsToggle"));
  auto* overlay = page.findChild<QWidget*>(QStringLiteral("titleDetailsOverlay"));
  QVERIFY(description != nullptr && synopsisToggle != nullptr && detailsToggle != nullptr &&
          overlay != nullptr);
  // The description this case supplied does not fit its preview, so the action
  // has to be there for the click below to prove anything.
  QVERIFY2(synopsisToggle->isVisible(),
           "the long description has no visible expand action to reach");
  overview->ensureWidgetVisible(synopsisToggle, 0, 0);
  QTest::mouseClick(synopsisToggle, Qt::LeftButton);
  QCOMPARE(description->text(), longCannedDescription());
  QTest::mouseClick(detailsToggle, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(), 5000);
  QTest::keyClick(&page, Qt::Key_Escape);
  QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 5000);
}

void TestFeedRender::loadedResultsRetranslateWithoutRefetchingOrLosingViewState() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QSettings settings;
  const QString languageKey = QString::fromLatin1(mikai::app::kUiLanguageSettingKey);
  settings.sync();
  const bool storedLanguagePresent = settings.contains(languageKey);
  const QVariant storedLanguage = settings.value(languageKey);

  QVERIFY2(primeBuiltCatalogForSwitching(),
           qPrintable(QStringLiteral("built Ukrainian catalog not found at: ") +
                      builtCatalogPath()));
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Results page workers did not stop");
  const auto restoreState = qScopeGuard([&settings, languageKey, storedLanguagePresent,
                                         storedLanguage, openingLanguage] {
    if (storedLanguagePresent) {
      settings.setValue(languageKey, storedLanguage);
    } else {
      settings.remove(languageKey);
    }
    settings.sync();
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreState);
  SearchPage page(runner, client);
  page.resize(1000, 560);
  page.show();

  // The home feed has to finish before the search replaces the discovery view,
  // so the assertions below cover both an already-loaded feed and an already
  // loaded result list.
  QTRY_VERIFY_WITH_TIMEOUT(page.findChildren<TitleCard*>().size() >= kCards, 30000);

  auto* query = page.findChild<QLineEdit*>(QStringLiteral("searchQuery"));
  auto* results = page.findChild<QListWidget*>(QStringLiteral("searchResults"));
  QVERIFY(query != nullptr && results != nullptr);

  QTest::keyClicks(query, QStringLiteral("canned-many"));
  QTest::keyClick(query, Qt::Key_Return);
  QTRY_COMPARE_WITH_TIMEOUT(results->count(), 30, 30000);
  if (auto* listBtn = page.findChild<QToolButton*>(QStringLiteral("resultsListButton"))) {
    listBtn->click();
  }
  QTRY_VERIFY_WITH_TIMEOUT(results->isVisible(), 5000);

  // The canned answer carries two formats, so the page offers a real filter.
  auto* formatBar = page.findChild<QTabBar*>();
  QVERIFY2(formatBar != nullptr, "the search page has no format bar");
  QTRY_VERIFY_WITH_TIMEOUT(formatBar->isVisible(), 5000);

  // The bar's own "All (n)" caption is app wording, while the counts and the
  // selected filter are state. One switch here proves the visible filter tab
  // survives; the filtered pass below proves its result set does.
  QVERIFY(formatBar->count() >= 3);
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  const int formatTabsBefore = formatBar->count();
  const QString allTabEnglish = formatBar->tabText(0);
  const int requestsBeforeBarSwitch = quietRequestCount(api);
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
  QCoreApplication::processEvents();
  QCOMPARE(formatBar->count(), formatTabsBefore);
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  QVERIFY2(formatBar->tabText(0) != allTabEnglish,
           "the format bar kept the language the result set was searched in");
  QCOMPARE(formatBar->tabText(0),
           QCoreApplication::translate("mikai::app::SearchPage", "All (%1)").arg(30));
  QCOMPARE(results->count(), 30);
  QCOMPARE(api.requestCount(), requestsBeforeBarSwitch);
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  QCoreApplication::processEvents();
  QCOMPARE(formatBar->tabText(0), allTabEnglish);
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  QCOMPARE(results->count(), 30);
  QCOMPARE(api.requestCount(), requestsBeforeBarSwitch);

  int movieTab = -1;
  for (int index = 0; index < formatBar->count(); ++index) {
    if (formatBar->tabData(index).toString() == QLatin1String("movie")) {
      movieTab = index;
      break;
    }
  }
  QVERIFY2(movieTab >= 0, "the format bar did not offer the canned movie rows");
  formatBar->setCurrentIndex(movieTab);

  // The filter is the server's: the filtered answer replaces the set, and its
  // rows are the format that was asked for.
  QTRY_COMPARE_WITH_TIMEOUT(results->count(), 15, 30000);
  for (int row = 0; row < results->count(); ++row) {
    QVERIFY2(results->item(row)->text().contains(QStringLiteral("MOVIE")),
             qPrintable(QStringLiteral("row %1 is not from the filtered set: %2")
                            .arg(row)
                            .arg(results->item(row)->text())));
  }

  // A filtered answer carries one format, but the control that produced it must
  // stay on screen: without its All tab the only way back to the whole set is a
  // new search the reader cannot ask for. The active tab is the filter itself.
  QTRY_VERIFY_WITH_TIMEOUT(formatBar->isVisible(), 5000);
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("movie"));
  const int scopedAllTab = tabIndexWithData(*formatBar, QStringLiteral("all"));
  QVERIFY2(scopedAllTab >= 0, "the filtered format bar has no All escape");
  QCOMPARE(formatBar->tabText(scopedAllTab), allTabEnglish);
  QCOMPARE(formatBar->tabText(formatBar->currentIndex()), QStringLiteral("MOVIE (21)"));

  results->setCurrentRow(6);
  QCOMPARE(results->currentRow(), 6);
  QScrollBar* resultsBar = results->verticalScrollBar();
  // Fifteen filtered rows can fit the whole result viewport on a tall window,
  // and a bar with no range would let a language switch reset the scroll
  // invisibly. Cap the real list to a handful of its own rows - the rows keep
  // the height the view gives them - and let the layout apply the cap, so the
  // assertions below read a scrollbar with an actual range to preserve.
  int resultRowHeight = results->sizeHintForRow(0);
  if (resultRowHeight <= 0 && results->item(0) != nullptr) {
    resultRowHeight = results->visualItemRect(results->item(0)).height();
  }
  QVERIFY2(resultRowHeight > 0, "the result rows have no measurable height");
  results->setMaximumHeight(results->frameWidth() * 2 + resultRowHeight * 5);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(resultsBar->maximum() > 0, 5000);
  QVERIFY2(resultsBar->maximum() > 0,
           "the filtered result set does not fill the view, so a scroll reset would be invisible");
  resultsBar->setValue(qMin(180, resultsBar->maximum()));
  const int resultsScrollBefore = resultsBar->value();
  QVERIFY(resultsScrollBefore > 0);

  const QString englishSelected = results->item(6)->text();

  // From here on only words may move. The settings dialog is the real surface:
  // its selector installs the preview into the running page before Save.
  SettingsDialog dialog(client, runner);
  dialog.show();
  QCoreApplication::processEvents();
  auto* language = dialog.findChild<QComboBox*>(QStringLiteral("uiLanguageCombo"));
  QVERIFY2(language != nullptr, "the settings surface has no language selector");
  const int english = language->findData(QStringLiteral("en"));
  const int ukrainian = language->findData(QStringLiteral("uk"));
  QVERIFY(english >= 0 && ukrainian >= 0);
  language->setCurrentIndex(english);
  QCoreApplication::processEvents();
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));

  const int requestsBeforeSwitch = quietRequestCount(api);
  const int cardsBefore = page.findChildren<TitleCard*>().size();
  QVERIFY(cardsBefore > 0);

  language->setCurrentIndex(ukrainian);
  QCoreApplication::processEvents();
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("uk"));

  // State, not wording: the query, the filtered set, the selected row and the
  // scroll stay exactly where the reader left them.
  QCOMPARE(query->text(), QStringLiteral("canned-many"));
  QCOMPARE(results->count(), 15);
  QCOMPARE(results->currentRow(), 6);
  QCOMPARE(resultsBar->value(), resultsScrollBefore);
  QCOMPARE(page.findChildren<TitleCard*>().size(), cardsBefore);
  for (int row = 0; row < results->count(); ++row) {
    QVERIFY2(results->item(row)->text().contains(QStringLiteral("MOVIE")),
             qPrintable(QStringLiteral("the filter was lost on row %1: %2")
                            .arg(row)
                            .arg(results->item(row)->text())));
  }
  const QString ukrainianSelected = results->item(6)->text();
  QVERIFY2(ukrainianSelected != englishSelected,
           "the selected row still shows the language the page was searched in");
  QVERIFY2(ukrainianSelected.startsWith(QStringLiteral("Canned 7")),
           qPrintable(QStringLiteral("the API title was rewritten: %1").arg(ukrainianSelected)));
  QVERIFY(ukrainianSelected.contains(QStringLiteral("MOVIE")));
  QVERIFY2(ukrainianSelected.contains(
               kEpisodes == 1
                   ? QCoreApplication::translate("mikai::app::SearchPage", "1 episode")
                   : QCoreApplication::translate("mikai::app::SearchPage", "%1 episodes")
                         .arg(kEpisodes)),
           qPrintable(QStringLiteral("the row's episode caption was not restated: %1")
                          .arg(ukrainianSelected)));

  // The visible control and the format it names survive the switch too.
  QVERIFY(formatBar->isVisible());
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("movie"));
  QVERIFY(tabIndexWithData(*formatBar, QStringLiteral("all")) >= 0);

  // Nothing was fetched to translate: the filtered result set is still the one
  // in hand.
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  language->setCurrentIndex(english);
  QCoreApplication::processEvents();
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));
  QCOMPARE(results->item(6)->text(), englishSelected);
  QCOMPARE(results->currentRow(), 6);
  QCOMPARE(resultsBar->value(), resultsScrollBefore);
  QVERIFY(formatBar->isVisible());
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("movie"));
  QVERIFY(tabIndexWithData(*formatBar, QStringLiteral("all")) >= 0);
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  dialog.reject();
  QCoreApplication::processEvents();
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));
  settings.sync();
  QCOMPARE(settings.contains(languageKey), storedLanguagePresent);
  QCOMPARE(settings.value(languageKey), storedLanguage);

  // The escape has to work, and it is the one place this slot expects a new
  // query: the reader explicitly asked for the unfiltered set. Everything a
  // language switch did before this point issued nothing.
  QVERIFY2(formatBar->isVisible(),
           "the filter control disappeared, so the All escape could not be pressed");
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("movie"));
  const int requestsBeforeAll = quietRequestCount(api);
  QCOMPARE(requestsBeforeAll, requestsBeforeSwitch);
  const int pathsBeforeAll = api.requestedPaths().size();
  const int allTab = tabIndexWithData(*formatBar, QStringLiteral("all"));
  QVERIFY2(allTab >= 0, "the visible format bar offers no All tab");
  formatBar->setCurrentIndex(allTab);

  // The server's unfiltered answer is back, and the bar names it as active.
  QTRY_COMPARE_WITH_TIMEOUT(results->count(), 30, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(formatBar->isVisible(), 5000);
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  int tvRows = 0;
  int movieRows = 0;
  for (int row = 0; row < results->count(); ++row) {
    const QString text = results->item(row)->text();
    if (text.contains(QStringLiteral(" · TV · "))) {
      ++tvRows;
    }
    if (text.contains(QStringLiteral(" · MOVIE · "))) {
      ++movieRows;
    }
  }
  QVERIFY2(tvRows > 0, "All did not return the TV rows");
  QVERIFY2(movieRows > 0, "All did not return the MOVIE rows");
  QCOMPARE(query->text(), QStringLiteral("canned-many"));

  // Exactly one unfiltered search was issued for that click; the page's own
  // per-format counts and poster requests are not searches.
  const int requestsAfterAll = quietRequestCount(api);
  int newUnfilteredSearches = 0;
  const QStringList newPaths = api.requestedPaths();
  for (int index = pathsBeforeAll; index < newPaths.size(); ++index) {
    const QString& path = newPaths.at(index);
    if (path.contains(QStringLiteral("search=canned-many")) &&
        !path.contains(QStringLiteral("formats="))) {
      ++newUnfilteredSearches;
    }
  }
  QCOMPARE(newUnfilteredSearches, 1);

  // A switch after All is still only words: the unfiltered set and the All
  // selection stay, and no request follows.
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
  QCoreApplication::processEvents();
  QCOMPARE(api.requestCount(), requestsAfterAll);
  QVERIFY(formatBar->isVisible());
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  QCOMPARE(results->count(), 30);

  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  QCoreApplication::processEvents();
  QCOMPARE(api.requestCount(), requestsAfterAll);
  QVERIFY(formatBar->isVisible());
  QCOMPARE(formatBar->tabData(formatBar->currentIndex()).toString(), QStringLiteral("all"));
  QCOMPARE(results->count(), 30);
  QCOMPARE(query->text(), QStringLiteral("canned-many"));
}

void TestFeedRender::loadedTitlePageRetranslatesWithoutRefetchingOrLosingDisclosureState() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QSettings settings;
  const QString languageKey = QString::fromLatin1(mikai::app::kUiLanguageSettingKey);
  settings.sync();
  const bool storedLanguagePresent = settings.contains(languageKey);
  const QVariant storedLanguage = settings.value(languageKey);

  QVERIFY2(primeBuiltCatalogForSwitching(),
           qPrintable(QStringLiteral("built Ukrainian catalog not found at: ") +
                      builtCatalogPath()));
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));

  CannedApi api;
  QString error;
  api.setDescription(longCannedDescription());
  QVERIFY2(api.start(&error), qPrintable(error));
  // Three pages of pills, so the episode pager has a selection to preserve.
  api.setReleaseEpisodeCount(300);

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  const auto restoreState = qScopeGuard([&settings, languageKey, storedLanguagePresent,
                                         storedLanguage, openingLanguage] {
    if (storedLanguagePresent) {
      settings.setValue(languageKey, storedLanguage);
    } else {
      settings.remove(languageKey);
    }
    settings.sync();
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreState);
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 620);
  page.show();

  auto* heading = page.findChild<QLabel*>(QStringLiteral("titleHeading"));
  auto* description = page.findChild<QLabel*>(QStringLiteral("titleDescription"));
  auto* details = page.findChild<QWidget*>(QStringLiteral("titleDetails"));
  auto* episodesHeading = page.findChild<QLabel*>(QStringLiteral("episodeSectionHeading"));
  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(heading != nullptr && description != nullptr && details != nullptr &&
               episodesHeading != nullptr && overview != nullptr && tabs != nullptr,
           "the title page does not expose its heading, description, details or episodes");

  QTRY_COMPARE_WITH_TIMEOUT(heading->text(), QStringLiteral("Canned 1"), 30000);
  QTRY_VERIFY_WITH_TIMEOUT(page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() > 0,
                           30000);

  // The API's description is longer than its preview, so its disclosure starts
  // collapsed and can be opened for real.
  QTRY_VERIFY_WITH_TIMEOUT(disclosureAction(page, false) != nullptr, 5000);
  QPushButton* descriptionButton = disclosureAction(page, false);
  QVERIFY(descriptionButton != nullptr);
  QVERIFY2(description->text() != longCannedDescription(),
           "the long description fits its preview, so expanding it would be invisible");
  QVERIFY(description->text().endsWith(QStringLiteral("…")));
  // The overview is scrollable; the action has to be inside its viewport before
  // a real click can reach it.
  overview->ensureWidgetVisible(descriptionButton, 0, 0);
  QCoreApplication::processEvents();
  QTest::mouseClick(descriptionButton, Qt::LeftButton);
  QCoreApplication::processEvents();
  QCOMPARE(description->text(), longCannedDescription());

  // The details action opens the sheet over the page; it is dismissed in place.
  QPushButton* metaButton = disclosureAction(page, true);
  QVERIFY(metaButton != nullptr);
  QTest::mouseClick(metaButton, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(details->isVisible(), 5000);
  QVERIFY(metaButton->isChecked());
  QTest::mouseClick(metaButton, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(!details->isVisible(), 5000);
  QVERIFY(!metaButton->isChecked());

  // A release other than the first is selected, and its chip is what the
  // language switch has to keep checked.
  const QList<QPushButton*> chips =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(chips.size(), 2);
  QPushButton* firstChip = chips.at(0);
  QPushButton* secondChip = chips.at(1);
  QVERIFY(firstChip->isChecked());
  QTest::mouseClick(secondChip, Qt::LeftButton);
  QCoreApplication::processEvents();
  QVERIFY(secondChip->isChecked());
  QVERIFY(!firstChip->isChecked());

  QWidget* currentTab = tabs->currentWidget();
  QVERIFY(currentTab != nullptr);
  RangePager* pager = currentTab->findChild<RangePager*>();
  QVERIFY2(pager != nullptr, "the episode tab has no pager");
  // Three or more pages means the page after the first is a full one, so its
  // pill count follows from the first page instead of a stride pinned here.
  QTRY_VERIFY_WITH_TIMEOUT(pager->pages() >= 3, 5000);

  // The visible pills are the only honest source for the page stride: the grid
  // decides how many fit and the payload decides what they read. The fixture
  // labels its episodes "Episode N", so the pill that follows the first page is
  // derived from what is on screen instead of a page-size constant pinned here.
  const auto pillTexts = [&page] {
    QStringList texts;
    for (QWidget* widget : page.findChildren<QWidget*>(QStringLiteral("episodeButton"))) {
      auto* pill = qobject_cast<QPushButton*>(widget);
      Q_ASSERT(pill != nullptr);
      texts.append(pill->text());
    }
    texts.sort();
    return texts;
  };
  // A render that follows a release switch leaves the previous pills queued for
  // deletion, so the grid is read once its contents stop moving rather than at
  // whatever count this slot happened to catch.
  QStringList firstPagePills = pillTexts();
  for (int stable = 0; stable < 3;) {
    QTest::qWait(20);
    const QStringList now = pillTexts();
    stable = (now == firstPagePills) ? stable + 1 : 0;
    firstPagePills = now;
  }
  QVERIFY2(!firstPagePills.isEmpty(), "the title page rendered no episode pills");
  const int pageSize = firstPagePills.size();
  QVERIFY2(pageSize > 0 && pageSize < 300,
           qPrintable(QStringLiteral("the canned release no longer needs a second episode page "
                                     "(%1 pills on the first)")
                          .arg(pageSize)));

  // The second episode page: a page selection, not just the first page.
  QPushButton* nextPage = pagerArrow(*pager, "next");
  QVERIFY(nextPage != nullptr);
  QTest::mouseClick(nextPage, Qt::LeftButton);
  QTRY_COMPARE_WITH_TIMEOUT(pager->page(), 2, 5000);
  // The departing pills are deleted through the event loop, so wait for the
  // grid to hold exactly one page again before reading it.
  QTRY_COMPARE_WITH_TIMEOUT(pillTexts().size(), pageSize, 10000);
  // The page stride is the grid's, not a caption's: the second page must hold
  // exactly one page of pills and none of them may be a first-page pill.
  QTRY_VERIFY_WITH_TIMEOUT(pillTexts() != firstPagePills, 10000);
  const QStringList pillTextsBefore = pillTexts();
  QSet<QString> secondPagePills;
  for (const QString& text : pillTextsBefore) {
    QVERIFY2(!firstPagePills.contains(text),
             qPrintable(QStringLiteral("the second page still shows a first-page pill: %1")
                            .arg(text)));
    secondPagePills.insert(text);
  }
  QCOMPARE(secondPagePills.size(), pageSize);

  QCoreApplication::processEvents();
  QTest::qWait(100);
  // One body scroll holds the hero, the carousels and the whole grid. Take a
  // nonzero offset: a switch must leave it alone.
  QScrollBar* overviewBar = overview->verticalScrollBar();
  QTRY_VERIFY_WITH_TIMEOUT(overviewBar->maximum() > 0, 5000);
  overviewBar->setValue(qMin(160, overviewBar->maximum()));
  QCoreApplication::processEvents();
  QVERIFY2(overviewBar->value() > 0,
           "the title body does not fill its view, so a scroll reset would be invisible");

  // Reopened sheet, checked action, expanded description, chosen release.
  metaButton = disclosureAction(page, true);
  QVERIFY(metaButton != nullptr);
  QTest::mouseClick(metaButton, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(details->isVisible(), 5000);
  QVERIFY(metaButton->isChecked());
  overviewBar->setValue(qMin(160, overviewBar->maximum()));
  QCoreApplication::processEvents();
  const int overviewScrollBefore = overviewBar->value();
  QVERIFY(overviewScrollBefore > 0);

  // Everything the switch must leave alone, captured in the opening language
  // after the release's quality probe has settled.
  const int requestsBeforeSwitch = quietRequestCount(api);
  const int episodePagesBeforeSwitch = pager->pages();
  const QString chipLabelBefore = secondChip->text();
  const QString chipTipBefore = secondChip->toolTip();
  const QString descriptionBefore = description->text();
  const QString descriptionActionBefore = descriptionButton->text();
  const QString episodesHeadingBefore = episodesHeading->text();

  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
  QCoreApplication::processEvents();

  // The app's own captions are restated while the API data below is not. The
  // sentence itself belongs to the page, so the assertion is that both actions
  // carry a new non-empty caption after the switch; the switch back further down
  // has to restore exactly the captions this page opened with.
  QVERIFY2(descriptionButton->text() != descriptionActionBefore,
           "the description action kept its opening caption after the language switch");
  QVERIFY2(!descriptionButton->text().isEmpty(),
           "the description action lost its caption after the language switch");
  QVERIFY2(episodesHeading->text() != episodesHeadingBefore,
           "the episodes heading kept its opening caption after the language switch");
  QVERIFY2(!episodesHeading->text().isEmpty(),
           "the episodes heading lost its caption after the language switch");
  QVERIFY(metaButton->isChecked());

  // ...while the title, the description and the release's team name are API
  // data and read exactly as they arrived.
  QCOMPARE(heading->text(), QStringLiteral("Canned 1"));
  QCOMPARE(description->text(), descriptionBefore);
  QVERIFY(details->isVisible());
  QVERIFY(secondChip->isChecked());
  QVERIFY(!firstChip->isChecked());
  QCOMPARE(secondChip->text(), chipLabelBefore);
  QVERIFY2(secondChip->toolTip() != chipTipBefore,
           "the release chip's own kind caption was not restated");
  QVERIFY2(secondChip->text().contains(QStringLiteral("Test Sub")),
           "the release's team name was rewritten");
  QVERIFY2(secondChip->toolTip().contains(QStringLiteral("Test Sub")),
           "the release tooltip lost the team name");
  QVERIFY2(secondChip->toolTip().contains(
               QCoreApplication::translate("Labels", "Subtitled")),
           qPrintable(QStringLiteral("the release tooltip kept its old kind: %1")
                          .arg(secondChip->toolTip())));

  // The episode page, its pills and the body scroll are where they were.
  QCOMPARE(pager->page(), 2);
  QCOMPARE(pager->pages(), episodePagesBeforeSwitch);
  QStringList pillTextsAfter;
  for (QWidget* widget : page.findChildren<QWidget*>(QStringLiteral("episodeButton"))) {
    auto* pill = qobject_cast<QPushButton*>(widget);
    QVERIFY(pill != nullptr);
    pillTextsAfter.append(pill->text());
  }
  pillTextsAfter.sort();
  QCOMPARE(pillTextsAfter, pillTextsBefore);
  QCOMPARE(overviewBar->value(), overviewScrollBefore);
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  QCoreApplication::processEvents();

  QCOMPARE(descriptionButton->text(), descriptionActionBefore);
  QCOMPARE(episodesHeading->text(), episodesHeadingBefore);
  QCOMPARE(heading->text(), QStringLiteral("Canned 1"));
  QCOMPARE(description->text(), descriptionBefore);
  QVERIFY(details->isVisible());
  QVERIFY(metaButton->isChecked());
  QVERIFY(secondChip->isChecked());
  QCOMPARE(secondChip->text(), chipLabelBefore);
  QCOMPARE(secondChip->toolTip(), chipTipBefore);
  QCOMPARE(pager->page(), 2);
  QCOMPARE(pager->pages(), episodePagesBeforeSwitch);
  QCOMPARE(overviewBar->value(), overviewScrollBefore);
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  settings.sync();
  QCOMPARE(settings.contains(languageKey), storedLanguagePresent);
  QCOMPARE(settings.value(languageKey), storedLanguage);
}

void TestFeedRender::titlePageBodyScrollsItsSectionsWithoutHorizontalClipping_data() {
  QTest::addColumn<int>("width");
  QTest::newRow("compact") << 760;
  QTest::newRow("wide") << 1440;
}

void TestFeedRender::titlePageBodyScrollsItsSectionsWithoutHorizontalClipping() {
  QFETCH(int, width);

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  // A window manager clamps a first geometry to the screen it opens on, which
  // would quietly measure both rows at the same width. The page is laid out at
  // the requested width wherever the suite runs.
  page.setAttribute(Qt::WA_DontShowOnScreen, true);
  page.resize(width, 720);
  page.show();
  QCOMPARE(page.width(), width);

  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* body = page.findChild<QWidget*>(QStringLiteral("titleBody"));
  auto* hero = page.findChild<QWidget*>(QStringLiteral("titleHero"));
  auto* related = page.findChild<QWidget*>(QStringLiteral("titleRelated"));
  auto* episodes = page.findChild<QWidget*>(QStringLiteral("titleEpisodes"));
  auto* heading = page.findChild<QLabel*>(QStringLiteral("episodeSectionHeading"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(overview != nullptr && body != nullptr && hero != nullptr && related != nullptr &&
               episodes != nullptr && heading != nullptr && tabs != nullptr,
           "the title page does not expose its body, hero, related host, episodes host or tabs");
  QVERIFY(overview->widget() == body);

  // The episodes and the recommendation carousel are both asynchronous: wait for
  // the real content before measuring the column either one lays out in.
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() >= kEpisodes, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QPushButton*>(QStringLiteral("animeCard")).size() > 0, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(related->isVisible(), 5000);
  // The last carousel and the episode grid both landed after a layout
  // activation: give the queue one turn before measuring widths against them.
  QCoreApplication::processEvents();
  QTest::qWait(50);

  QWidget* viewport = overview->viewport();
  QVERIFY2(body->width() <= viewport->width(),
           qPrintable(QStringLiteral("the content column (%1px) is wider than its viewport (%2px)")
                          .arg(body->width())
                          .arg(viewport->width())));
  // Widget-resizable scrolling only avoids horizontal clipping while the body's
  // minimum width still fits: a layout that cannot shrink leaves the right side
  // of the page unreachable because the horizontal bar is off.
  QVERIFY2(body->minimumSizeHint().width() <= viewport->width(),
           qPrintable(QStringLiteral("the body demands %1px, more than its %2px viewport")
                          .arg(body->minimumSizeHint().width())
                          .arg(viewport->width())));

  // Every section stays inside the content column. A section left inside the
  // hero's text column or a fixed-width block fails here.
  const QVector<QPair<QWidget*, QString>> sections = {
      {hero, QStringLiteral("hero")},
      {related, QStringLiteral("related")},
      {episodes, QStringLiteral("episodes")},
      {tabs, QStringLiteral("tabs")}};
  for (const auto& section : sections) {
    const QRect rect(section.first->mapTo(body, QPoint(0, 0)), section.first->size());
    QVERIFY2(rect.left() >= -1 && rect.right() <= body->width(),
             qPrintable(QStringLiteral("%1 escapes the content column: %2..%3 of %4px")
                            .arg(section.second)
                            .arg(rect.left())
                            .arg(rect.right())
                            .arg(body->width())));
  }

  // The related carousels and the episode grid use the content width rather than
  // being trapped in the narrower hero text column.
  QVERIFY2(related->width() >= body->width() / 2,
           "the related carousels are trapped in the hero's text column");
  QVERIFY2(tabs->width() >= body->width() / 2,
           "the episode tabs are trapped in the hero's text column");

  QWidget* currentTab = tabs->currentWidget();
  QVERIFY2(currentTab != nullptr, "the episode tabs hold no current page");
  const QList<QPushButton*> pills =
      currentTab->findChildren<QPushButton*>(QStringLiteral("episodeButton"));
  QVERIFY2(!pills.isEmpty(), "the current provider tab rendered no episode pills");
  for (QPushButton* pill : pills) {
    const QRect rect(pill->mapTo(body, QPoint(0, 0)), pill->size());
    QVERIFY2(rect.right() <= body->width(),
             qPrintable(QStringLiteral("an episode pill is clipped at %1px of %2px")
                            .arg(rect.right())
                            .arg(body->width())));
  }
  QPushButton* lastPill = *std::max_element(
      pills.begin(), pills.end(), [tabs](QPushButton* left, QPushButton* right) {
        return left->mapTo(tabs, QPoint(0, 0)).y() < right->mapTo(tabs, QPoint(0, 0)).y();
      });

  // The one body scroll reaches the full-width carousels and the episodes
  // section (header and last pill) instead of requiring a separate inner scroll.
  QScrollBar* bar = overview->verticalScrollBar();
  QTRY_VERIFY_WITH_TIMEOUT(bar->maximum() > 0, 5000);
  const auto reachable = [overview](QWidget* target) {
    overview->ensureWidgetVisible(target, 0, 0);
    QCoreApplication::processEvents();
    const QRect rect(target->mapTo(overview->viewport(), QPoint(0, 0)), target->size());
    return target->isVisible() && overview->viewport()->rect().intersects(rect);
  };
  QVERIFY2(reachable(related), "the related carousels cannot be scrolled into view");
  QVERIFY2(reachable(heading), "the episodes heading cannot be scrolled into view");
  QVERIFY2(reachable(lastPill), "the last episode pill cannot be scrolled into view");
}

void TestFeedRender::titlePageContentColumnFillsItsViewportUpToTheCap_data() {
  QTest::addColumn<int>("width");
  QTest::newRow("compact") << 760;
  QTest::newRow("wide") << 1440;
}

void TestFeedRender::titlePageContentColumnFillsItsViewportUpToTheCap() {
  QFETCH(int, width);

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.setAttribute(Qt::WA_DontShowOnScreen, true);
  page.resize(width, 720);
  page.show();
  QCOMPARE(page.width(), width);

  auto* overview = page.findChild<QScrollArea*>(QStringLiteral("titleOverview"));
  auto* body = page.findChild<QWidget*>(QStringLiteral("titleBody"));
  auto* column = page.findChild<QWidget*>(QStringLiteral("titleColumn"));
  auto* header = page.findChild<QWidget*>(QStringLiteral("titleHeader"));
  auto* headerRow = page.findChild<QWidget*>(QStringLiteral("titleHeaderRow"));
  QVERIFY2(overview != nullptr && body != nullptr && column != nullptr && header != nullptr &&
               headerRow != nullptr,
           "the title page does not expose its body, column or header row");

  // Wait for the asynchronous blocks: the page's natural height, and with it
  // the scrollbar that narrows the viewport, is only settled once they landed.
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() >= kEpisodes, 30000);
  QCoreApplication::processEvents();
  QTest::qWait(50);

  // The column fills every pixel the viewport offers and stops at the cap: a
  // stretch-shared column would keep only its share of the width.
  QWidget* viewport = overview->viewport();
  const int available = qMin(viewport->width(), mikai::app::theme::kTitlePageMaxWidth);
  QVERIFY2(qAbs(body->width() - available) <= 1,
           qPrintable(QStringLiteral("the content column is %1px of %2px available (cap %3px)")
                          .arg(body->width())
                          .arg(viewport->width())
                          .arg(mikai::app::theme::kTitlePageMaxWidth)));
  QCOMPARE(column->width(), body->width());

  // Past the cap the surplus is split evenly, so the column sits centred in the
  // viewport instead of hugging one side.
  const int bodyLeft = body->mapTo(viewport, QPoint(0, 0)).x();
  QVERIFY2(qAbs(bodyLeft - (viewport->width() - body->width()) / 2) <= 1,
           qPrintable(QStringLiteral("the column starts at %1px of %2px, not centred")
                          .arg(bodyLeft)
                          .arg(viewport->width())));

  // The sticky header spans the window, but the row inside it uses the same
  // content width and the same centring.
  const int headerAvailable = qMin(page.width(), mikai::app::theme::kTitlePageMaxWidth);
  QVERIFY2(qAbs(headerRow->width() - headerAvailable) <= 1,
           qPrintable(QStringLiteral("the header row is %1px of %2px available (cap %3px)")
                          .arg(headerRow->width())
                          .arg(page.width())
                          .arg(mikai::app::theme::kTitlePageMaxWidth)));
  const int headerLeft = headerRow->mapTo(&page, QPoint(0, 0)).x();
  QVERIFY2(qAbs(headerLeft - (page.width() - headerRow->width()) / 2) <= 1,
           qPrintable(QStringLiteral("the header row starts at %1px of %2px, not centred")
                          .arg(headerLeft)
                          .arg(page.width())));
}

void TestFeedRender::titleDetailsSheetDismissesInPlaceAndKeepsStateAcrossLanguageSwitch() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QSettings settings;
  const QString languageKey = QString::fromLatin1(mikai::app::kUiLanguageSettingKey);
  settings.sync();
  const bool storedLanguagePresent = settings.contains(languageKey);
  const QVariant storedLanguage = settings.value(languageKey);

  QVERIFY2(primeBuiltCatalogForSwitching(),
           qPrintable(QStringLiteral("built Ukrainian catalog not found at: ") +
                      builtCatalogPath()));
  QCOMPARE(mikai::app::activeInterfaceLanguage(), QStringLiteral("en"));

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  const auto restoreState = qScopeGuard([&settings, languageKey, storedLanguagePresent,
                                         storedLanguage, openingLanguage] {
    if (storedLanguagePresent) {
      settings.setValue(languageKey, storedLanguage);
    } else {
      settings.remove(languageKey);
    }
    settings.sync();
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreState);
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 760);
  page.show();

  auto* overlay = page.findChild<QWidget*>(QStringLiteral("titleDetailsOverlay"));
  auto* details = page.findChild<QWidget*>(QStringLiteral("titleDetails"));
  auto* close = page.findChild<QPushButton*>(QStringLiteral("titleDetailsClose"));
  auto* scrim = page.findChild<QPushButton*>(QStringLiteral("titleDetailsScrim"));
  auto* description = page.findChild<QLabel*>(QStringLiteral("titleDescription"));
  auto* heading = page.findChild<QLabel*>(QStringLiteral("titleHeading"));
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(overlay != nullptr && details != nullptr && close != nullptr && scrim != nullptr &&
               description != nullptr && heading != nullptr && tabs != nullptr,
           "the title page does not expose its details sheet, description or episode tabs");
  QVERIFY2(!overlay->isVisible(), "the details sheet is open before the reader asked for it");

  QTRY_COMPARE_WITH_TIMEOUT(heading->text(), QStringLiteral("Canned 1"), 30000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() > 0, 30000);

  QSignalSpy backRequested(&page, &TitlePage::backRequested);
  QVERIFY2(backRequested.isValid(), "the page no longer exposes backRequested");

  QPushButton* detailsAction = disclosureAction(page, true);
  QVERIFY2(detailsAction != nullptr, "the page has no details action");
  QVERIFY(detailsAction->isCheckable());

  // The close action.
  QTest::mouseClick(detailsAction, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(), 5000);
  QVERIFY(details->isVisible());
  QVERIFY(close->isVisible());
  QVERIFY(detailsAction->isChecked());
  QTest::mouseClick(close, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 5000);
  QVERIFY(!detailsAction->isChecked());
  QCOMPARE(backRequested.count(), 0);

  // Escape closes the sheet, not the page.
  QTest::mouseClick(detailsAction, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(), 5000);
  QTest::keyClick(&page, Qt::Key_Escape);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 5000);
  QVERIFY(!detailsAction->isChecked());
  QCOMPARE(backRequested.count(), 0);

  // The scrim behind the sheet.
  QTest::mouseClick(detailsAction, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(), 5000);
  QVERIFY(scrim->isVisible());
  QTest::mouseClick(scrim, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 5000);
  QVERIFY(!detailsAction->isChecked());
  QCOMPARE(backRequested.count(), 0);

  // Expanded description, second release, reopened sheet: all three survive.
  QPushButton* readMore = disclosureAction(page, false);
  QVERIFY2(readMore != nullptr, "the long canned description has no expand action");
  QTest::mouseClick(readMore, Qt::LeftButton);
  QCoreApplication::processEvents();
  QCOMPARE(description->text(), cannedDescription());
  const QString expandedDescription = description->text();

  const QList<QPushButton*> chips =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(chips.size(), 2);
  const QPointer<QWidget> openingTab = tabs->currentWidget();
  QTest::mouseClick(chips.at(1), Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(chips.at(1)->isChecked(), 5000);
  QTRY_VERIFY_WITH_TIMEOUT(
      tabs->currentWidget() != nullptr && tabs->currentWidget() != openingTab.data(), 10000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() > 0, 10000);

  QTest::mouseClick(detailsAction, Qt::LeftButton);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(), 5000);
  QVERIFY2(hasVisibleLabelContainingText(*details, QStringLiteral("Test Studio")),
           "the details sheet does not display the studio value");

  const int requestsBeforeSwitch = quietRequestCount(api);

  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
  QCoreApplication::processEvents();

  QVERIFY2(overlay->isVisible(), "the language switch closed the details sheet");
  QVERIFY(details->isVisible());
  QVERIFY2(detailsAction->isChecked(), "the language switch unchecked the details action");
  QCOMPARE(description->text(), expandedDescription);
  QVERIFY2(chips.at(1)->isChecked(), "the language switch reset the release selection");
  QTRY_VERIFY_WITH_TIMEOUT(
      hasVisibleLabelContainingText(*details, QStringLiteral("Test Studio")), 5000);
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  QCoreApplication::processEvents();

  QVERIFY(overlay->isVisible());
  QVERIFY(detailsAction->isChecked());
  QCOMPARE(description->text(), expandedDescription);
  QVERIFY(chips.at(1)->isChecked());
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  // Still dismissible without navigating back after the switch.
  QTest::keyClick(&page, Qt::Key_Escape);
  QCoreApplication::processEvents();
  QTRY_VERIFY_WITH_TIMEOUT(!overlay->isVisible(), 5000);
  QCOMPARE(backRequested.count(), 0);
  QCOMPARE(api.requestCount(), requestsBeforeSwitch);

  settings.sync();
  QCOMPARE(settings.contains(languageKey), storedLanguagePresent);
  QCOMPARE(settings.value(languageKey), storedLanguage);
}

void TestFeedRender::theTitlePageWatchActionFollowsTheSelectedRelease() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  // Watch resolves a real embed: the marker routes that request back here,
  // where it 404s without opening a player.
  api.setEmbedMarkers(true);

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 800);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(tabs != nullptr, "the title page exposes no provider tabs");
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(
      page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size() >= kEpisodes, 30000);

  const QList<QPushButton*> chips =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(chips.size(), 2);
  QVERIFY2(chips.at(0)->isChecked(), "the first release is not the opening selection");
  const QPointer<QWidget> openingTab = tabs->currentWidget();
  QTest::mouseClick(chips.at(1), Qt::LeftButton);
  QCoreApplication::processEvents();
  QVERIFY2(chips.at(1)->isChecked(), "the second release did not become the selection");
  // The old tab is queued for deletion, so wait for the new one rather than for
  // a count the old widgets still satisfy.
  QTRY_VERIFY_WITH_TIMEOUT(
      tabs->currentWidget() != nullptr && tabs->currentWidget() != openingTab.data(), 10000);
  QWidget* selectedTab = tabs->currentWidget();
  QVERIFY(selectedTab != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(
      selectedTab->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
      10000);

  auto* watchPanel = page.findChild<QWidget*>(QStringLiteral("titleWatchPanel"));
  auto* watch = page.findChild<QPushButton*>(QStringLiteral("titleWatchButton"));
  QVERIFY2(watchPanel != nullptr && watch != nullptr,
           "the title page exposes no Watch panel or action");
  QTRY_VERIFY_WITH_TIMEOUT(watchPanel->isVisible(), 5000);
  QTRY_VERIFY_WITH_TIMEOUT(watch->isVisible() && watch->isEnabled(), 5000);

  // The hero's duplicate caption line was removed; the watch panel owns the same
  // facts (episode and provider) and is the surface that has to state them.
  auto* selectedEpisode =
      page.findChild<QLabel*>(QStringLiteral("titleWatchEpisode"));
  auto* watchMeta = page.findChild<QLabel*>(QStringLiteral("titleWatchMeta"));
  auto* availability =
      page.findChild<QLabel*>(QStringLiteral("episodeAvailabilityLabel"));
  QVERIFY(selectedEpisode != nullptr && watchMeta != nullptr && availability != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(!selectedEpisode->text().isEmpty(), 5000);
  QVERIFY(watchMeta->text().contains(tabs->tabText(tabs->currentIndex())));
  QVERIFY(availability->isVisible());
  QVERIFY(!availability->text().isEmpty());

  // Drain each release's one-off quality probes, so the requests observed below
  // belong to Watch alone.
  QTRY_VERIFY_WITH_TIMEOUT(
      api.requestedPaths().join(QLatin1Char('|')).contains(
          QStringLiteral("/ashdi.vip/vod/voice/1")),
      15000);
  QTRY_VERIFY_WITH_TIMEOUT(
      api.requestedPaths().join(QLatin1Char('|')).contains(QStringLiteral("/ashdi.vip/vod/sub/1")),
      15000);
  const int requestsSettled = quietRequestCount(api);
  const int pathCountBefore = api.requestedPaths().size();

  QTest::mouseClick(watch, Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(api.requestCount() > requestsSettled, 15000);

  QStringList watchedPaths;
  const QStringList pathsAfter = api.requestedPaths();
  for (int index = pathCountBefore; index < pathsAfter.size(); ++index) {
    watchedPaths.append(pathsAfter.at(index));
  }
  bool selectedReleaseResolved = false;
  bool otherReleaseResolved = false;
  for (const QString& path : watchedPaths) {
    if (path.contains(QStringLiteral("/ashdi.vip/vod/sub/1"))) {
      selectedReleaseResolved = true;
    }
    if (path.contains(QStringLiteral("/ashdi.vip/vod/voice/"))) {
      otherReleaseResolved = true;
    }
  }
  QVERIFY2(selectedReleaseResolved,
           qPrintable(QStringLiteral("Watch did not resolve the selected release; requests: %1")
                          .arg(watchedPaths.join(QLatin1Char('|')))));
  QVERIFY2(!otherReleaseResolved,
           qPrintable(QStringLiteral("Watch resolved the unselected release; requests: %1")
                          .arg(watchedPaths.join(QLatin1Char('|')))));
}

void TestFeedRender::closingEpisodePlayerKeepsTitlePageUsable() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setEmbedMarkers(true);
  api.setSuccessfulEmbedResponses(true);

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 800);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 30000);
  QPointer<QPushButton> episode;
  QTRY_VERIFY_WITH_TIMEOUT([&] {
    episode = episodePill(*tabs->currentWidget(), QStringLiteral("1"));
    return !episode.isNull();
  }(), 30000);

  for (int attempt = 0; attempt < 2; ++attempt) {
    episode->click();
    QPointer<mplayer::quick::PlayerController> controller;
    QTRY_VERIFY_WITH_TIMEOUT([&] {
      const auto controllers = page.findChildren<mplayer::quick::PlayerController*>();
      if (controllers.size() != 1) return false;
      controller = controllers.constFirst();
      return controller->window() != nullptr && controller->window()->isVisible() &&
             controller->window()->rootObject() != nullptr;
    }(), 15000);
    auto* player = controller->window();
    controller->noteUserActivity();
    QQuickItem* close = player->rootObject()->findChild<QQuickItem*>(QStringLiteral("player.close"));
    QVERIFY(close != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(close->isVisible(), 5000);
    const QPoint point = close->mapToScene(QPointF(close->width() / 2, close->height() / 2)).toPoint();
    QTest::mouseClick(player, Qt::LeftButton, Qt::NoModifier, point);
    QTRY_VERIFY_WITH_TIMEOUT(controller.isNull(), 10000);
    QVERIFY(page.isVisible());
    QVERIFY(episode && episode->isEnabled());
  }
}

void TestFeedRender::switchingReleasePreservesAnOpenPlayerQualityRequest() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  const auto restoreLanguage = qScopeGuard([openingLanguage] {
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreLanguage);

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setEmbedMarkers(true);
  api.setSuccessfulEmbedResponses(true);
  api.setDelayedEmbedEpisode(2, 1200);

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 800);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY2(tabs != nullptr, "the title page exposes no provider tabs");
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* openingTab = tabs->currentWidget();
  QVERIFY(openingTab != nullptr);
  // Pills are created hidden and shown by the next event-loop pass, so a
  // wait that only counts them can snapshot them before Qt shows them and
  // episodePill() (which needs a visible pill) then returns null. Wait
  // until enough pills are actually visible instead.
  const auto visiblePillCount = [&openingTab] {
    int count = 0;
    for (const QPushButton* pill :
         openingTab->findChildren<QPushButton*>(QStringLiteral("episodeButton"))) {
      if (pill->isVisible()) {
        ++count;
      }
    }
    return count;
  };
  QTRY_VERIFY_WITH_TIMEOUT(visiblePillCount() >= kEpisodes, 30000);

  QPushButton* firstEpisode = episodePill(*openingTab, QStringLiteral("1"));
  QPushButton* secondEpisode = episodePill(*openingTab, QStringLiteral("2"));
  QVERIFY(firstEpisode != nullptr && secondEpisode != nullptr);
  QTest::mouseClick(firstEpisode, Qt::LeftButton);

  mplayer::quick::PlayerController* controller = nullptr;
  QTRY_VERIFY_WITH_TIMEOUT(([&page, &controller] {
    const auto controllers = page.findChildren<mplayer::quick::PlayerController*>();
    if (controllers.size() != 1) return false;
    controller = controllers.constFirst();
    return controller->window() != nullptr &&
           controller->window()->objectName() == QStringLiteral("playerWindow");
  }()), 15000);
  mplayer::quick::PlayerWindow* player = controller->window();
  QTRY_VERIFY_WITH_TIMEOUT(controller->episodeLabel().contains(QStringLiteral("1")), 15000);
  QTRY_COMPARE_WITH_TIMEOUT(controller->currentHeight(), 1080, 15000);
  QCOMPARE(player->title(), QStringLiteral("Episode 1 · 1080p"));
  mplayer::VideoSession* session = controller->session();
  QVERIFY(session != nullptr);
  QCOMPARE(page.findChildren<mplayer::quick::PlayerController*>().size(), 1);

  // The master playlist offers two real resolutions. Selecting the lower one
  // must reopen that quality's stream URL on the same player session.
  controller->selectQuality(720);
  QTRY_COMPARE_WITH_TIMEOUT(controller->currentHeight(), 720, 5000);
  QTRY_VERIFY_WITH_TIMEOUT(controller->mediaPath().endsWith(QStringLiteral("/hls/720.m3u8")),
                            5000);
  QCOMPARE(controller->session(), session);
  QCOMPARE(page.findChildren<mplayer::quick::PlayerController*>().size(), 1);

  // Start a release-owned playback and then join that same in-flight extraction
  // from the live player. The release switch must drop only the former callback.
  QTest::mouseClick(secondEpisode, Qt::LeftButton);
  const QString delayedPath = QStringLiteral("/ashdi.vip/vod/voice/2");
  QTRY_VERIFY_WITH_TIMEOUT(api.requestedPaths().contains(delayedPath), 10000);

  const QString openingEpisodeLabel = controller->episodeLabel();
  QVERIFY(openingEpisodeLabel.contains(QStringLiteral("1")));
  QVERIFY(controller->hasNextEpisode());
  QCOMPARE(controller->currentEpisodeIndex(), 0);
  QVERIFY(!controller->hasPreviousEpisode());
  auto* seriesMenu = controller->seriesMenu();
  QVERIFY(seriesMenu != nullptr);
  QCOMPARE(seriesMenu->rowCount(), kEpisodes);
  QCOMPARE(seriesMenu->rows().at(0).label, QStringLiteral("Episode 1"));
  QVERIFY(seriesMenu->rows().at(0).selected);
  QVERIFY(!seriesMenu->rows().at(1).selected);

  // Stepping is a request to the title-page host. Until its stream lookup
  // completes, the controller must not optimistically select or relabel the
  // next episode in its drawer/chevrons.
  controller->goToNextEpisode();
  QCoreApplication::processEvents();
  QCOMPARE(controller->currentEpisodeIndex(), 0);
  QCOMPARE(controller->episodeLabel(), openingEpisodeLabel);
  QVERIFY(!controller->hasPreviousEpisode());
  QVERIFY(controller->hasNextEpisode());
  QVERIFY(seriesMenu->rows().at(0).selected);
  QVERIFY(!seriesMenu->rows().at(1).selected);
  QCOMPARE(controller->session(), session);

  const QList<QPushButton*> chips =
      page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(chips.size(), 2);
  QTest::mouseClick(chips.at(1), Qt::LeftButton);
  QTRY_VERIFY_WITH_TIMEOUT(chips.at(1)->isChecked(), 5000);
  QTRY_VERIFY_WITH_TIMEOUT(
      tabs->currentWidget() != nullptr && tabs->currentWidget() != openingTab, 10000);

  QTRY_VERIFY_WITH_TIMEOUT(controller->episodeLabel().contains(QStringLiteral("2")), 15000);
  QCOMPARE(controller->currentEmbed(),
           QStringLiteral("http://ashdi.vip:%1/vod/voice/2").arg(api.port()));
  QCOMPARE(controller->currentEpisodeIndex(), 1);
  QVERIFY(controller->hasPreviousEpisode());
  QVERIFY(controller->hasNextEpisode());
  QCOMPARE(seriesMenu->rows().size(), kEpisodes);
  QVERIFY(!seriesMenu->rows().at(0).selected);
  QVERIFY(seriesMenu->rows().at(1).selected);
  QCOMPARE(controller->session(), session);
  QCOMPARE(player->controller(), controller);
  QCOMPARE(page.findChildren<mplayer::quick::PlayerController*>().size(), 1);
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QTRY_VERIFY_WITH_TIMEOUT(page.liveEpisodeEntryCount() <= kEpisodes + 1, 10000);
  for (int attempt = 0; attempt < 12; ++attempt) {
    controller->goToPreviousEpisode();
    QTRY_COMPARE_WITH_TIMEOUT(controller->currentEpisodeIndex(), 0, 10000);
    controller->goToNextEpisode();
    QTRY_COMPARE_WITH_TIMEOUT(controller->currentEpisodeIndex(), 1, 10000);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY2(page.liveEpisodeEntryCount() <= kEpisodes + 1,
             "completed player transitions retained historical episode records");
  }
}

void TestFeedRender::episodeMarksPersistAcrossReopenAndViewChanges() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;

  {
    TitlePage page(runner, client, cache, ref);
    page.resize(1100, 900);
    page.show();

    auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
    QVERIFY2(tabs != nullptr, "the title page exposes no provider tabs");
    QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
    QWidget* tabPage = tabs->currentWidget();
    QVERIFY(tabPage != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
        30000);

    auto* watchEpisode = page.findChild<QLabel*>(QStringLiteral("titleWatchEpisode"));
    auto* toggle = page.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
    QVERIFY2(watchEpisode != nullptr && toggle != nullptr,
             "the watch panel exposes no episode caption or manual mark");
    QTRY_VERIFY_WITH_TIMEOUT(toggle->isVisible() && toggle->isEnabled(), 5000);
    QVERIFY2(!toggle->isChecked(), "an unmarked episode opened with its mark already set");

    QPushButton* first = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (first = episodePill(*tabPage, QStringLiteral("1"))) != nullptr, 30000);
    QVERIFY2(!episodeWatchedMarkShown(first), "the grid painted a watched mark nobody recorded");

    QTest::mouseClick(toggle, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(toggle->isChecked());
    QVERIFY2(episodeWatchedMarkShown(first), "the manual mark never reached the grid");
    {
      WatchHistory store;
      QVERIFY(store.isWatched(ref, QStringLiteral("1")));
      QVERIFY2(store.current(ref).isEmpty(),
               "marking an episode by hand recorded it as the episode that played");
    }

    QPushButton* second = episodePill(*tabPage, QStringLiteral("2"));
    QVERIFY(second != nullptr);
    QTest::mouseClick(second, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(toggle->isVisible() && !toggle->isChecked());
    QVERIFY(episodeWatchedMarkShown(first));
    {
      WatchHistory store;
      QVERIFY(store.current(ref).isEmpty());
      QVERIFY(!store.isWatched(ref, QStringLiteral("2")));
    }

    QVERIFY2(primeBuiltCatalogForSwitching(), "the built Ukrainian catalog was not found");
    const QString openingLanguage = mikai::app::activeInterfaceLanguage();
    const auto restoreLanguage = qScopeGuard([openingLanguage] {
      mikai::app::applyInterfaceLanguage(openingLanguage);
      QCoreApplication::processEvents();
    });
    Q_UNUSED(restoreLanguage);
    QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
    QCoreApplication::processEvents();
    QVERIFY2(episodeWatchedMarkShown(first), "the language switch lost the watched mark");
    QVERIFY(!toggle->isChecked());
    {
      WatchHistory store;
      QVERIFY(store.isWatched(ref, QStringLiteral("1")));
    }
    QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
    QCoreApplication::processEvents();

    const QList<QPushButton*> chips =
        page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
    QCOMPARE(chips.size(), 2);
    const QPointer<QWidget> openingTab = tabs->currentWidget();
    QTest::mouseClick(chips.at(1), Qt::LeftButton);
    QCoreApplication::processEvents();
    QTRY_VERIFY_WITH_TIMEOUT(
        tabs->currentWidget() != nullptr && tabs->currentWidget() != openingTab.data(), 10000);
    QWidget* subPage = tabs->currentWidget();
    QTRY_VERIFY_WITH_TIMEOUT(
        subPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
        10000);
    QPushButton* subFirst = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (subFirst = episodePill(*subPage, QStringLiteral("1"))) != nullptr, 30000);
    QVERIFY2(episodeWatchedMarkShown(subFirst), "the release switch lost the watched mark");
  }

  {
    TitlePage reopened(runner, client, cache, ref);
    reopened.resize(1100, 900);
    reopened.show();
    auto* tabs = reopened.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
    QVERIFY(tabs != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
    QWidget* tabPage = tabs->currentWidget();
    QVERIFY(tabPage != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
        30000);
    auto* toggle = reopened.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
    QVERIFY(toggle != nullptr);
    QPushButton* first = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (first = episodePill(*tabPage, QStringLiteral("1"))) != nullptr, 30000);
    QTRY_VERIFY_WITH_TIMEOUT(episodeWatchedMarkShown(first), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(toggle->isChecked(), 5000);

    QTest::mouseClick(toggle, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(!toggle->isChecked());
    QVERIFY2(!episodeWatchedMarkShown(first), "unmarking left the watched rule on the pill");
    WatchHistory store;
    QVERIFY(!store.isWatched(ref, QStringLiteral("1")));
  }
}

void TestFeedRender::episodeContextMenuActionsUpdateOnlyTheOrderedPreviousEpisodes() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  const auto restoreLanguage = qScopeGuard([openingLanguage] {
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreLanguage);

  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  const QString otherRef = QStringLiteral("other-title");
  {
    WatchHistory store;
    store.setCurrent(ref, QStringLiteral("8"));
    store.setWatched(ref, QStringLiteral("1"), true);
    store.setWatched(ref, QStringLiteral("5"), true);
    store.setWatched(ref, QStringLiteral("9"), true);
    store.setCurrent(otherRef, QStringLiteral("2"));
    store.setWatched(otherRef, QStringLiteral("OVA 1"), true);
  }

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setEmbedMarkers(true);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* tabPage = tabs->currentWidget();
  QVERIFY(tabPage != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(
      tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
      30000);
  QPushButton* clicked = nullptr;
  QTRY_VERIFY_WITH_TIMEOUT(
      (clicked = episodePill(*tabs->currentWidget(), QStringLiteral("5"))) != nullptr, 10000);

  ContextMenuActionResult action =
      activateEpisodeContextAction(clicked, QStringLiteral("episodeWatchPreviousAction"));
  QVERIFY(action.found && action.enabled);
  {
    WatchHistory store;
    for (int number = 1; number <= 5; ++number) {
      QVERIFY2(store.isWatched(ref, QString::number(number)),
               qPrintable(QStringLiteral("previous episode %1 was not watched").arg(number)));
    }
    QVERIFY(store.isWatched(ref, QStringLiteral("9")));
    QVERIFY(episodeWatchedMarkShown(clicked));
    QCOMPARE(store.current(ref), QStringLiteral("8"));
    QCOMPARE(store.current(otherRef), QStringLiteral("2"));
    QVERIFY(store.isWatched(otherRef, QStringLiteral("OVA 1")));
  }

  action = activateEpisodeContextAction(clicked, QStringLiteral("episodeUnwatchPreviousAction"));
  QVERIFY(action.found && action.enabled);
  {
    WatchHistory store;
    for (int number = 1; number < 5; ++number) {
      QVERIFY2(!store.isWatched(ref, QString::number(number)),
               qPrintable(QStringLiteral("previous episode %1 remained watched").arg(number)));
    }
    QVERIFY(!episodeWatchedMarkShown(episodePill(*tabPage, QStringLiteral("1"))));
    QVERIFY(episodeWatchedMarkShown(clicked));
    QVERIFY(store.isWatched(ref, QStringLiteral("5")));
    QVERIFY(store.isWatched(ref, QStringLiteral("9")));
    QCOMPARE(store.current(ref), QStringLiteral("8"));
    QVERIFY(store.isWatched(otherRef, QStringLiteral("OVA 1")));
  }

  action = activateEpisodeContextAction(clicked, QStringLiteral("episodeUnwatchAction"));
  QVERIFY(action.found && action.enabled);
  {
    WatchHistory store;
    QVERIFY(!store.isWatched(ref, QStringLiteral("5")));
    QVERIFY(!episodeWatchedMarkShown(clicked));
    QVERIFY(store.isWatched(ref, QStringLiteral("9")));
  }

  QPushButton* markable = episodePill(*tabPage, QStringLiteral("4"));
  QVERIFY(markable != nullptr);
  action = activateEpisodeContextAction(markable, QStringLiteral("episodeMarkWatchedAction"));
  QVERIFY(action.found && action.enabled);
  {
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("4")));
    QVERIFY(episodeWatchedMarkShown(markable));
    QVERIFY(!store.isWatched(ref, QStringLiteral("5")));
    QVERIFY(store.isWatched(ref, QStringLiteral("9")));
    QCOMPARE(store.current(ref), QStringLiteral("8"));
  }

  quietRequestCount(api);
  const QStringList paths = api.requestedPaths();
  QVERIFY2(std::none_of(paths.cbegin(), paths.cend(), [](const QString& path) {
             return path.contains(QStringLiteral("/embed/")) ||
                    path.contains(QStringLiteral("/ashdi.vip/vod/"));
           }),
           qPrintable(QStringLiteral("opening a history menu requested media extraction: %1")
                          .arg(paths.join(QLatin1Char('|')))));
}

void TestFeedRender::episodeContextMenuHandlesPagingAndSpecialIdentifiers() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  {
    CannedApi api;
    QString error;
    QVERIFY2(api.start(&error), qPrintable(error));
    api.setReleaseEpisodeCount(150);
    MikaiClient client(QString(), api.baseUrl());
    Runner runner;
    const auto drainBeforeClientDestruction =
        drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
    QualityCache cache;
    TitlePage page(runner, client, cache, ref);
    page.resize(1100, 900);
    page.show();

    auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
    QVERIFY(tabs != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
    QWidget* tabPage = tabs->currentWidget();
    QVERIFY(tabPage != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        episodePill(*tabPage, QStringLiteral("1")) != nullptr, 30000);
    QVERIFY(episodePill(*tabPage, QStringLiteral("145")) == nullptr);

    auto* pager = tabPage->findChild<RangePager*>();
    QVERIFY(pager != nullptr && pager->isVisible());
    auto* pageNumber = pager->findChild<QSpinBox*>();
    QVERIFY(pageNumber != nullptr && pageNumber->isEnabled());
    pageNumber->setFocus();
    pageNumber->selectAll();
    QTest::keyClicks(pageNumber, QStringLiteral("2"));
    QTest::keyClick(pageNumber, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tabPage, QStringLiteral("145")) != nullptr, 10000);
    QVERIFY(episodePill(*tabPage, QStringLiteral("1")) == nullptr);

    QPushButton* late = episodePill(*tabPage, QStringLiteral("145"));
    ContextMenuActionResult action =
        activateEpisodeContextAction(late, QStringLiteral("episodeWatchPreviousAction"));
    QVERIFY(action.found && action.enabled);
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("1")));
    QVERIFY(store.isWatched(ref, QStringLiteral("144")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("145")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("146")));
  }

  clearEpisodeHistory();
  {
    CannedApi api;
    QString error;
    QVERIFY2(api.start(&error), qPrintable(error));
    api.setSpecialEpisodes(true);
    MikaiClient client(QString(), api.baseUrl());
    Runner runner;
    const auto drainBeforeClientDestruction =
        drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
    QualityCache cache;
    TitlePage page(runner, client, cache, ref);
    page.resize(1100, 900);
    page.show();

    auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
    QVERIFY(tabs != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
    QWidget* tabPage = tabs->currentWidget();
    QVERIFY(tabPage != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
        30000);

    QPushButton* first = nullptr;
    QPushButton* second = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (first = episodePill(*tabPage, QStringLiteral("OVA 1"))) != nullptr &&
            (second = episodePill(*tabPage, QStringLiteral("OVA 2"))) != nullptr,
        30000);
    ContextMenuActionResult action =
        activateEpisodeContextAction(first, QStringLiteral("episodeUnwatchPreviousAction"));
    QVERIFY(action.found && !action.enabled);
    action = activateEpisodeContextAction(second, QStringLiteral("episodeWatchPreviousAction"));
    QVERIFY(action.found && action.enabled);
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("OVA 1")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("OVA 2")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("OVA 12")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("1")));
  }
}

void TestFeedRender::titlePageRendersDeclaredEpisodesTheReleaseLacks() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  const auto restoreLanguage = qScopeGuard([openingLanguage] {
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreLanguage);

  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  {
    WatchHistory store;
    store.setCurrent(ref, QStringLiteral("11"));
  }

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setReleaseEpisodeCount(9);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;

  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* tabPage = tabs->currentWidget();
  QVERIFY(tabPage != nullptr);
  QTRY_COMPARE_WITH_TIMEOUT(
      tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size(), kEpisodes, 10000);

  QPushButton* carried = nullptr;
  QPushButton* missing = nullptr;
  QTRY_VERIFY_WITH_TIMEOUT([&] {
    QWidget* currentTabPage = tabs->currentWidget();
    carried = episodePill(*currentTabPage, QStringLiteral("9"));
    missing = episodePill(*currentTabPage, QStringLiteral("10"));
    return carried != nullptr && missing != nullptr;
  }(), 10000);
  QVERIFY(carried->isEnabled());
  QVERIFY2(!missing->isEnabled(), "a declared-but-missing episode was offered as playable");

  auto* toggle = page.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
  QVERIFY(toggle != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(toggle->isEnabled(), 5000);
  QTest::mouseClick(toggle, Qt::LeftButton);
  {
    WatchHistory store;
    QCOMPARE(store.current(ref), QStringLiteral("11"));
    QVERIFY(store.isWatched(ref, QStringLiteral("1")));
  }

  const int requestsBefore = quietRequestCount(api);
  QTest::mouseClick(missing, Qt::LeftButton);
  QCoreApplication::processEvents();
  QCOMPARE(quietRequestCount(api), requestsBefore);
  {
    WatchHistory store;
    QCOMPARE(store.current(ref), QStringLiteral("11"));
    QVERIFY(!store.isWatched(ref, QStringLiteral("10")));
  }
}

void TestFeedRender::titlePageKeepsSpecialEpisodeIdentifiers() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setSpecialEpisodes(true);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;

  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* tabPage = tabs->currentWidget();
  QVERIFY(tabPage != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(
      tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
      30000);

  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tabPage, QStringLiteral("OVA 1")) != nullptr, 30000);
  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tabPage, QStringLiteral("OVA 12")) != nullptr, 30000);
  QCOMPARE(tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size(), kEpisodes);
  QVERIFY2(episodePill(*tabPage, QStringLiteral("1")) == nullptr,
           "a numbered slot was invented beside the release's own identifiers");
  QVERIFY2(episodePill(*tabPage, QStringLiteral("13")) == nullptr,
           "a slot beyond the declared total was invented");
}

void TestFeedRender::clickingAnEpisodeDoesNotAdvanceTheCurrentEpisode() {
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("en")));
  const auto restoreLanguage = qScopeGuard([openingLanguage] {
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreLanguage);

  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  {
    WatchHistory store;
    store.setCurrent(ref, QStringLiteral("2"));
  }

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;

  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* tabPage = tabs->currentWidget();
  QVERIFY(tabPage != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(
      tabPage->findChildren<QPushButton*>(QStringLiteral("episodeButton")).size() >= kEpisodes,
      30000);

  auto* watchEpisode = page.findChild<QLabel*>(QStringLiteral("titleWatchEpisode"));
  QVERIFY(watchEpisode != nullptr);
  auto* toggle = page.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
  QVERIFY(toggle != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(toggle->isVisible() && toggle->isEnabled(), 5000);

  QPushButton* clicked = nullptr;
  QTRY_VERIFY_WITH_TIMEOUT(
      (clicked = episodePill(*tabs->currentWidget(), QStringLiteral("5"))) != nullptr, 10000);
  QTest::mouseClick(clicked, Qt::LeftButton);
  QCoreApplication::processEvents();

  {
    WatchHistory store;
    QCOMPARE(store.current(ref), QStringLiteral("2"));
    QVERIFY2(store.progress(ref).watched.isEmpty(), "a click was recorded as a completed episode");
  }
  QTest::mouseClick(toggle, Qt::LeftButton);
  {
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("5")));
    QVERIFY(!store.isWatched(ref, QStringLiteral("2")));
    QCOMPARE(store.current(ref), QStringLiteral("2"));
  }
}

void TestFeedRender::episodeMarksSurvivePagingAndLanguageSwitch() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  {
    WatchHistory store;
    store.setCurrent(ref, QStringLiteral("145"));
  }

  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setReleaseEpisodeCount(150);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;

  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();

  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->count() > 0, 30000);
  QWidget* tabPage = tabs->currentWidget();
  QVERIFY(tabPage != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(
      episodePill(*tabPage, QStringLiteral("145")) != nullptr, 30000);
  QVERIFY(episodePill(*tabPage, QStringLiteral("1")) == nullptr);

  auto* watchEpisode = page.findChild<QLabel*>(QStringLiteral("titleWatchEpisode"));
  auto* toggle = page.findChild<QPushButton*>(QStringLiteral("titleWatchWatchedToggle"));
  QVERIFY(watchEpisode != nullptr && toggle != nullptr);

  auto* pager = tabPage->findChild<RangePager*>();
  QVERIFY2(pager != nullptr && pager->isVisible(), "a 150-episode release offered no pager");
  auto* pageNumber = pager->findChild<QSpinBox*>();
  QVERIFY(pageNumber != nullptr && pageNumber->isEnabled());
  pageNumber->setFocus();
  pageNumber->selectAll();
  QTest::keyClicks(pageNumber, QStringLiteral("1"));
  QTest::keyClick(pageNumber, Qt::Key_Return);
  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tabPage, QStringLiteral("1")) != nullptr, 10000);
  QVERIFY(episodePill(*tabPage, QStringLiteral("145")) == nullptr);
  pageNumber->setFocus();
  pageNumber->selectAll();
  QTest::keyClicks(pageNumber, QStringLiteral("2"));
  QTest::keyClick(pageNumber, Qt::Key_Return);
  QCoreApplication::processEvents();

  QPushButton* late = nullptr;
  QTRY_VERIFY_WITH_TIMEOUT((late = episodePill(*tabPage, QStringLiteral("145"))) != nullptr, 10000);
  QVERIFY(episodePill(*tabPage, QStringLiteral("1")) == nullptr);
  QVERIFY(!episodeWatchedMarkShown(late));

  QTest::mouseClick(toggle, Qt::LeftButton);
  QCoreApplication::processEvents();
  QVERIFY(toggle->isChecked());
  QVERIFY2(episodeWatchedMarkShown(late), "the manual mark never reached the second page");
  {
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("145")));
  }

  QVERIFY2(primeBuiltCatalogForSwitching(), "the built Ukrainian catalog was not found");
  const QString openingLanguage = mikai::app::activeInterfaceLanguage();
  const auto restoreLanguage = qScopeGuard([openingLanguage] {
    mikai::app::applyInterfaceLanguage(openingLanguage);
    QCoreApplication::processEvents();
  });
  Q_UNUSED(restoreLanguage);
  QVERIFY(mikai::app::applyInterfaceLanguage(QStringLiteral("uk")));
  QCoreApplication::processEvents();
  QPushButton* restated = episodePill(*tabPage, QStringLiteral("145"));
  QVERIFY(restated != nullptr);
  QVERIFY2(episodeWatchedMarkShown(restated), "the language switch lost the watched mark");
  QVERIFY(toggle->isChecked());
  {
    WatchHistory store;
    QVERIFY(store.isWatched(ref, QStringLiteral("145")));
    QCOMPARE(store.current(ref), QStringLiteral("145"));
  }
}

void TestFeedRender::aFailedBackendShowsAVisibleFailureInsteadOfAnEmptyPage() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setMode(CannedApi::Mode::Fails);

  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Feed and title page workers did not stop");
  QualityCache cache;

  // The feed: no content, and the block's retry affordance on screen instead of
  // a silently empty page.
  SearchPage feed(runner, client);
  feed.resize(1280, 900);
  feed.show();
  QTRY_VERIFY_WITH_TIMEOUT(visibleCarouselRetries(feed) > 0, 30000);
  QCOMPARE(feed.findChildren<TitleCard*>().size(), 0);

  // "Something failed" is not an answer: the surface has to name the cause, and
  // a 522 has to read 522. This is the assertion the old suite had no way to
  // make, because the status never reached a widget.
  QTRY_VERIFY_WITH_TIMEOUT(!visibleFailureCode(feed).isEmpty(), 30000);
  QVERIFY2(visibleFailureCode(feed).contains(QStringLiteral("522")),
           qPrintable(QStringLiteral("the feed's failure code reads: %1")
                          .arg(visibleFailureCode(feed))));

  // The title page: the status line has to move off its loading text and name
  // something. A page that sits on "Loading…" forever is the failure this
  // asserts against.
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1280, 900);
  page.show();

  QWidget* status = page.findChild<QWidget*>(QStringLiteral("status"));
  QVERIFY2(status != nullptr, "the title page has no status line to report a failure on");
  auto* label = qobject_cast<QLabel*>(status);
  QVERIFY(label != nullptr);
  const QString loading = label->text();
  QVERIFY(!loading.isEmpty());

  QTRY_VERIFY_WITH_TIMEOUT(label->text() != loading, 30000);
  QVERIFY2(!label->text().isEmpty(), "the title page cleared its status instead of naming a failure");
  QCOMPARE(page.findChildren<QWidget*>(QStringLiteral("episodeButton")).size(), 0);

  // And the page's own surface names the cause too, not just its corner status.
  QTRY_VERIFY_WITH_TIMEOUT(!visibleFailureCode(page).isEmpty(), 30000);
  QVERIFY2(visibleFailureCode(page).contains(QStringLiteral("522")),
           qPrintable(QStringLiteral("the title page's failure code reads: %1")
                          .arg(visibleFailureCode(page))));
}

void TestFeedRender::everyRouteReportsTheStatusUnderADeadOrigin() {
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setMode(CannedApi::Mode::Fails);

  MikaiClient client(QString(), api.baseUrl());

  struct Attempt {
    QString name;
    std::function<void()> call;
  };
  const QList<Attempt> attempts = {
      {QStringLiteral("ongoing"), [&] { client.browseOngoing(1, 6); }},
      {QStringLiteral("popular"), [&] { client.browsePopular(1, 6); }},
      {QStringLiteral("updates"), [&] { client.getUpdates(1, 12); }},
      {QStringLiteral("schedule"), [&] { client.getSchedule(); }},
      {QStringLiteral("detail"), [&] { client.getAnime(QStringLiteral("7428")); }},
      {QStringLiteral("player"), [&] { client.getPlayer(QStringLiteral("7428")); }},
  };
  for (const Attempt& attempt : attempts) {
    try {
      attempt.call();
      QFAIL(qPrintable(QStringLiteral("a dead origin answered %1").arg(attempt.name)));
    } catch (const mikai::backend::MikaiApiError& failure) {
      QVERIFY2(failure.status == 522,
               qPrintable(QStringLiteral("%1 lost its status: code=%2 status=%3")
                              .arg(attempt.name, failure.code)
                              .arg(failure.status)));
      QCOMPARE(failure.code, QStringLiteral("http_error"));
    }
  }
}

int runTestFeedRender(int argc, char** argv) {
  // Same capture pattern as runTestDownloads: without it a crash or deadline
  // kill under the launcher discards QTest's console output and only the
  // bare FAIL line survives.
  TestFeedRender suite;
  QStringList arguments;
  arguments.reserve(argc + 1);
  arguments << QString::fromLocal8Bit(argv[0]);
  for (int i = 1; i < argc; ++i) arguments << QString::fromLocal8Bit(argv[i]);
  QTemporaryFile report;
  const bool captureReport = !arguments.contains(QStringLiteral("-o"));
  if (captureReport) {
    if (!report.open()) {
      std::fprintf(stderr, "[mikai_tests] cannot create report for TestFeedRender\n");
      return 2;
    }
    report.close();
    arguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
  }
  const int rc = QTest::qExec(&suite, arguments);
  if (captureReport && rc != 0) {
    QFile output(report.fileName());
    if (output.open(QIODevice::ReadOnly)) {
      const QByteArray text = output.readAll();
      std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
    } else {
      std::fprintf(stderr, "[mikai_tests] cannot read report for TestFeedRender\n");
    }
  }
  std::fflush(stderr);
  return rc;
}

void TestFeedRender::openingTitleSkipsTheWatchedRunAfterItsCurrentEpisode() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  const QString ref = QString::number(kRef);
  mikai::app::WatchHistory history;
  history.setCurrent(ref, QStringLiteral("2"));
  history.setEpisodesWatched(ref, {QStringLiteral("2"), QStringLiteral("3")}, true);
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Title page workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, ref);
  page.resize(1100, 900);
  page.show();
  auto* caption = page.findChild<QLabel*>(QStringLiteral("titleWatchEpisode"));
  QVERIFY(caption != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(caption->text().contains(QStringLiteral("4")), 30000);
  QCOMPARE(history.current(ref), QStringLiteral("2"));
}

void TestFeedRender::aSparseMaximumEpisodeRangeBuildsOnlyVisibleSlots() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  api.setReleaseEpisodeCount(2);
  const int declared = std::numeric_limits<int>::max();
  api.setDeclaredEpisodeCount(declared);
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Sparse title workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 900);
  page.show();
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 30000);
  QWidget* tab = tabs->currentWidget();
  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tab, QStringLiteral("1")) != nullptr, 10000);
  auto* pager = tab->findChild<RangePager*>();
  auto* jump = tab->findChild<QLineEdit*>(QStringLiteral("episodeJump"));
  QVERIFY(pager && jump);
  QCOMPARE(pager->pages(), 1 + (declared - 1) / mikai::app::theme::kEpisodesPerPage);
  QVERIFY2(page.liveEpisodeEntryCount() <= 54,
           "a sparse declared range materialized more than the sources plus visible slots");
  for (int index = 0; index < 12; ++index) {
    jump->setText(QString::number(declared - index * 10000));
    QTest::keyClick(jump, Qt::Key_Return);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QVERIFY2(page.liveEpisodeEntryCount() <= 54,
             "unavailable placeholders accumulated across sparse range navigation");
    int visible = 0;
    for (auto* pill : tab->findChildren<QPushButton*>(QStringLiteral("episodeButton")))
      if (pill->isVisible()) ++visible;
    QVERIFY(visible <= 52);
  }
  jump->setText(QString::number(declared));
  QTest::keyClick(jump, Qt::Key_Return);
  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tab, QString::number(declared)) != nullptr, 10000);
  QVERIFY(!episodePill(*tab, QString::number(declared))->isEnabled());
  const int lastPage = pager->page();
  jump->setText(QStringLiteral("2147483648"));
  QTest::keyClick(jump, Qt::Key_Return);
  QCOMPARE(pager->page(), lastPage);
  QVERIFY(page.liveEpisodeEntryCount() <= 54);
  jump->setText(QStringLiteral("1"));
  QTest::keyClick(jump, Qt::Key_Return);
  QTRY_VERIFY_WITH_TIMEOUT(episodePill(*tab, QStringLiteral("1")) != nullptr, 10000);
  QVERIFY(episodePill(*tab, QStringLiteral("1"))->isEnabled());
  QCOMPARE(pager->page(), 1);
}

void TestFeedRender::releaseSwitchesRetireTheirEpisodeRecords() {
  clearEpisodeHistory();
  const auto clearHistory = qScopeGuard([] { clearEpisodeHistory(); });
  CannedApi api;
  QString error;
  QVERIFY2(api.start(&error), qPrintable(error));
  MikaiClient client(QString(), api.baseUrl());
  Runner runner;
  const auto drainBeforeClientDestruction =
      drainWorkersBeforeClientDies(runner, "Release retirement workers did not stop");
  QualityCache cache;
  TitlePage page(runner, client, cache, QString::number(kRef));
  page.resize(1100, 900);
  page.show();
  auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("episodeTabs"));
  QVERIFY(tabs != nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget() != nullptr, 30000);
  QTRY_COMPARE_WITH_TIMEOUT(page.liveEpisodeEntryCount(), qsizetype(kEpisodes), 10000);
  const auto chips = page.findChildren<QPushButton*>(QStringLiteral("releaseChip"));
  QCOMPARE(chips.size(), 2);
  for (int index = 0; index < 48; ++index) {
    chips.at((index + 1) % 2)->click();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QCOMPARE(page.liveEpisodeEntryCount(), qsizetype(kEpisodes));
  }
}
