#include "NativeModelFiles.hpp"

#include <backend/Cancellation.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QIODevice>
#include <QtCore/QStringList>

#include <algorithm>
#include <array>

namespace mplayer::native {

bool modelDownloadUrlAllowed(const QUrl& catalogueUrl, const QUrl& candidate) {
    const auto https = [](const QUrl& url) {
        return url.isValid() && url.scheme() == QStringLiteral("https") &&
               !url.authority().contains(QLatin1Char('@')) && url.port(443) == 443 &&
               !url.hasFragment();
    };
    if (!https(catalogueUrl) || !https(candidate)) return false;
    const QString origin = catalogueUrl.host().toLower();
    const QString host = candidate.host().toLower();
    if (origin == QStringLiteral("raw.githubusercontent.com")) return host == origin;
    if (origin != QStringLiteral("huggingface.co")) return false;

    // Publisher-maintained sources, reviewed 2026-11-30:
    // https://huggingface.co/docs/hub/en/models-downloading
    // https://huggingface.co/.well-known/meta.json (cdnDomains + HF lfsDomains)
    // S3 upload endpoints, other Hub aliases and wildcard subdomains are not
    // needed for these anonymous pinned downloads and are deliberately absent.
    static const QStringList hosts{
        QStringLiteral("huggingface.co"),
        QStringLiteral("aws.cdn.hf.co"),
        QStringLiteral("us.aws.cdn.hf.co"),
        QStringLiteral("us-east-1.aws.cdn.hf.co"),
        QStringLiteral("us-west-2.aws.cdn.hf.co"),
        QStringLiteral("eu-west-3.aws.cdn.hf.co"),
        QStringLiteral("ap-southeast-1.aws.cdn.hf.co"),
        QStringLiteral("us.gcp.cdn.hf.co"),
        QStringLiteral("us-east1.us.gcp.cdn.hf.co"),
        QStringLiteral("us-central1.us.gcp.cdn.hf.co"),
        QStringLiteral("us-west4.us.gcp.cdn.hf.co"),
        QStringLiteral("europe-west4.us.gcp.cdn.hf.co"),
        QStringLiteral("asia-southeast1.us.gcp.cdn.hf.co"),
        QStringLiteral("cdn-lfs.hf.co"),
        QStringLiteral("cdn-lfs-us-1.hf.co"),
        QStringLiteral("cdn-lfs-eu-1.hf.co"),
        QStringLiteral("transfer.xethub.hf.co"),
        QStringLiteral("transfer.xethub-eu.hf.co")};
    return hosts.contains(host);
}

namespace detail {

bool copyPinnedModel(QIODevice& source, QIODevice* staging, qint64 expectedBytes,
                     const QString& expectedSha256, QString* reason) {
    const auto fail = [reason](const QString& message) {
        if (reason) *reason = message;
        return false;
    };
    const auto cancelled = [] {
        return mikai::backend::WorkCancellationScope::cancellationRequested();
    };
    const auto cancellationMessage = [] {
        return QCoreApplication::translate("NativeModelFiles", "Model publication was cancelled.");
    };
    if (cancelled()) return fail(cancellationMessage());
    if (expectedBytes <= 0 || expectedSha256.size() != 64 ||
        !std::all_of(expectedSha256.cbegin(), expectedSha256.cend(), [](QChar c) {
            return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
                   (c >= QLatin1Char('a') && c <= QLatin1Char('f')) ||
                   (c >= QLatin1Char('A') && c <= QLatin1Char('F'));
        })) {
        return fail(QCoreApplication::translate("NativeModelFiles", "The model pin is invalid."));
    }
    if (!source.isReadable() || (!source.isSequential() && !source.seek(0))) {
        return fail(QCoreApplication::translate("NativeModelFiles", "The model input cannot be read."));
    }
    if (!source.isSequential() && source.size() != expectedBytes) {
        return fail(QCoreApplication::translate("NativeModelFiles", "The model size does not match its pin."));
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    std::array<char, 64 * 1024> buffer;
    qint64 received = 0;
    for (;;) {
        if (cancelled()) return fail(cancellationMessage());
        const qint64 remaining = expectedBytes - received;
        // One extra byte detects an overlong sequential source without either
        // buffering it or writing anything beyond the exact pin.
        const qint64 request = remaining == 0 ? 1 : std::min<qint64>(buffer.size(), remaining);
        const qint64 count = source.read(buffer.data(), request);
        if (count < 0 || (count == 0 && !source.atEnd())) {
            return fail(QCoreApplication::translate("NativeModelFiles", "The model input could not be read completely."));
        }
        if (count == 0) break;
        if (count > remaining) {
            return fail(QCoreApplication::translate("NativeModelFiles", "The model size does not match its pin."));
        }
        if (staging && staging->write(buffer.data(), count) != count) {
            return fail(QCoreApplication::translate("NativeModelFiles", "The staged model could not be written completely."));
        }
        hash.addData(QByteArrayView(buffer.data(), count));
        received += count;
    }
    if (cancelled()) return fail(cancellationMessage());
    if (received != expectedBytes) {
        return fail(QCoreApplication::translate("NativeModelFiles", "The model size does not match its pin."));
    }
    if (QString::fromLatin1(hash.result().toHex()).compare(expectedSha256, Qt::CaseInsensitive) != 0) {
        return fail(QCoreApplication::translate("NativeModelFiles", "The model digest does not match its pin."));
    }
    if (reason) reason->clear();
    return true;
}

}  // namespace detail
}  // namespace mplayer::native
