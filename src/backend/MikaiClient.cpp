#include "MikaiClient.hpp"

#include "HttpTransport.hpp"
#include "Json.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDeadlineTimer>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QMutexLocker>
#include <QHash>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>
#include <QVector>

#include <chrono>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <QtCore/qt_windows.h>
#include <aclapi.h>
#include <io.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mikai::backend {
namespace {

constexpr int kApiTimeoutMs = 15000;
constexpr int kArtworkTimeoutMs = 20000;
constexpr int kValidateTimeoutMs = 10000;
constexpr auto kApiHeader = "X-API-Key";
// Bound retries so repeated 429 responses cannot pin a worker indefinitely.
constexpr int kMaxRateLimitRetries = 3;
// Poll parked callers regularly so cancellation does not wait out the quota window.
constexpr int kCancelSliceMs = 200;
constexpr qsizetype kMaxCacheEntries = 128;
constexpr qsizetype kMaxCacheBytes = 4 * 1024 * 1024;
// Catalogue pages and details can carry many nested rows. Account writes
// and the credential profile have smaller response shapes.
constexpr qint64 kCatalogueJsonBudget = 8 * 1024 * 1024;
constexpr qint64 kMutationJsonBudget = 1024 * 1024;
constexpr qint64 kCredentialJsonBudget = 256 * 1024;

struct CachedJson {
    QJsonObject body;
    QByteArray etag;
    double freshUntil = 0.0;
    qsizetype bytes = 0;
    quint64 touched = 0;
};

struct JsonCache {
    QMutex mutex;
    QHash<QByteArray, CachedJson> entries;
    qsizetype bytes = 0;
    quint64 clock = 0;
};

JsonCache& jsonCache() {
    static JsonCache cache;
    return cache;
}

QByteArray cacheKey(const QUrl& url, const CredentialSlot& slot) {
    QByteArray identity = url.toEncoded(QUrl::FullyEncoded);
    identity += '\n';
    identity += QByteArray::number(slot.generation);
    identity += '\n';
    identity += QCryptographicHash::hash(slot.key.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QCryptographicHash::hash(identity, QCryptographicHash::Sha256);
}

bool cacheableEndpoint(const QUrl& url, const QString& overrideKey) {
    if (!overrideKey.isEmpty()) return false;
    const QString path = url.path();
    return !path.endsWith(QStringLiteral("/health")) &&
           !path.endsWith(QStringLiteral("/me")) &&
           !path.contains(QStringLiteral("/me/")) &&
           !path.contains(QStringLiteral("/auth/device")) &&
           !path.contains(QStringLiteral("/translit")) &&
           !path.endsWith(QStringLiteral("/anime/random"));
}

int cacheMaxAge(const QString& control) {
    if (control.contains(QStringLiteral("no-store"), Qt::CaseInsensitive) ||
        control.contains(QStringLiteral("no-cache"), Qt::CaseInsensitive)) return 0;
    const QStringList directives = control.split(QLatin1Char(','));
    for (const QString& directive : directives) {
        const QString item = directive.trimmed();
        const qsizetype equals = item.indexOf(QLatin1Char('='));
        if (equals >= 0 && item.left(equals).trimmed().compare(QStringLiteral("max-age"), Qt::CaseInsensitive) == 0) {
            bool ok = false;
            const int seconds = item.mid(equals + 1).trimmed().remove(QLatin1Char('"')).toInt(&ok);
            return ok ? std::max(0, seconds) : 0;
        }
    }
    return 0;
}

void pruneCache(JsonCache& cache) {
    // P2-04: one sort, then evict oldest-first. The old loop rescanned the
    // whole hash for the single oldest entry on every eviction (O(k*n));
    // entries are now ordered once by `touched` and dropped in that order.
    // Same eviction rule as before: oldest `touched` first, until both the
    // entry count and the byte budget are back inside their limits.
    if (cache.entries.size() <= kMaxCacheEntries && cache.bytes <= kMaxCacheBytes) return;
    QVector<std::pair<quint64, QByteArray>> byAge;
    byAge.reserve(cache.entries.size());
    for (auto it = cache.entries.cbegin(); it != cache.entries.cend(); ++it) {
        byAge.append({it->touched, it.key()});
    }
    std::sort(byAge.begin(), byAge.end(), [](const auto& left, const auto& right) {
        return left.first < right.first;
    });
    for (const auto& oldest : byAge) {
        if (cache.entries.size() <= kMaxCacheEntries && cache.bytes <= kMaxCacheBytes) break;
        const auto it = cache.entries.find(oldest.second);
        if (it == cache.entries.end()) continue;
        cache.bytes -= it->bytes;
        cache.entries.erase(it);
    }
}

double monotonicSeconds() {
    static const QElapsedTimer timer = [] {
        QElapsedTimer started;
        started.start();
        return started;
    }();
    return static_cast<double>(timer.nsecsElapsed()) / 1e9;
}

// Keep API-facing cancellation and timeout wording in this caller.
QString apiTransportError(const HttpFetchResult& result, int timeoutMs) {
    if (result.cancelled) {
        return QStringLiteral("the request was cancelled");
    }
    if (result.timedOut) {
        return QStringLiteral("the request timed out after %1 ms").arg(timeoutMs);
    }
    return result.networkError;
}

void requireJsonBudget(const HttpFetchResult& result) {
    if (result.responseTooLarge) {
        throw MikaiApiError(QStringLiteral("response_too_large"),
                            QStringLiteral("the JSON response exceeded its size limit"),
                            result.status);
    }
}

// An isolated caller - a test, a probe - installs its own .env location here so
// the search below can never reach a file that belongs to the repository or to
// an installed build. An empty override restores the search.
QString& envOverride() {
    static QString path;
    return path;
}

QString reasonFor(int status) {
    switch (status) {
        case 400: return QStringLiteral("Bad Request");
        case 401: return QStringLiteral("Unauthorized");
        case 403: return QStringLiteral("Forbidden");
        case 404: return QStringLiteral("Not Found");
        case 429: return QStringLiteral("Too Many Requests");
        case 500: return QStringLiteral("Internal Server Error");
        case 503: return QStringLiteral("Service Unavailable");
        default: return QStringLiteral("request failed");
    }
}

SearchResult searchFromPayload(const QJsonObject& payload, int fallbackPage) {
    SearchResult result;
    // P1-07: checked numbers — out-of-range doubles fall back with a
    // warning inside json::optInt instead of undefined behaviour.
    result.total = json::optInt(payload.value(QStringLiteral("total")));
    result.page = json::optInt(payload.value(QStringLiteral("page"))).value_or(fallbackPage);
    result.pages = json::optInt(payload.value(QStringLiteral("pages")));
    const QJsonArray items = payload.value(QStringLiteral("result")).toArray();
    result.items.reserve(items.size());
    for (const QJsonValue& value : items) {
        result.items.append(parseSummary(value.toObject()));
    }
    return result;
}

TeamProfile parseTeamProfile(const QJsonObject& data) {
    TeamProfile profile;
    profile.team = parseTeam(data);
    // P1-07: checked reads — a missing or wrong-typed field keeps the old
    // default and logs once instead of silently collapsing to ""/false/0.
    const QJsonValue descriptionValue = data.value(QStringLiteral("description"));
    if (descriptionValue.isString()) {
        profile.description = descriptionValue.toString();
    } else {
        qWarning("MikaiClient: parseTeamProfile: 'description' missing or wrong type; "
                 "using default");
    }
    const QJsonValue birthdayValue = data.value(QStringLiteral("birthday"));
    if (birthdayValue.isString()) {
        profile.birthday = birthdayValue.toString();
    } else {
        qWarning("MikaiClient: parseTeamProfile: 'birthday' missing or wrong type; using default");
    }
    profile.avatar = parsePosterSet(data.value(QStringLiteral("avatar")).toObject());
    const QJsonObject links = data.value(QStringLiteral("links")).toObject();
    for (auto it = links.begin(); it != links.end(); ++it) {
        if (it.value().isString()) profile.links.insert(it.key(), it.value().toString());
    }
    const QJsonValue hasVoiceValue = data.value(QStringLiteral("hasVoice"));
    if (hasVoiceValue.isBool()) {
        profile.has_voice = hasVoiceValue.toBool();
    } else {
        qWarning("MikaiClient: parseTeamProfile: 'hasVoice' missing or wrong type; using default");
    }
    const QJsonValue hasSubsValue = data.value(QStringLiteral("hasSubs"));
    if (hasSubsValue.isBool()) {
        profile.has_subs = hasSubsValue.toBool();
    } else {
        qWarning("MikaiClient: parseTeamProfile: 'hasSubs' missing or wrong type; using default");
    }
    const QJsonValue animeCountValue = data.value(QStringLiteral("animeCount"));
    if (const std::optional<int> animeCount = json::optInt(animeCountValue)) {
        profile.anime_count = *animeCount;
    } else if (!animeCountValue.isDouble()) {
        // An out-of-range double is already warned about inside optInt.
        qWarning("MikaiClient: parseTeamProfile: 'animeCount' missing or wrong type; "
                 "using default");
    }
    const QJsonObject views = data.value(QStringLiteral("views")).toObject();
    const QJsonValue viewsTotalValue = views.value(QStringLiteral("total"));
    if (const std::optional<qint64> viewsTotal = json::optInt64(viewsTotalValue)) {
        profile.views_total = *viewsTotal;
    } else if (!viewsTotalValue.isDouble()) {
        qWarning("MikaiClient: parseTeamProfile: 'views.total' missing or wrong type; "
                 "using default");
    }
    const QJsonValue viewsLast30DaysValue = views.value(QStringLiteral("last30Days"));
    if (const std::optional<qint64> viewsLast30Days = json::optInt64(viewsLast30DaysValue)) {
        profile.views_last_30_days = *viewsLast30Days;
    } else if (!viewsLast30DaysValue.isDouble()) {
        qWarning("MikaiClient: parseTeamProfile: 'views.last30Days' missing or wrong type; "
                 "using default");
    }
    return profile;
}

const QStringList& weekdayOrder() {
    static const QStringList days{QStringLiteral("monday"),   QStringLiteral("tuesday"),
                                  QStringLiteral("wednesday"), QStringLiteral("thursday"),
                                  QStringLiteral("friday"),   QStringLiteral("saturday"),
                                  QStringLiteral("sunday")};
    return days;
}

}  // namespace

QString envFilePath() {
    const QString override = envOverride();
    if (!override.isEmpty()) {
        return override;
    }
    // P0-03 (rung 1 — delete the branch): the working directory is
    // deliberately NOT searched. It depends on how the app was launched, and a
    // planted .env there would supply the API key. Only the executable's
    // directory and its parent are searched; when neither holds a .env the
    // exe-dir path is still returned, so setApiKey() writes there.
    QDir dir = QCoreApplication::applicationDirPath();
    for (int depth = 0; depth < 2; ++depth) {
        const QString candidate = dir.filePath(QStringLiteral(".env"));
        if (QFile::exists(candidate)) {
            return candidate;
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(".env"));
}

void setEnvFilePathOverride(const QString& path) { envOverride() = path; }

QString apiUserAgent() {
    QString name = QCoreApplication::applicationName().simplified();
    if (name.isEmpty()) name = kApiApplicationName;
    name.replace(QLatin1Char(' '), QLatin1Char('-'));
    const QString declaredVersion = QCoreApplication::applicationVersion();
    const QString version = declaredVersion.isEmpty() ? kApiApplicationVersion : declaredVersion;
    return QStringLiteral("%1/%2 (+https://github.com/smyhlin/Mikai-Ja-Nai)").arg(name, version);
}

namespace {

// Remove inherited Windows ACL entries before writing the credential.
#ifdef Q_OS_WIN
bool restrictWindowsFileAcl(QSaveFile& file, const QString& path, QString* reason) {
    const auto fail = [reason, &path](DWORD error) {
        if (reason != nullptr) {
            *reason = QStringLiteral("could not protect %1 (Windows error %2)").arg(path).arg(error);
        }
        return false;
    };

    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return fail(GetLastError());
    }

    DWORD tokenBytes = 0;
    const BOOL sized = GetTokenInformation(token, TokenUser, nullptr, 0, &tokenBytes);
    const DWORD sizingError = sized ? ERROR_SUCCESS : GetLastError();
    if ((!sized && sizingError != ERROR_INSUFFICIENT_BUFFER) || tokenBytes == 0) {
        const DWORD error = tokenBytes == 0 ? ERROR_INVALID_DATA : sizingError;
        CloseHandle(token);
        return fail(error);
    }
    QByteArray tokenInfo(static_cast<qsizetype>(tokenBytes), Qt::Uninitialized);
    if (!GetTokenInformation(token, TokenUser, tokenInfo.data(), tokenBytes, &tokenBytes)) {
        const DWORD error = GetLastError();
        CloseHandle(token);
        return fail(error);
    }

    auto* tokenUser = reinterpret_cast<TOKEN_USER*>(tokenInfo.data());
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = GENERIC_ALL;
    access.grfAccessMode = SET_ACCESS;
    access.grfInheritance = NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.TrusteeType = TRUSTEE_IS_USER;
    access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(tokenUser->User.Sid);

    const intptr_t nativeHandle = _get_osfhandle(static_cast<int>(file.handle()));
    if (nativeHandle == -1) {
        CloseHandle(token);
        return fail(ERROR_INVALID_HANDLE);
    }
    HANDLE nativeFile = reinterpret_cast<HANDLE>(nativeHandle);
    const DWORD pathLength =
        GetFinalPathNameByHandleW(nativeFile, nullptr, 0, FILE_NAME_NORMALIZED);
    if (pathLength == 0 || pathLength > 32767) {
        const DWORD error = pathLength == 0 ? GetLastError() : ERROR_FILENAME_EXCED_RANGE;
        CloseHandle(token);
        return fail(error);
    }
    QVector<wchar_t> temporaryPath(static_cast<qsizetype>(pathLength) + 1);
    const DWORD pathWritten =
        GetFinalPathNameByHandleW(nativeFile, temporaryPath.data(),
                                  static_cast<DWORD>(temporaryPath.size()), FILE_NAME_NORMALIZED);
    if (pathWritten == 0 || pathWritten >= static_cast<DWORD>(temporaryPath.size())) {
        const DWORD error = pathWritten == 0 ? GetLastError() : ERROR_INSUFFICIENT_BUFFER;
        CloseHandle(token);
        return fail(error);
    }

    PACL dacl = nullptr;
    DWORD error = SetEntriesInAclW(1, &access, nullptr, &dacl);
    HANDLE aclFile = INVALID_HANDLE_VALUE;
    if (error == ERROR_SUCCESS) {
        aclFile = CreateFileW(temporaryPath.constData(), READ_CONTROL | WRITE_DAC,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (aclFile == INVALID_HANDLE_VALUE) {
            error = GetLastError();
        }
    }
    if (error == ERROR_SUCCESS) {
        error = SetSecurityInfo(aclFile, SE_FILE_OBJECT,
                                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                nullptr, nullptr, dacl, nullptr);
    }
    if (aclFile != INVALID_HANDLE_VALUE) {
        CloseHandle(aclFile);
    }
    if (dacl != nullptr) {
        LocalFree(dacl);
    }
    CloseHandle(token);
    if (error != ERROR_SUCCESS) {
        return fail(error);
    }
    return true;
}
#endif

QString readApiKeyFromEnv() {
    QFile file(envFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "mikai: MikaiClient::readApiKeyFromEnv: could not open API key file:"
                   << envFilePath();
        return {};
    }
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const int equals = line.indexOf(QLatin1Char('='));
        const int separator = equals >= 0 ? equals : line.indexOf(QLatin1Char(':'));
        if (separator < 0) {
            continue;
        }
        const QString name = line.left(separator).trimmed().toLower();
        if (name == QLatin1String("x-api-key") || name == QLatin1String("api_key") ||
            name == QLatin1String("apikey")) {
            const QString value = line.mid(separator + 1).trimmed();
            return value.isEmpty() ? QString{} : value;
        }
    }
    qWarning() << "mikai: MikaiClient::readApiKeyFromEnv: no API key entry in file";
    return {};
}

// The payload the file holds, written through a QSaveFile so a partial write
// never lands. Clearing the key writes an empty file rather than removing it:
// the Python client reads the location, not the entry.
bool writeEnvFile(const QString& path, const QString& apiKey, QString* reason) {
    QSaveFile file(path);
    // No direct-write fallback: renaming a temporary onto the target is what
    // makes a failed replace leave the previous key exactly as it was.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (reason != nullptr) {
            *reason = QStringLiteral("could not write %1: %2").arg(path, file.errorString());
        }
        return false;
    }
#ifdef Q_OS_WIN
    if (!restrictWindowsFileAcl(file, path, reason)) {
        return false;
    }
#else
    if (!file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) {
        if (reason != nullptr) {
            *reason = QStringLiteral("could not protect %1: %2").arg(path, file.errorString());
        }
        return false;
    }
#endif
    const QByteArray payload =
        apiKey.isEmpty() ? QByteArray{} : QStringLiteral("X-API-Key: %1\n").arg(apiKey).toUtf8();
    if (!payload.isEmpty() && file.write(payload) != payload.size()) {
        if (reason != nullptr) {
            *reason = QStringLiteral("could not write %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    if (!file.commit()) {
        if (reason != nullptr) {
            *reason = QStringLiteral("could not save %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

// Preserve API error envelopes before falling back to transport or status errors.
MikaiApiError apiErrorFromHttp(const HttpFetchResult& result, const QString& transportError) {
    ApiErrorEnvelope envelope;
    if (parseApiErrorEnvelope(result.body, result.status, &envelope)) {
        return MikaiApiError(envelope.code, envelope.message, envelope.status);
    }
    if (!transportError.isEmpty() && !isHttpStatusError(result.status)) {
        return MikaiApiError(QStringLiteral("network_error"), transportError, 0);
    }
    return MikaiApiError(QStringLiteral("http_error"), reasonFor(result.status), result.status);
}

}  // namespace

int RateLimiter::acquireSlot() {
    bool waiting = false;
    std::unique_lock<std::mutex> locker(mutex_);
    for (;;) {
        if (WorkCancellationScope::cancellationRequested()) {
            // A canceled waiter never consumes a request slot.
            if (waiting) {
                --waiters_;
            }
            throw MikaiApiError(QStringLiteral("cancelled"),
                                QStringLiteral("the request was cancelled before it was sent"), 0);
        }
        const double now = monotonicSeconds();
        // Clear expired quota before calculating waits.
        forgetElapsedWindow();
        const double resetWait = std::max(0.0, resetAt_ - now);
        const double retryWait = std::max(0.0, retryAt_ - now);
        const double quotaWait = (remaining_.has_value() && *remaining_ <= inFlight_) ? resetWait : 0.0;
        const double delay = std::max(retryWait, quotaWait);
        if (delay <= 0.0) {
            if (waiting) {
                --waiters_;
            }
            ++inFlight_;
            return generation_;
        }
        if (!waiting) {
            ++waiters_;
            waiting = true;
        }
        // Poll cancellation while waiting on the quota window.
        const double windowMs = (delay + 0.05) * 1000.0;
        const int sliceMs = std::isfinite(windowMs)
                                ? static_cast<int>(std::clamp(
                                      windowMs, 1.0, static_cast<double>(kCancelSliceMs)))
                                : kCancelSliceMs;
        condition_.wait_for(locker, std::chrono::milliseconds(sliceMs));
    }
}

void RateLimiter::finishCall(const QMap<QString, QString>& headers, int generation, int statusCode) {
    // Parse quota headers in one case-insensitive pass.
    std::optional<int> limit;
    std::optional<int> remaining;
    std::optional<int> reset;
    std::optional<int> retryAfter;
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        switch (classifyQuotaHeader(it.key().toLatin1())) {
            case QuotaHeader::kLimit:
                limit = quotaHeaderValue(it.value());
                break;
            case QuotaHeader::kRemaining:
                remaining = quotaHeaderValue(it.value());
                break;
            case QuotaHeader::kReset:
                reset = quotaHeaderValue(it.value());
                break;
            case QuotaHeader::kRetryAfter:
                retryAfter = quotaHeaderValue(it.value());
                break;
            case QuotaHeader::kNone:
                break;
        }
    }
    applyQuota(std::move(limit), std::move(remaining), std::move(reset), std::move(retryAfter),
               generation, statusCode);
}

void RateLimiter::applyQuota(std::optional<int> limit, std::optional<int> remaining,
                             std::optional<int> reset, std::optional<int> retryAfter, int generation,
                             int statusCode) {
    std::lock_guard<std::mutex> locker(mutex_);
    inFlight_ = std::max(0, inFlight_ - 1);
    if (generation != generation_) {
        // Ignore quota from an obsolete credential generation.
        condition_.notify_one();
        return;
    }
    if (limit.has_value()) {
        limit_ = limit;
    }
    if (remaining.has_value()) {
        // Keep the conservative remaining count until the advertised reset.
        if (resetAt_ != 0.0 && monotonicSeconds() < resetAt_) {
            remaining_ = remaining_.has_value() ? std::min(*remaining_, *remaining) : remaining;
        } else {
            remaining_ = remaining;
        }
    }
    if (reset.has_value()) {
        resetAt_ = monotonicSeconds() + *reset;
    }
    if (statusCode == 429) {
        retryAt_ = std::max(retryAt_, monotonicSeconds() + retryAfter.value_or(1));
    }
    // Wake only callers the updated quota can admit.
    int admissible = waiters_;
    if (retryAt_ > monotonicSeconds()) {
        admissible = 0;
    } else if (remaining_.has_value()) {
        admissible = std::min(admissible, *remaining_ - inFlight_);
    }
    for (int i = 0; i < admissible; ++i) {
        condition_.notify_one();
    }
}

// state() reports elapsed windows without mutation; mutators clear them.
void RateLimiter::forgetElapsedWindow() {
    const double now = monotonicSeconds();
    if (resetAt_ != 0.0 && now >= resetAt_) {
        remaining_.reset();
        resetAt_ = 0.0;
    }
}

RateLimitState RateLimiter::state(bool keyed) const {
    std::lock_guard<std::mutex> locker(mutex_);
    const double now = monotonicSeconds();
    // Report elapsed windows as empty until the next mutator clears them.
    const bool windowElapsed = resetAt_ != 0.0 && now >= resetAt_;
    RateLimitState snapshot;
    snapshot.limit = limit_.value_or(keyed ? kApiKeyedRequestsPerMinute
                                         : kApiAnonymousRequestsPerMinute);
    if (!windowElapsed) {
        snapshot.remaining = remaining_;
        if (remaining_.has_value()) {
            snapshot.used = std::max(0, snapshot.limit - *remaining_);
        }
        snapshot.resetIn =
            resetAt_ != 0.0 ? static_cast<int>(std::max(0.0, std::floor(resetAt_ - now + 0.999))) : 0;
    }
    snapshot.queued = waiters_;
    snapshot.inFlight = inFlight_;
    return snapshot;
}

int RateLimiter::generation() const {
    std::lock_guard<std::mutex> locker(mutex_);
    return generation_;
}

void RateLimiter::reset() {
    std::lock_guard<std::mutex> locker(mutex_);
    ++generation_;
    limit_.reset();
    remaining_.reset();
    resetAt_ = 0.0;
    retryAt_ = 0.0;
    // Every parked caller is released, so the next one out of the queue takes
    // the credential snapshot of the new epoch rather than continuing with the
    // header it captured before the key changed.
    condition_.notify_all();
}

MikaiClient::MikaiClient(const QString& apiKey, const QString& baseUrl)
    : baseUrl_(baseUrl.isEmpty() ? kBaseUrl : baseUrl) {
    const QString explicitKey = apiKey.trimmed();
    if (!explicitKey.isEmpty()) {
        apiKey_ = explicitKey;
        return;
    }
    const QString fromEnv = qEnvironmentVariable("MIKAI_API_KEY").trimmed();
    apiKey_ = fromEnv.isEmpty() ? readApiKeyFromEnv() : fromEnv;
}

MikaiClient::~MikaiClient() = default;

QNetworkAccessManager* MikaiClient::managerForThread() const { return transportManagerForThread(); }

CredentialSlot MikaiClient::credentialSlot() const {
    // One lock for both fields: the key and the epoch it was captured for leave
    // this function together or not at all, so a caller that parks and resumes
    // can never send the old header under the new generation.
    QMutexLocker locker(&keyMutex_);
    CredentialSlot slot;
    slot.key = apiKey_;
    slot.generation = limiter_.generation();
    return slot;
}

QJsonObject MikaiClient::apiGet(const QString& url, const QMap<QString, QString>& params,
                                const QString& overrideKey, int timeoutMs) const {
    QUrl target(url);
    if (!params.isEmpty()) {
        QUrlQuery query(target.query());
        for (auto it = params.cbegin(); it != params.cend(); ++it) {
            query.addQueryItem(it.key(), it.value());
        }
        target.setQuery(query);
    }

    if (WorkCancellationScope::cancellationRequested()) {
        throw MikaiApiError(QStringLiteral("cancelled"),
                            QStringLiteral("the request was cancelled"), 0);
    }
    const bool cacheable = cacheableEndpoint(target, overrideKey);
    QByteArray key;
    QByteArray validator;
    QJsonObject revalidationBody;
    if (cacheable) {
        const CredentialSlot slot = credentialSlot();
        key = cacheKey(target, slot);
        JsonCache& cache = jsonCache();
        QMutexLocker lock(&cache.mutex);
        auto it = cache.entries.find(key);
        if (it != cache.entries.end()) {
            it->touched = ++cache.clock;
            if (it->freshUntil > monotonicSeconds()) return it->body;
            validator = it->etag;
            if (!validator.isEmpty()) revalidationBody = it->body;
        }
    }

    for (int attempt = 0;; ++attempt) {
        // Read credentials after acquiring the slot so parked calls use the current key.
        limiter_.acquireSlot();
        QNetworkRequest request(target);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::SameOriginRedirectPolicy);
        request.setRawHeader("Accept", "application/json");
        request.setRawHeader("User-Agent", apiUserAgent().toUtf8());
        // Charge quota to the credential epoch used for this request.
        const CredentialSlot slot =
            overrideKey.isEmpty()
                ? credentialSlot()
                : CredentialSlot{overrideKey, limiter_.generation()};
        if (cacheable) {
            const QByteArray actualKey = cacheKey(target, slot);
            if (actualKey != key) {
                key = actualKey;
                validator.clear();
                revalidationBody = {};
            }
        }
        if (!validator.isEmpty()) request.setRawHeader("If-None-Match", validator);
        if (!slot.key.isEmpty()) {
            request.setRawHeader(kApiHeader, slot.key.toUtf8());
        }

        const HttpFetchResult result =
            runBlockingFetch(managerForThread(), request, HttpFetchOptions{timeoutMs, false, {}, kCatalogueJsonBudget});
        const QString transportError = apiTransportError(result, timeoutMs);
        const int status = result.status;
        limiter_.applyQuota(result.quota.limit, result.quota.remaining, result.quota.reset,
                            result.quota.retryAfter, slot.generation, status);
        if (result.cancelled) {
            throw MikaiApiError(QStringLiteral("cancelled"),
                                QStringLiteral("the request was cancelled"), 0);
        }
        requireJsonBudget(result);
        if (status == 429 && attempt < kMaxRateLimitRetries) {
            continue;  // the limiter parked us; the same request may now succeed
        }
        if (status == 304 && cacheable && !key.isEmpty() && !validator.isEmpty()) {
            JsonCache& cache = jsonCache();
            QMutexLocker lock(&cache.mutex);
            auto it = cache.entries.find(key);
            // A different request can evict or replace this entry while the
            // validator is in flight. A 304 describes the body that supplied
            // that validator, never a later entry found under the same key.
            if (it != cache.entries.end() && it->etag == validator) {
                if (result.cacheControl.contains(QStringLiteral("no-store"), Qt::CaseInsensitive)) {
                    cache.bytes -= it->bytes;
                    cache.entries.erase(it);
                } else {
                    if (!result.etag.isEmpty()) it->etag = result.etag;
                    it->freshUntil = monotonicSeconds() + cacheMaxAge(result.cacheControl);
                    it->touched = ++cache.clock;
                }
            }
            return revalidationBody;
        }
        if (!transportError.isEmpty() && !isHttpStatusError(status)) {
            throw MikaiApiError(QStringLiteral("network_error"), transportError, 0);
        }
        if (isHttpStatusError(status)) {
            // The envelope is decoded before the transport classification: a
            // documented API failure keeps its code, message and status.
            throw apiErrorFromHttp(result, transportError);
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(result.body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            qWarning() << "mikai: MikaiClient::apiGet: unparsable JSON response; status:"
                       << status << "body bytes:" << result.body.size()
                       << "parse error:" << parseError.errorString();
            throw MikaiApiError(QStringLiteral("http_error"), reasonFor(status), status);
        }
        const QJsonObject object = document.object();
        if (cacheable && !key.isEmpty()) {
            JsonCache& cache = jsonCache();
            QMutexLocker lock(&cache.mutex);
            const QString control = result.cacheControl;
            auto old = cache.entries.find(key);
            const bool noStore = control.contains(QStringLiteral("no-store"), Qt::CaseInsensitive);
            const bool success = object.value(QStringLiteral("ok")).toBool();
            if (success && noStore) {
                if (old != cache.entries.end()) {
                    cache.bytes -= old->bytes;
                    cache.entries.erase(old);
                }
            } else if (success) {
                const qsizetype bytes = document.toJson(QJsonDocument::Compact).size();
                if (bytes <= kMaxCacheBytes) {
                    if (old != cache.entries.end()) cache.bytes -= old->bytes;
                    CachedJson entry;
                    entry.body = object;
                    entry.etag = result.etag;
                    entry.bytes = bytes;
                    entry.freshUntil = monotonicSeconds() + cacheMaxAge(control);
                    entry.touched = ++cache.clock;
                    cache.entries.insert(key, entry);
                    cache.bytes += bytes;
                    pruneCache(cache);
                }
            }
        }
        return object;
    }
}

QJsonObject MikaiClient::apiPost(const QString& url, const QJsonObject& body,
                                 int timeoutMs) const {
    return apiMutate(static_cast<int>(HttpMethod::Post), url, body, timeoutMs);
}

QJsonObject MikaiClient::apiMutate(int methodEnum, const QString& url, const QJsonObject& body,
                                   int timeoutMs) const {
    if (WorkCancellationScope::cancellationRequested()) {
        throw MikaiApiError(QStringLiteral("cancelled"),
                            QStringLiteral("the request was cancelled"), 0);
    }
    const auto method = static_cast<HttpMethod>(methodEnum);
    const QByteArray encoded =
        (method == HttpMethod::Delete && body.isEmpty())
            ? QByteArray()
            : QJsonDocument(body).toJson(QJsonDocument::Compact);
    for (int attempt = 0;; ++attempt) {
        limiter_.acquireSlot();
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::SameOriginRedirectPolicy);
        if (!encoded.isEmpty()) {
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        }
        request.setRawHeader("Accept", "application/json");
        request.setRawHeader("User-Agent", apiUserAgent().toUtf8());
        const CredentialSlot slot = credentialSlot();
        if (!slot.key.isEmpty()) {
            request.setRawHeader(kApiHeader, slot.key.toUtf8());
        }

        const HttpFetchResult result = runBlockingRequest(
            managerForThread(), method, request, encoded,
            HttpFetchOptions{timeoutMs, false, {}, kMutationJsonBudget});

        const QString transportError = apiTransportError(result, timeoutMs);
        limiter_.applyQuota(result.quota.limit, result.quota.remaining, result.quota.reset,
                            result.quota.retryAfter, slot.generation, result.status);
        if (result.cancelled) {
            throw MikaiApiError(QStringLiteral("cancelled"),
                                QStringLiteral("the request was cancelled"), 0);
        }
        requireJsonBudget(result);
        if (result.status == 429 && attempt < kMaxRateLimitRetries) {
            continue;
        }
        if (!transportError.isEmpty() && !isHttpStatusError(result.status)) {
            throw MikaiApiError(QStringLiteral("network_error"), transportError, 0);
        }
        if (isHttpStatusError(result.status)) {
            throw apiErrorFromHttp(result, transportError);
        }
        if (result.body.trimmed().isEmpty()) {
            QJsonObject ok;
            ok.insert(QStringLiteral("ok"), true);
            return ok;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(result.body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            throw MikaiApiError(QStringLiteral("http_error"), reasonFor(result.status),
                                result.status);
        }
        return document.object();
    }
}

QJsonObject MikaiClient::get(const QString& path, const QMap<QString, QString>& params) const {
    const QJsonObject payload = apiGet(baseUrl_ + path, params);
    if (!payload.value(QStringLiteral("ok")).toBool()) {
        const QJsonObject error = payload.value(QStringLiteral("error")).toObject();
        const QJsonValue code = error.value(QStringLiteral("code"));
        const QJsonValue message = error.value(QStringLiteral("message"));
        throw MikaiApiError(code.isString() ? code.toString() : QStringLiteral("unknown"),
                            message.isString() ? message.toString() : QStringLiteral("request failed"),
                            error.value(QStringLiteral("errorCode")).toInt(0));
    }
    return payload;
}

namespace {
QJsonObject requireOkEnvelope(const QJsonObject& payload) {
    if (!payload.value(QStringLiteral("ok")).toBool()) {
        const QJsonObject error = payload.value(QStringLiteral("error")).toObject();
        const QJsonValue code = error.value(QStringLiteral("code"));
        const QJsonValue message = error.value(QStringLiteral("message"));
        throw MikaiApiError(code.isString() ? code.toString() : QStringLiteral("unknown"),
                            message.isString() ? message.toString() : QStringLiteral("request failed"),
                            error.value(QStringLiteral("errorCode")).toInt(0));
    }
    return payload;
}
}  // namespace

QJsonObject MikaiClient::post(const QString& path, const QJsonObject& body) const {
    return requireOkEnvelope(apiMutate(static_cast<int>(HttpMethod::Post), baseUrl_ + path, body));
}

QJsonObject MikaiClient::put(const QString& path, const QJsonObject& body) const {
    return requireOkEnvelope(apiMutate(static_cast<int>(HttpMethod::Put), baseUrl_ + path, body));
}

QJsonObject MikaiClient::patch(const QString& path, const QJsonObject& body) const {
    return requireOkEnvelope(apiMutate(static_cast<int>(HttpMethod::Patch), baseUrl_ + path, body));
}

QJsonObject MikaiClient::del(const QString& path, const QJsonObject& body) const {
    return requireOkEnvelope(apiMutate(static_cast<int>(HttpMethod::Delete), baseUrl_ + path, body));
}

SearchResult MikaiClient::search(const AnimeQuery& query) const {
    if (!query.license_platforms.isEmpty())
        throw MikaiApiError{QStringLiteral("featureUnavailable"),
            QStringLiteral("The current catalogue API does not support filtering by licence platform."), 422};
    QMap<QString, QString> params;
    params.insert(QStringLiteral("page"), QString::number(query.page));
    params.insert(QStringLiteral("limit"), QString::number(query.limit));
    const auto csv = [](const auto& values) {
        QStringList items;
        items.reserve(values.size());
        for (const auto& value : values) items.append(QString::number(value));
        return items.join(QLatin1Char(','));
    };
    const auto addList = [&params](const QString& name, const QStringList& values) {
        if (!values.isEmpty()) params.insert(name, values.join(QLatin1Char(',')));
    };
    if (!query.search.trimmed().isEmpty()) params.insert(QStringLiteral("search"), query.search.trimmed());
    addList(QStringLiteral("genres"), query.genres);
    addList(QStringLiteral("genresExclude"), query.genres_exclude);
    addList(QStringLiteral("tags"), query.tags);
    addList(QStringLiteral("tagsExclude"), query.tags_exclude);
    addList(QStringLiteral("seasons"), query.seasons);
    addList(QStringLiteral("formats"), query.formats);
    addList(QStringLiteral("statuses"), query.statuses);
    addList(QStringLiteral("studios"), query.studios);
    if (!query.years.isEmpty()) params.insert(QStringLiteral("years"), csv(query.years));
    if (query.year_from) params.insert(QStringLiteral("yearFrom"), QString::number(*query.year_from));
    if (query.year_to) params.insert(QStringLiteral("yearTo"), QString::number(*query.year_to));
    if (!query.teams.isEmpty()) params.insert(QStringLiteral("teams"), csv(query.teams));
    if (query.licensed.has_value()) {
        params.insert(QStringLiteral("hasUaLicense"),
                      *query.licensed ? QStringLiteral("true") : QStringLiteral("false"));
    }
    addList(QStringLiteral("licensedBy"), query.license_holders);
    const auto addFlag = [&params](const QString& key, std::optional<bool> value) {
        if (value) params.insert(key, *value ? QStringLiteral("true") : QStringLiteral("false"));
    };
    addFlag(QStringLiteral("hasUaManga"), query.has_ua_manga);
    addFlag(QStringLiteral("hasUaDub"), query.has_ua_dub);
    addFlag(QStringLiteral("hasUaSubs"), query.has_ua_subs);
    if (query.licenses_match != QLatin1String("any") && query.licenses_match != QLatin1String("exact"))
        throw MikaiApiError{QStringLiteral("invalid_parameter"), QStringLiteral("Invalid licences match mode."), 422};
    if (query.licensed || query.has_ua_manga || query.has_ua_dub || query.has_ua_subs || !query.license_holders.isEmpty())
        params.insert(QStringLiteral("licensesMatch"), query.licenses_match);
    params.insert(QStringLiteral("genresMatch"), query.genres_match);
    params.insert(QStringLiteral("tagsMatch"), query.tags_match);
    params.insert(QStringLiteral("sort"), query.sort);
    if (!query.order.isEmpty()) params.insert(QStringLiteral("order"), query.order);
    return searchFromPayload(get(QStringLiteral("/anime"), params), query.page);
}

ApiMeta MikaiClient::getMeta() const {
    const QJsonObject payload = get(QStringLiteral("/meta"));
    const QJsonObject result = payload.value(QStringLiteral("result")).toObject();
    const auto strings = [](const QJsonValue& value) {
        QStringList values;
        if (value.isArray()) {
            for (const QJsonValue& item : value.toArray()) {
                if (item.isString()) values.append(item.toString());
            }
        }
        return values;
    };
    ApiMeta meta;
    meta.version = result.value(QStringLiteral("version")).toString();
    meta.formats = strings(result.value(QStringLiteral("formats")));
    meta.statuses = strings(result.value(QStringLiteral("statuses")));
    meta.seasons = strings(result.value(QStringLiteral("seasons")));
    meta.anime_sort_fields = strings(result.value(QStringLiteral("animeSortFields")));
    meta.sort_orders = strings(result.value(QStringLiteral("sortOrders")));
    meta.match_modes = strings(result.value(QStringLiteral("matchModes")));
    meta.release_kinds = strings(result.value(QStringLiteral("releaseKinds")));
    meta.providers = strings(result.value(QStringLiteral("providers")));
    meta.age_ratings = strings(result.value(QStringLiteral("ageRatings")));
    meta.character_roles = strings(result.value(QStringLiteral("characterRoles")));
    meta.list_statuses = strings(result.value(QStringLiteral("listStatuses")));
    meta.api_key_levels = strings(result.value(QStringLiteral("apiKeyLevels")));
    meta.collection_icons = strings(result.value(QStringLiteral("collectionIcons")));
    meta.public_fields = result;
    return meta;
}

QVector<GenreTag> MikaiClient::getGenres() const {
    QVector<GenreTag> values;
    const QJsonArray array = get(QStringLiteral("/genres")).value(QStringLiteral("result")).toArray();
    values.reserve(array.size());
    for (const QJsonValue& raw : array) {
        const QJsonObject object = raw.toObject();
        values.append(GenreTag{object.value(QStringLiteral("name")).toString(),
                               object.value(QStringLiteral("ua")).toString()});
    }
    return values;
}

QVector<GenreTag> MikaiClient::getTags() const {
    QVector<GenreTag> values;
    const QJsonArray array = get(QStringLiteral("/tags")).value(QStringLiteral("result")).toArray();
    values.reserve(array.size());
    for (const QJsonValue& raw : array) {
        const QJsonObject object = raw.toObject();
        values.append(GenreTag{object.value(QStringLiteral("name")).toString(),
                               object.value(QStringLiteral("ua")).toString()});
    }
    return values;
}

QStringList MikaiClient::getStudios() const {
    QStringList values;
    const QJsonArray array = get(QStringLiteral("/studios")).value(QStringLiteral("result")).toArray();
    values.reserve(array.size());
    for (const QJsonValue& raw : array) {
        if (raw.isString()) values.append(raw.toString());
        else if (raw.isObject()) values.append(raw.toObject().value(QStringLiteral("name")).toString());
    }
    return values;
}

TeamsResult MikaiClient::getTeams(const QString& search, int page, int limit,
                                  std::optional<bool> haveVoice, std::optional<bool> haveSubs,
                                  const QString& sort, const QString& order) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!search.trimmed().isEmpty()) params.insert(QStringLiteral("search"), search.trimmed());
    if (haveVoice.has_value()) {
        params.insert(QStringLiteral("haveVoice"),
                      *haveVoice ? QStringLiteral("true") : QStringLiteral("false"));
    }
    if (haveSubs.has_value()) {
        params.insert(QStringLiteral("haveSubs"),
                      *haveSubs ? QStringLiteral("true") : QStringLiteral("false"));
    }
    if (!sort.trimmed().isEmpty()) params.insert(QStringLiteral("sort"), sort.trimmed());
    if (!order.trimmed().isEmpty()) params.insert(QStringLiteral("order"), order.trimmed());
    const QJsonObject payload = get(QStringLiteral("/teams"), params);
    TeamsResult result;
    // P1-07: checked numbers — out-of-range doubles fall back with a
    // warning inside json::optInt instead of undefined behaviour
    // (same unchecked cast as searchFromPayload above, fixed here).
    result.total = json::optInt(payload.value(QStringLiteral("total")));
    result.page = json::optInt(payload.value(QStringLiteral("page")));
    result.pages = json::optInt(payload.value(QStringLiteral("pages")));
    const QJsonArray items = payload.value(QStringLiteral("result")).toArray();
    result.items.reserve(items.size());
    for (const QJsonValue& raw : items) result.items.append(parseTeamProfile(raw.toObject()));
    return result;
}

namespace {
QString encodePathSegment(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed == QLatin1String(".")) return QStringLiteral("%2E");
    if (trimmed == QLatin1String("..")) return QStringLiteral("%2E%2E");
    return QString::fromLatin1(QUrl::toPercentEncoding(trimmed, ":"));
}
}  // namespace

TeamProfile MikaiClient::getTeam(const QString& ref) const {
    return parseTeamProfile(get(QStringLiteral("/teams/") + encodePathSegment(ref))
                                .value(QStringLiteral("result")).toObject());
}

SearchResult MikaiClient::getTeamAnime(const QString& ref, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return searchFromPayload(get(QStringLiteral("/teams/") + encodePathSegment(ref) + QStringLiteral("/anime"), params), page);
}

SearchResult MikaiClient::browseOngoing(int page, int limit) const {
    AnimeQuery query;
    query.statuses = {QStringLiteral("ongoing")};
    query.sort = QStringLiteral("updated");
    query.order = QStringLiteral("desc");
    query.page = page;
    query.limit = limit;
    return search(query);
}

SearchResult MikaiClient::browsePopular(int page, int limit) const {
    AnimeQuery query;
    query.sort = QStringLiteral("views");
    query.order = QStringLiteral("desc");
    query.page = page;
    query.limit = limit;
    return search(query);
}

UpdatesResult MikaiClient::getUpdates(int page, int limit, const QString& since,
                                      const QString& order) const {
    QMap<QString, QString> params;
    params.insert(QStringLiteral("page"), QString::number(page));
    params.insert(QStringLiteral("limit"), QString::number(limit));
    if (!since.isEmpty()) params.insert(QStringLiteral("since"), since);
    if (!order.trimmed().isEmpty()) params.insert(QStringLiteral("order"), order.trimmed());
    const QJsonObject payload = get(QStringLiteral("/updates"), params);
    UpdatesResult result;
    // P1-07: checked number (plan ground truth missed this second `total`
    // site; same unchecked cast as searchFromPayload above).
    result.total = json::optInt(payload.value(QStringLiteral("total")));
    result.page = json::optInt(payload.value(QStringLiteral("page")));
    result.pages = json::optInt(payload.value(QStringLiteral("pages")));
    const QJsonArray items = payload.value(QStringLiteral("result")).toArray();
    result.items.reserve(items.size());
    for (const QJsonValue& value : items) {
        result.items.append(parseUpdate(value.toObject()));
    }
    return result;
}

ScheduleResult MikaiClient::getSchedule() const {
    const QJsonObject payload =
        get(QStringLiteral("/schedule")).value(QStringLiteral("result")).toObject();
    ScheduleResult schedule;
    for (const QString& day : weekdayOrder()) {
        const QJsonArray entries = payload.value(day).toArray();
        QVector<AiringEntry> parsed;
        parsed.reserve(entries.size());
        for (const QJsonValue& value : entries) {
            parsed.append(parseAiringEntry(value.toObject()));
        }
        schedule.days.insert(day, parsed);
    }
    return schedule;
}

AnimeDetail MikaiClient::getAnime(const QString& ref, const QStringList& include) const {
    QMap<QString, QString> params;
    if (!include.isEmpty()) {
        params.insert(QStringLiteral("include"), include.join(QLatin1Char(',')));
    }
    return parseDetail(
        get(QStringLiteral("/anime/") + encodePathSegment(ref), params).value(QStringLiteral("result")).toObject());
}

PlayerResult MikaiClient::getPlayer(const QString& ref) const {
    return parsePlayer(get(QStringLiteral("/anime/") + encodePathSegment(ref) + QStringLiteral("/player"))
                           .value(QStringLiteral("result"))
                           .toObject());
}

QJsonObject MikaiClient::getHealth() const {
    return get(QStringLiteral("/health")).value(QStringLiteral("result")).toObject();
}

AnimeDetail MikaiClient::getRandomAnime(const QStringList& genres,
                                        const QStringList& formats) const {
    QMap<QString, QString> params;
    if (!genres.isEmpty()) params.insert(QStringLiteral("genres"), genres.join(QLatin1Char(',')));
    if (!formats.isEmpty()) params.insert(QStringLiteral("formats"), formats.join(QLatin1Char(',')));
    return parseDetail(
        get(QStringLiteral("/anime/random"), params).value(QStringLiteral("result")).toObject());
}

namespace {
struct ReferenceGroup {
    QString source;
    QStringList refs;
    QJsonArray ids;
};

QVector<ReferenceGroup> groupReferences(const QStringList& refs) {
    if (refs.size() > 100)
        throw MikaiApiError{QStringLiteral("too_many_ids"), QStringLiteral("At most 100 references are supported."), 422};
    QVector<ReferenceGroup> groups;
    for (const auto& raw : refs) {
        const auto ref = raw.trimmed();
        const auto colon = ref.indexOf(QLatin1Char(':'));
        const auto source = colon < 0 ? QStringLiteral("mikai") : ref.left(colon);
        const auto id = colon < 0 ? ref : ref.mid(colon + 1);
        if (id.isEmpty() || id.size() > 256 ||
            (source != QLatin1String("mikai") && source != QLatin1String("mal") && source != QLatin1String("al") &&
             source != QLatin1String("hikka") && source != QLatin1String("slug")))
            throw MikaiApiError{QStringLiteral("invalid_reference"), QStringLiteral("Use a documented Mikai, mal, al, hikka or slug reference."), 422};
        if (source == QLatin1String("mikai") || source == QLatin1String("mal") || source == QLatin1String("al")) {
            bool numeric = false;
            const auto value = id.toLongLong(&numeric);
            if (!numeric || value < 1)
                throw MikaiApiError{QStringLiteral("invalid_reference"), QStringLiteral("This reference requires a positive numeric identifier."), 422};
        }
        auto found = std::find_if(groups.begin(), groups.end(), [&source](const ReferenceGroup& group) { return group.source == source; });
        if (found == groups.end()) { groups.append(ReferenceGroup{source, {}, {}}); found = groups.end() - 1; }
        found->refs.append(ref);
        found->ids.append(id);
    }
    return groups;
}

QJsonObject pageEmbeddedArray(const QJsonArray& entries, int page, int limit) {
    if (page < 1 || limit < 1 || limit > 100)
        throw MikaiApiError{QStringLiteral("invalid_parameter"), QStringLiteral("Invalid page bounds."), 422};
    QJsonArray selected;
    const qint64 first = qint64(page - 1) * limit;
    for (qint64 i = first; i < entries.size() && i < first + limit; ++i) selected.append(entries.at(i));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("result"), selected}, {QStringLiteral("page"), page},
        {QStringLiteral("pages"), qMax<qint64>(1, (entries.size() + limit - 1) / limit)}, {QStringLiteral("total"), entries.size()}};
}
} // namespace

