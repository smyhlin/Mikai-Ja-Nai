#include "CompanionSession.hpp"

#include "theme/Theme.hpp"
#include <backend/Cancellation.hpp>
#include <backend/MikaiClient.hpp>
#include <backend/Streams.hpp>
#include <player/cast/CastPreparation.hpp>

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUuid>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <atomic>
#include <utility>

static void initCompanionResources() { Q_INIT_RESOURCE(mikai_companion); }

namespace mikai::app {
namespace {

namespace cast = mplayer::cast;
constexpr int kSocketLimit = 16;
constexpr qsizetype kHeaderLimit = 8192;
// Keep cancellations beyond the HTTP/browser request deadlines. Never evict a
// recent token to make room: reject new work at capacity until entries expire.
// Stopping the one active job may reserve one extra entry, so memory stays bounded.
constexpr qsizetype kStoppedRequestLimit = 256;
constexpr qint64 kStoppedRequestWindowMs = 5 * 60 * 1000;

void reply(QTcpSocket* socket, const QByteArray& status, const QByteArray& type,
           const QByteArray& data) {
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
    socket->write("HTTP/1.1 " + status +
                  "\r\nConnection: close\r\nCache-Control: no-store\r\n"
                  "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
                  "Content-Security-Policy: default-src 'none'; script-src 'self'; "
                  "style-src 'self'; img-src 'self' https:; "
                  "media-src http: https: blob:; connect-src 'self' http: https:; "
                  "worker-src blob:; frame-ancestors 'none'; form-action 'none'; base-uri 'none'\r\n"
                  "Content-Type: " + type + "\r\nContent-Length: " +
                  QByteArray::number(data.size()) + "\r\n\r\n");
    socket->write(data);
    socket->disconnectFromHost();
}

void json(QTcpSocket* socket, const QJsonObject& data, const QByteArray& status = "200 OK") {
    reply(socket, status, "application/json; charset=utf-8",
          QJsonDocument(data).toJson(QJsonDocument::Compact));
}

void failure(QTcpSocket* socket, const QString& code, const QByteArray& status) {
    json(socket, {{QStringLiteral("error"), code}}, status);
}

QString value(const QUrlQuery& query, const char* key) {
    return query.queryItemValue(QString::fromLatin1(key), QUrl::FullyDecoded);
}

bool validRef(const QString& ref) {
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9_~.:-]{0,127}\\z"));
    return pattern.match(ref).hasMatch();
}

bool isClientRequestId(const QString& id) {
    static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-fA-F]{32}\\z"));
    return pattern.match(id).hasMatch();
}

QString titleName(const backend::Titles& titles) {
    if (!titles.ua.isEmpty()) return titles.ua;
    return titles.english.isEmpty() ? titles.original : titles.english;
}

QString artwork(const backend::PosterSet& poster) {
    for (const auto* img : {&poster.medium, &poster.big, &poster.small}) {
        for (const auto* candidate : {&img->webp, &img->jpg}) {
            const QUrl url(*candidate);
            if (url.isValid() && url.scheme() == QLatin1String("https") &&
                !url.host().isEmpty() && url.userInfo().isEmpty())
                return url.toString(QUrl::FullyEncoded);
        }
    }
    return {};
}

QJsonObject item(const QString& ref, const backend::Titles& titles, const backend::PosterSet& poster) {
    return {{QStringLiteral("ref"), ref}, {QStringLiteral("title"), titleName(titles)},
            {QStringLiteral("original"), titles.original}, {QStringLiteral("poster"), artwork(poster)}};
}

QString friendlyRelease(const backend::Release& release) {
    QStringList names;
    for (const auto& team : release.teams)
        if (!team.name.isEmpty()) names.append(team.name);
    return names.join(QStringLiteral(" / "));
}

QJsonArray describeReleases(const QVector<backend::Release>& releases) {
    QJsonArray result;
    for (qsizetype i = 0; i < releases.size(); ++i) {
        const auto& release = releases.at(i);
        QJsonArray episodes;
        for (const auto& episode : release.episodes) {
            if (episode.sources.isEmpty()) continue;
            const auto number = episode.number.toString();
            if (number.isEmpty()) continue;
            episodes.append(QJsonObject{{QStringLiteral("number"), number},
                                        {QStringLiteral("label"), episode.label}});
        }
        if (episodes.isEmpty()) continue;
        result.append(QJsonObject{{QStringLiteral("id"), release.id},
                                  {QStringLiteral("name"), friendlyRelease(release)},
                                  {QStringLiteral("kind"), release.kind},
                                  {QStringLiteral("episodes"), episodes}});
    }
    return result;
}

