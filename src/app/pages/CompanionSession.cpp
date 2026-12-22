#include "CompanionSession.hpp"

#include "theme/Theme.hpp"
#include "state/WatchHistory.hpp"
#include "state/AppearanceStore.hpp"
#include "support/I18n.hpp"
#include "support/Labels.hpp"
#include "state/FavouriteTeams.hpp"
#include "state/Feeds.hpp"
#include "state/SettingsKeys.hpp"
#include "support/PlaybackLink.hpp"
#include "companion/CompanionApi.hpp"
#include "theme/Metrics.hpp"
#include <QSettings>
#include "companion/PreparedProcessing.hpp"
#include <backend/Cancellation.hpp>
#include <backend/Diagnostics.hpp>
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
#include <QScreen>
#include <QSet>
#include <QCoreApplication>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QStyle>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

static void initCompanionResources() { Q_INIT_RESOURCE(mikai_companion); }

namespace mikai::app {
namespace {

namespace cast = mplayer::cast;
constexpr int kSocketLimit = 16;
constexpr qsizetype kHeaderLimit = 8192;
constexpr qsizetype kBodyLimit = 64 * 1024;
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

struct PlayRequest {
    QString requestId;
    QString previous;
    QString ref;
    QString releaseId;
    QString provider;
    QString episode;
    QString directUrl;
    QString legacyPreset;
    int height = 0;
    double startSeconds = 0;
    cast::ProcessingSelection processing;
    cast::VideoEncoder videoEncoder = cast::VideoEncoder::Auto;
    cast::StreamEncoding streamEncoding;
    QByteArray canonical;
    bool version2 = false;
};

bool exactKeys(const QJsonObject& object, const QStringList& required,
               const QStringList& optional = {}) {
    for (const auto& key : required) if (!object.contains(key)) return false;
    for (auto it = object.begin(); it != object.end(); ++it)
        if (!required.contains(it.key()) && !optional.contains(it.key())) return false;
    return true;
}

bool validEpisode(const QString& episode);

bool parsePlayRequest(const QUrlQuery& query, const QByteArray& body, PlayRequest* result) {
    PlayRequest request;
    if (!body.isEmpty()) {
        if (!query.isEmpty()) return false;
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(body, &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) return false;
        const auto object = document.object();
        if (!exactKeys(object, {QStringLiteral("schema"), QStringLiteral("requestId"), QStringLiteral("source"),
                               QStringLiteral("processing")}, {QStringLiteral("previous"), QStringLiteral("videoEncoder"), QStringLiteral("streamEncoding"), QStringLiteral("startSeconds")}) ||
            object.value(QStringLiteral("schema")).toString() != QLatin1String("mikai.companion.play/2") ||
            !object.value(QStringLiteral("requestId")).isString() ||
            !object.value(QStringLiteral("source")).isObject() ||
            !object.value(QStringLiteral("processing")).isObject() ||
            (object.contains(QStringLiteral("previous")) && !object.value(QStringLiteral("previous")).isString())) return false;
        request.requestId = object.value(QStringLiteral("requestId")).toString().toLower();
        request.previous = object.value(QStringLiteral("previous")).toString();
        if (!isClientRequestId(request.requestId) || request.previous.size() > 128 ||
            !cast::parseProcessingSelection(object.value(QStringLiteral("processing")).toObject(), &request.processing)) return false;
        if (object.contains(QStringLiteral("videoEncoder"))) {
            const auto encoder = cast::parseVideoEncoder(object.value(QStringLiteral("videoEncoder")).toString());
            if (!encoder) return false;
            request.videoEncoder = *encoder;
        }
        if (object.contains(QStringLiteral("streamEncoding")) &&
            (!object.value(QStringLiteral("streamEncoding")).isObject() ||
             !cast::parseStreamEncoding(object.value(QStringLiteral("streamEncoding")).toObject(), &request.streamEncoding))) return false;
        if (object.contains(QStringLiteral("startSeconds"))) {
            const auto offset = object.value(QStringLiteral("startSeconds"));
            if (!offset.isDouble() || !std::isfinite(offset.toDouble()) ||
                offset.toDouble() < 0 || offset.toDouble() > 86400) return false;
            request.startSeconds = offset.toDouble();
        }
        auto source = object.value(QStringLiteral("source")).toObject();
        const auto kind = source.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("catalogue")) {
            if (!exactKeys(source, {QStringLiteral("kind"), QStringLiteral("ref"), QStringLiteral("release"),
                                   QStringLiteral("episode"), QStringLiteral("height")},
                           {QStringLiteral("provider")}) ||
                (source.contains(QStringLiteral("provider")) &&
                 (!source.value(QStringLiteral("provider")).isString() ||
                  !validRef(source.value(QStringLiteral("provider")).toString()))) ||
                !source.value(QStringLiteral("ref")).isString() || !source.value(QStringLiteral("release")).isString() ||
                !source.value(QStringLiteral("episode")).isString() || !source.value(QStringLiteral("height")).isDouble()) return false;
            const auto height = source.value(QStringLiteral("height")).toDouble();
            if (height != 480 && height != 720 && height != 1080) return false;
            request.height = static_cast<int>(height);
            request.ref = source.value(QStringLiteral("ref")).toString();
            request.releaseId = source.value(QStringLiteral("release")).toString();
            request.provider = source.value(QStringLiteral("provider")).toString();
            request.episode = source.value(QStringLiteral("episode")).toString();
        } else if (kind == QLatin1String("direct")) {
            if (!exactKeys(source, {QStringLiteral("kind"), QStringLiteral("url")}) ||
                !source.value(QStringLiteral("url")).isString()) return false;
            const auto text = source.value(QStringLiteral("url")).toString();
            const QUrl url(text, QUrl::StrictMode);
            if (text.size() > 8192 || text.contains(QChar::Null) || !url.isValid() || url.host().isEmpty() ||
                !url.userInfo().isEmpty() || url.hasFragment() || !backend::isSafeStreamUrl(text)) return false;
            request.directUrl = url.toString(QUrl::FullyEncoded);
            source.insert(QStringLiteral("url"), request.directUrl);
        } else return false;
        request.version2 = true;
        request.canonical = QJsonDocument(QJsonObject{{QStringLiteral("source"), source},
            {QStringLiteral("processing"), cast::processingSelectionToJson(request.processing)},
            {QStringLiteral("videoEncoder"), cast::videoEncoderName(request.videoEncoder)},
            {QStringLiteral("streamEncoding"), cast::streamEncodingToJson(request.streamEncoding)},
            {QStringLiteral("startSeconds"), request.startSeconds}}).toJson(QJsonDocument::Compact);
    } else {
        request.ref = value(query, "ref");
        request.releaseId = value(query, "release");
        request.episode = value(query, "episode");
        request.legacyPreset = value(query, "model");
        request.height = value(query, "height").toInt();
        request.requestId = value(query, "requestId").toLower();
        request.previous = value(query, "previous");
        if ((query.hasQueryItem(QStringLiteral("requestId")) && !isClientRequestId(request.requestId)) ||
            (!request.legacyPreset.isEmpty() && request.legacyPreset != QLatin1String("builtin1001") &&
             request.legacyPreset != QLatin1String("builtin1002") && request.legacyPreset != QLatin1String("builtin1003")) ||
            request.previous.size() > 128 || (request.height != 480 && request.height != 720 && request.height != 1080)) return false;
        request.canonical = QJsonDocument(QJsonArray{request.ref, request.releaseId, request.episode,
            request.legacyPreset, request.height}).toJson(QJsonDocument::Compact);
    }
    if (request.directUrl.isEmpty() && (!validRef(request.ref) || request.releaseId.isEmpty() ||
        request.releaseId.size() > 128 || !validEpisode(request.episode))) return false;
    if (isClientRequestId(request.previous)) request.previous = request.previous.toLower();
    *result = std::move(request);
    return true;
}

QString preparationStage(int phase) {
    switch (static_cast<cast::PreparationPhase>(phase)) {
    case cast::PreparationPhase::Starting: return QStringLiteral("starting");
    case cast::PreparationPhase::Downloading: return QStringLiteral("downloading");
    case cast::PreparationPhase::ApplyingAnimeJanai: return QStringLiteral("processing");
    case cast::PreparationPhase::Converting: return QStringLiteral("encoding");
    case cast::PreparationPhase::Buffering: return QStringLiteral("buffering");
    }
    return QStringLiteral("resolving");
}

QJsonValue measuredSeconds(double value) {
    return std::isfinite(value) && value >= 0 ? QJsonValue(value) : QJsonValue(QJsonValue::Null);
}

QJsonObject historyValue(const TitleWatchProgress& progress) {
    QJsonObject offsets, durations;
    for (auto it = progress.offsets.cbegin(); it != progress.offsets.cend(); ++it)
        if (!progress.watched.contains(it.key())) offsets.insert(it.key(), it.value());
    for (auto it = progress.durations.cbegin(); it != progress.durations.cend(); ++it)
        if (!progress.watched.contains(it.key())) durations.insert(it.key(), it.value());
    return {{QStringLiteral("current"), progress.current},
        {QStringLiteral("watched"), QJsonArray::fromStringList(progress.watched)},
        {QStringLiteral("offsets"), offsets}, {QStringLiteral("durations"), durations}};
}

QJsonObject historyFor(const QString& ref) {
    return historyValue(WatchHistory().progress(ref));
}

QJsonArray recentTitlesForWeb() {
    const auto document = QJsonDocument::fromJson(QSettings().value(
        QString::fromUtf8(kHomeRecentTitles)).toString().toUtf8());
    QJsonArray result;
    for (const auto& value : document.array()) {
        const auto row = value.toObject();
        const auto ref = row.value(QStringLiteral("ref")).toString();
        if (!validRef(ref)) continue;
        const QUrl poster(row.value(QStringLiteral("poster")).toString());
        const auto artwork = poster.isValid() && poster.scheme() == QLatin1String("https") &&
            !poster.host().isEmpty() && poster.userInfo().isEmpty() ? poster.toString(QUrl::FullyEncoded) : QString();
        result.append(QJsonObject{{QStringLiteral("ref"), ref},
            {QStringLiteral("title"), row.value(QStringLiteral("title")).toString().left(300)},
            {QStringLiteral("poster"), artwork}, {QStringLiteral("history"), historyFor(ref)}});
        if (result.size() >= theme::kHomeRecentMaxTitles) break;
    }
    return result;
}

bool qualifiesForContinueWatching(const TitleWatchProgress& entry) {
    if (entry.current.isEmpty()) return false;
    if (entry.watched.contains(entry.current)) return false;
    const double offset = entry.offsets.value(entry.current, 0.0);
    return std::isfinite(offset) && offset >= 30.0;
}

QJsonObject historyLibrary(const QString& ref = {}, int page = 1, int limit = 100, const QString& view = {}) {
    const auto recent = recentTitlesForWeb();
    QMap<QString, QJsonObject> metadata;
    for (const auto& value : recent) metadata.insert(value.toObject().value(QStringLiteral("ref")).toString(), value.toObject());
    const auto progress = WatchHistory().entries();
    const bool continueOnly = view == QLatin1String("continue");
    QStringList refs;
    refs.reserve(progress.size());
    for (auto it = progress.cbegin(); it != progress.cend(); ++it) {
        if (!validRef(it.key())) continue;
        if (continueOnly && !qualifiesForContinueWatching(it.value())) continue;
        refs.append(it.key());
    }
    const int total = static_cast<int>(refs.size());
    const int pages = qMax(1, (total + limit - 1) / limit);
    page = qBound(1, page, pages);
    QJsonArray entries;
    for (int index = (page - 1) * limit; index < qMin(total, page * limit); ++index) {
        const auto& key = refs.at(index);
        auto entry = metadata.value(key);
        entry.insert(QStringLiteral("ref"), key);
        entry.insert(QStringLiteral("history"), historyValue(progress.value(key)));
        entries.append(entry);
    }
    QJsonObject result{{QStringLiteral("recent"), recent}, {QStringLiteral("entries"), entries},
        {QStringLiteral("page"), page}, {QStringLiteral("pages"), pages},
        {QStringLiteral("total"), total}};
    if (!view.isEmpty()) result.insert(QStringLiteral("view"), view);
    if (!ref.isEmpty()) result.insert(QStringLiteral("history"), historyValue(progress.value(ref)));
    return result;
}

bool onlyObjectKeys(const QJsonObject& object, const QStringList& keys) {
    for (auto it = object.cbegin(); it != object.cend(); ++it) if (!keys.contains(it.key())) return false;
    return true;
}

bool parseObject(const QByteArray& body, QJsonObject* object) {
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return false;
    *object = document.object();
    return true;
}

bool validEpisode(const QString& episode) {
    if (episode.isEmpty() || episode.size() > 80) return false;
    for (const auto character : episode) if (character.category() == QChar::Other_Control) return false;
    return true;
}

QString historyUrl(const QString& raw) {
    if (raw.size() > 8192) return {};
    if (isPlaybackLinkUrl(raw)) {
        const auto link = parsePlaybackLink(raw);
        return link ? formatPlaybackLink(*link) : QString();
    }
    QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) return {};
    url.setUserInfo({});
    url.setQuery(QString());
    url.setFragment({});
    return url.toString(QUrl::FullyEncoded);
}

