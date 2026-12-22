#include "Streams.hpp"

#include "Diagnostics.hpp"
#include "HttpTransport.hpp"
#include "Cancellation.hpp"

#include <QByteArray>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QWaitCondition>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <QtEndian>

namespace mikai::backend {
namespace {

QMap<QString, QString> siteHeaders(const QString& accept) {
    QMap<QString, QString> headers;
    headers.insert(QStringLiteral("User-Agent"), kUserAgent);
    headers.insert(QStringLiteral("Accept-Language"), QStringLiteral("uk-UA,uk;q=0.9,en;q=0.8"));
    if (!accept.isEmpty()) {
        headers.insert(QStringLiteral("Accept"), accept);
    }
    return headers;
}

QMap<QString, QString> pageHeaderSet() {
    return siteHeaders(
        QStringLiteral("text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"));
}

QMap<QString, QString> mediaHeaderSet() { return siteHeaders(QStringLiteral("*/*")); }

QMap<QString, QString> bareHeaderSet() {
    QMap<QString, QString> headers;
    headers.insert(QStringLiteral("User-Agent"), kUserAgent);
    return headers;
}

bool retryableStatus(int status) {
    return status == 429 || status == 500 || status == 502 || status == 503 || status == 504;
}

// Retry-After is advisory and sometimes nonsense, so clamp it the way the
// Python client does; fall back to a growing linear backoff.
double retryDelaySeconds(const QMap<QString, QString>& headers, int attempt) {
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        if (it.key().compare(QLatin1String("Retry-After"), Qt::CaseInsensitive) == 0 &&
            !it.value().isEmpty()) {
            bool ok = false;
            const double seconds = it.value().toDouble(&ok);
            if (ok && std::isfinite(seconds)) {
                return std::min(2.0, std::max(0.25, seconds));
            }
        }
    }
    return 0.4 * (attempt + 1);
}

namespace aes256gcm {

constexpr uint8_t kSbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16,
};

constexpr uint8_t kRcon[11] = {0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};

inline uint8_t xtime(uint8_t x) { return static_cast<uint8_t>((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00)); }

void expandKey256(const uint8_t key[32], uint8_t rk[240]) {
    std::copy(key, key + 32, rk);
    int bytes = 32;
    int rcon = 1;
    uint8_t temp[4];
    while (bytes < 240) {
        for (int i = 0; i < 4; ++i) temp[i] = rk[bytes - 4 + i];
        if (bytes % 32 == 0) {
            const uint8_t t = temp[0];
            temp[0] = kSbox[temp[1]] ^ kRcon[rcon++];
            temp[1] = kSbox[temp[2]];
            temp[2] = kSbox[temp[3]];
            temp[3] = kSbox[t];
        } else if (bytes % 32 == 16) {
            for (int i = 0; i < 4; ++i) temp[i] = kSbox[temp[i]];
        }
        for (int i = 0; i < 4; ++i) {
            rk[bytes] = rk[bytes - 32] ^ temp[i];
            ++bytes;
        }
    }
}

void encryptBlock(const uint8_t in[16], uint8_t out[16], const uint8_t rk[240]) {
    uint8_t s[16];
    for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
    for (int round = 1; round <= 14; ++round) {
        for (int i = 0; i < 16; ++i) s[i] = kSbox[s[i]];
        uint8_t t;
        t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
        std::swap(s[2], s[10]); std::swap(s[6], s[14]);
        t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
        if (round < 14) {
            for (int c = 0; c < 4; ++c) {
                uint8_t* col = s + 4 * c;
                const uint8_t a = col[0], b = col[1], d = col[2], e = col[3];
                const uint8_t u = a ^ b ^ d ^ e;
                col[0] ^= u ^ xtime(a ^ b);
                col[1] ^= u ^ xtime(b ^ d);
                col[2] ^= u ^ xtime(d ^ e);
                col[3] ^= u ^ xtime(e ^ a);
            }
        }
        const uint8_t* rkp = rk + 16 * round;
        for (int i = 0; i < 16; ++i) s[i] ^= rkp[i];
    }
    std::copy(s, s + 16, out);
}

void gfMul(uint8_t x[16], const uint8_t y[16]) {
    uint8_t z[16] = {};
    uint8_t v[16];
    std::copy(y, y + 16, v);
    for (int i = 0; i < 128; ++i) {
        if ((x[i / 8] >> (7 - (i % 8))) & 1) {
            for (int j = 0; j < 16; ++j) z[j] ^= v[j];
        }
        const bool lsb = (v[15] & 1) != 0;
        for (int j = 15; j > 0; --j) {
            v[j] = static_cast<uint8_t>((v[j] >> 1) | ((v[j - 1] & 1) << 7));
        }
        v[0] >>= 1;
        if (lsb) v[0] ^= 0xe1;
    }
    std::copy(z, z + 16, x);
}

bool decrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& ctWithTag,
             QByteArray* outPlain) {
    if (key.size() != 32 || iv.size() != 12 || ctWithTag.size() < 16 || outPlain == nullptr) {
        return false;
    }
    uint8_t rk[240];
    expandKey256(reinterpret_cast<const uint8_t*>(key.constData()), rk);

    uint8_t zero[16] = {};
    uint8_t h[16] = {};
    encryptBlock(zero, h, rk);

    uint8_t j0[16] = {};
    std::copy(reinterpret_cast<const uint8_t*>(iv.constData()),
              reinterpret_cast<const uint8_t*>(iv.constData()) + 12, j0);
    j0[15] = 1;

    const qsizetype ctLen = ctWithTag.size() - 16;
    const auto* ct = reinterpret_cast<const uint8_t*>(ctWithTag.constData());
    const uint8_t* tag = ct + ctLen;

    uint8_t ghash[16] = {};
    for (qsizetype off = 0; off < ctLen; off += 16) {
        const qsizetype n = std::min<qsizetype>(16, ctLen - off);
        for (qsizetype i = 0; i < n; ++i) ghash[i] ^= ct[off + i];
        gfMul(ghash, h);
    }
    uint8_t lenBlock[16] = {};
    const uint64_t ctBits = static_cast<uint64_t>(ctLen) * 8ULL;
    for (int i = 0; i < 8; ++i) {
        lenBlock[8 + i] = static_cast<uint8_t>((ctBits >> (56 - 8 * i)) & 0xff);
    }
    for (int i = 0; i < 16; ++i) ghash[i] ^= lenBlock[i];
    gfMul(ghash, h);

    uint8_t s0[16] = {};
    encryptBlock(j0, s0, rk);
    uint8_t diff = 0;
    for (int i = 0; i < 16; ++i) diff |= static_cast<uint8_t>((ghash[i] ^ s0[i]) ^ tag[i]);
    if (diff != 0) return false;

    outPlain->resize(ctLen);
    uint8_t ctr[16];
    std::copy(j0, j0 + 16, ctr);
    uint8_t stream[16];
    auto* plain = reinterpret_cast<uint8_t*>(outPlain->data());
    for (qsizetype off = 0; off < ctLen; off += 16) {
        for (int i = 15; i >= 12; --i) {
            if (++ctr[i] != 0) break;
        }
        encryptBlock(ctr, stream, rk);
        const qsizetype n = std::min<qsizetype>(16, ctLen - off);
        for (qsizetype i = 0; i < n; ++i) plain[off + i] = ct[off + i] ^ stream[i];
    }
    return true;
}

}  // namespace aes256gcm