QString streamFor(const backend::Release& release, const QString& number, int quality) {
    for (const auto& episode : release.episodes) {
        if (episode.number.toString() != number) continue;
        for (const auto& source : episode.sources) {
            try {
                const auto options = backend::qualityStreams(source.embed_url);
                if (options.isEmpty()) continue;
                auto it = options.upperBound(quality);
                if (it != options.cbegin()) --it;
                const QUrl url(it.value());
                if (backend::isSafeStreamUrl(it.value()) && url.userInfo().isEmpty())
                    return it.value();
            } catch (const backend::StreamError&) {
                // Try another source from the same release. Dubs are never switched.
            } catch (const std::invalid_argument&) {
                // The catalogue may include providers without a native resolver.
            }
        }
    }
    return {};
}

QByteArray asset(const QString& name) {
    QFile file(QStringLiteral(":/mikai/companion/") + name);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}

} // namespace

struct CompanionSession::Playback {
    Playback(QString requestId, QStringList requestedSelection)
        : id(requestId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                                 : std::move(requestId)),
          selection(std::move(requestedSelection)) {}

    const QString id;
    const QStringList selection;
    QTemporaryDir files{QDir::temp().filePath(QStringLiteral("mikai-web-XXXXXX"))};
    std::atomic_bool cancelled{false};
    std::atomic_int phase{-1};
    std::atomic_int progress{-1};
    QString title;
    QString error;
    bool finished = false;
    bool streaming = true;
};

CompanionSession::CompanionSession(backend::MikaiClient& client, QWidget* parent)
    : QDialog(parent), client_(client) {
    static const bool resources = [] { initCompanionResources(); return true; }();
    Q_UNUSED(resources);
    setWindowTitle(tr("Mikai Web"));
    setModal(false);
    setMinimumWidth(460);
    auto* layout = new QVBoxLayout(this);
    auto* description = new QLabel(tr("Browse Mikai and play episodes on an iPad or another device on this network."), this);
    description->setWordWrap(true);
    layout->addWidget(description);
    interfaces_ = new QComboBox(this);
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        if (!interface.flags().testFlag(QNetworkInterface::IsUp) ||
            !interface.flags().testFlag(QNetworkInterface::IsRunning)) continue;
        for (const auto& entry : interface.addressEntries()) {
            const auto address = entry.ip();
            if (cast::eligibleLanAddress(address) && interfaces_->findData(address.toString()) < 0)
                interfaces_->addItem(tr("%1 · %2").arg(interface.humanReadableName(), address.toString()),
                                     address.toString());
        }
    }
    auto* form = new QFormLayout;
    form->addRow(tr("Local network"), interfaces_);
    layout->addLayout(form);
    link_ = new QLineEdit(this);
    link_->setObjectName(QStringLiteral("companionLink"));
    link_->setReadOnly(true);
    link_->setAccessibleName(tr("Mikai Web link"));
    link_->hide();
    layout->addWidget(link_);
    qr_ = new QLabel(this);
    qr_->setObjectName(QStringLiteral("companionQr"));
    qr_->setAlignment(Qt::AlignCenter);
    qr_->setAccessibleName(tr("Mikai Web QR code"));
    qr_->hide();
    layout->addWidget(qr_);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* actions = new QHBoxLayout;
    auto* close = new QPushButton(tr("Close"), this);
    copy_ = new QPushButton(tr("Copy link"), this);
    toggle_ = new QPushButton(this);
    toggle_->setObjectName(QStringLiteral("companionToggle"));
    theme::applyActionRole(toggle_, theme::ActionRole::Primary);
    actions->addWidget(close);
    actions->addStretch();
    actions->addWidget(copy_);
    actions->addWidget(toggle_);
    layout->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::hide);
    connect(copy_, &QPushButton::clicked, this, [this] {
        link_->selectAll();
        link_->copy();
    });
    connect(toggle_, &QPushButton::clicked, this, [this] {
        if (server_.isListening()) stop();
        else start();
    });

    server_.setMaxPendingConnections(kSocketLimit);
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        while (server_.hasPendingConnections()) {
            auto* socket = server_.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            if (server_.findChildren<QTcpSocket*>(Qt::FindDirectChildrenOnly).size() > kSocketLimit) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            socket->setReadBufferSize(kHeaderLimit);
            QTimer::singleShot(12000, socket, &QTcpSocket::abort);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readRequest(socket); });
            readRequest(socket);
        }
    });
    qrProcess_.setStandardErrorFile(QProcess::nullDevice());
    connect(&qrProcess_, &QProcess::finished, this, [this] {
        const auto bytes = qrProcess_.readAllStandardOutput();
        if (link_->text().isEmpty()) return;
        if (qrUrl_ != link_->text()) { showQr(link_->text()); return; }
        QPixmap picture;
        if (picture.loadFromData(bytes, "PNG")) {
            qr_->setPixmap(picture);
            qr_->show();
        }
    });
    poll_.setInterval(200);
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (!playback_ || !playback_->streaming || !media_.mediaUrl().isEmpty()) return;
        const auto playlist = playback_->files.filePath(QString::fromLatin1(cast::kStreamPlaylist));
        if (cast::streamHasInitialBuffer(playlist)) publish(playlist);
    });
    stop();
}