QVector<AnimeDetail> MikaiClient::getAnimeBatch(const QStringList& refs,
                                              const QStringList& include) const {
    if (!include.isEmpty())
        throw MikaiApiError{QStringLiteral("featureUnavailable"),
            QStringLiteral("Batch responses use the catalogue summary; request a title to select detail blocks."), 422};
    const auto groups = groupReferences(refs);
    QMap<QString, AnimeDetail> byReference;
    for (const auto& group : groups) {
        const QJsonValue resultValue = post(QStringLiteral("/anime/batch"),
            {{QStringLiteral("source"), group.source}, {QStringLiteral("ids"), group.ids}}).value(QStringLiteral("result"));
        auto insertBatchItem = [&](const QJsonValue& item, const QString& keyId = {}) {
            if (!item.isObject()) return;
            const auto object = item.toObject();
            QString observedId = object.value(QStringLiteral("ids")).toObject().value(group.source).toVariant().toString();
            if (observedId.isEmpty()) observedId = keyId;
            if (observedId.isEmpty()) return;
            for (qsizetype index = 0; index < group.ids.size(); ++index) {
                // Match source identity, never response order: missing/omitted
                // entries and a reordered response cannot name the wrong title.
                if (group.ids.at(index).toString() == observedId)
                    byReference.insert(group.refs.at(index), parseDetail(object));
            }
        };
        if (resultValue.isObject()) {
            const auto map = resultValue.toObject();
            for (auto it = map.constBegin(); it != map.constEnd(); ++it)
                insertBatchItem(it.value(), it.key());
        } else {
            for (const auto& item : resultValue.toArray())
                insertBatchItem(item);
        }
    }
    QVector<AnimeDetail> result;
    result.reserve(refs.size());
    for (const auto& ref : refs) if (byReference.contains(ref.trimmed())) result.append(byReference.value(ref.trimmed()));
    return result;
}

