#pragma once

#include <QtCore/QString>
#include <QtCore/QUrl>

class QIODevice;

namespace mplayer::native {

/// Exact HTTPS publisher/CDN hosts for the compiled model catalogues. Applies
/// to the initial URL and every redirect; never expands a server-provided policy.
bool modelDownloadUrlAllowed(const QUrl& catalogueUrl, const QUrl& candidate);

namespace detail {

/// Rewinds a seekable input, verifies its exact length and digest, and optionally
/// copies it to an already-open private staging device. Reads at most 64 KiB at
/// once and polls WorkCancellationScope between chunks. A failed copy must not
/// be published by its caller. Neither device is closed or committed here.
bool copyPinnedModel(QIODevice& source, QIODevice* staging, qint64 expectedBytes,
                     const QString& expectedSha256, QString* reason = nullptr);

}  // namespace detail
}  // namespace mplayer::native
