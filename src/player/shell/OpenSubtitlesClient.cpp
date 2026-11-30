#include "OpenSubtitlesClient.hpp"

#include <backend/HttpTransport.hpp>
#include <backend/Cancellation.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QDeadlineTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QHostInfo>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkProxy>
#include <QtNetwork/QNetworkProxyFactory>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QSslConfiguration>

#include <algorithm>

namespace mplayer {
namespace shell {
namespace {

constexpr char kBaseUrl[] = "https://api.opensubtitles.com/api/v1";
#ifdef MIKAI_PROJECT_VERSION
constexpr char kUserAgent[] = "Mikai Ja Nai " MIKAI_PROJECT_VERSION;
#else
constexpr char kUserAgent[] = "Mikai Ja Nai";
#endif
constexpr qint64 kMaxJsonResponseBytes = 2 * 1024 * 1024;

QString computeOpenSubtitlesMovieHash(const QString& localPath) {
    QFile file(localPath);
    const qint64 size = file.size();
    constexpr qint64 kChunk = 65536;
    if (size < kChunk * 2 || !file.open(QIODevice::ReadOnly)) return {};
    quint64 hash = static_cast<quint64>(size);
    const auto accumulate = [&hash](const QByteArray& bytes) {
        const auto* ptr = reinterpret_cast<const unsigned char*>(bytes.constData());
        for (qsizetype i = 0; i + 8 <= bytes.size(); i += 8) {
            quint64 word = 0;
            for (int b = 0; b < 8; ++b) word |= static_cast<quint64>(ptr[i + b]) << (b * 8);
            hash += word;
        }
    };
    const QByteArray head = file.read(kChunk);
    if (head.size() != kChunk) return {};
    accumulate(head);
    if (!file.seek(size - kChunk)) return {};
    const QByteArray tail = file.read(kChunk);
    if (tail.size() != kChunk) return {};
    accumulate(tail);
    return QStringLiteral("%1").arg(hash, 16, 16, QLatin1Char('0'));
}
constexpr qint64 kMaxSubtitleResponseBytes = 10 * 1024 * 1024;
constexpr int kMaxSubtitleRedirects = 5;

QNetworkRequest makeRequest(const QString& path, const QString& apiKey) {
    QNetworkRequest request{QUrl(QString::fromLatin1(kBaseUrl) + path)};
    // The service rejects a request without these two; the key is per account.
    request.setRawHeader("Api-Key", apiKey.toUtf8());
    request.setRawHeader("User-Agent", QByteArray(kUserAgent));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    return request;
}

/// One POST on the calling thread with bounded size, timeout, and cancellation;
/// the download endpoint accepts no other verb.
QByteArray postJson(const QNetworkRequest& request, const QByteArray& body,
                    int timeoutMs, qint64 maxBytes, QString* error) {
    if (error != nullptr) error->clear();
    if (mikai::backend::WorkCancellationScope::cancellationRequested()) {
        if (error != nullptr) *error = QStringLiteral("cancelled");
        return {};
    }
    QNetworkAccessManager* manager = mikai::backend::transportManagerForThread();
    QNetworkRequest post = request;
    post.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply = manager->post(post, body);
    QByteArray payload;
    bool timedOut = false;
    bool cancelled = false;
    bool tooLarge = false;

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QTimer cancelPoll;
    cancelPoll.setInterval(100);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        timedOut = true;
        if (reply->isRunning()) reply->abort();
        loop.quit();
    });
    QObject::connect(&cancelPoll, &QTimer::timeout, &loop, [&] {
        if (mikai::backend::WorkCancellationScope::cancellationRequested()) {
            cancelled = true;
            if (reply->isRunning()) reply->abort();
            loop.quit();
        }
    });
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, [&] {
        const QByteArray chunk = reply->readAll();
        if (maxBytes > 0 && static_cast<qint64>(payload.size()) + chunk.size() > maxBytes) {
            tooLarge = true;
            payload.clear();
            if (reply->isRunning()) reply->abort();
            loop.quit();
            return;
        }
        payload.append(chunk);
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) {
        timer.start(timeoutMs);
        cancelPoll.start();
        loop.exec();
        timer.stop();
        cancelPoll.stop();
    }