QJsonObject MikaiClient::resolveAnime(const QStringList& refs) const {
    QJsonObject result;
    for (const auto& group : groupReferences(refs)) {
        const auto values = post(QStringLiteral("/resolve"),
            {{QStringLiteral("source"), group.source}, {QStringLiteral("ids"), group.ids}}).value(QStringLiteral("result")).toObject();
        for (qsizetype index = 0; index < group.refs.size(); ++index)
            result.insert(group.refs.at(index), values.value(group.ids.at(index).toString()));
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("result"), result}};
}

QJsonObject MikaiClient::getLicenses(int page, int limit, const QString& since,
                                     const QString& holder, const QString& platform,
                                     const QString& type, const QString& order) const {
    if (!holder.isEmpty() || !platform.isEmpty())
        throw MikaiApiError{QStringLiteral("featureUnavailable"),
            QStringLiteral("The licence feed supports type, since and order; use the catalogue for licence holders."), 422};
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!since.isEmpty()) params.insert(QStringLiteral("since"), since);
    if (!type.isEmpty()) params.insert(QStringLiteral("type"), type);
    if (!order.isEmpty()) params.insert(QStringLiteral("order"), order);
    return get(QStringLiteral("/licenses"), params);
}

QJsonArray MikaiClient::getLicenseHolders() const {
    return get(QStringLiteral("/licenses/holders")).value(QStringLiteral("result")).toArray();
}