QJsonObject urlHistory() {
    QJsonArray items;
    QSet<QString> seen;
    for (const auto& raw : QSettings().value(QString::fromUtf8(kMediaOpenUrlHistory)).toStringList()) {
        const auto sanitized = historyUrl(raw);
        if (sanitized.isEmpty() || seen.contains(sanitized)) continue;
        seen.insert(sanitized);
        items.append(sanitized);
        if (items.size() >= 20) break;
    }
    return {{QStringLiteral("items"), items}};
}

void rememberUrl(const QString& raw) {
    const auto sanitized = historyUrl(raw);
    if (sanitized.isEmpty()) return;
    QSettings settings;
    auto values = settings.value(QString::fromUtf8(kMediaOpenUrlHistory)).toStringList();
    values.removeIf([&sanitized](const QString& value) { return historyUrl(value) == sanitized; });
    values.prepend(sanitized);
    while (values.size() > 20) values.removeLast();
    settings.setValue(QString::fromUtf8(kMediaOpenUrlHistory), values);
}

QJsonObject favouriteFor(const QString& ref) {
    const auto value = FavouriteTeams().favourite(ref);
    return {{QStringLiteral("favourite"), value ? QJsonValue(QJsonObject{
        {QStringLiteral("provider"), value->provider}, {QStringLiteral("teamSlug"), value->teamSlug},
        {QStringLiteral("releaseId"), value->releaseId}}) : QJsonValue(QJsonValue::Null)}};
}