    if (reply->isRunning()) {
        reply->abort();
        QEventLoop drain;
        QTimer drainTimer;
        drainTimer.setSingleShot(true);
        QObject::connect(reply, &QNetworkReply::finished, &drain, &QEventLoop::quit);
        QObject::connect(&drainTimer, &QTimer::timeout, &drain, &QEventLoop::quit);
        drainTimer.start(1000);
        if (!reply->isFinished()) drain.exec();
    }
    if (!tooLarge && !cancelled && !timedOut) {
        const QByteArray rest = reply->readAll();
        if (maxBytes > 0 && static_cast<qint64>(payload.size()) + rest.size() > maxBytes) {
            tooLarge = true;
            payload.clear();
        } else {
            payload.append(rest);
        }
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (error != nullptr) {
        if (cancelled) {
            *error = QCoreApplication::translate("OpenSubtitlesClient", "Search cancelled.");
        } else if (timedOut) {
            *error = QCoreApplication::translate("OpenSubtitlesClient", "The request timed out.");
        } else if (tooLarge) {
            *error = QCoreApplication::translate("OpenSubtitlesClient", "The reply exceeded the size limit.");
        } else if (reply->error() != QNetworkReply::NoError && status == 0) {
            *error = reply->errorString();
        } else if (status < 200 || status >= 300) {
            *error = QCoreApplication::translate("OpenSubtitlesClient", "HTTP %1").arg(status);
        }
    }
    reply->deleteLater();
    return (cancelled || timedOut || tooLarge) ? QByteArray() : payload;
}

}  // namespace

bool isSafeOpenSubtitlesDownloadUrl(const QUrl& url) {
    if (!mikai::backend::isPublicHttpsUrl(url) || url.port(443) != 443) return false;
    // POST /download documents www.opensubtitles.com; the service also uses
    // dl.opensubtitles.com. Do not extend this to arbitrary public hosts or a
    // wildcard suffix: this policy is applied before every redirect hop.
    const QString host = url.host().toLower();
    return host == QLatin1String("www.opensubtitles.com") ||
           host == QLatin1String("dl.opensubtitles.com");
}

bool isPublicOpenSubtitlesAddress(const QHostAddress& address) {
    if (!address.isGlobal() || address.isPrivateUse() || address.isUniqueLocalUnicast() ||
        address.isLinkLocal() || address.isLoopback() || address.isMulticast()) return false;
    if (address.protocol() == QAbstractSocket::IPv4Protocol) {
        return !address.isInSubnet(QHostAddress(QStringLiteral("0.0.0.0")), 8) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("100.64.0.0")), 10) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("192.0.0.0")), 24) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("192.0.2.0")), 24) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("198.18.0.0")), 15) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("198.51.100.0")), 24) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("203.0.113.0")), 24) &&
               !address.isInSubnet(QHostAddress(QStringLiteral("240.0.0.0")), 4);
    }
    // Restrict IPv6 to global unicast, excluding transition and special-use
    // prefixes. In particular an IPv4-mapped answer is never used as IPv6.
    return address.protocol() == QAbstractSocket::IPv6Protocol &&
           address.scopeId().isEmpty() &&
           address.isInSubnet(QHostAddress(QStringLiteral("2000::")), 3) &&
           !address.isInSubnet(QHostAddress(QStringLiteral("2001::")), 23) &&
           !address.isInSubnet(QHostAddress(QStringLiteral("2001:db8::")), 32) &&
           !address.isInSubnet(QHostAddress(QStringLiteral("2002::")), 16) &&
           !address.isInSubnet(QHostAddress(QStringLiteral("3fff::")), 20);
}