QVector<UaPoster> MikaiClient::getAnimePosters(const QString& ref) const {
    QVector<UaPoster> out;
    const QJsonValue resultValue =
        get(QStringLiteral("/anime/") + encodePathSegment(ref) + QStringLiteral("/posters"))
            .value(QStringLiteral("result"));
    const QJsonArray items = resultValue.isObject()
        ? resultValue.toObject().value(QStringLiteral("uaPosters")).toArray()
        : resultValue.toArray();
    out.reserve(items.size());
    for (const QJsonValue& value : items) {
        const QJsonObject raw = value.toObject();
        UaPoster poster;
        poster.id = raw.value(QStringLiteral("id")).toVariant().toLongLong();
        poster.is_selected = raw.value(QStringLiteral("isSelected")).toBool(false);
        poster.author = raw.value(QStringLiteral("author")).toString();
        if (raw.value(QStringLiteral("team")).isObject()) {
            poster.team = parseTeam(raw.value(QStringLiteral("team")).toObject());
        }
        poster.images = parsePosterSet(raw.value(QStringLiteral("images")).toObject());
        out.append(poster);
    }
    return out;
}

QJsonObject MikaiClient::getUaPosters(int page, int limit, const QString& author,
                                      std::optional<qint64> teamId, const QString& since, const QString& order) const {
    if (!author.isEmpty() || teamId)
        throw MikaiApiError{QStringLiteral("featureUnavailable"),
            QStringLiteral("The poster feed supports since and order; author and team are attribution fields."), 422};
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!since.isEmpty()) params.insert(QStringLiteral("since"), since);
    if (!order.isEmpty()) params.insert(QStringLiteral("order"), order);
    return get(QStringLiteral("/posters/ua"), params);
}