// MoonAnime wraps its iframe HTML in an AES-256-GCM + zlib-deflate script envelope
// whose 32-byte key is split between a slice of the octet-stream payload and an
// inline atob('...') share. Unwrap it when present; return the original HTML otherwise.
QString unwrapMoonEnvelope(const QString& html, const QString& pageUrl) {
    static const QRegularExpression octetPattern(
        QStringLiteral("<script[^>]*type=[\"']application/octet-stream[\"'][^>]*>([^<]+)</script>"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch octetMatch = octetPattern.match(html);
    if (!octetMatch.hasMatch()) {
        return html;
    }

    QString b64 = octetMatch.captured(1);
    b64.remove(QRegularExpression(QStringLiteral("\\s+")));
    const QByteArray raw = QByteArray::fromBase64(b64.toLatin1());

    static const QRegularExpression slicePattern(QStringLiteral("\\.slice\\((\\d+),(\\d+)\\)"));
    const QRegularExpressionMatch sliceMatch = slicePattern.match(html);
    static const QRegularExpression keySharePattern(
        QStringLiteral("atob\\(['\"]([A-Za-z0-9+/=]{40,48})['\"]\\)"));
    const QRegularExpressionMatch keyShareMatch = keySharePattern.match(html);
    if (!sliceMatch.hasMatch() || !keyShareMatch.hasMatch()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime envelope metadata not found in %1").arg(pageUrl)));
    }

    const qsizetype s0 = sliceMatch.captured(1).toLongLong();
    const qsizetype s1 = sliceMatch.captured(2).toLongLong();
    const QByteArray share2 = QByteArray::fromBase64(keyShareMatch.captured(1).toLatin1());
    if (s0 < 0 || s1 <= s0 || s1 > raw.size() || (s1 - s0) != 32 || share2.size() != 32) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime envelope key invalid in %1").arg(pageUrl)));
    }

    QByteArray key(32, Qt::Uninitialized);
    for (int i = 0; i < 32; ++i) {
        key[i] = static_cast<char>(static_cast<uint8_t>(raw.at(s0 + i)) ^
                                   static_cast<uint8_t>(share2.at(i)));
    }

    QByteArray payload;
    payload.reserve(raw.size() - 32);
    payload.append(raw.constData(), s0);
    payload.append(raw.constData() + s1, raw.size() - s1);
    if (payload.size() < 12 + 16) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime envelope payload too short in %1").arg(pageUrl)));
    }

    QByteArray compressed;
    if (!aes256gcm::decrypt(key, payload.left(12), payload.mid(12), &compressed)) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime envelope decryption failed in %1").arg(pageUrl)));
    }

    // Qt's qUncompress expects a 4-byte big-endian expected-size prefix before
    // the RFC 1950 zlib stream produced by DecompressionStream('deflate').
    QByteArray prefixed;
    prefixed.resize(4 + compressed.size());
    const quint32 hint = static_cast<quint32>(
        std::min<qsizetype>(std::max<qsizetype>(compressed.size() * 8, 65536), 64 * 1024 * 1024));
    qToBigEndian(hint, reinterpret_cast<uchar*>(prefixed.data()));
    std::copy(compressed.cbegin(), compressed.cend(), prefixed.begin() + 4);
    const QByteArray inflated = qUncompress(prefixed);
    if (inflated.isEmpty()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime envelope inflate failed in %1").arg(pageUrl)));
    }
    return QString::fromUtf8(inflated);
}