namespace {

QList<QHostAddress> resolveSubtitleHost(const QString& host, int timeoutMs) {
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer cancelPoll;
    QObject::connect(&cancelPoll, &QTimer::timeout, &loop, [&] {
        if (mikai::backend::WorkCancellationScope::cancellationRequested()) loop.quit();
    });
    QList<QHostAddress> addresses;
    bool finished = false;
    const int lookup = QHostInfo::lookupHost(host, &loop, [&](const QHostInfo& result) {
        if (result.error() == QHostInfo::NoError) addresses = result.addresses();
        finished = true;
        loop.quit();
    });
    timeout.start(timeoutMs);
    cancelPoll.start(100);
    loop.exec();
    if (!finished) QHostInfo::abortHostLookup(lookup);
    return addresses;
}

QNetworkRequest pinnedSubtitleRequest(const QUrl& logicalUrl, const QHostAddress& address) {
    QUrl destination = logicalUrl;
    destination.setHost(address.toString());
    QNetworkRequest request(destination);
    request.setPeerVerifyName(logicalUrl.host());
    request.setRawHeader("Host", QUrl::toAce(logicalUrl.host()));
    request.setRawHeader("User-Agent", QByteArray(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setAttribute(QNetworkRequest::Http2DirectAttribute, false);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    auto ssl = request.sslConfiguration();
    ssl.setAllowedNextProtocols({QByteArrayLiteral("http/1.1")});
    request.setSslConfiguration(ssl);
    return request;
}

QByteArray downloadPinnedSubtitle(QUrl logicalUrl, int timeoutMs, QString* error) {
    const auto fail = [error](const char* message) {
        if (error != nullptr) *error = QCoreApplication::translate("OpenSubtitlesClient", message);
        return QByteArray();
    };
    const QDeadlineTimer deadline(qMax(0, timeoutMs));
    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy::NoProxy);
    for (int redirect = 0; redirect <= kMaxSubtitleRedirects; ++redirect) {
        if (mikai::backend::WorkCancellationScope::cancellationRequested()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "Download cancelled."));
        }
        if (deadline.hasExpired()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The download timed out."));
        }
        if (!isSafeOpenSubtitlesDownloadUrl(logicalUrl)) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The service offered an unsafe download URL."));
        }

        // Decide against the logical URL so PAC and hostname proxy rules are
        // honored. A proxy requiring its own DNS cannot enforce this policy.
        const auto routes = QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(logicalUrl));
        if (routes.isEmpty() || routes.constFirst().type() != QNetworkProxy::NoProxy) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "Subtitle file downloads require a direct connection."));
        }

        const auto addresses = resolveSubtitleHost(logicalUrl.host(), int(deadline.remainingTime()));
        if (mikai::backend::WorkCancellationScope::cancellationRequested()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "Download cancelled."));
        }
        if (deadline.hasExpired()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The download timed out."));
        }
        if (addresses.isEmpty()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "Could not resolve the subtitle download host."));
        }
        if (!std::all_of(addresses.cbegin(), addresses.cend(), isPublicOpenSubtitlesAddress)) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The subtitle download host resolved to a disallowed address."));
        }

        mikai::backend::HttpFetchResult fetch;
        for (const QHostAddress& address : addresses) {
            if (deadline.hasExpired()) break;
            const mikai::backend::HttpFetchOptions options{
                int(deadline.remainingTime()), false, {}, kMaxSubtitleResponseBytes};
            fetch = mikai::backend::runBlockingFetch(
                &manager, pinnedSubtitleRequest(logicalUrl, address), options);
            if (fetch.status != 0 || fetch.timedOut || fetch.cancelled || fetch.responseTooLarge) break;
        }
        if (fetch.cancelled || mikai::backend::WorkCancellationScope::cancellationRequested()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "Download cancelled."));
        }
        if (fetch.timedOut || deadline.hasExpired()) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The download timed out."));
        }
        if (fetch.responseTooLarge) {
            return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The subtitle file exceeded the size limit."));
        }
        if (fetch.status == 301 || fetch.status == 302 || fetch.status == 303 ||
            fetch.status == 307 || fetch.status == 308) {
            if (redirect == kMaxSubtitleRedirects || fetch.redirectLocation.isEmpty()) {
                return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The subtitle download redirect could not be followed."));
            }
            const QUrl target = QUrl::fromEncoded(fetch.redirectLocation, QUrl::StrictMode);
            if (!target.isValid()) {
                return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The service offered an unsafe download URL."));
            }
            logicalUrl = logicalUrl.resolved(target);
            continue;
        }
        if (fetch.status >= 200 && fetch.status < 300 && fetch.networkError.isEmpty() && !fetch.body.isEmpty()) {
            return fetch.body;
        }
        return fail(QT_TRANSLATE_NOOP("OpenSubtitlesClient", "The subtitle download failed."));
    }
    return {};
}

}  // namespace