CompanionSession::~CompanionSession() {
    // No QR completion may touch widgets once their owner's teardown starts.
    disconnect(&qrProcess_, nullptr, this, nullptr);
    stop();
    // kill() is asynchronous. Reap this small helper before QProcess dies; normal
    // Stop and restart remain nonblocking and FFmpeg still unwinds on its worker.
    if (qrProcess_.state() != QProcess::NotRunning)
        qrProcess_.waitForFinished(1000);
}

void CompanionSession::start() {
    const QHostAddress address(interfaces_->currentData().toString());
    if (!cast::eligibleLanAddress(address) || !server_.listen(address)) {
        status_->setText(tr("Could not open Mikai Web on this address."));
        return;
    }
    runner_ = std::make_unique<Runner>();
    route_ = "/mikai/" + QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1() + '/';
    const auto url = QStringLiteral("http://%1:%2%3")
        .arg(address.toString()).arg(server_.serverPort()).arg(QString::fromLatin1(route_));
    link_->setText(url);
    link_->show();
    copy_->show();
    interfaces_->setEnabled(false);
    toggle_->setText(tr("Stop Mikai Web"));
    status_->setText(tr("Open the link on your device. Mikai Web stays on until you stop it or quit the app."));
    showQr(url);
}

void CompanionSession::showQr(const QString& url) {
    const auto qrTool = QStandardPaths::findExecutable(QStringLiteral("qrencode"));
    if (qrTool.isEmpty() || qrProcess_.state() != QProcess::NotRunning) return;
    qrUrl_ = url;
    qrProcess_.start(qrTool, {QStringLiteral("-t"), QStringLiteral("PNG"), QStringLiteral("-s"),
                             QStringLiteral("5"), QStringLiteral("-o"), QStringLiteral("-")});
    qrProcess_.write(url.toUtf8());
    qrProcess_.closeWriteChannel();
    QTimer::singleShot(4000, &qrProcess_, [this, url] {
        if (qrUrl_ == url && qrProcess_.state() != QProcess::NotRunning) qrProcess_.kill();
    });
}

void CompanionSession::stop() {
    server_.close();
    route_.clear();
    for (auto* socket : server_.findChildren<QTcpSocket*>(Qt::FindDirectChildrenOnly))
        socket->abort();
    stopPlayback();
    stoppedRequests_.clear();
    runner_.reset();
    catalogueRequests_ = 0;
    playbackRequests_ = 0;
    link_->clear();
    if (qrProcess_.state() != QProcess::NotRunning) qrProcess_.kill();
    link_->hide();
    qr_->clear();
    qr_->hide();
    copy_->hide();
    interfaces_->setEnabled(true);
    toggle_->setText(tr("Start Mikai Web"));
    toggle_->setEnabled(interfaces_->count() > 0);
    status_->setText(interfaces_->count() ? tr("Mikai Web is off.")
                                          : tr("No local IPv4 network is available."));
}

void CompanionSession::stopPlayback() {
    poll_.stop();
    if (playback_) {
        playback_->cancelled.store(true);
        if (isClientRequestId(playback_->id)) {
            pruneStoppedRequests();
            stoppedRequests_.insert(playback_->id, QDeadlineTimer(kStoppedRequestWindowMs));
        }
    }
    media_.stop();
    playback_.reset();
}