// The bootstrap uses a rolling XOR seeded by byte zero and a 32-byte key.
QString decodeMoonPayload(const QString& html, const QString& pageUrl) {
    const QString resolvedHtml = unwrapMoonEnvelope(html, pageUrl);
    static const QRegularExpression blobPattern(QStringLiteral("atob\\(\"([A-Za-z0-9+/=]{100,})\"\\)"));
    const QRegularExpressionMatch blobMatch = blobPattern.match(resolvedHtml);
    if (!blobMatch.hasMatch()) {
        // P1-05: every URL in an exception is wrapped with redactDiagnostic()
        // at construction, so a signed URL (token in path and query) can never
        // reach logs or the UI through the exception chain.
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime payload not found in %1").arg(pageUrl)));
    }

    const QByteArray cipher = QByteArray::fromBase64(blobMatch.captured(1).toLatin1());
    if (cipher.size() < 34) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime payload too short in %1").arg(pageUrl)));
    }
    const char* key = cipher.constData() + 1;
    const char* enc = cipher.constData() + 33;
    const int length = cipher.size() - 33;
    QByteArray out(length, Qt::Uninitialized);
    unsigned char k = static_cast<unsigned char>(cipher.at(0));
    for (int i = 0; i < length; ++i) {
        const unsigned char kb = static_cast<unsigned char>(key[i % 32]);
        const unsigned char e = static_cast<unsigned char>(enc[i]);
        out[i] = static_cast<char>(e ^ kb ^ k);
        k = static_cast<unsigned char>((e + kb) & 255);
    }
    return QString::fromUtf8(out);
}

