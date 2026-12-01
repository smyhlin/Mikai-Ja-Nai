#pragma once

#include <QByteArray>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

namespace mplayer::cast::detail {

// Private worker transport. Requests travel through the inherited pipe, never
// through the command line or a log where a signed media URL could escape.
struct EncoderProcessRequest {
    QString program;
    QStringList arguments;
    QString directory;
    QProcessEnvironment environment;
    QByteArray message;
    qint64 deadlineMs = 2 * 60 * 60 * 1000;
};

struct EncoderProcessResult {
    bool started = false;
    bool succeeded = false;
    bool cancelled = false;
    bool timedOut = false;
    bool protocolFailed = false;
    bool treeRetired = false;
    int exitCode = -1;
    QByteArray diagnostic; // Bounded, private; callers return a fixed error.
};

// Runs on a worker. Cancellation and normal completion both retire the entire
// process tree before returning, so the caller can safely release its plan's
// cache lease and temporary files. A false message/tick result aborts the job.
EncoderProcessResult runEncoderProcess(
    const EncoderProcessRequest& request, const std::atomic_bool& cancelled,
    const std::function<bool(const QByteArray&, const std::function<bool(const QByteArray&)>&)>& message,
    const std::function<bool()>& tick = {});

// The headless helper calls this before any decoding or inference. A parent
// disappearing closes stdin; the monitor then terminates this isolated tree.
// readEncoderRequest and the monitor deliberately use the same stdio stream.
bool readEncoderRequest(QByteArray* message);
bool monitorEncoderParent(const std::function<bool(const QByteArray&)>& control = {});

} // namespace mplayer::cast::detail
