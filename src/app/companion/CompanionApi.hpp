#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QUrlQuery>

namespace mikai::backend { class MikaiClient; }

namespace mikai::app::companion {

/// Fixed catalogue/account operations exposed by the opt-in companion listener.
/// No route accepts an upstream URL, filesystem path, key or HTTP method.
bool handlesApiRoute(const QByteArray& route);

/// Blocking, worker-only adapter. The caller installs WorkCancellationScope.
/// Invalid input throws MikaiApiError("invalidRequest", ..., 400) before I/O.
QJsonObject executeApiRequest(backend::MikaiClient& client, const QByteArray& route,
                             const QUrlQuery& query, const QByteArray& body);

} // namespace mikai::app::companion