bool knownMoonSegmentType(const QString& type) {
    return type == QLatin1String("opening") || type == QLatin1String("ending") ||
           type == QLatin1String("recap") || type == QLatin1String("mixed_opening") ||
           type == QLatin1String("mixed_ending");
}

}  // namespace

QString detectSite(const QString& pageUrl) {
    const QUrl url(pageUrl);
    const QString host = url.host().toLower();
    const QString path = url.path().toLower();
    const auto hostIsOrSubdomainOf = [&host](const QString& domain) {
        return host == domain || host.endsWith(QLatin1Char('.') + domain);
    };
    if (url.isValid() && !url.host().isEmpty() &&
        (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0 ||
         url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0)) {
        if (hostIsOrSubdomainOf(QStringLiteral("ashdi.vip")) &&
            path.startsWith(QStringLiteral("/vod/")) && path.size() > 5) {
            return QStringLiteral("ashdi");
        }
        if (hostIsOrSubdomainOf(QStringLiteral("moonanime.art")) &&
            path.startsWith(QStringLiteral("/iframe/")) && path.size() > 8) {
            return QStringLiteral("moon");
        }
        if (hostIsOrSubdomainOf(QStringLiteral("tortuga.tw")) &&
            path.startsWith(QStringLiteral("/vod/")) && path.size() > 5) {
            return QStringLiteral("tortuga");
        }
        if (path.endsWith(QStringLiteral(".m3u8")) || path.endsWith(QStringLiteral(".mp4")) ||
            path.endsWith(QStringLiteral(".mkv")) || path.endsWith(QStringLiteral(".webm")) ||
            path.endsWith(QStringLiteral(".mov")) || path.endsWith(QStringLiteral(".m4v")) ||
            path.endsWith(QStringLiteral(".ts")) || path.endsWith(QStringLiteral(".avi")) ||
            path.endsWith(QStringLiteral(".flv")) || path.endsWith(QStringLiteral(".ogv"))) {
            return QStringLiteral("direct");
        }
    }
    throw std::invalid_argument(
        redactDiagnostic(QStringLiteral("unsupported episode url: ") + pageUrl).toStdString());
}