QJsonObject MikaiClient::getCharacters(const QString& search, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!search.trimmed().isEmpty()) params.insert(QStringLiteral("search"), search.trimmed());
    return get(QStringLiteral("/characters"), params);
}

QJsonObject MikaiClient::getCharacter(const QString& ref) const {
    return get(QStringLiteral("/characters/") + encodePathSegment(ref)).value(QStringLiteral("result")).toObject();
}

// ── API v1.5 Tier 2: Device Auth & Account (/auth/device*, /me/*) ─────────

QJsonObject MikaiClient::startDeviceAuth(const QString& clientName) const {
    QJsonObject body;
    if (!clientName.trimmed().isEmpty()) {
        body.insert(QStringLiteral("clientName"), clientName.trimmed());
    }
    return post(QStringLiteral("/auth/device"), body).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::pollDeviceAuthToken(const QString& deviceCode) const {
    QJsonObject body;
    body.insert(QStringLiteral("deviceCode"), deviceCode);
    return post(QStringLiteral("/auth/device/token"), body).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::cancelDeviceAuth(const QString& deviceCode) const {
    QJsonObject body;
    body.insert(QStringLiteral("deviceCode"), deviceCode);
    return post(QStringLiteral("/auth/device/cancel"), body);
}

QJsonObject MikaiClient::revokeMyApiKey() const {
    return del(QStringLiteral("/me/key"));
}

QJsonObject MikaiClient::getMyList(const QString& status, int page, int limit,
                                   const QString& sort, const QString& order) const {
    if (!sort.isEmpty() || !order.isEmpty())
        throw MikaiApiError{QStringLiteral("featureUnavailable"), QStringLiteral("Account lists are ordered by status change time by the service."), 422};
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!status.trimmed().isEmpty()) params.insert(QStringLiteral("status"), status.trimmed());
    if (!sort.trimmed().isEmpty()) params.insert(QStringLiteral("sort"), sort.trimmed());
    if (!order.trimmed().isEmpty()) params.insert(QStringLiteral("order"), order.trimmed());
    return get(QStringLiteral("/me/list"), params);
}

QJsonObject MikaiClient::getMyListEntry(const QString& ref) const {
    return get(QStringLiteral("/me/list/") + encodePathSegment(ref)).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::putMyListEntry(const QString& ref, const QJsonObject& entry) const {
    return put(QStringLiteral("/me/list/") + encodePathSegment(ref), entry).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::deleteMyListEntry(const QString& ref) const {
    return del(QStringLiteral("/me/list/") + encodePathSegment(ref));
}

QJsonObject MikaiClient::addMyListRewatch(const QString& ref, const QJsonObject& payload) const {
    return post(QStringLiteral("/me/list/") + encodePathSegment(ref) + QStringLiteral("/rewatch"), payload)
        .value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::deleteMyListRewatch(const QString& ref) const {
    return del(QStringLiteral("/me/list/") + encodePathSegment(ref) + QStringLiteral("/rewatch"));
}

QJsonObject MikaiClient::getMyHistory(int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/me/history"), params);
}

QJsonObject MikaiClient::getMySubscriptions(int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/me/subscriptions"), params);
}

QJsonObject MikaiClient::getMySubscription(const QString& ref) const {
    return get(QStringLiteral("/me/subscriptions/") + encodePathSegment(ref)).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::putMySubscription(const QString& ref, const QJsonObject& payload) const {
    return put(QStringLiteral("/me/subscriptions/") + encodePathSegment(ref), payload)
        .value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::deleteMySubscription(const QString& ref) const {
    return del(QStringLiteral("/me/subscriptions/") + encodePathSegment(ref));
}

QJsonObject MikaiClient::getMyNotifications(int page, int limit, bool unreadOnly) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    params.insert(QStringLiteral("filter"), unreadOnly ? QStringLiteral("unread") : QStringLiteral("all"));
    return get(QStringLiteral("/me/notifications"), params);
}

QJsonObject MikaiClient::markMyNotificationsRead(const QJsonObject& payload) const {
    return post(QStringLiteral("/me/notifications/read"), payload);
}

QJsonObject MikaiClient::getMyCollections(int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/me/collections"), params);
}

QJsonObject MikaiClient::createMyCollection(const QJsonObject& payload) const {
    return post(QStringLiteral("/me/collections"), payload)
        .value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::getMySavedCollections(int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/me/collections/saved"), params);
}

QJsonObject MikaiClient::getMyCollection(const QString& id) const {
    return get(QStringLiteral("/me/collections/") + encodePathSegment(id)).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::updateMyCollection(const QString& id, const QJsonObject& payload) const {
    return patch(QStringLiteral("/me/collections/") + encodePathSegment(id), payload)
        .value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::deleteMyCollection(const QString& id) const {
    return del(QStringLiteral("/me/collections/") + encodePathSegment(id));
}

QJsonObject MikaiClient::getMyCollectionAnime(const QString& id, int page, int limit,
                                            const QString& sort, const QString& order) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!sort.isEmpty()) params.insert(QStringLiteral("sort"), sort);
    if (!order.isEmpty()) params.insert(QStringLiteral("order"), order);
    return get(QStringLiteral("/me/collections/") + encodePathSegment(id) + QStringLiteral("/anime"), params);
}

QJsonObject MikaiClient::addAnimeToMyCollection(const QString& id, const QString& ref,
                                                const QJsonObject& payload) const {
    return put(QStringLiteral("/me/collections/") + encodePathSegment(id) + QStringLiteral("/anime/") + encodePathSegment(ref), payload)
        .value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::removeAnimeFromMyCollection(const QString& id, const QString& ref) const {
    return del(QStringLiteral("/me/collections/") + encodePathSegment(id) + QStringLiteral("/anime/") + encodePathSegment(ref));
}

QJsonObject MikaiClient::reorderMyCollection(const QString& id, const QJsonObject& payload) const {
    return put(QStringLiteral("/me/collections/") + encodePathSegment(id) + QStringLiteral("/order"), payload);
}

// ── API v1.5 Tier 3: Cast, Collections, Comments, Blog & Translit ─────────

QJsonObject MikaiClient::getCharacterAnime(const QString& ref, int page, int limit) const {
    // The public character detail owns its appearances. There is no /anime
    // subresource; paginate the actual returned array without inventing one.
    return pageEmbeddedArray(getCharacter(ref).value(QStringLiteral("anime")).toArray(), page, limit);
}

QJsonObject MikaiClient::getCharacterVoices(const QString& ref, int page, int limit) const {
    const auto voices = get(QStringLiteral("/characters/") + encodePathSegment(ref) + QStringLiteral("/voices"))
        .value(QStringLiteral("result"));
    if (!voices.isArray())
        throw MikaiApiError{QStringLiteral("apiShape"), QStringLiteral("Unexpected character voice response."), 502};
    return pageEmbeddedArray(voices.toArray(), page, limit);
}

QJsonObject MikaiClient::getPeople(const QString&, int, int) const {
    throw MikaiApiError{QStringLiteral("featureUnavailable"),
        QStringLiteral("The public API provides person lookup and credits, but no people search catalogue."), 422};
}

QJsonObject MikaiClient::getPerson(const QString& ref) const {
    return get(QStringLiteral("/people/") + encodePathSegment(ref)).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::getPersonAnime(const QString&, int, int) const {
    throw MikaiApiError{QStringLiteral("featureUnavailable"),
        QStringLiteral("Use the person's voice roles or staff credits; there is no combined anime endpoint."), 422};
}

QJsonObject MikaiClient::getPersonVoices(const QString& ref, int page, int limit,
                                       const QString& language, const QString& sort) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!language.isEmpty()) params.insert(QStringLiteral("lang"), language);
    if (!sort.isEmpty()) params.insert(QStringLiteral("sort"), sort);
    return get(QStringLiteral("/people/") + encodePathSegment(ref) + QStringLiteral("/voices"), params);
}

QJsonObject MikaiClient::getPersonStaff(const QString& ref, int page, int limit, const QString& sort) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!sort.isEmpty()) params.insert(QStringLiteral("sort"), sort);
    return get(QStringLiteral("/people/") + encodePathSegment(ref) + QStringLiteral("/staff"), params);
}

QJsonObject MikaiClient::getAnimeCharacters(const QString& ref, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/anime/") + encodePathSegment(ref) + QStringLiteral("/characters"), params);
}

QJsonObject MikaiClient::getAnimeStaff(const QString& ref, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/anime/") + encodePathSegment(ref) + QStringLiteral("/staff"), params);
}

QJsonObject MikaiClient::getCollections(const QString& search, int page, int limit,
                                        const QString& sort, const QString& order) const {
    if (!order.isEmpty())
        throw MikaiApiError{QStringLiteral("featureUnavailable"), QStringLiteral("Collection catalogue ordering is selected by sort."), 422};
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!search.trimmed().isEmpty()) params.insert(QStringLiteral("search"), search.trimmed());
    if (!sort.trimmed().isEmpty()) params.insert(QStringLiteral("sort"), sort.trimmed());
    if (!order.trimmed().isEmpty()) params.insert(QStringLiteral("order"), order.trimmed());
    return get(QStringLiteral("/collections"), params);
}

QJsonObject MikaiClient::getCollection(const QString& ref) const {
    return get(QStringLiteral("/collections/") + encodePathSegment(ref)).value(QStringLiteral("result")).toObject();
}

QJsonObject MikaiClient::getCollectionAnime(const QString& ref, int page, int limit,
                                          const QString& sort, const QString& order) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!sort.isEmpty()) params.insert(QStringLiteral("sort"), sort);
    if (!order.isEmpty()) params.insert(QStringLiteral("order"), order);
    return get(QStringLiteral("/collections/") + encodePathSegment(ref) + QStringLiteral("/anime"), params);
}

QJsonObject MikaiClient::getCollectionComments(const QString& ref, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/collections/") + encodePathSegment(ref) + QStringLiteral("/comments"), params);
}

QJsonObject MikaiClient::getUserCollections(const QString& username, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/users/") + encodePathSegment(username) + QStringLiteral("/collections"), params);
}

QJsonObject MikaiClient::getComments(const QString& targetType, const QString& targetRef,
                                     int page, int limit) const {
    if (!targetType.isEmpty() || !targetRef.isEmpty()) {
        if (targetRef.isEmpty()) throw MikaiApiError{QStringLiteral("invalid_reference"), QStringLiteral("A comment target is required."), 422};
        if (targetType == QLatin1String("anime")) return getAnimeComments(targetRef, page, limit);
        if (targetType == QLatin1String("blog")) return getBlogPostComments(targetRef, page, limit);
        if (targetType == QLatin1String("collection")) return getCollectionComments(targetRef, page, limit);
        throw MikaiApiError{QStringLiteral("invalid_parameter"), QStringLiteral("Unknown comment target type."), 422};
    }
    return get(QStringLiteral("/comments"), {{QStringLiteral("page"), QString::number(page)},
                                             {QStringLiteral("limit"), QString::number(limit)}});
}

QJsonObject MikaiClient::getAnimeComments(const QString& ref, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/anime/") + encodePathSegment(ref) + QStringLiteral("/comments"), params);
}

QJsonObject MikaiClient::getBlogPostComments(const QString& slug, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/blog/posts/") + encodePathSegment(slug) + QStringLiteral("/comments"), params);
}

QJsonObject MikaiClient::getCommentReplies(const QString& id, int page, int limit) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    return get(QStringLiteral("/comments/") + encodePathSegment(id) + QStringLiteral("/replies"), params);
}

