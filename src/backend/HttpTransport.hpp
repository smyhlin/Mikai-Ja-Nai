#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QMap>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkRequest;

namespace mikai::backend {

// Shared blocking transport used by API, stream and download callers.

// Quota headers are classified case-insensitively.
enum class QuotaHeader { kNone, kLimit, kRemaining, kReset, kRetryAfter };

QuotaHeader classifyQuotaHeader(QByteArrayView name);
std::optional<int> quotaHeaderValue(const QString& value);

// The quota snapshot a reply's four headers describe.
struct QuotaSnapshot {
    std::optional<int> limit;
    std::optional<int> remaining;
    std::optional<int> reset;
    std::optional<int> retryAfter;
};

// Transport outcome; callers retain their own error wording.
struct HttpFetchResult {
    int status = 0;
    QByteArray body;
    bool cancelled = false;
    bool timedOut = false;
    bool responseTooLarge = false;
    bool redirectRejected = false;
    QString networkError;
    QuotaSnapshot quota;
    QString cacheControl;
    QByteArray etag;
    // Raw Location from a single-hop request with an explicit manual policy.
    QByteArray redirectLocation;
    // Present only when `HttpFetchOptions::collectHeaders` asked for it.
    QMap<QString, QString> headers;
};

struct HttpFetchOptions {
    int timeoutMs = 20000;
    // Collect arbitrary headers only for callers that need them.
    bool collectHeaders = false;
    std::function<void(qint64 received, qint64 total)> progress;
    qint64 maxResponseBytes = 0;
    // Validate the initial URL and every followed redirect before contacting it.
    // Credential-bearing requests still stay on their original origin.
    std::function<bool(const QUrl&)> acceptUrl = {};
};

enum class HttpMethod { Get, Post, Put, Patch, Delete };

// Runs one bounded HTTP request (GET/POST/PUT/PATCH/DELETE) with optional body on the calling thread;
// retry policy remains with callers.
HttpFetchResult runBlockingRequest(QNetworkAccessManager* manager, HttpMethod method,
                                   const QNetworkRequest& request,
                                   const QByteArray& body,
                                   const HttpFetchOptions& options);

// Runs one bounded GET on the calling thread; retry policy remains with callers.
HttpFetchResult runBlockingFetch(QNetworkAccessManager* manager, const QNetworkRequest& request,
                                 const HttpFetchOptions& options);

// Public HTTPS download policy: reject userinfo and local/private address literals.
// This is URL validation, not DNS resolution or a DNS-rebinding defence.
bool isPublicHttpsUrl(const QUrl& url);

// Lazily creates a manager on the calling thread and retires it with that thread.
QNetworkAccessManager* transportManagerForThread();

}  // namespace mikai::backend