QString fetchText(QNetworkAccessManager* manager, const QString& url,
                  const QMap<QString, QString>& headers) {
    for (int attempt = 0; attempt <= kFetchRetries; ++attempt) {
        QNetworkRequest request{QUrl(url)};
        request.setRawHeader("User-Agent", kUserAgent.toUtf8());
        for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
            request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
        }

        // T-403: the shared transport loop carries this scraper's timeout and
        // collects the raw headers the backoff below consults.
        const HttpFetchResult result =
            runBlockingFetch(manager, request, HttpFetchOptions{kTimeoutMs, true, {}});
        // T-305: transport failures - a timeout, a remote close, a refused
        // connection - retry with the same clamp-and-backoff the 429/5xx
        // path uses. Qt reports a definite HTTP error answer as a network
        // error too, so a bare error string is not enough to classify: a
        // status this scraper treats as final (403, 404, ...) fails at once
        // instead of burning the budget on an answer that cannot change.
        // Only a cancellation is final for the transport classes, because the
        // caller asked to stop. The budget is the loop counter itself, shared
        // with the HTTP status retries, so the total attempt count stays
        // bounded.
        const bool transportFailure =
            (result.timedOut || !result.networkError.isEmpty()) && result.status < 400;
        const bool retryable =
            !result.cancelled && (transportFailure || retryableStatus(result.status));
        if (result.cancelled) {
            throw StreamError(redactDiagnostic(
                QStringLiteral("GET failed for %1: the request was cancelled").arg(url)));
        }
        if (retryable) {
            if (attempt < kFetchRetries) {
                int remainingMs =
                    static_cast<int>(retryDelaySeconds(result.headers, attempt) * 1000.0);
                // P1-05 (rung 3): an interruptible QWaitCondition wait, not a
                // blocking sleep, on the 2-thread stream pool. The same
                // retryDelaySeconds() backoff (0.25-2.0 s) in 200 ms slices,
                // so cancellation is still observed at most a slice late.
                // No waker is wired to this wait yet: it times out per slice
                // and the cancellation check above runs each time round.
                QMutex backoffMutex;
                QWaitCondition backoffWait;
                QMutexLocker backoffLocker(&backoffMutex);
                while (remainingMs > 0) {
                    if (WorkCancellationScope::cancellationRequested()) {
                        throw StreamError(redactDiagnostic(
                            QStringLiteral("GET failed for %1: the request was cancelled")
                                .arg(url)));
                    }
                    const int sleepMs = std::min(200, remainingMs);
                    backoffWait.wait(&backoffMutex, sleepMs);
                    remainingMs -= sleepMs;
                }
                if (WorkCancellationScope::cancellationRequested()) {
                    throw StreamError(redactDiagnostic(
                        QStringLiteral("GET failed for %1: the request was cancelled")
                            .arg(url)));
                }
                continue;
            }
            // T-305: reachable now that transport classes joined the retry
            // budget - the last attempt failed in a retryable way and there
            // are no attempts left to spend on it, so name what it was.
            const QString detail =
                result.timedOut
                    ? QStringLiteral("timed out after %1 ms").arg(kTimeoutMs)
                    : result.status >= 400
                          ? QStringLiteral("HTTP %1").arg(result.status)
                          : result.networkError;
            throw StreamError(redactDiagnostic(
                QStringLiteral("GET failed for %1: exhausted retries (%2)").arg(url, detail)));
        }
        if (result.status >= 400) {
            throw StreamError(redactDiagnostic(
                QStringLiteral("GET failed for %1: HTTP %2").arg(url).arg(result.status)));
        }
        return QString::fromUtf8(result.body);
    }
    throw StreamError(redactDiagnostic(
        QStringLiteral("GET failed for %1: exhausted retries").arg(url)));
}

QString ashdiMaster(QNetworkAccessManager* manager, const QString& pageUrl) {
    const QString html = fetchText(manager, pageUrl, bareHeaderSet());
    static const QRegularExpression pattern(
        QStringLiteral("file\\s*:\\s*['\"](https?://[^'\"]+?\\.m3u8[^'\"]*)['\"]"));
    const QRegularExpressionMatch match = pattern.match(html);
    if (!match.hasMatch()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("ashdi master playlist not found in %1").arg(pageUrl)));
    }
    return match.captured(1);
}