QJsonObject MikaiClient::getBlogPosts(int page, int limit, const QString& tag,
                                     const QString& search, const QString& sort, const QString& order) const {
    QMap<QString, QString> params{{QStringLiteral("page"), QString::number(page)},
                                  {QStringLiteral("limit"), QString::number(limit)}};
    if (!tag.trimmed().isEmpty()) params.insert(QStringLiteral("tag"), tag.trimmed());
    if (!search.trimmed().isEmpty()) params.insert(QStringLiteral("q"), search.trimmed());
    if (!sort.trimmed().isEmpty()) params.insert(QStringLiteral("sort"), sort.trimmed());
    if (!order.trimmed().isEmpty()) params.insert(QStringLiteral("order"), order.trimmed());
    return get(QStringLiteral("/blog/posts"), params);
}

QJsonObject MikaiClient::getBlogPost(const QString& slug) const {
    return get(QStringLiteral("/blog/posts/") + encodePathSegment(slug)).value(QStringLiteral("result")).toObject();
}

QJsonArray MikaiClient::getBlogTags() const {
    return get(QStringLiteral("/blog/tags")).value(QStringLiteral("result")).toArray();
}

QJsonObject MikaiClient::transliterate(const QString& text, const QString& system,
                                      const QString& language, const QString& mode) const {
    if (language != QLatin1String("ja") && language != QLatin1String("zh") && language != QLatin1String("ko") && language != QLatin1String("en"))
        throw MikaiApiError{QStringLiteral("invalid_parameter"), QStringLiteral("Unsupported transliteration language."), 422};
    QJsonObject body{{QStringLiteral("text"), text}, {QStringLiteral("lang"), language}};
    if (!system.trimmed().isEmpty()) body.insert(QStringLiteral("system"), system.trimmed());
    if (!mode.trimmed().isEmpty()) body.insert(QStringLiteral("mode"), mode.trimmed());
    return post(QStringLiteral("/translit"), body).value(QStringLiteral("result")).toObject();
}