QString streamFor(const backend::Release& release, const QString& number, int quality,
                  const QString& provider, QString& resolvedProvider) {
    for (const auto& episode : release.episodes) {
        if (labels::episodeIdentifier(episode) != number) continue;
        for (const auto& source : episode.sources) {
            if (!provider.isEmpty() && source.provider != provider) continue;
            try {
                const auto options = backend::qualityStreams(source.embed_url);
                if (options.isEmpty()) continue;
                auto it = options.upperBound(quality);
                if (it != options.cbegin()) --it;
                const QUrl url(it.value());
                if (backend::isSafeStreamUrl(it.value()) && url.userInfo().isEmpty()) {
                    resolvedProvider = labels::providerKey(labels::providerFor(source));
                    return it.value();
                }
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
    explicit Playback(const PlayRequest& request)
        : id(request.requestId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                                        : request.requestId),
          recoveryToken(QUuid::createUuid().toString(QUuid::Id128)),
          selection(request.canonical), processing(request.processing), videoEncoder(request.videoEncoder), streamEncoding(request.streamEncoding), startSeconds(request.startSeconds),
          ref(request.ref), episode(request.episode),
          processed(!request.legacyPreset.isEmpty() || request.processing.family != cast::ProcessingFamily::None ||
                    !request.processing.anime4kId.isEmpty()) {}

    const QString id;
    const QString recoveryToken;
    const QByteArray selection;
    const cast::ProcessingSelection processing;
    const cast::VideoEncoder videoEncoder;
    const cast::StreamEncoding streamEncoding;
    const double startSeconds;
    const QString ref;
    const QString episode;
    const bool processed;
    QTemporaryDir files{QDir::temp().filePath(QStringLiteral("mikai-web-XXXXXX"))};
    std::atomic_bool cancelled{false};
    std::atomic_int phase{-1};
    std::atomic_int progress{-1};
    std::mutex detailMutex;
    cast::ProcessingProgress detail;
    QString sourceProvider;
    QString title;
    QString error;
    QString errorKey;
    bool finished = false;
    bool completionRecorded = false;
};

CompanionSession::CompanionSession(backend::MikaiClient& client, QWidget* parent)
    : QDialog(parent), client_(client) {
    static const bool resources = [] { initCompanionResources(); return true; }();
    Q_UNUSED(resources);
    static const bool preparedResolver = [] { installCompanionPreparedProcessingResolver(); return true; }();
    Q_UNUSED(preparedResolver);
    setWindowTitle(tr("Mikai Web"));
    setModal(false);
    setMinimumWidth(460);
    auto* outer = new QVBoxLayout(this);
    outer->setSpacing(10);
    // The QR arrives asynchronously and can make the body taller than the
    // available logical screen height at high DPI. Keep the footer outside
    // that scrollable body; it must never be pushed over the QR or status.
    content_ = new QScrollArea(this);
    content_->setObjectName(QStringLiteral("companionContent"));
    content_->setWidgetResizable(true);
    content_->setFrameShape(QFrame::NoFrame);
    content_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content_->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    auto* body = new QWidget(content_);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    auto* description = new QLabel(tr("Browse Mikai and play episodes on an iPad or another device on this network."), body);
    description->setWordWrap(true);
    layout->addWidget(description);
    interfaces_ = new QComboBox(body);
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
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->addRow(tr("Local network"), interfaces_);
    layout->addLayout(form);
    link_ = new QLineEdit(body);
    link_->setObjectName(QStringLiteral("companionLink"));
    link_->setReadOnly(true);
    link_->setAccessibleName(tr("Mikai Web link"));
    link_->hide();
    layout->addWidget(link_);
    qr_ = new QLabel(body);
    qr_->setObjectName(QStringLiteral("companionQr"));
    qr_->setAlignment(Qt::AlignCenter);
    qr_->setMargin(0);
    qr_->setScaledContents(false);
    qr_->setFixedSize(208, 208);
    qr_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    qr_->setAccessibleName(tr("Mikai Web QR code"));
    qr_->hide();
    layout->addWidget(qr_, 0, Qt::AlignHCenter);
    status_ = new QLabel(body);
    status_->setObjectName(QStringLiteral("companionStatus"));
    status_->setWordWrap(true);
    status_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    layout->addWidget(status_);
    layout->addStretch();
    content_->setWidget(body);
    outer->addWidget(content_, 1);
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
    outer->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::hide);
    connect(copy_, &QPushButton::clicked, this, [this] {
        link_->selectAll();
        link_->copy();
        link_->deselect();
        link_->setCursorPosition(0);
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
            socket->setReadBufferSize(kHeaderLimit + kBodyLimit + 1);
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
        if (picture.loadFromData(bytes, "PNG") && picture.width() == picture.height() &&
            picture.width() > 0 && picture.width() <= 256) {
            // qrencode emits exactly one pixel per module, including a four-
            // module quiet zone. Use an integer *physical* pixel multiplier
            // rather than interpolating modules at fractional DPI.
            const qreal dpr = qr_->devicePixelRatioF();
            const int physical = qMax(1, qFloor(qr_->width() * dpr));
            const int factor = qMax(1, physical / picture.width());
            auto scaled = picture.scaled(picture.width() * factor, picture.height() * factor,
                                         Qt::IgnoreAspectRatio, Qt::FastTransformation);
            scaled.setDevicePixelRatio(dpr);
            qr_->setPixmap(scaled);
            qr_->show();
            refreshDialogGeometry();
        }
    });
    poll_.setInterval(200);
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (!playback_ || !media_.mediaUrl().isEmpty()) return;
        if (playback_->processed) {
            const std::lock_guard lock(playback_->detailMutex);
            if (!playback_->detail.processingConfirmed) return;
        }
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
    link_->setCursorPosition(0);
    link_->setToolTip(url);
    link_->show();
    copy_->show();
    interfaces_->setEnabled(false);
    toggle_->setText(tr("Stop Mikai Web"));
    status_->setText(tr("Open the link on your device. Mikai Web stays on until you stop it or quit the app."));
    refreshDialogGeometry();
    showQr(url);
}

void CompanionSession::refreshDialogGeometry() {
    if (!content_ || !content_->widget()) return;
    auto* bodyLayout = content_->widget()->layout();
    bodyLayout->invalidate();
    bodyLayout->activate();
    auto* outer = layout();
    const auto margins = outer->contentsMargins();
    const int footerHeight = outer->itemAt(1)->sizeHint().height();
    const int chrome = margins.top() + margins.bottom() + outer->spacing() + footerHeight;
    // Leave room for title bar and window-manager decorations. If the body
    // cannot fit, it scrolls while the action row remains fully accessible.
    const int available = screen() ? screen()->availableGeometry().height() : 720;
    const int usableWidth = qMax(208, qMax(width(), minimumWidth()) - margins.left() -
        margins.right() - content_->style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    const int preferred = qMax(bodyLayout->minimumSize().height(),
        bodyLayout->hasHeightForWidth() ? bodyLayout->heightForWidth(usableWidth) : bodyLayout->sizeHint().height());
    content_->setMinimumHeight(qMin(preferred + 6, qMax(72, available - chrome - 56)));
    content_->updateGeometry();
    outer->invalidate();
    outer->activate();
    adjustSize();
}

void CompanionSession::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    refreshDialogGeometry();
}

void CompanionSession::showQr(const QString& url) {
    const auto qrTool = QStandardPaths::findExecutable(QStringLiteral("qrencode"));
    if (qrTool.isEmpty() || qrProcess_.state() != QProcess::NotRunning) return;
    qrUrl_ = url;
    qrProcess_.start(qrTool, {QStringLiteral("-t"), QStringLiteral("PNG"), QStringLiteral("-s"),
                             QStringLiteral("1"), QStringLiteral("-m"), QStringLiteral("4"),
                             QStringLiteral("-o"), QStringLiteral("-")});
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
    stoppedRecoveries_.clear();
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
    refreshDialogGeometry();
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

QJsonObject CompanionSession::activePlaybackSnapshot() const {
    QJsonObject result{{QStringLiteral("schema"), QStringLiteral("mikai.companion.active-playback/1")},
        {QStringLiteral("active"), bool(playback_)}};
    if (playback_) {
        // Discovery does not disclose the owner's replacement id or its source.
        // This separate token can only authorize an explicit compare-and-stop.
        result.insert(QStringLiteral("title"), backend::redactDiagnostic(playback_->title).left(300));
        result.insert(QStringLiteral("ready"), !media_.mediaUrl().isEmpty());
        result.insert(QStringLiteral("finished"), playback_->finished);
        result.insert(QStringLiteral("recoveryToken"), playback_->recoveryToken);
    }
    return result;
}

void CompanionSession::stopActivePlayback(QTcpSocket* socket, const QByteArray& body) {
    QJsonObject request;
    if (!parseObject(body, &request) || !exactKeys(request, {QStringLiteral("recoveryToken")}) ||
        !request.value(QStringLiteral("recoveryToken")).isString() ||
        !isClientRequestId(request.value(QStringLiteral("recoveryToken")).toString())) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
        return;
    }
    const auto token = request.value(QStringLiteral("recoveryToken")).toString().toLower();
    pruneStoppedRequests();
    if (stoppedRecoveries_.contains(token)) {
        // A lost acknowledgement remains recoverable even after somebody has
        // started a different job. Repeating this stop never touches that job.
        json(socket, {{QStringLiteral("stopped"), true}});
        return;
    }
    if (!playback_ || playback_->recoveryToken != token) {
        failure(socket, QStringLiteral("recoveryChanged"), "409 Conflict");
        return;
    }
    if (stoppedRecoveries_.size() >= kStoppedRequestLimit) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    // The comparison, tombstone and route revocation all happen on the GUI
    // thread without yielding. The producer retires asynchronously through its
    // existing cancellation/process-tree gate before a replacement can run.
    stoppedRecoveries_.insert(token, QDeadlineTimer(kStoppedRequestWindowMs));
    stopPlayback();
    json(socket, {{QStringLiteral("stopped"), true}});
}

void CompanionSession::pruneStoppedRequests() {
    for (auto it = stoppedRequests_.begin(); it != stoppedRequests_.end();) {
        if (it.value().hasExpired()) it = stoppedRequests_.erase(it);
        else ++it;
    }
    for (auto it = stoppedRecoveries_.begin(); it != stoppedRecoveries_.end();) {
        if (it.value().hasExpired()) it = stoppedRecoveries_.erase(it);
        else ++it;
    }
}

void CompanionSession::readRequest(QTcpSocket* socket) {
    const auto data = socket->peek(kHeaderLimit + kBodyLimit + 1);
    const auto reject = [this, socket](const QByteArray& status) {
        disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
        socket->readAll();
        reply(socket, status, "text/plain", {});
    };
    const auto end = data.indexOf("\r\n\r\n");
    if (end < 0) {
        if (data.size() >= kHeaderLimit) reject("431 Request Header Fields Too Large");
        return;
    }
    if (end + 4 > kHeaderLimit) { reject("431 Request Header Fields Too Large"); return; }
    const auto lines = data.first(end).split('\n');
    const auto first = lines.first().trimmed().split(' ');
    if (first.size() != 3 || (first[2] != "HTTP/1.1" && first[2] != "HTTP/1.0")) {
        reject("400 Bad Request"); return;
    }
    const auto authority = server_.serverAddress().toString().toLatin1()
        + ':' + QByteArray::number(server_.serverPort());
    bool host = false, lengthSeen = false, client = false;
    qsizetype bodyLength = 0;
    QByteArray contentType;
    for (const auto& raw : lines.sliced(1)) {
        const auto line = raw.endsWith('\r') ? raw.chopped(1) : raw;
        const auto colon = line.indexOf(':');
        if (colon <= 0 || line.startsWith(' ') || line.startsWith('\t')) { reject("400 Bad Request"); return; }
        const auto name = line.first(colon).toLower();
        const auto field = line.mid(colon + 1).trimmed();
        if (name == "host") {
            if (host || field != authority) { reject("400 Bad Request"); return; }
            host = true;
        } else if (name == "content-length") {
            if (lengthSeen || field.isEmpty() || std::any_of(field.cbegin(), field.cend(), [](char c) { return c < '0' || c > '9'; })) {
                reject("400 Bad Request"); return;
            }
            bool valid = false;
            const auto bytes = field.toLongLong(&valid);
            if (!valid || bytes > kBodyLimit) { reject("413 Content Too Large"); return; }
            bodyLength = static_cast<qsizetype>(bytes);
            lengthSeen = true;
        } else if (name == "transfer-encoding") {
            // One bounded Content-Length frame only; never reinterpret chunked
            // bodies or an ambiguous length after checking a different request.
            reject("400 Bad Request"); return;
        } else if (name == "content-type") {
            if (!contentType.isEmpty()) { reject("400 Bad Request"); return; }
            contentType = field.toLower().split(';').first().trimmed();
        } else if (name == "origin" && field != QByteArray("http://") + authority) {
            reject("403 Forbidden"); return;
        } else if (name == "x-mikai-companion" && field == "1") {
            client = true;
        }
    }
    // A capability link is only valid on the advertised address, never through
    // a different Host that could turn a browser into a DNS-rebinding client.
    if (!host) { reject("400 Bad Request"); return; }
    const auto parts = first[1].indexOf('?');
    const auto path = parts < 0 ? first[1] : first[1].first(parts);
    if (route_.isEmpty() || !path.startsWith(route_)) { reject("404 Not Found"); return; }
    const auto name = path.mid(route_.size());
    const bool staticAsset = first[0] == "GET" && (name.isEmpty() || name == "app.js" ||
        name == "app.css" || name == "tv-remote.js" || name == "hls.js" || name == "hls.LICENSE");
    const bool write = name == "api/play" || name == "api/stop" || name == "api/stop-active" || name == "api/progress" ||
        name == "api/history-action" || name == "api/url-history-action" || name == "api/favourite-action" ||
        name == "api/desktop-action" || name == "api/account-action";
    if (!staticAsset && (!name.startsWith("api/") || first[0] != (write ? "POST" : "GET"))) {
        reject("404 Not Found"); return;
    }
    if (!staticAsset && !client) { reject("403 Forbidden"); return; }
    if (bodyLength > 0 && (!write || name == "api/stop" || name == "api/progress" || contentType != "application/json")) {
        reject("400 Bad Request"); return;
    }
    const QUrl target = QUrl::fromEncoded(first[1], QUrl::StrictMode);
    if (!target.isValid() || !target.isRelative() || target.hasFragment()) { reject("400 Bad Request"); return; }
    // A request may arrive in several TCP packets. Do not disconnect readyRead
    // or dispatch until the full declared JSON body is buffered.
    if (data.size() < end + 4 + bodyLength) return;
    disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
    const auto body = data.mid(end + 4, bodyLength);
    socket->readAll();
    if (staticAsset) {
        const auto file = name.isEmpty() ? QStringLiteral("index.html") : QString::fromLatin1(name);
        const auto type = name.isEmpty() ? "text/html; charset=utf-8" :
            name == "app.css" ? "text/css; charset=utf-8" :
            name == "hls.LICENSE" ? "text/plain; charset=utf-8" : "text/javascript; charset=utf-8";
        const auto page = asset(file);
        reply(socket, page.isEmpty() ? "404 Not Found" : "200 OK", type, page);
        return;
    }
    dispatch(socket, name, QUrlQuery(target), body);
}

void CompanionSession::dispatch(QTcpSocket* socket, const QByteArray& name, const QUrlQuery& query,
                                const QByteArray& body) {
    if (companion::handlesApiRoute(name)) {
        browse(socket, name, query, body);
        return;
    }
    if (name == "api/active-playback" && query.isEmpty()) { json(socket, activePlaybackSnapshot()); return; }
    if (name == "api/stop-active" && query.isEmpty()) { stopActivePlayback(socket, body); return; }
    if (name == "api/history-action" && query.isEmpty()) { historyAction(socket, body); return; }
    if (name == "api/url-history-action" && query.isEmpty()) { urlHistoryAction(socket, body); return; }
    if (name == "api/favourite-action" && query.isEmpty()) { favouriteAction(socket, body); return; }
    if (name == "api/url-history" && query.isEmpty()) { json(socket, urlHistory()); return; }
    if (name == "api/favourite" && validRef(value(query, "ref"))) {
        const auto ref = value(query, "ref");
        json(socket, favouriteFor(favouriteRefs_.value(ref, ref)));
        return;
    }
    if (name == "api/desktop" && query.isEmpty()) { json(socket, desktopSnapshot()); return; }
    if (name == "api/desktop-action" && query.isEmpty()) {
        QJsonObject action;
        if (!parseObject(body, &action)) { failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return; }
        if (!desktopAction_) { failure(socket, QStringLiteral("desktopUnavailable"), "503 Service Unavailable"); return; }
        if (!desktopAction_(action)) { failure(socket, QStringLiteral("desktopRejected"), "409 Conflict"); return; }
        json(socket, {{QStringLiteral("accepted"), true}});
        return;
    }
    if (name == "api/capabilities") {
        if (query.isEmpty()) { capabilities(socket); return; }
    } else if (name == "api/history") {
        const auto ref = value(query, "ref");
        const auto view = value(query, "view");
        bool pageOk = true, limitOk = true;
        const auto page = query.hasQueryItem(QStringLiteral("page")) ? value(query, "page").toInt(&pageOk) : 1;
        const auto limit = query.hasQueryItem(QStringLiteral("limit")) ? value(query, "limit").toInt(&limitOk) : 100;
        const bool viewOk = view.isEmpty() || view == QLatin1String("all") || view == QLatin1String("continue");
        bool keysOk = true;
        for (const auto& entry : query.queryItems())
            if (entry.first != QLatin1String("ref") && entry.first != QLatin1String("page") &&
                entry.first != QLatin1String("limit") && entry.first != QLatin1String("view")) keysOk = false;
        if ((ref.isEmpty() || validRef(ref)) && pageOk && limitOk && viewOk && keysOk && page >= 1 && page <= 100000 && limit >= 1 && limit <= 500) {
            json(socket, historyLibrary(ref, page, limit, view));
            return;
        }
    } else if (name == "api/progress") {
        const auto id = value(query, "id").toLower();
        if (!playback_ || playback_->id != id || playback_->ref.isEmpty() || playback_->episode.isEmpty()) {
            failure(socket, QStringLiteral("sessionEnded"), "404 Not Found");
            return;
        }
        bool ok = false;
        const double position = value(query, "position").toDouble(&ok);
        const bool finished = value(query, "finished") == QLatin1String("1");
        const bool reset = value(query, "reset") == QLatin1String("1");
        cast::ProcessingProgress detail;
        {
            const std::lock_guard lock(playback_->detailMutex);
            detail = playback_->detail;
        }
        const auto duration = detail.sourceDurationSeconds > 0 ? detail.sourceDurationSeconds + playback_->startSeconds : 0;
        const auto produced = detail.producedUntilSeconds >= 0 ? detail.producedUntilSeconds + playback_->startSeconds : playback_->startSeconds;
        // A growing prefix does not prove the episode's length. Only a
        // successful ENDLIST can turn its produced endpoint into a duration.
        const auto completionEnd = duration > 0 ? duration : (detail.producedUntilSeconds > 0 ? produced : 0);
        if (!ok || !std::isfinite(position) || position < 0 || position > 86400 ||
            media_.mediaUrl().isEmpty() || (!reset && (position < playback_->startSeconds - .5 || position > produced + 3)) ||
            (duration > 0 && position > duration + 3) || (reset && (position != 0 || finished)) ||
            (finished && (!playback_->finished || !playback_->error.isEmpty() || !detail.endListCommitted ||
                          completionEnd <= 0 || position < completionEnd - 3))) {
            failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
            return;
        }
        const auto ref = playback_->ref;
        const auto episode = playback_->episode;
        // A retry after a lost reply acknowledges the same completion. It
        // must not move the desktop's current episode or replay the mutation.
        if (!finished || !playback_->completionRecorded) {
            WatchHistory history;
            history.setCurrent(ref, episode);
            if (reset) history.clearOffset(ref, episode);
            else if (finished) {
                history.setWatched(ref, episode, true);
                playback_->completionRecorded = true;
            } else if (position >= 30) history.setOffset(ref, episode, position, duration);
            Q_EMIT watchHistoryChanged(ref);
        }
        json(socket, {{QStringLiteral("history"), historyFor(ref)}, {QStringLiteral("episode"), episode}});
        return;
    } else if (name == "api/play") {
        play(socket, query, body);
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
        const int phase = playback_->phase.load();
        cast::ProcessingProgress detail;
        QString sourceProvider;
        {
            const std::lock_guard lock(playback_->detailMutex);
            detail = playback_->detail;
            sourceProvider = playback_->sourceProvider;
        }
        const auto percent = progress < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(progress);
        const auto stagePercent = detail.stage.isEmpty() ? percent : detail.progress < 0 ?
            QJsonValue(QJsonValue::Null) : QJsonValue(qBound(0, detail.progress, 100));
        QJsonObject producer{{QStringLiteral("stage"), detail.stage.isEmpty() ? preparationStage(phase) : detail.stage},
            {QStringLiteral("progress"), stagePercent},
            {QStringLiteral("sourceDurationSeconds"), measuredSeconds(detail.sourceDurationSeconds < 0 ? -1 :
                detail.sourceDurationSeconds + playback_->startSeconds)},
            {QStringLiteral("streamStartSeconds"), playback_->startSeconds},
            {QStringLiteral("producedUntilSeconds"), measuredSeconds(detail.producedUntilSeconds < 0 ? -1 :
                detail.producedUntilSeconds + playback_->startSeconds)},
            {QStringLiteral("processingFps"), measuredSeconds(detail.processingFps)},
            {QStringLiteral("processingSpeed"), measuredSeconds(detail.processingSpeed)},
            {QStringLiteral("bitrateKbps"), measuredSeconds(detail.bitrateKbps)},
            {QStringLiteral("sourceFetchComplete"), detail.sourceFetchComplete ? QJsonValue(*detail.sourceFetchComplete) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("processingComplete"), detail.endListCommitted}};
        json(socket, {{QStringLiteral("phase"), phase}, {QStringLiteral("progress"), percent},
            {QStringLiteral("error"), playback_->error}, {QStringLiteral("errorKey"), playback_->errorKey},
            {QStringLiteral("ready"), !media_.mediaUrl().isEmpty()}, {QStringLiteral("finished"), playback_->finished},
            {QStringLiteral("url"), media_.mediaUrl().toString()},
            {QStringLiteral("sourceProvider"), sourceProvider},
            {QStringLiteral("requestedProcessing"), cast::processingSelectionToJson(playback_->processing)},
            {QStringLiteral("requestedVideoEncoder"), cast::videoEncoderName(playback_->videoEncoder)},
            {QStringLiteral("requestedStreamEncoding"), cast::streamEncodingToJson(playback_->streamEncoding)},
            {QStringLiteral("effectiveProcessing"), detail.effectiveProcessing.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(detail.effectiveProcessing)},
            {QStringLiteral("producer"), producer}});
        return;
    }
    failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
}

void CompanionSession::setDesktopBridge(std::function<QJsonObject()> snapshot,
                                        std::function<bool(const QJsonObject&)> action) {
    desktopSnapshot_ = std::move(snapshot);
    desktopAction_ = std::move(action);
}

QJsonObject CompanionSession::desktopSnapshot() const {
    QSettings settings;
    const auto appearance = loadAppearance();
    QJsonArray enabledFeeds;
    const auto enabled = feeds::enabled(settings.value(feeds::settingsKey()).toString());
    for (const auto& feed : feeds::all()) if (enabled.contains(feed)) enabledFeeds.append(feed);
    const auto quota = client_.rateLimitState();
    QJsonObject result{{QStringLiteral("available"), bool(desktopSnapshot_ && desktopAction_)},
        {QStringLiteral("accountAvailable"), !client_.apiKey().isEmpty()},
        {QStringLiteral("accountScopeVerified"), false},
        {QStringLiteral("build"), QJsonObject{{QStringLiteral("version"), QCoreApplication::applicationVersion()},
            {QStringLiteral("revision"), QStringLiteral(MIKAI_BUILD_REVISION)},
            {QStringLiteral("stamp"), QStringLiteral(MIKAI_BUILD_STAMP)}}},
        {QStringLiteral("defaults"), QJsonObject{{QStringLiteral("language"), activeInterfaceLanguage()},
            {QStringLiteral("theme"), theme::themeId(appearance.siteTheme)},
            {QStringLiteral("titleLanguage"), theme::languageId(appearance.titleLanguage)},
            {QStringLiteral("nameLanguage"), theme::nameLanguageId(appearance.nameLanguage)},
            {QStringLiteral("preferredProvider"), settings.value(QString::fromUtf8(kPlaybackPreferredProvider)).toString()},
            {QStringLiteral("feeds"), enabledFeeds},
            {QStringLiteral("searchView"), settings.value(QString::fromUtf8(kSearchViewMode), QStringLiteral("grid")).toString()},
            {QStringLiteral("pageSize"), qBound(20, settings.value(QString::fromUtf8(kSearchPageSize), theme::kSearchResultsPerPage).toInt(), 60)}}},
        {QStringLiteral("features"), QJsonObject{{QStringLiteral("catalogue"), true}, {QStringLiteral("history"), true},
            {QStringLiteral("account"), true}, {QStringLiteral("processing"), QStringLiteral("capabilities")},
            {QStringLiteral("modelEditing"), QStringLiteral("desktop")}, {QStringLiteral("componentInstall"), QStringLiteral("desktop")},
            {QStringLiteral("compare"), QStringLiteral("desktop")}, {QStringLiteral("clipExport"), QStringLiteral("desktop")}}},
        {QStringLiteral("quota"), QJsonObject{{QStringLiteral("limit"), quota.limit},
            {QStringLiteral("remaining"), quota.remaining ? QJsonValue(*quota.remaining) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("resetIn"), quota.resetIn}, {QStringLiteral("queued"), quota.queued}, {QStringLiteral("inFlight"), quota.inFlight}}},
        {QStringLiteral("settingsSections"), QJsonArray{}}, {QStringLiteral("player"), QJsonValue(QJsonValue::Null)}};
    if (desktopSnapshot_) {
        const auto native = desktopSnapshot_();
        for (auto it = native.cbegin(); it != native.cend(); ++it) result.insert(it.key(), it.value());
    }
    return result;
}

void CompanionSession::historyAction(QTcpSocket* socket, const QByteArray& body) {
    QJsonObject request;
    if (!parseObject(body, &request) || !request.value(QStringLiteral("action")).isString()) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return;
    }
    const auto action = request.value(QStringLiteral("action")).toString();
    const auto ref = request.value(QStringLiteral("ref")).toString();
    const auto episode = request.value(QStringLiteral("episode")).toString();
    const bool episodeAction = action == QLatin1String("watched") || action == QLatin1String("reset") || action == QLatin1String("current");
    QStringList keys{QStringLiteral("action")};
    if (episodeAction || action == QLatin1String("remove-title") || action == QLatin1String("recent.remove")) keys.append(QStringLiteral("ref"));
    if (episodeAction) keys.append(QStringLiteral("episode"));
    if (action == QLatin1String("watched")) keys.append(QStringLiteral("watched"));
    if (!onlyObjectKeys(request, keys) || (keys.contains(QStringLiteral("ref")) && !validRef(ref)) ||
        (episodeAction && !validEpisode(episode)) ||
        (action == QLatin1String("watched") && !request.value(QStringLiteral("watched")).isBool())) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return;
    }
    WatchHistory history;
    if (action == QLatin1String("watched")) history.setWatched(ref, episode, request.value(QStringLiteral("watched")).toBool());
    else if (action == QLatin1String("reset")) { history.setWatched(ref, episode, false); history.clearOffset(ref, episode); }
    else if (action == QLatin1String("current")) history.setCurrent(ref, episode);
    else if (action == QLatin1String("remove-title")) history.removeTitle(ref);
    else if (action == QLatin1String("clear")) history.clear();
    else if (action == QLatin1String("recent.remove") || action == QLatin1String("recent.clear")) {
        QSettings settings;
        QJsonArray kept;
        if (action == QLatin1String("recent.remove")) {
            const auto stored = QJsonDocument::fromJson(settings.value(QString::fromUtf8(kHomeRecentTitles)).toString().toUtf8()).array();
            for (const auto& value : stored) if (value.toObject().value(QStringLiteral("ref")).toString() != ref) kept.append(value);
        }
        settings.setValue(QString::fromUtf8(kHomeRecentTitles), QString::fromUtf8(QJsonDocument(kept).toJson(QJsonDocument::Compact)));
        Q_EMIT recentTitlesChanged();
        json(socket, historyLibrary(ref));
        return;
    } else { failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return; }
    Q_EMIT watchHistoryChanged(ref);
    json(socket, historyLibrary(ref));
}