namespace {
QString moonSourceText(QNetworkAccessManager* manager, const QString& pageUrl) {
    const QString html = fetchText(manager, pageUrl, pageHeaderSet());
    const QString js = decodeMoonPayload(html, pageUrl);

    static const QRegularExpression emptySource(
        QStringLiteral("var rawVideo\\s*=\\s*[\"']\\s*[\"']|file:\\s*[\"']\\s*[\"']|\"video\"\\s*:\\s*[\"']\\s*[\"']"));
    if (emptySource.match(js).hasMatch()) {
        throw NoSourceError(redactDiagnostic(
            QStringLiteral("moonanime has no video source for %1 (no_source)").arg(pageUrl)));
    }

    static const QRegularExpression xkPattern(
        QStringLiteral("function _0xd\\(e\\)\\{var k=\"([^\"]+)\""));
    static const QRegularExpression rawPattern(
        QStringLiteral("var rawVideo = _0xd\\(\"([^\"]*)\"\\)"));
    const QRegularExpressionMatch xkMatch = xkPattern.match(js);
    const QRegularExpressionMatch rawMatch = rawPattern.match(js);
    if (!xkMatch.hasMatch() || !rawMatch.hasMatch()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime keys not found in %1").arg(pageUrl)));
    }
    if (rawMatch.captured(1).trimmed().isEmpty()) {
        throw NoSourceError(redactDiagnostic(
            QStringLiteral("moonanime has no video source for %1 (no_source)").arg(pageUrl)));
    }

    const QByteArray xk = xkMatch.captured(1).toUtf8();
    const QByteArray raw = QByteArray::fromBase64(rawMatch.captured(1).toLatin1());
    if (xk.isEmpty()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime keys not found in %1").arg(pageUrl)));
    }
    QByteArray decoded(raw.size(), Qt::Uninitialized);
    for (int i = 0; i < raw.size(); ++i) {
        decoded[i] = static_cast<char>(static_cast<unsigned char>(raw.at(i)) ^
                                       static_cast<unsigned char>(xk.at(i % xk.size())));
    }
    const QString result = QString::fromUtf8(decoded);
    if (result.trimmed().isEmpty()) {
        throw NoSourceError(redactDiagnostic(
            QStringLiteral("moonanime has no video source for %1 (no_source)").arg(pageUrl)));
    }
    return result;
}

QString legacyMoonMaster(const QString& text, const QString& pageUrl) {
    QString master = text.trimmed();
    while (master.endsWith(QLatin1Char('"')) || master.endsWith(QLatin1Char(' '))) {
        master.chop(1);
    }
    if (master.startsWith(QLatin1Char('"'))) {
        master.remove(0, 1);
    }
    if (!master.startsWith(QStringLiteral("http"))) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("moonanime master not found in %1").arg(pageUrl)));
    }
    return master;
}
}  // namespace

QVector<QualityVariant> parseMoonSourceList(const QString& decoded) {
    static const QRegularExpression labelled(
        QStringLiteral("\\[(\\d{2,4})p[^\\]]*\\](https?://[^,\\[\\s]+)"));
    QVector<QualityVariant> variants;
    QRegularExpressionMatchIterator matches = labelled.globalMatch(decoded);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const int height = match.captured(1).toInt();
        const QString url = match.captured(2);
        bool known = false;
        for (const QualityVariant& variant : variants) {
            if (variant.height == height) {
                known = true;
                break;
            }
        }
        if (height > 0 && !known) {
            variants.append(QualityVariant{height, url});
        }
    }
    return variants;
}

QVector<QualityVariant> moonVariants(QNetworkAccessManager* manager, const QString& pageUrl) {
    const QString text = moonSourceText(manager, pageUrl);
    const QVector<QualityVariant> variants = parseMoonSourceList(text);
    if (!variants.isEmpty()) {
        return variants;
    }
    // Older payloads carried one HLS master URL where the labelled list is now.
    return {QualityVariant{0, legacyMoonMaster(text, pageUrl)}};
}