QJsonArray MikaiClient::getTranslitSystems() const {
    return get(QStringLiteral("/translit/systems")).value(QStringLiteral("result")).toArray();
}

QByteArray MikaiClient::fetchBytes(
    const QString& url, int timeoutMs,
    const std::function<void(qint64, qint64)>& progress, Redirects redirects,
    qint64 maxResponseBytes) const {
    QNetworkRequest request{QUrl(url)};
    // Artwork keeps to its own origin. A pinned payload may follow a mirror to
    // another https host: HuggingFace answers resolve/ with a CDN redirect, and
    // NoLessSafe still refuses an https-to-http downgrade.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         redirects == Redirects::FollowSafe
                             ? QNetworkRequest::NoLessSafeRedirectPolicy
                             : QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("User-Agent", apiUserAgent().toUtf8());
    const int timeout = timeoutMs > 0 ? timeoutMs : kArtworkTimeoutMs;
    // A nonpositive override must not silently restore unbounded buffering.
    const qint64 budget = maxResponseBytes > 0 ? maxResponseBytes : kMaxArtworkBytes;
    HttpFetchOptions options{timeout, false, progress, budget};
    if (redirects == Redirects::FollowSafe) options.acceptUrl = isPublicHttpsUrl;
    const HttpFetchResult result = runBlockingFetch(managerForThread(), request, options);
    if (result.cancelled) {
        throw MikaiApiError(QStringLiteral("cancelled"), QStringLiteral("the request was cancelled"), 0);
    }
    if (result.redirectRejected) {
        throw MikaiApiError(QStringLiteral("unsafe_redirect"),
                            QStringLiteral("the download URL or redirect is not safe"), 0);
    }
    if (result.responseTooLarge) {
        throw MikaiApiError(QStringLiteral("response_too_large"),
                            QStringLiteral("the response exceeded the %1-byte limit").arg(budget), 0);
    }
    const QString transportError = apiTransportError(result, timeout);
    if (!transportError.isEmpty() && !isHttpStatusError(result.status)) {
        throw MikaiApiError(QStringLiteral("network_error"), transportError, 0);
    }
    if (isHttpStatusError(result.status)) {
        // Artwork mirrors answer with a bare status, but an API-shaped envelope
        // would still carry the documented code and message, so it is decoded
        // here rather than discarded.
        throw apiErrorFromHttp(result, transportError);
    }
    return result.body;
}