void CompanionSession::urlHistoryAction(QTcpSocket* socket, const QByteArray& body) {
    QJsonObject request;
    if (!parseObject(body, &request)) { failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return; }
    const auto action = request.value(QStringLiteral("action")).toString();
    const auto raw = request.value(QStringLiteral("url")).toString();
    const auto target = historyUrl(raw);
    if ((action != QLatin1String("clear") && action != QLatin1String("remove")) ||
        !onlyObjectKeys(request, action == QLatin1String("clear") ? QStringList{QStringLiteral("action")} :
            QStringList{QStringLiteral("action"), QStringLiteral("url")}) ||
        (action == QLatin1String("remove") && target.isEmpty())) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return;
    }
    QSettings settings;
    if (action == QLatin1String("clear")) settings.remove(QString::fromUtf8(kMediaOpenUrlHistory));
    else {
        auto values = settings.value(QString::fromUtf8(kMediaOpenUrlHistory)).toStringList();
        values.removeIf([&target](const QString& value) { return historyUrl(value) == target; });
        settings.setValue(QString::fromUtf8(kMediaOpenUrlHistory), values);
    }
    json(socket, urlHistory());
}

void CompanionSession::favouriteAction(QTcpSocket* socket, const QByteArray& body) {
    QJsonObject request;
    if (!parseObject(body, &request)) { failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return; }
    const auto action = request.value(QStringLiteral("action")).toString();
    const auto ref = request.value(QStringLiteral("ref")).toString();
    const auto provider = request.value(QStringLiteral("provider")).toString();
    const auto slug = request.value(QStringLiteral("teamSlug")).toString();
    const auto release = request.value(QStringLiteral("releaseId")).toString();
    const bool set = action == QLatin1String("set");
    if (!validRef(ref) || (!set && action != QLatin1String("clear")) ||
        !onlyObjectKeys(request, set ? QStringList{QStringLiteral("action"), QStringLiteral("ref"), QStringLiteral("provider"),
            QStringLiteral("teamSlug"), QStringLiteral("releaseId")} : QStringList{QStringLiteral("action"), QStringLiteral("ref")}) ||
        (set && (!validRef(provider) || !validRef(slug) || release.size() > 160))) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request"); return;
    }
    FavouriteTeams favourites;
    const QString canonical = favouriteRefs_.value(ref, ref);
    if (set) favourites.setFavourite(canonical, provider, slug, release);
    else favourites.clearFavourite(canonical);
    Q_EMIT favouriteTeamsChanged(canonical);
    json(socket, favouriteFor(canonical));
}