QVector<QVariantMap> parseMoonSkipSegments(const QString& html, const QString& pageUrl) {
    const QString redactedUrl = redactDiagnostic(pageUrl);
    QString js;
    try {
        js = decodeMoonPayload(html, pageUrl);
    } catch (const StreamError& failure) {
        qWarning().noquote() << "mikai: moonanime skip metadata unavailable:" << failure.message;
        return {};
    }

    if (!js.contains(QStringLiteral("__skipSegments"))) {
        return {};
    }

    static const QRegularExpression skipPattern(
        QStringLiteral("__skipSegments[\\s\\S]{0,512}?JSON\\.parse\\(\\s*_0xd\\(\\s*[\"']([^\"']*)[\"']\\s*\\)\\s*\\)"));
    const QRegularExpressionMatch skipMatch = skipPattern.match(js);
    if (!skipMatch.hasMatch()) {
        qWarning().noquote()
            << "mikai: moonanime skip metadata pattern not found in" << redactedUrl;
        return {};
    }

    static const QRegularExpression keyPattern(
        QStringLiteral("function\\s+_0xd\\s*\\(\\s*e\\s*\\)\\s*\\{\\s*var\\s+k\\s*=\\s*[\"']([^\"']+)[\"']"));
    const QRegularExpressionMatch keyMatch = keyPattern.match(js);
    if (!keyMatch.hasMatch() || keyMatch.captured(1).isEmpty()) {
        qWarning().noquote()
            << "mikai: moonanime skip metadata key not found in" << redactedUrl;
        return {};
    }

    const QByteArray cipher = QByteArray::fromBase64(skipMatch.captured(1).toLatin1());
    const QByteArray key = keyMatch.captured(1).toUtf8();
    QByteArray decoded(cipher.size(), Qt::Uninitialized);
    for (int i = 0; i < cipher.size(); ++i) {
        decoded[i] = static_cast<char>(static_cast<unsigned char>(cipher.at(i)) ^
                                       static_cast<unsigned char>(key.at(i % key.size())));
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(decoded, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qWarning().noquote() << "mikai: moonanime skip metadata is not valid JSON in"
                             << redactedUrl << "at byte" << parseError.offset << "-"
                             << parseError.errorString();
        return {};
    }
    if (!document.isArray()) {
        qWarning().noquote()
            << "mikai: moonanime skip metadata is not a JSON array in" << redactedUrl;
        return {};
    }

    QVector<QVariantMap> segments;
    int rejected = 0;
    const QJsonArray items = document.array();
    for (const QJsonValue& value : items) {
        if (!value.isObject()) {
            ++rejected;
            continue;
        }
        const QJsonObject item = value.toObject();
        const QString type = item.value(QStringLiteral("t")).toString();
        const QJsonValue startValue = item.value(QStringLiteral("s"));
        const QJsonValue endValue = item.value(QStringLiteral("e"));
        const double start = startValue.toDouble();
        const double end = endValue.toDouble();
        if (!knownMoonSegmentType(type) || !startValue.isDouble() || !endValue.isDouble() ||
            !std::isfinite(start) || !std::isfinite(end) || start < 0.0 || start >= end) {
            ++rejected;
            continue;
        }
        QVariantMap segment;
        segment.insert(QStringLiteral("type"), type);
        segment.insert(QStringLiteral("start"), start);
        segment.insert(QStringLiteral("end"), end);
        segments.append(segment);
    }
    if (rejected > 0) {
        qWarning().noquote() << "mikai: moonanime skip metadata ignored" << rejected
                             << "invalid segment(s) in" << redactedUrl;
    }
    return segments;
}

QVector<QVariantMap> moonSkipSegments(QNetworkAccessManager* manager, const QString& pageUrl) {
    const QString html = fetchText(manager, pageUrl, pageHeaderSet());
    return parseMoonSkipSegments(html, pageUrl);
}

QString tortugaDecode(const QString& token) {
    const QByteArray cipher = QByteArray::fromBase64(token.toLatin1());
    if (cipher.isEmpty()) {
        throw StreamError(QStringLiteral("tortuga token decode failed: empty payload"));
    }
    const unsigned char seed = static_cast<unsigned char>(cipher.at(0));
    QByteArray out(cipher.size() - 1, Qt::Uninitialized);
    for (int i = 0; i + 1 < cipher.size(); ++i) {
        const unsigned char mask = static_cast<unsigned char>((seed + 13 + 7 * i) % 256);
        out[i] = static_cast<char>(static_cast<unsigned char>(cipher.at(i + 1)) ^ mask);
    }
    return QString::fromUtf8(out);
}

QString tortugaMaster(QNetworkAccessManager* manager, const QString& pageUrl) {
    const QString html = fetchText(manager, pageUrl, bareHeaderSet());
    static const QRegularExpression pattern(QStringLiteral("file:\\s*\"([^\"]+)\""));
    const QRegularExpressionMatch match = pattern.match(html);
    if (!match.hasMatch()) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("tortuga file token not found in %1").arg(pageUrl)));
    }
    try {
        return tortugaDecode(match.captured(1));
    } catch (const std::exception& exc) {
        throw StreamError(redactDiagnostic(
            QStringLiteral("tortuga token decode failed for %1: %2")
                .arg(pageUrl, QString::fromUtf8(exc.what()))));
    }
}