void CompanionSession::pruneStoppedRequests() {
    for (auto it = stoppedRequests_.begin(); it != stoppedRequests_.end();) {
        if (it.value().hasExpired()) it = stoppedRequests_.erase(it);
        else ++it;
    }
}

void CompanionSession::readRequest(QTcpSocket* socket) {
    const auto data = socket->peek(kHeaderLimit);
    if (data.size() >= kHeaderLimit) {
        socket->readAll();
        reply(socket, "431 Request Header Fields Too Large", "text/plain", {});
        return;
    }
    const auto end = data.indexOf("\r\n\r\n");
    if (end < 0) return;
    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
    socket->readAll();
    const auto lines = data.first(end).split('\n');
    const auto first = lines.first().trimmed().split(' ');
    if (first.size() != 3 || (first[2] != "HTTP/1.1" && first[2] != "HTTP/1.0")) {
        reply(socket, "400 Bad Request", "text/plain", {});
        return;
    }
    const auto authority = server_.serverAddress().toString().toLatin1()
        + ':' + QByteArray::number(server_.serverPort());
    bool host = false;
    for (const auto& line : lines.sliced(1)) {
        if (!line.left(5).toLower().startsWith("host:")) continue;
        if (host || line.mid(5).trimmed() != authority) {
            reply(socket, "400 Bad Request", "text/plain", {});
            return;
        }
        host = true;
    }
    // A capability link is only valid on the advertised address, never through
    // a different Host that could turn a browser into a DNS-rebinding client.
    if (!host) {
        reply(socket, "400 Bad Request", "text/plain", {});
        return;
    }
    const auto parts = first[1].indexOf('?');
    const auto path = parts < 0 ? first[1] : first[1].first(parts);
    if (route_.isEmpty() || !path.startsWith(route_)) {
        reply(socket, "404 Not Found", "text/plain", {});
        return;
    }
    const auto name = path.mid(route_.size());
    if (first[0] == "GET" && (name.isEmpty() || name == "app.js" || name == "app.css" || name == "hls.js" || name == "hls.LICENSE")) {
        const auto file = name.isEmpty() ? QStringLiteral("index.html") : QString::fromLatin1(name);
        const auto type = name.isEmpty() ? "text/html; charset=utf-8" :
            name == "app.css" ? "text/css; charset=utf-8" :
            name == "hls.LICENSE" ? "text/plain; charset=utf-8" : "text/javascript; charset=utf-8";
        const auto page = asset(file);
        reply(socket, page.isEmpty() ? "404 Not Found" : "200 OK", type, page);
        return;
    }
    const bool write = name == "api/play" || name == "api/stop";
    if (!name.startsWith("api/") || first[0] != (write ? "POST" : "GET")) {
        reply(socket, "404 Not Found", "text/plain", {});
        return;
    }
    // A normal cross-origin link, image or form cannot issue a catalogue request.
    bool client = false;
    for (const auto& line : lines) {
        if (line.trimmed().toLower() == "x-mikai-companion: 1") client = true;
        if (line.left(7).toLower() == "origin:") {
            const auto expected = QByteArray("http://") + server_.serverAddress().toString().toLatin1()
                + ':' + QByteArray::number(server_.serverPort());
            if (line.mid(7).trimmed() != expected) {
                reply(socket, "403 Forbidden", "text/plain", {});
                return;
            }
        }
    }
    if (!client) {
        reply(socket, "403 Forbidden", "text/plain", {});
        return;
    }
    const QUrl target = QUrl::fromEncoded(first[1], QUrl::StrictMode);
    if (!target.isValid()) {
        reply(socket, "400 Bad Request", "text/plain", {});
        return;
    }
    dispatch(socket, name, QUrlQuery(target));
}