void CompanionSession::capabilities(QTcpSocket* socket) {
    if (catalogueRequests_ >= 4) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    ++catalogueRequests_;
    const QPointer<QTcpSocket> guarded(socket);
    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    connect(socket, &QTcpSocket::disconnected, socket, [cancelled] { cancelled->store(true); });
    const auto runtime = cast::processingRuntimeSnapshot();
    runner_->run([runtime, cancelled] {
        backend::WorkCancellationScope cancellation(cancelled.get());
        if (cancelled->load()) return QVariant();
        return QVariant::fromValue(cast::processingCapabilities(runtime));
    }, [this, guarded](const QVariant& result) {
        --catalogueRequests_;
        json(guarded, result.toJsonObject());
    }, [this, guarded](const backend::Failure&) {
        --catalogueRequests_;
        failure(guarded, QStringLiteral("capabilitiesFailed"), "500 Internal Server Error");
    });
}

void CompanionSession::browse(QTcpSocket* socket, const QByteArray& route, const QUrlQuery& query,
                              const QByteArray& body) {
    if (catalogueRequests_ >= 4) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    ++catalogueRequests_;
    const QPointer<QTcpSocket> guarded(socket);
    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    connect(socket, &QTcpSocket::disconnected, socket, [cancelled] { cancelled->store(true); });
    runner_->run([client = &client_, route, query, body, cancelled] {
        backend::WorkCancellationScope cancellation(cancelled.get());
        const auto result = companion::executeApiRequest(*client, route, query, body);
        if (QJsonDocument(result).toJson(QJsonDocument::Compact).size() > 4 * 1024 * 1024)
            throw backend::MikaiApiError{QStringLiteral("responseTooLarge"), QString(), 502};
        return QVariant::fromValue(result);
    }, [this, guarded, route, ref = value(query, "ref")](const QVariant& result) {
        --catalogueRequests_;
        auto object = result.toJsonObject();
        if (guarded && route == "api/title" && !object.isEmpty()) {
            Q_EMIT recentTitleLoaded(ref, object.value(QStringLiteral("title")).toString(),
                object.value(QStringLiteral("poster")).toString());
            object.insert(QStringLiteral("history"), historyFor(ref));
            const QString resolved = object.value(QStringLiteral("ref")).toString();
            const QString canonical = FavouriteTeams().canonicalize(ref, resolved,
                object.value(QStringLiteral("ids")).toObject().toVariantMap());
            if (favouriteRefs_.size() >= 512) favouriteRefs_.erase(favouriteRefs_.begin());
            favouriteRefs_.insert(ref, canonical);
            if (!resolved.isEmpty()) favouriteRefs_.insert(resolved, canonical);
            object.insert(QStringLiteral("favouriteRef"), canonical);
            object.insert(QStringLiteral("favourite"), favouriteFor(canonical).value(QStringLiteral("favourite")));
        }
        json(guarded, object);
    }, [this, guarded](const backend::Failure& error) {
        --catalogueRequests_;
        const int status = error.status >= 400 && error.status < 500 ? error.status : 502;
        const QByteArray reason = status == 400 ? "Bad Request" : status == 401 ? "Unauthorized" :
            status == 403 ? "Forbidden" : status == 404 ? "Not Found" : status == 409 ? "Conflict" :
            status == 422 ? "Unprocessable Content" : status == 429 ? "Too Many Requests" : "Bad Gateway";
        const QString code = error.code.isEmpty() ? QStringLiteral("catalogueFailed") : error.code.left(80);
        json(guarded, {{QStringLiteral("error"), code}, {QStringLiteral("status"), status},
            {QStringLiteral("message"), status < 500 ? error.message.left(600) : QString()}},
            QByteArray::number(status) + ' ' + reason);
    });
}