// P0-02: http/https only, shared so callers outside this file (TitlePage)
// gate OS URL dispatch on the same rule. Exact semantics preserved from the
// anonymous-namespace version.
bool isSafeStreamUrl(const QString& rawUrl) {
    const QUrl parsed(rawUrl, QUrl::StrictMode);
    if (!parsed.isValid() || parsed.host().isEmpty()) {
        return false;
    }
    const QString scheme = parsed.scheme().toLower();
    return scheme == QLatin1String("https") || scheme == QLatin1String("http");
}

QVector<QualityVariant> parseVariants(const QString& masterText, const QString& baseUrl) {
    QVector<QualityVariant> variants;
    bool pending = false;
    QualityVariant current;
    const QUrl base(baseUrl);

    const QStringList lines = masterText.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        if (line.startsWith(QStringLiteral("#EXT-X-STREAM-INF"))) {
            static const QRegularExpression resolution(QStringLiteral("RESOLUTION=(\\d+)x(\\d+)"));
            const QRegularExpressionMatch match = resolution.match(line);
            current = QualityVariant{};
            if (match.hasMatch()) {
                current.height = match.captured(2).toInt();
            }
            pending = true;
        } else if (pending && !line.startsWith(QLatin1Char('#'))) {
            if (line.startsWith(QStringLiteral("http"))) {
                current.url = line;
            } else if (base.isValid() && !base.isEmpty()) {
                current.url = base.resolved(QUrl(line)).toString();
            } else {
                current.url = line;
            }
            variants.append(current);
            pending = false;
        }
    }
    return variants;
}

QString qualityUrl(const QVector<QualityVariant>& variants, int height) {
    if (variants.isEmpty()) {
        throw StreamError(QStringLiteral("master playlist has no variants"));
    }
    for (const QualityVariant& variant : variants) {
        if (variant.height == height) {
            return variant.url;
        }
    }
    const QualityVariant* bestLower = nullptr;
    for (const QualityVariant& variant : variants) {
        if (variant.height > 0 && variant.height < height &&
            (bestLower == nullptr || variant.height > bestLower->height)) {
            bestLower = &variant;
        }
    }
    if (bestLower != nullptr) {
        return bestLower->url;
    }
    const QualityVariant* bestKnown = nullptr;
    for (const QualityVariant& variant : variants) {
        if (variant.height > 0 && (bestKnown == nullptr || variant.height > bestKnown->height)) {
            bestKnown = &variant;
        }
    }
    if (bestKnown != nullptr) {
        return bestKnown->url;
    }
    return variants.first().url;
}

QMap<int, QString> qualityStreams(const QString& pageUrl) {
    const QString site = detectSite(pageUrl);
    if (site == QLatin1String("direct")) {
        if (!isSafeStreamUrl(pageUrl)) {
            return {};
        }
        return {{0, pageUrl}};
    }
    // T-403: the shared per-thread manager. One manager per worker thread
    // rather than one per call: a fresh manager means a fresh cookie jar and a
    // fresh TLS handshake, so a local one paid for the provider handshake
    // again on every episode click. Tied to the thread's lifetime so an
    // expiring pool thread leaves nothing behind.
    QNetworkAccessManager* manager = transportManagerForThread();
    QVector<QualityVariant> variants;
    if (site == QLatin1String("moon")) {
        variants = moonVariants(manager, pageUrl);
        // An unlabelled entry is the older single master playlist, which still
        // has to be read before its variants are known.
        if (variants.size() == 1 && variants.first().height == 0) {
            const QString master = variants.first().url;
            variants = parseVariants(fetchText(manager, master, mediaHeaderSet()), master);
        }
    } else {
        const QString master =
            site == QLatin1String("ashdi") ? ashdiMaster(manager, pageUrl)
                                           : tortugaMaster(manager, pageUrl);
        variants = parseVariants(fetchText(manager, master, bareHeaderSet()), master);
    }
    QMap<int, QString> streams;
    for (const QualityVariant& variant : variants) {
        if (!variant.url.isEmpty() && isSafeStreamUrl(variant.url)) {
            streams.insert(variant.height, variant.url);
        }
    }
    if (streams.isEmpty() && isSafeStreamUrl(pageUrl)) {
        streams.insert(0, pageUrl);
    }
    return streams;
}

}  // namespace mikai::backend