void CompanionSession::dispatch(QTcpSocket* socket, const QByteArray& name, const QUrlQuery& query) {
    if (name == "api/search") {
        bool ok = false;
        const bool hasPage = query.hasQueryItem(QStringLiteral("page"));
        const auto page = hasPage ? value(query, "page").toInt(&ok) : 1;
        const auto search = value(query, "q").trimmed();
        if (search.size() <= 120 && (!hasPage || ok) && page >= 1 && page <= 100) {
            browse(socket, name, search, page);
            return;
        }
    } else if (name == "api/title") {
        const auto ref = value(query, "ref");
        if (validRef(ref)) { browse(socket, name, ref, 1); return; }
    } else if (name == "api/play") {
        play(socket, query);
        return;
    } else if (name == "api/state" || name == "api/stop") {
        auto id = value(query, "id");
        const bool clientRequest = isClientRequestId(id);
        if (clientRequest) id = id.toLower();
        if (name == "api/stop") {
            if (playback_ && id == playback_->id) {
                stopPlayback();
                json(socket, {});
                return;
            }
            if (clientRequest) {
                // Stop may arrive before an unacknowledged Play. Remember that
                // request without revoking an unrelated browser's active job.
                pruneStoppedRequests();
                if (!stoppedRequests_.contains(id) && stoppedRequests_.size() >= kStoppedRequestLimit) {
                    failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
                    return;
                }
                stoppedRequests_.insert(id, QDeadlineTimer(kStoppedRequestWindowMs));
                json(socket, {});
                return;
            }
        }
        if (!playback_ || id != playback_->id) {
            failure(socket, QStringLiteral("sessionEnded"), "404 Not Found");
            return;
        }
        const int progress = playback_->progress.load();
        json(socket, {{QStringLiteral("phase"), playback_->phase.load()},
                      {QStringLiteral("progress"), progress < 0 ? QJsonValue(QJsonValue::Null)
                                                               : QJsonValue(progress)},
                      {QStringLiteral("error"), playback_->error},
                      {QStringLiteral("ready"), !media_.mediaUrl().isEmpty()},
                      {QStringLiteral("finished"), playback_->finished},
                      {QStringLiteral("url"), media_.mediaUrl().toString()}});
        return;
    }
    failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
}

void CompanionSession::browse(QTcpSocket* socket, const QByteArray& route, const QString& input, int page) {
    if (catalogueRequests_ >= 4) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    ++catalogueRequests_;
    const QPointer<QTcpSocket> guarded(socket);
    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    connect(socket, &QTcpSocket::disconnected, socket, [cancelled] { cancelled->store(true); });
    runner_->run([client = &client_, route, input, page, cancelled] {
        backend::WorkCancellationScope cancellation(cancelled.get());
        if (backend::WorkCancellationScope::cancellationRequested()) return QVariant();
        QJsonObject result;
        if (route == "api/search") {
            backend::AnimeQuery query;
            query.search = input;
            query.page = page;
            const auto hits = input.isEmpty() ? client->browsePopular(page, query.limit) : client->search(query);
            QJsonArray rows;
            for (const auto& row : hits.items) {
                if (!validRef(row.ref)) continue;
                auto entry = item(row.ref, row.titles, row.poster);
                if (row.year) entry.insert(QStringLiteral("year"), *row.year);
                rows.append(entry);
            }
            result = {{QStringLiteral("items"), rows}, {QStringLiteral("page"), page},
                      {QStringLiteral("pages"), qMin(100, hits.pages.value_or(page))}};
        } else {
            const auto title = client->getAnime(input);
            result = item(input, title.titles, title.poster);
            result.insert(QStringLiteral("description"), title.description.left(12000));
            result.insert(QStringLiteral("format"), title.format);
            result.insert(QStringLiteral("studio"), title.studio);
            const auto player = client->getPlayer(input);
            result.insert(QStringLiteral("licensed"), player.licensed || title.licensed);
            result.insert(QStringLiteral("releases"), describeReleases(player.releases));
            auto available = mplayer::native::describeAnimeJanaiInstallation(mplayer::native::Backend::TensorRT).installed;
#ifdef Q_OS_WIN
            available = available ||
                mplayer::native::describeAnimeJanaiInstallation(mplayer::native::Backend::TensorRTRTX).installed;
#endif
            result.insert(QStringLiteral("upscale"), available);
        }
        return QVariant::fromValue(result);
    }, [this, guarded](const QVariant& result) {
        --catalogueRequests_;
        json(guarded, result.toJsonObject());
    }, [this, guarded](const backend::Failure&) {
        --catalogueRequests_;
        failure(guarded, QStringLiteral("catalogueFailed"), "502 Bad Gateway");
    });
}

