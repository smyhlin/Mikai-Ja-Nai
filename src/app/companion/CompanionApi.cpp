#include "CompanionApi.hpp"

#include <backend/Cancellation.hpp>
#include <backend/Errors.hpp>
#include <backend/MikaiClient.hpp>
#include <backend/Models.hpp>
#include "support/Labels.hpp"
#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QTextDocument>
#include <QUrl>
#include <cmath>
#include <limits>

namespace mikai::app::companion {
namespace {

[[noreturn]] void invalid() {
    throw backend::MikaiApiError{QStringLiteral("invalidRequest"),
        QStringLiteral("The request does not match this operation."), 400};
}

QString text(const QUrlQuery& query, const char* key) {
    QString raw = query.queryItemValue(QString::fromLatin1(key), QUrl::FullyEncoded);
    raw.replace(QLatin1Char('+'), QStringLiteral("%20"));
    return QUrl::fromPercentEncoding(raw.toUtf8()).trimmed();
}

bool validRef(const QString& value) {
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9_~.:-]{0,127}\\z"));
    return pattern.match(value).hasMatch();
}

QString required(const QUrlQuery& query, const char* key) {
    const auto result = text(query, key);
    if (!validRef(result)) invalid();
    return result;
}

bool onlyKeys(const QJsonObject& object, const QStringList& keys) {
    for (auto it = object.cbegin(); it != object.cend(); ++it)
        if (!keys.contains(it.key())) return false;
    return true;
}

void queryKeys(const QUrlQuery& query, const QStringList& allowed) {
    QSet<QString> seen;
    static const QSet<QString> lists{QStringLiteral("genres"), QStringLiteral("genresExclude"),
        QStringLiteral("tags"), QStringLiteral("tagsExclude"), QStringLiteral("seasons"),
        QStringLiteral("formats"), QStringLiteral("statuses"), QStringLiteral("studios"),
        QStringLiteral("teams"), QStringLiteral("years"), QStringLiteral("licenseHolders"),
        QStringLiteral("licensePlatforms"), QStringLiteral("licensedBy"), QStringLiteral("refs")};
    const auto entries = query.queryItems(QUrl::FullyDecoded);
    if (entries.size() > 100) invalid();
    for (const auto& entry : entries) {
        if (!allowed.contains(entry.first) || entry.second.size() > 2048 ||
            (seen.contains(entry.first) && !lists.contains(entry.first))) invalid();
        seen.insert(entry.first);
    }
}

QStringList list(const QUrlQuery& query, const char* name, int limit = 40) {
    QStringList result;
    for (const auto& raw : query.allQueryItemValues(QString::fromLatin1(name), QUrl::FullyDecoded)) {
        for (const auto& item : raw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const auto value = item.trimmed();
            if (value.isEmpty() || value.size() > 128 || value.contains(QChar::Null)) invalid();
            if (!result.contains(value)) result.append(value);
            if (result.size() > limit) invalid();
        }
    }
    return result;
}

int integer(const QUrlQuery& query, const char* key, int fallback, int minimum, int maximum) {
    if (!query.hasQueryItem(QString::fromLatin1(key))) return fallback;
    bool ok = false;
    const auto result = text(query, key).toInt(&ok);
    if (!ok || result < minimum || result > maximum) invalid();
    return result;
}

std::optional<bool> boolean(const QUrlQuery& query, const char* name) {
    if (!query.hasQueryItem(QString::fromLatin1(name))) return {};
    const auto value = text(query, name);
    if (value == QLatin1String("true") || value == QLatin1String("1")) return true;
    if (value == QLatin1String("false") || value == QLatin1String("0")) return false;
    invalid();
}

QString safeUrl(const QString& candidate, bool image = false) {
    const QUrl url(candidate, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != QLatin1String("https") && (image || url.scheme() != QLatin1String("http")))) return {};
    return url.toString(QUrl::FullyEncoded);
}

QString artwork(const backend::PosterSet& poster) {
    for (const auto* image : {&poster.medium, &poster.big, &poster.small})
        for (const auto* candidate : {&image->webp, &image->jpg})
            if (const auto url = safeUrl(*candidate, true); !url.isEmpty()) return url;
    return {};
}

QJsonObject titles(const backend::Titles& value) {
    return {{QStringLiteral("ua"), value.ua}, {QStringLiteral("english"), value.english},
        {QStringLiteral("original"), value.original}};
}

QString titleName(const backend::Titles& value) {
    if (!value.ua.isEmpty()) return value.ua;
    return !value.english.isEmpty() ? value.english : value.original;
}

QJsonObject baseItem(const QString& ref, const backend::Titles& names, const backend::PosterSet& poster) {
    return {{QStringLiteral("ref"), ref}, {QStringLiteral("title"), titleName(names)},
        {QStringLiteral("original"), names.original}, {QStringLiteral("titles"), titles(names)},
        {QStringLiteral("poster"), artwork(poster)}};
}