void CompanionSession::play(QTcpSocket* socket, const QUrlQuery& query, const QByteArray& body) {
    PlayRequest request;
    if (!parsePlayRequest(query, body, &request)) {
        failure(socket, QStringLiteral("invalidRequest"), "400 Bad Request");
        return;
    }
    pruneStoppedRequests();
    if (!request.requestId.isEmpty() && stoppedRequests_.contains(request.requestId)) {
        failure(socket, QStringLiteral("sessionEnded"), "410 Gone");
        return;
    }
    // Compare the immutable accepted request before reading today's mutable
    // native catalogue. Recovery must not reinterpret an accepted pipeline after
    // its profile/settings changed or repeat work after a lost HTTP response.
    if (!request.requestId.isEmpty() && playback_ && request.requestId == playback_->id) {
        if (request.canonical != playback_->selection) {
            failure(socket, QStringLiteral("requestConflict"), "409 Conflict");
            return;
        }
        json(socket, {{QStringLiteral("id"), playback_->id}}, "202 Accepted");
        return;
    }
    if (!request.requestId.isEmpty() && stoppedRequests_.size() >= kStoppedRequestLimit) {
        failure(socket, QStringLiteral("busy"), "503 Service Unavailable");
        return;
    }
    if (playback_ && playback_->error.isEmpty() && request.previous != playback_->id) {
        failure(socket, QStringLiteral("busy"), "409 Conflict");
        return;
    }
    if (playbackRequests_ >= 2) {
        // Foreign owners were rejected above. A stopped or failed job can also
        // leave retiring workers here; let the new owner retry until they drain.
        failure(socket, QStringLiteral("retiring"), "409 Conflict");
        return;
    }
    if (request.startSeconds > 0 && playback_ && request.previous == playback_->id &&
        request.directUrl.isEmpty() && !request.ref.isEmpty() &&
        playback_->ref == request.ref && playback_->episode == request.episode) {
        const std::lock_guard lock(playback_->detailMutex);
        const double remaining = playback_->detail.sourceDurationSeconds;
        if (remaining > 0 && request.startSeconds >= remaining + playback_->startSeconds) {
            failure(socket, QStringLiteral("seekOutOfRange"), "400 Bad Request");
            return;
        }
    }
    auto job = std::make_shared<Playback>(request);
    if (!job->files.isValid()) {
        failure(socket, QStringLiteral("storageFailed"), "500 Internal Server Error");
        return;
    }
    const auto runtime = cast::processingRuntimeSnapshot();
    stopPlayback();
    playback_ = job;
    job->title = request.directUrl.isEmpty() ? tr("Episode %1").arg(request.episode) : tr("Mikai Web video");
    poll_.start();

    const auto client = &client_;
    ++playbackRequests_;
    const auto producerGate = producerGate_;
    runner_->runTransfer([client, job, request, runtime, producerGate] {
        const auto stopped = [job] { return job->cancelled.load(); };
        const auto resultObject = [](const QString& path, const QString& error, const QString& key = QString()) {
            return QVariant::fromValue(QJsonObject{{QStringLiteral("path"), path},
                {QStringLiteral("error"), backend::redactDiagnostic(error)}, {QStringLiteral("errorKey"), key}});
        };
        backend::WorkCancellationScope cancellation(&job->cancelled);
        // Replacement must not instantiate a second decoder/TRT context while
        // the canceled job is still retiring its process tree. The mutex lives
        // across listener stop/restart, and the waiting job is cancelable.
        std::unique_lock gate(*producerGate, std::defer_lock);
        while (!gate.try_lock()) {
            if (stopped()) return QVariant();
            QThread::msleep(20);
        }
        if (stopped()) return QVariant();
        std::shared_ptr<const mplayer::native::AnimeJanaiConfig> acceptedConfig;
        if (request.version2) {
            QString reasonKey, reason;
            if (!cast::validateProcessingSelection(request.processing, runtime, &reasonKey, &reason, &acceptedConfig))
                return resultObject({}, reason, reasonKey);
        }
        QString input = request.directUrl;
        QString resolvedProvider;
        if (input.isEmpty()) {
            const auto player = client->getPlayer(request.ref);
            for (const auto& release : player.releases) {
                if (release.id != request.releaseId) continue;
                input = streamFor(release, request.episode, request.height, request.provider, resolvedProvider);
                break;
            }
        }
        if (stopped()) return QVariant();
        if (input.isEmpty()) return resultObject({}, tr("No playable source was found for this release."), QStringLiteral("sourceUnavailable"));
        {
            const std::lock_guard lock(job->detailMutex);
            job->sourceProvider = resolvedProvider;
        }
        cast::Source source;
        source.url = input;
        source.position = request.startSeconds;
        source.cataloguePreset = request.legacyPreset;
        source.processing = request.processing;
        source.videoEncoder = request.videoEncoder;
        source.streamEncoding = request.streamEncoding;
        source.processingRuntime = runtime;
        source.processingConfig = std::move(acceptedConfig);
        source.progressDetail = [job](const cast::ProcessingProgress& detail) {
            if (job->cancelled.load()) return;
            const std::lock_guard lock(job->detailMutex);
            job->detail = detail;
        };
        const auto result = cast::prepareMedia(source,
            job->processed ? cast::VideoMode::AnimeJanai : cast::VideoMode::Compatible,
            job->files.path(), job->cancelled, [job](cast::PreparationPhase phase, int progress) {
                job->progress.store(progress < 0 ? -1 : qBound(0, progress, 100));
                job->phase.store(static_cast<int>(phase));
            });
        return resultObject(result.path, result.error, result.errorKey);
    }, [this, job](const QVariant& result) {
        --playbackRequests_;
        if (playback_ != job) return;
        poll_.stop();
        job->finished = true;
        const auto fields = result.toJsonObject();
        const auto path = fields.value(QStringLiteral("path")).toString();
        bool confirmed = !job->processed;
        {
            const std::lock_guard lock(job->detailMutex);
            confirmed = confirmed || job->detail.processingConfirmed;
        }
        if (!path.isEmpty() && confirmed) {
            job->progress.store(100);
            if (media_.mediaUrl().isEmpty()) publish(path);
        } else {
            media_.stop();
            job->error = fields.value(QStringLiteral("error")).toString();
            job->errorKey = fields.value(QStringLiteral("errorKey")).toString();
            if (job->error.isEmpty()) job->error = tr("The selected video could not be prepared.");
            if (job->errorKey.isEmpty()) job->errorKey = QStringLiteral("processingFailed");
        }
    }, [this, job](const backend::Failure&) {
        --playbackRequests_;
        if (playback_ != job) return;
        poll_.stop();
        media_.stop();
        job->finished = true;
        job->errorKey = QStringLiteral("processingFailed");
        job->error = tr("The selected video could not be prepared.");
    });
    // The producer retains the complete signed URL in its immutable request.
    // Shared history follows the desktop's credential-free display policy.
    if (!request.directUrl.isEmpty()) rememberUrl(request.directUrl);
    json(socket, {{QStringLiteral("id"), job->id}}, "202 Accepted");
}

void CompanionSession::publish(const QString& path) {
    QString error;
    if (!media_.start(server_.serverAddress(), path, &error, playback_->title)) {
        playback_->error = tr("Could not open the prepared video on this network.");
        playback_->errorKey = QStringLiteral("streamFailed");
        playback_->cancelled.store(true);
        poll_.stop();
    }
}

} // namespace mikai::app