void CompanionSession::play(QTcpSocket* socket, const QUrlQuery& query) {
    const auto ref = value(query, "ref");
    const auto releaseId = value(query, "release");
    const auto episode = value(query, "episode");
    const auto preset = value(query, "model");
    const int height = value(query, "height").toInt();
    const auto requestId = value(query, "requestId").toLower();
    const bool validRequestId = !query.hasQueryItem(QStringLiteral("requestId")) ||
        isClientRequestId(requestId);
    const auto supportedModel = preset.isEmpty() || preset == QLatin1String("builtin1001") ||
        preset == QLatin1String("builtin1002") || preset == QLatin1String("builtin1003");
    if (!validRef(ref) || releaseId.isEmpty() || releaseId.size() > 128 || episode.isEmpty() ||
        episode.size() > 40 || !supportedModel || !validRequestId ||
        (height != 1080 && height != 720 && height != 480)) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
        return;
    }
    pruneStoppedRequests();
    if (!requestId.isEmpty() && stoppedRequests_.contains(requestId)) {
        failure(socket, QStringLiteral("sessionEnded"), "410 Gone");
        return;
    }
    const QStringList selection{ref, releaseId, episode, preset, QString::number(height)};
    // The browser persists its random request ID before sending Play. A reply
    // lost after acceptance can then be recovered without another worker or a
    // replacement stream, including while canceled old workers still unwind.
    if (!requestId.isEmpty() && playback_ && requestId == playback_->id) {
        if (selection != playback_->selection) {
            failure(socket, QStringLiteral("requestConflict"), "409 Conflict");
            return;
        }
        json(socket, {{QStringLiteral("id"), playback_->id}}, "202 Accepted");
        return;
    }
    if (!requestId.isEmpty() && stoppedRequests_.size() >= kStoppedRequestLimit) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    if (playbackRequests_ >= 2 ||
        (playback_ && playback_->error.isEmpty() && value(query, "previous") != playback_->id)) {
        failure(socket, QStringLiteral("busy"), "409 Conflict");
        return;
    }
    auto job = std::make_shared<Playback>(requestId, selection);
    if (!job->files.isValid()) {
        failure(socket, QStringLiteral("storageFailed"), "500 Internal Server Error");
        return;
    }
    stopPlayback();
    playback_ = job;
    job->streaming = preset.isEmpty();
    job->title = tr("Episode %1").arg(episode);
    poll_.start();

    const auto client = &client_;
    ++playbackRequests_;
    runner_->runTransfer([client, job, ref, releaseId, episode, preset, height] {
        const auto stopped = [job] { return job->cancelled.load(); };
        backend::WorkCancellationScope cancellation(&job->cancelled);
        if (stopped()) return QVariant();
        const auto player = client->getPlayer(ref);
        QString input;
        for (const auto& release : player.releases) {
            if (release.id != releaseId) continue;
            input = streamFor(release, episode, height);
            break;
        }
        if (stopped()) return QVariant();
        if (input.isEmpty()) return QVariant(QStringList{{}, tr("No playable source was found for this release.")});
        cast::Source source;
        source.url = input;
        source.cataloguePreset = preset;
        const auto result = cast::prepareMedia(source,
            preset.isEmpty() ? cast::VideoMode::Compatible : cast::VideoMode::AnimeJanai,
            job->files.path(), job->cancelled, [job](cast::PreparationPhase phase, int progress) {
                job->progress.store(progress < 0 ? -1 : qBound(0, progress, 100));
                job->phase.store(static_cast<int>(phase));
            });
        return QVariant(QStringList{result.path, result.error});
    }, [this, job](const QVariant& result) {
        --playbackRequests_;
        if (playback_ != job) return;
        poll_.stop();
        job->finished = true;
        const auto fields = result.toStringList();
        if (!fields.value(0).isEmpty()) {
            job->progress.store(100);
            if (media_.mediaUrl().isEmpty()) publish(fields.first());
        } else {
            media_.stop();
            job->error = fields.value(1);
            if (job->error.isEmpty()) job->error = tr("The selected video could not be prepared.");
        }
    }, [this, job](const backend::Failure&) {
        --playbackRequests_;
        if (playback_ != job) return;
        poll_.stop();
        media_.stop();
        job->finished = true;
        job->error = tr("The selected video could not be prepared.");
    });
    json(socket, {{QStringLiteral("id"), job->id}}, "202 Accepted");
}

void CompanionSession::publish(const QString& path) {
    QString error;
    if (!media_.start(server_.serverAddress(), path, &error, playback_->title)) {
        playback_->error = tr("Could not open the prepared video on this network.");
        playback_->cancelled.store(true);
        poll_.stop();
    }
}

} // namespace mikai::app