template <typename T> QJsonValue optional(const std::optional<T>& value) {
    return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonObject summary(const backend::AnimeSummary& value) {
    auto result = baseItem(value.ref, value.titles, value.poster);
    result.insert(QStringLiteral("year"), optional(value.year));
    result.insert(QStringLiteral("format"), value.format);
    result.insert(QStringLiteral("status"), value.status);
    result.insert(QStringLiteral("episodes"), optional(value.episodes));
    return result;
}

QJsonObject team(const backend::Team& value) {
    return {{QStringLiteral("id"), value.id}, {QStringLiteral("slug"), value.slug},
        {QStringLiteral("name"), value.name}};
}

QJsonObject teamProfile(const backend::TeamProfile& value) {
    auto result = team(value.team);
    QJsonObject links;
    for (auto it = value.links.cbegin(); it != value.links.cend(); ++it)
        if (const auto url = safeUrl(it.value()); !url.isEmpty()) links.insert(it.key(), url);
    result.insert(QStringLiteral("ref"), value.team.slug.isEmpty() ? QString::number(value.team.id) : value.team.slug);
    result.insert(QStringLiteral("description"), value.description.left(12000));
    result.insert(QStringLiteral("birthday"), value.birthday);
    result.insert(QStringLiteral("poster"), artwork(value.avatar));
    result.insert(QStringLiteral("avatar"), artwork(value.avatar));
    result.insert(QStringLiteral("links"), links);
    result.insert(QStringLiteral("hasVoice"), value.has_voice);
    result.insert(QStringLiteral("hasSubs"), value.has_subs);
    result.insert(QStringLiteral("animeCount"), value.anime_count);
    result.insert(QStringLiteral("viewsTotal"), value.views_total);
    result.insert(QStringLiteral("viewsLast30Days"), value.views_last_30_days);
    return result;
}

QJsonArray tags(const QVector<backend::GenreTag>& values) {
    QJsonArray result;
    for (const auto& value : values)
        result.append(QJsonObject{{QStringLiteral("name"), value.name}, {QStringLiteral("ua"), value.ua}});
    return result;
}

QJsonObject poster(const backend::UaPoster& value) {
    return {{QStringLiteral("id"), value.id}, {QStringLiteral("selected"), value.is_selected},
        {QStringLiteral("author"), value.author}, {QStringLiteral("poster"), artwork(value.images)},
        {QStringLiteral("team"), value.team ? QJsonValue(team(*value.team)) : QJsonValue(QJsonValue::Null)}};
}

QJsonObject pagination(QJsonArray items, int page, std::optional<int> pages, std::optional<int> total) {
    return {{QStringLiteral("items"), items}, {QStringLiteral("page"), page},
        {QStringLiteral("pages"), qBound(1, pages.value_or(page), 100)}, {QStringLiteral("total"), optional(total)}};
}

QJsonObject searchResult(const backend::SearchResult& result, int page) {
    QJsonArray items;
    for (const auto& value : result.items) if (validRef(value.ref)) items.append(summary(value));
    return pagination(items, result.page.value_or(page), result.pages, result.total);
}

QJsonObject detail(const backend::AnimeDetail& value) {
    const auto* cover = backend::coverPoster(value);
    auto result = baseItem(value.ref, value.titles, cover ? cover->images : value.poster);
    QJsonObject ids, lists, episodeTypes;
    for (auto it = value.ids.cbegin(); it != value.ids.cend(); ++it) ids.insert(it.key(), QJsonValue::fromVariant(it.value()));
    for (auto it = value.lists.cbegin(); it != value.lists.cend(); ++it) lists.insert(it.key(), it.value());
    for (auto it = value.episode_types.cbegin(); it != value.episode_types.cend(); ++it) {
        QJsonArray ranges;
        for (const auto& range : it.value()) ranges.append(QJsonObject{{QStringLiteral("from"), range.from}, {QStringLiteral("to"), range.to}});
        episodeTypes.insert(it.key(), ranges);
    }
    result.insert(QStringLiteral("url"), safeUrl(value.url));
    result.insert(QStringLiteral("ids"), ids);
    result.insert(QStringLiteral("description"), value.description.left(12000));
    result.insert(QStringLiteral("format"), value.format);
    result.insert(QStringLiteral("status"), value.status);
    result.insert(QStringLiteral("startDate"), value.start_date);
    result.insert(QStringLiteral("source"), value.source);
    result.insert(QStringLiteral("studio"), value.studio);
    result.insert(QStringLiteral("country"), value.country);
    result.insert(QStringLiteral("ageRating"), value.age_rating);
    result.insert(QStringLiteral("views"), value.views);
    result.insert(QStringLiteral("lists"), lists);
    result.insert(QStringLiteral("episodes"), QJsonObject{{QStringLiteral("total"), optional(value.episodes.total)},
        {QStringLiteral("aired"), value.episodes.aired}, {QStringLiteral("localized"), value.episodes.localized},
        {QStringLiteral("durationMin"), optional(value.episodes.duration_min)}});
    result.insert(QStringLiteral("scores"), QJsonObject{{QStringLiteral("mikai"), optional(value.scores.mikai)},
        {QStringLiteral("mikaiCount"), value.scores.mikai_count}, {QStringLiteral("mal"), optional(value.scores.mal)},
        {QStringLiteral("malCount"), value.scores.mal_count}, {QStringLiteral("hikka"), optional(value.scores.hikka)},
        {QStringLiteral("hikkaCount"), value.scores.hikka_count}});
    result.insert(QStringLiteral("genres"), tags(value.genres));
    result.insert(QStringLiteral("tags"), tags(value.tags));
    result.insert(QStringLiteral("episodeTypes"), episodeTypes);
    result.insert(QStringLiteral("nextEpisode"), value.next_episode ? QJsonValue(QJsonObject{
        {QStringLiteral("episode"), QJsonValue::fromVariant(value.next_episode->episode)},
        {QStringLiteral("airing"), value.next_episode->airing}}) : QJsonValue(QJsonValue::Null));
    result.insert(QStringLiteral("licensed"), value.licensed);
    result.insert(QStringLiteral("license"), value.license);
    QJsonArray relations, similar, posters, links;
    for (const auto& relation : value.relations) relations.append(QJsonObject{{QStringLiteral("kind"), relation.kind},
        {QStringLiteral("anime"), summary(relation.anime)}});
    for (const auto& anime : value.similar) similar.append(summary(anime));
    for (const auto& entry : value.ua_posters) posters.append(poster(entry));
    for (const auto& link : backend::externalLinks(value)) {
        const auto url = safeUrl(link.second);
        if (!url.isEmpty()) links.append(QJsonObject{{QStringLiteral("label"), link.first}, {QStringLiteral("url"), url}});
    }
    result.insert(QStringLiteral("relations"), relations);
    result.insert(QStringLiteral("similar"), similar);
    result.insert(QStringLiteral("posters"), posters);
    result.insert(QStringLiteral("externalLinks"), links);
    return result;
}

QJsonArray releases(const QVector<backend::Release>& values) {
    QJsonArray result;
    for (const auto& release : values) {
        QJsonArray teams, episodes;
        QStringList names, providers;
        for (const auto& entry : release.teams) { teams.append(team(entry)); names.append(entry.name); }
        for (const auto& episode : release.episodes) {
            const bool hasIdentity = !labels::variant(episode.number).trimmed().isEmpty()
                                     || !episode.label.trimmed().isEmpty();
            const QString id = hasIdentity ? labels::episodeIdentifier(episode) : QString();
            if (episode.sources.isEmpty() || id.isEmpty()) continue;
            QStringList sources;
            for (const auto& source : episode.sources) {
                if (!sources.contains(source.provider)) sources.append(source.provider);
                if (!providers.contains(source.provider)) providers.append(source.provider);
            }
            episodes.append(QJsonObject{{QStringLiteral("number"), id},
                {QStringLiteral("label"), episode.label}, {QStringLiteral("kind"), episode.kind},
                {QStringLiteral("providers"), QJsonArray::fromStringList(sources)}});
        }
        if (episodes.isEmpty()) continue;
        result.append(QJsonObject{{QStringLiteral("id"), release.id}, {QStringLiteral("name"), names.join(QStringLiteral(" / "))},
            {QStringLiteral("kind"), release.kind}, {QStringLiteral("teams"), teams},
            {QStringLiteral("isCollab"), release.is_collab}, {QStringLiteral("episodesCount"), optional(release.episodes_count)},
            {QStringLiteral("providers"), QJsonArray::fromStringList(providers)}, {QStringLiteral("episodes"), episodes}});
    }
    return result;
}

// These endpoints never return credentials. Still discard credential-shaped
// fields from an upstream addition instead of accidentally widening the LAN API.
QJsonValue safeData(const QJsonValue& value, int depth = 0) {
    if (depth > 16) return QJsonValue(QJsonValue::Null);
    if (value.isArray()) {
        QJsonArray result;
        for (const auto& item : value.toArray()) result.append(safeData(item, depth + 1));
        return result;
    }
    if (value.isObject()) {
        QJsonObject result;
        const auto object = value.toObject();
        for (auto it = object.cbegin(); it != object.cend(); ++it) {
            const auto key = it.key().toLower();
            if (key == QLatin1String("apikey") || key == QLatin1String("api_key") || key == QLatin1String("key") ||
                key == QLatin1String("token") || key == QLatin1String("accesstoken") || key == QLatin1String("refreshtoken") ||
                key == QLatin1String("authorization") || key == QLatin1String("password") ||
                key == QLatin1String("devicecode") || key == QLatin1String("clientsecret")) continue;
            result.insert(it.key(), safeData(it.value(), depth + 1));
        }
        return result;
    }
    return value;
}

QJsonObject wrap(const QJsonValue& source, int defaultPage = 1) {
    QJsonObject envelope;
    QJsonValue result = source;
    if (source.isObject()) {
        const auto object = source.toObject();
        if (object.contains(QStringLiteral("ok"))) {
            if (!object.value(QStringLiteral("ok")).toBool()) invalid();
            envelope = object;
            result = object.contains(QStringLiteral("result")) ? object.value(QStringLiteral("result")) : QJsonValue(QJsonObject());
        }
    }
    if (!result.isArray() && !result.isObject())
        throw backend::MikaiApiError{QStringLiteral("apiShape"), QStringLiteral("The service returned an unexpected response."), 502};
    result = safeData(result);
    QJsonObject response{{QStringLiteral("result"), result}};
    if (result.isArray()) {
        response.insert(QStringLiteral("items"), result);
        response.insert(QStringLiteral("page"), envelope.value(QStringLiteral("page")).toInt(defaultPage));
        response.insert(QStringLiteral("pages"), qBound(1, envelope.value(QStringLiteral("pages")).toInt(defaultPage), 100));
        response.insert(QStringLiteral("total"), envelope.value(QStringLiteral("total")));
    }
    return response;
}

backend::AnimeQuery animeQuery(const QUrlQuery& query) {
    queryKeys(query, {QStringLiteral("q"), QStringLiteral("page"), QStringLiteral("limit"), QStringLiteral("genres"),
        QStringLiteral("genresExclude"), QStringLiteral("genresMatch"), QStringLiteral("tags"), QStringLiteral("tagsExclude"),
        QStringLiteral("tagsMatch"), QStringLiteral("years"), QStringLiteral("yearFrom"), QStringLiteral("yearTo"),
        QStringLiteral("seasons"), QStringLiteral("formats"), QStringLiteral("statuses"), QStringLiteral("studios"),
        QStringLiteral("teams"), QStringLiteral("licensed"), QStringLiteral("licenseHolders"), QStringLiteral("licensePlatforms"),
        QStringLiteral("sort"), QStringLiteral("order"), QStringLiteral("hasUaLicense"), QStringLiteral("hasUaManga"),
        QStringLiteral("hasUaDub"), QStringLiteral("hasUaSubs"), QStringLiteral("licensedBy"), QStringLiteral("licensesMatch")});
    backend::AnimeQuery result;
    result.search = text(query, "q");
    if (result.search.size() > 120) invalid();
    result.page = integer(query, "page", 1, 1, 100);
    result.limit = integer(query, "limit", 20, 1, 60);
    result.genres = list(query, "genres"); result.genres_exclude = list(query, "genresExclude");
    result.tags = list(query, "tags"); result.tags_exclude = list(query, "tagsExclude");
    result.seasons = list(query, "seasons"); result.formats = list(query, "formats");
    result.statuses = list(query, "statuses"); result.studios = list(query, "studios");
    result.license_holders = list(query, "licenseHolders");
    const auto licensedBy = list(query, "licensedBy");
    if (!licensedBy.isEmpty() && !result.license_holders.isEmpty() && licensedBy != result.license_holders) invalid();
    if (!licensedBy.isEmpty()) result.license_holders = licensedBy;
    result.license_platforms = list(query, "licensePlatforms");
    if (!result.license_platforms.isEmpty())
        throw backend::MikaiApiError{QStringLiteral("featureUnavailable"), QStringLiteral("Licence platform filters are not supported by the service."), 422};
    for (const auto& raw : list(query, "years")) { bool ok = false; const int value = raw.toInt(&ok); if (!ok || value < 1900 || value > 2200) invalid(); result.years.append(value); }
    for (const auto& raw : list(query, "teams")) { bool ok = false; const auto value = raw.toLongLong(&ok); if (!ok || value < 1) invalid(); result.teams.append(value); }
    if (query.hasQueryItem(QStringLiteral("yearFrom"))) result.year_from = integer(query, "yearFrom", 0, 1900, 2200);
    if (query.hasQueryItem(QStringLiteral("yearTo"))) result.year_to = integer(query, "yearTo", 0, 1900, 2200);
    if (result.year_from && result.year_to && *result.year_from > *result.year_to) invalid();
    result.licensed = boolean(query, "licensed");
    const auto hasUaLicense = boolean(query, "hasUaLicense");
    if (result.licensed && hasUaLicense && result.licensed != hasUaLicense) invalid();
    if (hasUaLicense) result.licensed = hasUaLicense;
    result.has_ua_manga = boolean(query, "hasUaManga");
    result.has_ua_dub = boolean(query, "hasUaDub");
    result.has_ua_subs = boolean(query, "hasUaSubs");
    if (query.hasQueryItem(QStringLiteral("licensesMatch"))) {
        result.licenses_match = text(query, "licensesMatch");
        if (result.licenses_match != QLatin1String("any") && result.licenses_match != QLatin1String("exact")) invalid();
    }
    for (const auto* name : {"genresMatch", "tagsMatch"}) {
        const auto mode = text(query, name);
        if (!mode.isEmpty() && mode != QLatin1String("all") && mode != QLatin1String("any")) invalid();
        if (name[0] == 'g' && !mode.isEmpty()) result.genres_match = mode;
        if (name[0] == 't' && !mode.isEmpty()) result.tags_match = mode;
    }
    const auto sort = text(query, "sort");
    const auto order = text(query, "order");
    if (sort.size() > 40 || (!order.isEmpty() && order != QLatin1String("asc") && order != QLatin1String("desc"))) invalid();
    if (!sort.isEmpty()) result.sort = sort;
    result.order = order;
    return result;
}

bool stringField(const QJsonObject& object, const char* key, int maximum, bool nonempty = false) {
    const auto name = QString::fromLatin1(key);
    if (!object.contains(name)) return !nonempty;
    const auto value = object.value(name);
    return value.isString() && value.toString().size() <= maximum &&
        (!nonempty || !value.toString().trimmed().isEmpty()) && !value.toString().contains(QChar::Null);
}

bool numberField(const QJsonObject& object, const char* key, double minimum, double maximum, bool integral = true) {
    const auto name = QString::fromLatin1(key);
    if (!object.contains(name)) return true;
    const auto value = object.value(name);
    const double number = value.toDouble(std::numeric_limits<double>::quiet_NaN());
    return value.isDouble() && std::isfinite(number) && number >= minimum && number <= maximum &&
        (!integral || std::floor(number) == number);
}

bool enumField(const QJsonObject& object, const char* key, const QStringList& allowed, bool required = false) {
    const auto name = QString::fromLatin1(key);
    if (!object.contains(name)) return !required;
    return object.value(name).isString() && allowed.contains(object.value(name).toString());
}

bool boolField(const QJsonObject& object, const char* key) {
    const auto name = QString::fromLatin1(key);
    return !object.contains(name) || object.value(name).isBool();
}

bool intArray(const QJsonValue& value, int maximum) {
    if (!value.isArray() || value.toArray().isEmpty() || value.toArray().size() > maximum) return false;
    QSet<qint64> seen;
    for (const auto& entry : value.toArray()) {
        const auto number = entry.toDouble(-1);
        if (!entry.isDouble() || number < 1 || number > 9007199254740991.0 || std::floor(number) != number || seen.contains(qint64(number))) return false;
        seen.insert(qint64(number));
    }
    return true;
}

QJsonObject accountAction(backend::MikaiClient& client, const QByteArray& body) {
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) invalid();
    const auto request = document.object();
    if (!onlyKeys(request, {QStringLiteral("action"), QStringLiteral("ref"), QStringLiteral("id"), QStringLiteral("payload")}) ||
        !stringField(request, "action", 40, true) || !stringField(request, "ref", 128) || !stringField(request, "id", 128) ||
        (request.contains(QStringLiteral("payload")) && !request.value(QStringLiteral("payload")).isObject())) invalid();
    const auto action = request.value(QStringLiteral("action")).toString();
    const auto ref = request.value(QStringLiteral("ref")).toString();
    const auto id = request.value(QStringLiteral("id")).toString();
    const auto payload = request.value(QStringLiteral("payload")).toObject();
    if (action.startsWith(QLatin1String("list.")) || action.startsWith(QLatin1String("rewatch.")) ||
        action.startsWith(QLatin1String("subscription.")) || action == QLatin1String("collection.add") ||
        action == QLatin1String("collection.remove")) { if (!validRef(ref)) invalid(); }
    if (action.startsWith(QLatin1String("collection.")) && action != QLatin1String("collection.create")) {
        static const QRegularExpression numeric(QStringLiteral("\\A[1-9][0-9]{0,15}\\z"));
        if (!numeric.match(id).hasMatch()) invalid();
    }
    if (action == QLatin1String("list.put")) {
        if (payload.isEmpty() || !onlyKeys(payload, {QStringLiteral("status"), QStringLiteral("episodes"), QStringLiteral("score"),
            QStringLiteral("note"), QStringLiteral("rewatches"), QStringLiteral("startedAt"), QStringLiteral("finishedAt")}) ||
            !enumField(payload, "status", {QStringLiteral("planned"), QStringLiteral("watching"), QStringLiteral("completed"), QStringLiteral("paused"), QStringLiteral("dropped")}) ||
            !numberField(payload, "episodes", 0, 1000000) || !numberField(payload, "rewatches", 0, 100000) ||
            !stringField(payload, "note", 10000)) invalid();
        if (payload.contains(QStringLiteral("score")) && !payload.value(QStringLiteral("score")).isNull() &&
            !numberField(payload, "score", .5, 10, false)) invalid();
        for (const auto* key : {"startedAt", "finishedAt"}) if (payload.contains(QString::fromLatin1(key))) {
            const auto value = payload.value(QString::fromLatin1(key));
            if (!value.isString() || !QDate::fromString(value.toString(), Qt::ISODate).isValid() || value.toString().size() != 10) invalid();
        }
        return wrap(client.putMyListEntry(ref, payload));
    }
    if (action == QLatin1String("subscription.put")) {
        if (!onlyKeys(payload, {QStringLiteral("kind"), QStringLiteral("allTeams"), QStringLiteral("teams")}) ||
            !enumField(payload, "kind", {QStringLiteral("all"), QStringLiteral("voice"), QStringLiteral("sub"), QStringLiteral("none")}, true) || !boolField(payload, "allTeams")) invalid();
        if (payload.contains(QStringLiteral("teams"))) {
            if (!payload.value(QStringLiteral("teams")).isArray() || payload.value(QStringLiteral("teams")).toArray().size() > 50) invalid();
            for (const auto& entry : payload.value(QStringLiteral("teams")).toArray()) if (!entry.isString() || !validRef(entry.toString())) invalid();
        }
        return wrap(client.putMySubscription(ref, payload));
    }
    if (action == QLatin1String("notifications.read")) {
        if (!onlyKeys(payload, {QStringLiteral("ids"), QStringLiteral("all")}) ||
            !((payload.size() == 1 && payload.value(QStringLiteral("all")).isBool() && payload.value(QStringLiteral("all")).toBool()) ||
              (payload.size() == 1 && intArray(payload.value(QStringLiteral("ids")), 100)))) invalid();
        return wrap(client.markMyNotificationsRead(payload));
    }
    if (action == QLatin1String("collection.create") || action == QLatin1String("collection.update")) {
        auto allowed = QStringList{QStringLiteral("name"), QStringLiteral("description"), QStringLiteral("icon"), QStringLiteral("visibility"), QStringLiteral("linkEnabled"), QStringLiteral("spoiler")};
        const bool create = action == QLatin1String("collection.create");
        if (create) allowed.append(QStringLiteral("anime"));
        if (payload.isEmpty() || !onlyKeys(payload, allowed) || !stringField(payload, "name", 80, create) ||
            !stringField(payload, "description", 500) || !stringField(payload, "icon", 80) || !stringField(payload, "anime", 128) ||
            !enumField(payload, "visibility", {QStringLiteral("public"), QStringLiteral("friends"), QStringLiteral("private")}) ||
            !boolField(payload, "linkEnabled") || !boolField(payload, "spoiler")) invalid();
        if (payload.contains(QStringLiteral("anime")) && !validRef(payload.value(QStringLiteral("anime")).toString())) invalid();
        return wrap(create ? client.createMyCollection(payload) : client.updateMyCollection(id, payload));
    }
    if (action == QLatin1String("collection.add")) {
        if (!onlyKeys(payload, {QStringLiteral("note"), QStringLiteral("position")}) ||
            !stringField(payload, "note", 300) || !numberField(payload, "position", 0, 1000000)) invalid();
        return wrap(client.addAnimeToMyCollection(id, ref, payload));
    }
    if (action == QLatin1String("collection.reorder")) {
        if (payload.size() != 1 || !intArray(payload.value(QStringLiteral("animeIds")), 500)) invalid();
        return wrap(client.reorderMyCollection(id, payload));
    }
    if (!payload.isEmpty()) invalid();
    if (action == QLatin1String("list.delete")) return wrap(client.deleteMyListEntry(ref));
    if (action == QLatin1String("rewatch.start")) return wrap(client.addMyListRewatch(ref));
    if (action == QLatin1String("rewatch.cancel")) return wrap(client.deleteMyListRewatch(ref));
    if (action == QLatin1String("subscription.delete")) return wrap(client.deleteMySubscription(ref));
    if (action == QLatin1String("collection.delete")) return wrap(client.deleteMyCollection(id));
    if (action == QLatin1String("collection.remove")) return wrap(client.removeAnimeFromMyCollection(id, ref));
    invalid();
}

} // namespace