QString MikaiClient::apiKey() const {
    QMutexLocker locker(&keyMutex_);
    return apiKey_;
}

ApiKeySaveResult MikaiClient::setApiKey(const QString& apiKey) {
    const QString candidate = apiKey.trimmed();
    // Publish the active key only after its atomic file save succeeds.
    QString reason;
    if (!writeEnvFile(envFilePath(), candidate, &reason)) {
        return ApiKeySaveResult{false, reason};
    }
    {
        // Publish the key and reset its quota generation atomically.
        QMutexLocker locker(&keyMutex_);
        apiKey_ = candidate;
        limiter_.reset();
    }
    return ApiKeySaveResult{true, {}};
}

QMap<QString, QVariant> MikaiClient::validateApiKey(const QString& candidateKey) const {
    const QString key = candidateKey.trimmed();
    QNetworkRequest request{QUrl(baseUrl_ + QStringLiteral("/me"))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", apiUserAgent().toUtf8());
    if (!key.isEmpty()) {
        request.setRawHeader(kApiHeader, key.toUtf8());
    }

    HttpFetchResult result;
    try {
        const CredentialSlot saved = credentialSlot();
        if (!key.isEmpty() && key == saved.key) {
            // Validation tests the fixed candidate, not whichever key becomes
            // current while it parks. Its quota must therefore stay with the
            // candidate's original epoch even if Save releases this waiter.
            limiter_.acquireSlot();
            result = runBlockingFetch(managerForThread(), request,
                                      HttpFetchOptions{kValidateTimeoutMs, false, {}, kCredentialJsonBudget});
            const int status = result.status;
            limiter_.applyQuota(result.quota.limit, result.quota.remaining, result.quota.reset,
                                result.quota.retryAfter, saved.generation, status);
            if (result.cancelled) {
                throw MikaiApiError(QStringLiteral("cancelled"),
                                    QStringLiteral("the request was cancelled"), 0);
            }
        } else {
            // A candidate key, anonymous access included, has its own quota:
            // keep its response out of the saved key's counter.
            result = runBlockingFetch(managerForThread(), request,
                                      HttpFetchOptions{kValidateTimeoutMs, false, {}, kCredentialJsonBudget});
            if (result.cancelled) {
                throw MikaiApiError(QStringLiteral("cancelled"),
                                    QStringLiteral("the request was cancelled"), 0);
            }
        }
        requireJsonBudget(result);
        const QString transportError = apiTransportError(result, kValidateTimeoutMs);
        if (!transportError.isEmpty() && !isHttpStatusError(result.status)) {
            throw MikaiApiError(QStringLiteral("network_error"), transportError, 0);
        }
        if (isHttpStatusError(result.status)) {
            // A disabled or invalid key is an HTTP answer first, and its
            // envelope is the only thing that says which of the two it is.
            const MikaiApiError http = apiErrorFromHttp(result, transportError);
            QMap<QString, QVariant> refused;
            refused.insert(QStringLiteral("valid"), false);
            refused.insert(QStringLiteral("error_code"), http.code);
            refused.insert(QStringLiteral("error"), http.message);
            return refused;
        }
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(result.body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            throw MikaiApiError(QStringLiteral("http_error"), QStringLiteral("non-JSON response"),
                                result.status);
        }

        const QJsonObject data = document.object();
        QMap<QString, QVariant> out;
        if (data.value(QStringLiteral("ok")).toBool()) {
            const QJsonObject payload = data.value(QStringLiteral("result")).toObject();
            const bool authenticated = payload.value(QStringLiteral("authenticated")).toBool();
            out.insert(QStringLiteral("valid"), true);
            out.insert(QStringLiteral("authenticated"), authenticated);
            out.insert(QStringLiteral("rate_limit"),
                       payload.value(QStringLiteral("rateLimitPerMin"))
                           .toInt(authenticated ? kApiKeyedRequestsPerMinute
                                                : kApiAnonymousRequestsPerMinute));
            out.insert(QStringLiteral("name"), payload.value(QStringLiteral("name")).toString());
            if (payload.contains(QStringLiteral("level"))) {
                out.insert(QStringLiteral("level"), payload.value(QStringLiteral("level")).toString());
            }
            if (payload.value(QStringLiteral("user")).isObject()) {
                out.insert(QStringLiteral("user"),
                           payload.value(QStringLiteral("user")).toObject().toVariantMap());
            }
        } else {
            const QJsonObject error = data.value(QStringLiteral("error")).toObject();
            out.insert(QStringLiteral("valid"), false);
            out.insert(QStringLiteral("error_code"),
                       error.value(QStringLiteral("code")).toString(QStringLiteral("unknown")));
            out.insert(QStringLiteral("error"), error.value(QStringLiteral("message"))
                                                    .toString(QStringLiteral("invalid key")));
        }
        return out;
    } catch (const MikaiApiError& error) {
        QMap<QString, QVariant> out;
        out.insert(QStringLiteral("valid"), false);
        out.insert(QStringLiteral("error_code"), error.code);
        out.insert(QStringLiteral("error"), error.message);
        return out;
    }
}

RateLimitState MikaiClient::rateLimitState() const {
    QMutexLocker locker(&keyMutex_);
    return limiter_.state(!apiKey_.isEmpty());
}

}  // namespace mikai::backend