OpenSubtitlesSearch searchOpenSubtitles(const QString& apiKey, const QString& query,
                                        const QString& languageCode, int timeoutMs) {
    OpenSubtitlesSearch result;
    const QString trimmedKey = apiKey.trimmed();
    if (trimmedKey.isEmpty()) {
        result.error = QCoreApplication::translate("OpenSubtitlesClient", "An API key is required.");
        return result;
    }
    const QString language = languageCode.trimmed();
    const auto fillError = [&result](const QString& text) { result.error = text; };

    QUrl url(QString::fromLatin1(kBaseUrl) + QStringLiteral("/subtitles"));
    QUrlQuery params;
    const QString trimmedQuery = query.trimmed();
    if (QFileInfo::exists(trimmedQuery) && QFileInfo(trimmedQuery).isFile()) {
        const QString movieHash = computeOpenSubtitlesMovieHash(trimmedQuery);
        if (!movieHash.isEmpty()) {
            params.addQueryItem(QStringLiteral("moviehash"), movieHash);
        }
        params.addQueryItem(QStringLiteral("query"), QFileInfo(trimmedQuery).completeBaseName());
    } else {
        params.addQueryItem(QStringLiteral("query"), trimmedQuery);
    }
    if (!language.isEmpty()) params.addQueryItem(QStringLiteral("languages"), language);
    params.addQueryItem(QStringLiteral("order_by"), QStringLiteral("download_count"));
    params.addQueryItem(QStringLiteral("order_direction"), QStringLiteral("desc"));
    url.setQuery(params);

    QNetworkRequest request = makeRequest(QStringLiteral("/subtitles"), trimmedKey);
    request.setUrl(url);
    const mikai::backend::HttpFetchResult fetch = mikai::backend::runBlockingFetch(
        mikai::backend::transportManagerForThread(), request,
        mikai::backend::HttpFetchOptions{timeoutMs, false, {}, kMaxJsonResponseBytes});
    if (fetch.cancelled) {
        fillError(QCoreApplication::translate("OpenSubtitlesClient", "Search cancelled."));
        return result;
    }
    if (fetch.timedOut) {
        fillError(QCoreApplication::translate("OpenSubtitlesClient", "The request timed out."));
        return result;
    }
    if (fetch.responseTooLarge) {
        fillError(QCoreApplication::translate("OpenSubtitlesClient", "The reply exceeded the size limit."));
        return result;
    }
    if (fetch.status < 200 || fetch.status >= 300) {
        fillError(fetch.networkError.isEmpty()
                      ? QCoreApplication::translate("OpenSubtitlesClient", "HTTP %1").arg(fetch.status)
                      : fetch.networkError);
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(fetch.body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        fillError(QCoreApplication::translate("OpenSubtitlesClient", "The reply was not readable."));
        return result;
    }
    const QJsonArray data = document.object().value(QStringLiteral("data")).toArray();
    for (const QJsonValue& entry : data) {
        const QJsonObject attributes = entry.toObject().value(QStringLiteral("attributes")).toObject();
        const QJsonArray files = attributes.value(QStringLiteral("files")).toArray();
        const QString language = attributes.value(QStringLiteral("language")).toString();
        for (const QJsonValue& file : files) {
            const QJsonObject object = file.toObject();
            OpenSubtitlesHit hit;
            hit.fileId = object.value(QStringLiteral("file_id")).toInt();
            hit.language = language;
            hit.releaseName = object.value(QStringLiteral("file_name")).toString();
            hit.hearingImpaired =
                attributes.value(QStringLiteral("hearing_impaired")).toBool()
                    ? QStringLiteral("HI")
                    : QString();
            hit.downloads = attributes.value(QStringLiteral("download_count")).toInt();
            if (hit.fileId > 0) result.hits.append(hit);
        }
    }
    return result;
}

QByteArray downloadOpenSubtitles(const QString& apiKey, int fileId, QString* error,
                                 int timeoutMs) {
    if (error != nullptr) error->clear();
    const auto fail = [error](const QString& text) {
        if (error != nullptr) *error = text;
        return QByteArray();
    };
    if (apiKey.trimmed().isEmpty()) return fail(QStringLiteral("an API key is required"));
    if (fileId <= 0) return fail(QStringLiteral("no subtitle was selected"));

    QString postError;
    const QByteArray body =
        QStringLiteral("{\"file_id\":%1}").arg(fileId).toUtf8();
    const QByteArray reply =
        postJson(makeRequest(QStringLiteral("/download"), apiKey), body, timeoutMs,
                 kMaxJsonResponseBytes, &postError);
    if (!postError.isEmpty()) return fail(postError);
    const QJsonDocument document = QJsonDocument::fromJson(reply);
    const QString link = document.object().value(QStringLiteral("link")).toString().trimmed();
    if (link.isEmpty()) return fail(QStringLiteral("the service offered no file"));

    return downloadPinnedSubtitle(QUrl(link, QUrl::StrictMode), timeoutMs, error);
}

}  // namespace shell
}  // namespace mplayer