bool handlesApiRoute(const QByteArray& route) {
    static const QSet<QByteArray> routes{"api/search", "api/title", "api/metadata", "api/popular", "api/ongoing",
        "api/updates", "api/schedule", "api/random", "api/teams", "api/team", "api/team-anime", "api/characters",
        "api/character", "api/character-anime", "api/character-voices", "api/people", "api/person", "api/person-anime",
        "api/person-voices", "api/person-staff", "api/collections", "api/collection", "api/collection-anime",
        "api/collection-comments", "api/user-collections", "api/anime-characters", "api/anime-staff", "api/anime-comments",
        "api/comments", "api/comment-replies", "api/blog", "api/blog-post", "api/blog-comments", "api/blog-tags",
        "api/licenses", "api/license-holders", "api/posters", "api/anime-posters", "api/translit-systems", "api/transliterate",
        "api/account", "api/account-action", "api/batch", "api/resolve", "api/health"};
    return routes.contains(route);
}

QJsonObject executeApiRequest(backend::MikaiClient& client, const QByteArray& route,
                             const QUrlQuery& query, const QByteArray& body) {
    if (!handlesApiRoute(route)) invalid();
    if (backend::WorkCancellationScope::cancellationRequested())
        throw backend::MikaiApiError{QStringLiteral("cancelled"), QString(), 0};
    if (route == "api/account-action") { if (!query.isEmpty()) invalid(); return accountAction(client, body); }
    if (!body.isEmpty()) invalid();
    if (route == "api/search") {
        const auto request = animeQuery(query);
        bool defaultBrowse = request.search.isEmpty();
        for (const auto& entry : query.queryItems())
            if (entry.first != QLatin1String("q") && entry.first != QLatin1String("page") && entry.first != QLatin1String("limit")) defaultBrowse = false;
        return searchResult(defaultBrowse ? client.browsePopular(request.page, request.limit) : client.search(request), request.page);
    }
    // Only this fixed parameter vocabulary reaches fixed client operations.
    queryKeys(query, {QStringLiteral("q"), QStringLiteral("page"), QStringLiteral("limit"), QStringLiteral("ref"),
        QStringLiteral("id"), QStringLiteral("sort"), QStringLiteral("order"), QStringLiteral("since"), QStringLiteral("genres"),
        QStringLiteral("formats"), QStringLiteral("haveVoice"), QStringLiteral("haveSubs"), QStringLiteral("username"),
        QStringLiteral("type"), QStringLiteral("tag"), QStringLiteral("slug"), QStringLiteral("holder"), QStringLiteral("platform"),
        QStringLiteral("author"), QStringLiteral("team"), QStringLiteral("text"), QStringLiteral("system"), QStringLiteral("section"),
        QStringLiteral("status"), QStringLiteral("unread"), QStringLiteral("refs"), QStringLiteral("lang"), QStringLiteral("mode")});
    const int page = integer(query, "page", 1, 1, 100);
    const int limit = integer(query, "limit", 20, 1, 60);
    const auto search = text(query, "q"), sort = text(query, "sort"), order = text(query, "order");
    if (search.size() > 120 || sort.size() > 40 || (!order.isEmpty() && order != QLatin1String("asc") && order != QLatin1String("desc"))) invalid();
    if (route == "api/title") {
        const auto ref = required(query, "ref");
        const auto anime = client.getAnime(ref);
        auto result = detail(anime);
        if (result.value(QStringLiteral("ref")).toString().isEmpty()) result.insert(QStringLiteral("ref"), ref);
        const auto player = client.getPlayer(ref);
        result.insert(QStringLiteral("licensed"), anime.licensed || player.licensed);
        if (!player.license.isEmpty()) result.insert(QStringLiteral("license"), player.license);
        result.insert(QStringLiteral("releases"), releases(player.releases));
        return result;
    }
    if (route == "api/metadata") {
        if (!query.isEmpty()) invalid();
        const auto meta = client.getMeta();
        QJsonObject result = safeData(meta.public_fields).toObject();
        result.insert(QStringLiteral("version"), meta.version);
        result.insert(QStringLiteral("features"), QJsonObject{{QStringLiteral("peopleBrowse"), false},
            {QStringLiteral("personLookup"), true}, {QStringLiteral("personAnime"), false},
            {QStringLiteral("characterAnime"), QStringLiteral("detail")}, {QStringLiteral("licensePlatforms"), false},
            {QStringLiteral("licenceTypes"), meta.public_fields.value(QStringLiteral("licenseTypes"))},
            {QStringLiteral("posterAuthorFilter"), false}, {QStringLiteral("posterTeamFilter"), false}});
        const auto add = [&result](const char* key, const QStringList& values) { result.insert(QString::fromLatin1(key), QJsonArray::fromStringList(values)); };
        add("formats", meta.formats); add("statuses", meta.statuses); add("seasons", meta.seasons);
        add("animeSortFields", meta.anime_sort_fields); add("sortOrders", meta.sort_orders); add("matchModes", meta.match_modes);
        add("releaseKinds", meta.release_kinds); add("providers", meta.providers); add("ageRatings", meta.age_ratings);
        add("characterRoles", meta.character_roles); add("listStatuses", meta.list_statuses); add("collectionIcons", meta.collection_icons);
        result.insert(QStringLiteral("genres"), tags(client.getGenres()));
        result.insert(QStringLiteral("tags"), tags(client.getTags()));
        add("studios", client.getStudios());
        return result;
    }
    if (route == "api/popular") return searchResult(client.browsePopular(page, limit), page);
    if (route == "api/ongoing") return searchResult(client.browseOngoing(page, limit), page);
    if (route == "api/random") return detail(client.getRandomAnime(list(query, "genres"), list(query, "formats")));
    if (route == "api/updates") {
        const auto updates = client.getUpdates(page, limit, text(query, "since"), order);
        QJsonArray items;
        for (const auto& update : updates.items) {
            QJsonArray teams;
            for (const auto& entry : update.teams) teams.append(team(entry));
            items.append(QJsonObject{{QStringLiteral("releaseId"), update.release_id}, {QStringLiteral("anime"), summary(update.anime)},
                {QStringLiteral("teams"), teams}, {QStringLiteral("teamName"), update.team_name}, {QStringLiteral("isCollab"), update.is_collab},
                {QStringLiteral("kind"), update.kind}, {QStringLiteral("provider"), update.provider},
                {QStringLiteral("episode"), QJsonValue::fromVariant(update.episode)}, {QStringLiteral("publishedAt"), update.published_at}});
        }
        return pagination(items, updates.page.value_or(page), updates.pages, updates.total);
    }
    if (route == "api/schedule") {
        QJsonObject days;
        const auto schedule = client.getSchedule();
        for (auto it = schedule.days.cbegin(); it != schedule.days.cend(); ++it) {
            QJsonArray entries;
            for (const auto& entry : it.value()) entries.append(QJsonObject{{QStringLiteral("anime"), summary(entry.anime)},
                {QStringLiteral("episode"), QJsonValue::fromVariant(entry.episode)}, {QStringLiteral("airing"), entry.airing},
                {QStringLiteral("finished"), entry.finished}});
            days.insert(it.key(), entries);
        }
        return {{QStringLiteral("days"), days}};
    }
    if (route == "api/teams") {
        const auto result = client.getTeams(search, page, limit, boolean(query, "haveVoice"), boolean(query, "haveSubs"), sort, order);
        QJsonArray items; for (const auto& value : result.items) items.append(teamProfile(value));
        return pagination(items, result.page.value_or(page), result.pages, result.total);
    }
    if (route == "api/team") return teamProfile(client.getTeam(required(query, "ref")));
    if (route == "api/team-anime") return searchResult(client.getTeamAnime(required(query, "ref"), page, limit), page);
    if (route == "api/characters") return wrap(client.getCharacters(search, page, limit), page);
    if (route == "api/character") return wrap(client.getCharacter(required(query, "ref")));
    if (route == "api/character-anime") return wrap(client.getCharacterAnime(required(query, "ref"), page, limit), page);
    if (route == "api/character-voices") return wrap(client.getCharacterVoices(required(query, "ref"), page, limit), page);
    if (route == "api/people") return wrap(client.getPeople(search, page, limit), page);
    if (route == "api/person") return wrap(client.getPerson(required(query, "ref")));
    if (route == "api/person-anime") return wrap(client.getPersonAnime(required(query, "ref"), page, limit), page);
    if (route == "api/person-voices") return wrap(client.getPersonVoices(required(query, "ref"), page, limit, text(query, "lang"), sort), page);
    if (route == "api/person-staff") return wrap(client.getPersonStaff(required(query, "ref"), page, limit, sort), page);
    if (route == "api/anime-characters") return wrap(client.getAnimeCharacters(required(query, "ref"), page, limit), page);
    if (route == "api/anime-staff") return wrap(client.getAnimeStaff(required(query, "ref"), page, limit), page);
    if (route == "api/anime-comments") return wrap(client.getAnimeComments(required(query, "ref"), page, limit), page);
    if (route == "api/collections") return wrap(client.getCollections(search, page, limit, sort, order), page);
    if (route == "api/collection") return wrap(client.getCollection(required(query, "ref")));
    if (route == "api/collection-anime") return wrap(client.getCollectionAnime(required(query, "ref"), page, limit, sort, order), page);
    if (route == "api/collection-comments") return wrap(client.getCollectionComments(required(query, "ref"), page, limit), page);
    if (route == "api/user-collections") return wrap(client.getUserCollections(required(query, "username"), page, limit), page);
    if (route == "api/comments") {
        const auto type = text(query, "type"), ref = text(query, "ref");
        if ((!type.isEmpty() && type != QLatin1String("anime") && type != QLatin1String("blog") && type != QLatin1String("collection")) ||
            (!ref.isEmpty() && !validRef(ref))) invalid();
        return wrap(client.getComments(type, ref, page, limit), page);
    }
    if (route == "api/comment-replies") return wrap(client.getCommentReplies(required(query, "id"), page, limit), page);
    if (route == "api/blog") return wrap(client.getBlogPosts(page, limit, text(query, "tag"), search, sort, order), page);
    if (route == "api/blog-post") {
        auto post = client.getBlogPost(required(query, "slug"));
        const auto markdown = post.value(QStringLiteral("content")).toString();
        if (!markdown.isEmpty()) {
            QTextDocument document;
            auto features = QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub);
            features.setFlag(QTextDocument::MarkdownNoHTML);
            document.setMarkdown(markdown, features);
            post.insert(QStringLiteral("contentHtml"), document.toHtml());
        }
        return wrap(post);
    }
    if (route == "api/blog-comments") return wrap(client.getBlogPostComments(required(query, "slug"), page, limit), page);
    if (route == "api/blog-tags") return wrap(client.getBlogTags());
    if (route == "api/licenses") return wrap(client.getLicenses(page, limit, text(query, "since"), text(query, "holder"), text(query, "platform"), text(query, "type"), order), page);
    if (route == "api/license-holders") return wrap(client.getLicenseHolders());
    if (route == "api/posters") {
        std::optional<qint64> teamId;
        if (query.hasQueryItem(QStringLiteral("team"))) teamId = integer(query, "team", 0, 1, std::numeric_limits<int>::max());
        return wrap(client.getUaPosters(page, limit, text(query, "author"), teamId, text(query, "since"), order), page);
    }
    if (route == "api/anime-posters") {
        QJsonArray result; for (const auto& value : client.getAnimePosters(required(query, "ref"))) result.append(poster(value));
        return wrap(result);
    }
    if (route == "api/translit-systems") return wrap(client.getTranslitSystems());
    if (route == "api/transliterate") {
        const auto input = text(query, "text");
        if (input.isEmpty() || input.size() > 2000 || text(query, "system").size() > 80) invalid();
        const auto language = query.hasQueryItem(QStringLiteral("lang")) ? text(query, "lang") : QStringLiteral("ja");
        const auto mode = text(query, "mode");
        if (!mode.isEmpty() && mode != QLatin1String("auto") && mode != QLatin1String("name") && mode != QLatin1String("text")) invalid();
        return wrap(client.transliterate(input, text(query, "system"), language, mode));
    }
    if (route == "api/batch" || route == "api/resolve") {
        const auto refs = list(query, "refs", 40);
        if (refs.isEmpty()) invalid();
        for (const auto& ref : refs) if (!validRef(ref)) invalid();
        if (route == "api/resolve") return wrap(client.resolveAnime(refs));
        QJsonArray items; for (const auto& value : client.getAnimeBatch(refs)) items.append(detail(value));
        return {{QStringLiteral("items"), items}};
    }
    if (route == "api/health") return wrap(client.getHealth());
    if (route == "api/account") {
        const auto section = text(query, "section");
        if (section == QLatin1String("list")) return wrap(client.getMyList(text(query, "status"), page, limit, sort, order), page);
        if (section == QLatin1String("entry")) return wrap(client.getMyListEntry(required(query, "ref")));
        if (section == QLatin1String("history")) return wrap(client.getMyHistory(page, limit), page);
        if (section == QLatin1String("subscriptions")) return wrap(client.getMySubscriptions(page, limit), page);
        if (section == QLatin1String("subscription")) return wrap(client.getMySubscription(required(query, "ref")));
        if (section == QLatin1String("notifications")) return wrap(client.getMyNotifications(page, limit, boolean(query, "unread").value_or(false)), page);
        if (section == QLatin1String("collections")) return wrap(client.getMyCollections(page, limit), page);
        if (section == QLatin1String("saved-collections")) return wrap(client.getMySavedCollections(page, qMin(limit, 48)), page);
        if (section == QLatin1String("collection")) return wrap(client.getMyCollection(required(query, "id")));
        if (section == QLatin1String("collection-anime")) return wrap(client.getMyCollectionAnime(required(query, "id"), page, limit, sort, order), page);
    }
    invalid();
}

} // namespace mikai::app::companion
