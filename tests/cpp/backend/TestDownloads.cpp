#include "TestDownloads.hpp"

#include <backend/Downloads.hpp>
#include <backend/MikaiClient.hpp>
#include <native/models/NativeUpscalers.hpp>
#include <backend/Cancellation.hpp>

#include <cstdio>
#include <functional>
#include <stdexcept>

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include <QtCore/QStringList>
#include <QtCore/QTemporaryFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QtGlobal>
#include <QtNetwork/QAbstractSocket>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

using mikai::backend::downloadToFile;

namespace {

QString sha256Of(const QByteArray& bytes) {
  return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

bool writeFile(const QString& path, const QByteArray& bytes) {
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
  return file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return file.readAll();
}

// A loopback server that hands one payload to one request. Paced mode sends the
// body in small chunks on a timer, which is the only way a single-threaded test
// can have a transfer still in flight while it changes its mind.
class LoopbackServer : public QObject {
 public:
  LoopbackServer(const QByteArray& body, QObject* parent = nullptr)
      : QObject(parent), body_(body) {}

  ~LoopbackServer() override { stop(); }

  bool start(QString* error) {
    if (!server_.listen(QHostAddress::LocalHost, 0)) {
      if (error) *error = server_.errorString();
      return false;
    }
    connect(&server_, &QTcpServer::newConnection, this, &LoopbackServer::onNewConnection);
    return true;
  }

  QUrl url(const QString& path) const {
    return QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                    .arg(server_.serverPort())
                    .arg(path));
  }

  QUrl url() const { return url(QStringLiteral("/payload.bin")); }

  void setChunkBytes(int bytes) { chunkBytes_ = qMax(1, bytes); }
  void setStatus(int status) { status_ = status; }
  void setRequiredAccept(QByteArray accept) { requiredAccept_ = std::move(accept); }
  void setDelayMs(int ms) { delayMs_ = ms; }
  void setOmitContentLength(bool omit) { omitLength_ = omit; }

  int chunksServed() const { return chunks_; }
  int requestsServed() const { return requests_; }

  void stop() {
    for (QTimer* timer : timers_) {
      timer->stop();
      timer->deleteLater();
    }
    timers_.clear();
    for (QTcpSocket* socket : sockets_) {
      socket->abort();
      socket->deleteLater();
    }
    sockets_.clear();
    server_.close();
  }

 private:
  void onNewConnection() {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
      sockets_.append(socket);
      socket->setProperty("sent", 0);
      connect(socket, &QTcpSocket::readyRead, this, &LoopbackServer::onReadyRead);
      connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
        sockets_.removeOne(socket);
        socket->deleteLater();
      });
    }
  }

  void onReadyRead() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == nullptr || served_.contains(socket)) return;
    if (!requiredAccept_.isEmpty()) {
      const QByteArray request = socket->peek(socket->bytesAvailable()).toLower();
      const auto headerEnd = request.indexOf("\r\n\r\n");
      if (headerEnd < 0) return;
      if (!request.first(headerEnd + 2).contains("\r\naccept: " + requiredAccept_ + "\r\n")) {
        status_ = 406;
      }
    }
    served_.insert(socket, true);
    serve(socket);
  }

  void serve(QTcpSocket* socket) {
    ++requests_;
    const QByteArray reason = status_ == 200 ? QByteArrayLiteral("OK")
        : status_ == 404 ? QByteArrayLiteral("Not Found") : QByteArrayLiteral("Response");
    const QByteArray header = QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(status_) + " " +
                              reason + QByteArrayLiteral("\r\n") +
                              QByteArrayLiteral("Content-Type: application/octet-stream\r\n") +
                              (omitLength_ ? QByteArray() : QByteArrayLiteral("Content-Length: ") +
                                  QByteArray::number(body_.size()) + QByteArrayLiteral("\r\n")) +
                              QByteArrayLiteral("Connection: close\r\n\r\n");
    socket->write(header);
    if (delayMs_ <= 0) {
      socket->write(body_);
      socket->flush();
      ++chunks_;
      socket->disconnectFromHost();
      return;
    }
    sendChunk(socket);
    QTimer* timer = new QTimer(this);
    timers_.append(timer);
    connect(timer, &QTimer::timeout, this, [this, socket, timer] {
      // A socket the transfer gave up on is gone by now; serving it would write
      // into a socket nobody is reading and count chunks nobody received.
      if (socket->state() != QAbstractSocket::ConnectedState || !socket->property("paced").toBool()) {
        retire(timer);
        return;
      }
      if (!sendChunk(socket)) {
        retire(timer);
      }
    });
    timer->start(delayMs_);
  }

  void retire(QTimer* timer) {
    timer->stop();
    timers_.removeOne(timer);
    timer->deleteLater();
  }

  bool sendChunk(QTcpSocket* socket) {
    socket->setProperty("paced", true);
    const qint64 already = static_cast<qint64>(socket->property("sent").toLongLong());
    if (already >= body_.size()) {
      socket->flush();
      socket->disconnectFromHost();
      return false;
    }
    const qint64 want = qMin<qint64>(chunkBytes_, body_.size() - already);
    const qint64 written = socket->write(body_.constData() + already, want);
    socket->flush();
    if (written != want) return false;
    socket->setProperty("sent", static_cast<qlonglong>(already + want));
    ++chunks_;
    return true;
  }

  QTcpServer server_;
  QByteArray body_;
  QByteArray requiredAccept_;
  int status_ = 200;
  int chunkBytes_ = 1024;
  int delayMs_ = 0;
  bool omitLength_ = false;
  int chunks_ = 0;
  int requests_ = 0;
  QList<QTcpSocket*> sockets_;
  QHash<QTcpSocket*, bool> served_;
  QList<QTimer*> timers_;
};

// One payload: 4 KiB of deterministic bytes, big enough that a paced transfer is
// still in flight after the first few chunks and small enough that a digest is
// computed instantly.
QByteArray payload() {
  QByteArray bytes;
  bytes.resize(4096);
  for (int i = 0; i < bytes.size(); ++i) {
    bytes[i] = static_cast<char>((i * 31 + (i >> 8)) & 0xFF);
  }
  return bytes;
}

}  // namespace

void TestDownloads::aFileThatIsAlreadyThereSurvivesTheRefusal() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("already.bin"));
  const QByteArray existing = QByteArrayLiteral("the caller's file, not ours to delete\n");
  QVERIFY(writeFile(destination, existing));
  const QDateTime modifiedBefore = QFileInfo(destination).lastModified();

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 {}, &reason);

  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(!reason.isEmpty(), "a refusal has to say why");
  QVERIFY2(QFileInfo::exists(destination),
           "the destination this invocation did not create was destroyed");
  QCOMPARE(readFile(destination), existing);
  QCOMPARE(QFileInfo(destination).lastModified(), modifiedBefore);
}

void TestDownloads::theRefusalNamesWhatItRefusedToOverwrite() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("named.bin"));
  QVERIFY(writeFile(destination, QByteArrayLiteral("contents\n")));

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 {}, &reason);
  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(reason.contains(QStringLiteral("refus"), Qt::CaseInsensitive),
           qPrintable(QStringLiteral("refusal text is not a refusal: %1").arg(reason)));
  QVERIFY2(reason.contains(QStringLiteral("named.bin")),
           qPrintable(QStringLiteral("refusal does not name the file: %1").arg(reason)));
  // Whatever the reason says, the file it refused to overwrite is still there.
  QVERIFY(QFileInfo::exists(destination));
  QCOMPARE(readFile(destination), QByteArrayLiteral("contents\n"));
}

void TestDownloads::aDownloadedFileIsTheBytesThatWereSentAndWritten() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("payload.bin"));

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 {}, &reason);
  QVERIFY2(ok, qPrintable(reason));
  const QByteArray onDisk = readFile(destination);
  QCOMPARE(onDisk.size(), body.size());
  QCOMPARE(onDisk, body);
  // The file on disk hashes to what the caller was told to expect, which is the
  // only thing "verified" can honestly mean.
  QCOMPARE(sha256Of(onDisk), sha256Of(body));
  QCOMPARE(server.chunksServed(), 1);
}

void TestDownloads::streamsWithCallerSuppliedRequestHeaders() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setRequiredAccept(QByteArrayLiteral("application/octet-stream"));
  QString reason;
  QVERIFY2(server.start(&reason), qPrintable(reason));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = directory.filePath(QStringLiteral("asset.bin"));
  QNetworkRequest request(server.url());
  request.setRawHeader("Accept", "application/octet-stream");
  int status = 0;
  QVERIFY2(downloadToFile(request, destination, body.size(), sha256Of(body), {},
                          {}, &reason, &status, {}, 3000), qPrintable(reason));
  QCOMPARE(status, 200);
  QCOMPARE(readFile(destination), body);
}

void TestDownloads::anHttpErrorDoesNotPublishMatchingResponseBytes() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setStatus(404);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("not-found.bin"));

  QString reason;
  int status = 0;
  const bool ok = downloadToFile(QNetworkRequest(server.url()), destination, body.size(),
                                 sha256Of(body), {}, {}, &reason, &status);
  QCOMPARE(status, 404);

  QVERIFY2(!ok, "a matching response body from HTTP 404 was accepted");
  QVERIFY2(!reason.isEmpty(), "an HTTP failure must report a reason");
  QVERIFY2(reason.contains(QStringLiteral("HTTP status 404")),
           qPrintable(QStringLiteral("the HTTP status lost precedence: %1").arg(reason)));
  QVERIFY2(!QFileInfo::exists(destination), "an HTTP error left a published file");
}

void TestDownloads::fetchUrlBytesPrefersHttpStatusToQtReplyError() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setStatus(404);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QString failure;
  try {
    mikai::backend::fetchUrlBytes(server.url(), {}, 5000);
  } catch (const std::runtime_error& caught) {
    failure = QString::fromUtf8(caught.what());
  }
  QVERIFY2(failure.contains(QStringLiteral("HTTP status 404")), qPrintable(failure));
}

void TestDownloads::anHttpRedirectWithoutLocationDoesNotPublishMatchingResponseBytes() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setStatus(302);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("redirect.bin"));

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 {}, &reason);

  QVERIFY2(!ok, "an HTTP redirect response was accepted as an asset");
  QVERIFY2(!reason.isEmpty(), "an HTTP redirect failure must report a reason");
  QVERIFY2(!QFileInfo::exists(destination), "an HTTP redirect left a published file");
}

void TestDownloads::theProgressCallbackEndsOnTheWrittenSize() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setChunkBytes(512);
  server.setDelayMs(2);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("paced.bin"));

  qint64 lastReceived = -1;
  qint64 lastTotal = -1;
  qint64 previous = 0;
  bool monotonic = true;
  const auto progress = [&](qint64 received, qint64 total) {
    if (received < previous) monotonic = false;
    previous = received;
    lastReceived = received;
    lastTotal = total;
  };

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), progress,
                                 {}, &reason);
  QVERIFY2(ok, qPrintable(reason));
  QVERIFY2(lastReceived >= 0, "progress was never reported");
  QCOMPARE(lastReceived, static_cast<qint64>(body.size()));
  QCOMPARE(lastTotal, static_cast<qint64>(body.size()));
  QVERIFY2(monotonic, "progress went backwards");
  // The reported size is what the file actually holds: a callback that reported
  // the stream's byte would still be a lie if the disk disagreed.
  QCOMPARE(readFile(destination).size(), lastReceived);
}

void TestDownloads::anUnexpectedDigestRefusesTheFileAndRemovesIt() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("badDigest.bin"));

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(),
                                 QStringLiteral("0").repeated(64), {}, {}, &reason);

  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(!reason.isEmpty(), "a digest mismatch has to be named");
  QVERIFY2(reason.contains(QStringLiteral("sha"), Qt::CaseInsensitive) ||
               reason.contains(QStringLiteral("digest"), Qt::CaseInsensitive),
           qPrintable(QStringLiteral("unexpected failure reason: %1").arg(reason)));
  QVERIFY2(!QFileInfo::exists(destination),
           "a file whose digest did not verify was left on disk");
}

void TestDownloads::anUnexpectedSizeRefusesTheFileAndRemovesIt() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("badSize.bin"));

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size() + 7, sha256Of(body), {}, {},
                                 &reason);

  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(!reason.isEmpty(), "a size mismatch has to be named");
  QVERIFY2(reason.contains(QStringLiteral("size"), Qt::CaseInsensitive),
           qPrintable(QStringLiteral("unexpected failure reason: %1").arg(reason)));
  QVERIFY2(!QFileInfo::exists(destination),
           "a short transfer left a file behind that claims to be complete");
}

void TestDownloads::anUnwritableDestinationFailsWithoutClaimingSuccess() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());

  // A destination whose parent is a file: nothing can be created there, and the
  // failure has to come back as a failure rather than a success with no bytes.
  const QString blocker = QDir(directory.path()).filePath(QStringLiteral("blocker"));
  QVERIFY(writeFile(blocker, QByteArrayLiteral("not a directory\n")));
  const QString underAFile = QDir(blocker).filePath(QStringLiteral("payload.bin"));
  QString firstReason;
  const bool firstOk = downloadToFile(server.url(), underAFile, body.size(), sha256Of(body), {}, {},
                                      &firstReason);
  QVERIFY2(!firstOk, qPrintable(firstReason));
  QVERIFY2(!firstReason.isEmpty(), "an unwritable destination has to be explained");
  QVERIFY2(!QFileInfo::exists(underAFile), "a failed destination produced a file");
  QVERIFY2(readFile(blocker) == QByteArrayLiteral("not a directory\n"),
           "the failure damaged the file that blocked the write");

  // A destination whose parent directory was never made: same contract, and the
  // reason names the path a caller would have to fix.
  const QString missingParent =
      QDir(directory.path()).filePath(QStringLiteral("absent/folder/payload.bin"));
  QString secondReason;
  const bool secondOk = downloadToFile(server.url(), missingParent, body.size(), sha256Of(body),
                                       {}, {}, &secondReason);
  QVERIFY2(!secondOk, qPrintable(secondReason));
  QVERIFY2(!secondReason.isEmpty(), "a missing parent directory has to be explained");
  QVERIFY2(secondReason.contains(QStringLiteral("payload.bin")),
           qPrintable(QStringLiteral("the reason does not name the destination: %1")
                          .arg(secondReason)));
  QVERIFY2(!QFileInfo::exists(missingParent), "a failed destination produced a file");

  // A destination that is itself a directory: whatever guard catches it first,
  // the refusal has to name the path and the directory has to survive. The
  // destination here was not created by this invocation, so nothing it owns is
  // removable, and a create that truncates in place is exactly the bug.
  const QString occupied = QDir(directory.path()).filePath(QStringLiteral("occupied"));
  QVERIFY(QDir().mkpath(occupied));
  const QByteArray insideIt = QByteArrayLiteral("the directory's own contents\n");
  const QString insideFile = QDir(occupied).filePath(QStringLiteral("inner.txt"));
  QVERIFY(writeFile(insideFile, insideIt));

  QString thirdReason;
  const bool thirdOk =
      downloadToFile(server.url(), occupied, body.size(), sha256Of(body), {}, {}, &thirdReason);
  QVERIFY2(!thirdOk, qPrintable(thirdReason));
  QVERIFY2(!thirdReason.isEmpty(), "a destination that is a directory has to be explained");
  QVERIFY2(thirdReason.contains(QStringLiteral("occupied")),
           qPrintable(QStringLiteral("the reason does not name the destination: %1")
                          .arg(thirdReason)));
  QVERIFY2(QFileInfo(occupied).isDir(), "the refused destination was replaced");
  QCOMPARE(readFile(insideFile), insideIt);
}

void TestDownloads::cancellingMidTransferRemovesWhatWasWritten() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setChunkBytes(256);
  server.setDelayMs(20);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("cancelled.bin"));

  // Cancel only once real bytes are in flight, so the transfer being abandoned is
  // the one under test rather than one that had not started.
  const auto cancelled = [&server] { return server.chunksServed() >= 3; };

  QString reason;
  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 cancelled, &reason);

  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(!QFileInfo::exists(destination),
           "cancelling left a partial file that reads as a complete download");
  QCOMPARE(server.requestsServed(), 1);
}

void TestDownloads::aCancelledDownloadReportsThatItWasCancelled() {
  const QByteArray body = payload();
  LoopbackServer server(body);
  server.setChunkBytes(256);
  server.setDelayMs(20);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("stopped.bin"));

  bool cancelNow = false;
  const auto cancelled = [&cancelNow] { return cancelNow; };

  QString reason;
  // Arm the cancellation from a timer on the same event loop the transfer runs
  // on: the poll inside downloadToFile observes it without any test-side sleep.
  QTimer arm;
  arm.setSingleShot(true);
  QObject::connect(&arm, &QTimer::timeout, [&cancelNow] { cancelNow = true; });
  arm.start(120);

  const bool ok = downloadToFile(server.url(), destination, body.size(), sha256Of(body), {},
                                 cancelled, &reason);
  arm.stop();

  QVERIFY2(!ok, qPrintable(reason));
  QVERIFY2(reason.contains(QStringLiteral("cancel"), Qt::CaseInsensitive),
           qPrintable(QStringLiteral("a cancelled transfer is reported as: %1").arg(reason)));
  QVERIFY2(!QFileInfo::exists(destination), "cancelling left the partial file behind");
}

void TestDownloads::anOversizedStreamStopsBeforeTheWholeBodyArrives() {
  const QByteArray body(64 * 1024, 'x');
  LoopbackServer server(body);
  server.setOmitContentLength(true);
  server.setChunkBytes(512);
  server.setDelayMs(10);
  QString error;
  QVERIFY2(server.start(&error), qPrintable(error));
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString destination = directory.filePath(QStringLiteral("bounded.onnx"));
  QString reason;
  QVERIFY(!downloadToFile(server.url(), destination, 2048, sha256Of(body.left(2048)),
                          {}, {}, &reason));
  QVERIFY2(reason.contains(QStringLiteral("size mismatch")), qPrintable(reason));
  QVERIFY(server.chunksServed() < body.size() / 512);
  QVERIFY(!QFileInfo::exists(destination));
  QVERIFY(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

namespace {
void startSleepingHelper(QProcess& process) {
#ifdef Q_OS_WIN
  process.start(QStringLiteral("powershell.exe"),
                {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                 QStringLiteral("-Command"), QStringLiteral("Start-Sleep -Seconds 30")});
#else
  process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
#endif
}
}

void TestDownloads::cancellationPredicatesReachSharedProcessWaits() {
  using namespace mikai::backend;
  QElapsedTimer elapsed;
  elapsed.start();
  const std::function<bool()> cancelOperation = [&] { return elapsed.elapsed() >= 150; };
  const WorkCancellationScope operation(cancelOperation);
  QProcess process;
  startSleepingHelper(process);
  QCOMPARE(waitForProcessStarted(process, 3000), ProcessWaitResult::Finished);
  QCOMPARE(waitForProcessFinished(process, 5000), ProcessWaitResult::Cancelled);
  QCOMPARE(process.state(), QProcess::NotRunning);
  QVERIFY(elapsed.elapsed() < 2500);
}

void TestDownloads::aHungProcessIsKilledAtItsDeadline() {
  using namespace mikai::backend;
  QProcess process;
  startSleepingHelper(process);
  QCOMPARE(waitForProcessStarted(process, 3000), ProcessWaitResult::Finished);
  QElapsedTimer elapsed;
  elapsed.start();
  QCOMPARE(waitForProcessFinished(process, 150), ProcessWaitResult::TimedOut);
  QCOMPARE(process.state(), QProcess::NotRunning);
  QVERIFY(elapsed.elapsed() < 2500);
}

void TestDownloads::nestedCancellationPredicatesPreserveOuterScopes() {
  using mikai::backend::WorkCancellationScope;
  QVERIFY(!WorkCancellationScope::cancellationRequested());
  std::atomic_bool outerCancelled{false};
  {
    const WorkCancellationScope outer(&outerCancelled);
    bool operationCancelled = false;
    const std::function<bool()> predicate = [&] {
      return operationCancelled || WorkCancellationScope::cancellationRequested();
    };
    {
      const WorkCancellationScope inner(predicate);
      QVERIFY(!WorkCancellationScope::cancellationRequested());
      outerCancelled = true;
      QVERIFY(WorkCancellationScope::cancellationRequested());
      outerCancelled = false;
      operationCancelled = true;
      QVERIFY(WorkCancellationScope::cancellationRequested());
    }
    QVERIFY(!WorkCancellationScope::cancellationRequested());
  }
  QVERIFY(!WorkCancellationScope::cancellationRequested());
}

void TestDownloads::cancellingTheFinalLocalChunkRemovesTheCopy() {
  const QByteArray body = payload();
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString source = QDir(directory.path()).filePath(QStringLiteral("source.bin"));
  const QString destination = QDir(directory.path()).filePath(QStringLiteral("copy.bin"));
  QVERIFY(writeFile(source, body));

  std::atomic_bool cancelled{false};
  const mikai::backend::WorkCancellationScope scope(&cancelled);
  QString reason;
  const bool ok = downloadToFile(
      QUrl::fromLocalFile(source), destination, body.size(), sha256Of(body),
      [&cancelled](qint64 received, qint64 total) {
        if (received == total) cancelled.store(true);
      },
      {}, &reason);

  QVERIFY(!ok);
  QVERIFY(reason.contains(QStringLiteral("cancel"), Qt::CaseInsensitive));
  QVERIFY(!QFileInfo::exists(destination));
  QCOMPARE(readFile(source), body);
}

void TestDownloads::cancellationTakesPrecedenceWhenSevenZipIsAlreadyInstalled() {
  QTemporaryDir tools;
  QVERIFY(tools.isValid());

#ifdef Q_OS_WIN
  const QString tool = QDir(tools.path()).filePath(QStringLiteral("7z.exe"));
  const QString library = QDir(tools.path()).filePath(QStringLiteral("7z.dll"));
  QVERIFY(writeFile(tool, QByteArrayLiteral("fixture")));
  QVERIFY(writeFile(library, QByteArrayLiteral("fixture")));
#else
  const QString tool = QDir(tools.path()).filePath(QStringLiteral("7z"));
  QVERIFY(writeFile(tool, QByteArrayLiteral("fixture")));
  QVERIFY(QFile::setPermissions(tool, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
#endif

  std::atomic_bool cancelled{true};
  const mikai::backend::WorkCancellationScope scope(&cancelled);
  QString failure;
  try {
    mikai::backend::ensureSevenZip(tools.path());
  } catch (const std::runtime_error& error) {
    failure = QString::fromUtf8(error.what());
  }

  QVERIFY2(failure.contains(QStringLiteral("cancelled"), Qt::CaseInsensitive),
           qPrintable(QStringLiteral("cancelled work returned the installed tool: %1").arg(failure)));
}

void TestDownloads::cancelledExtractionDoesNotTouchTheDestination() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString sentinel = QDir(directory.path()).filePath(QStringLiteral("existing.txt"));
  QVERIFY(writeFile(sentinel, QByteArrayLiteral("keep")));

  std::atomic_bool cancelled{true};
  const mikai::backend::WorkCancellationScope scope(&cancelled);
  // Exercise both the ordinary 7-Zip path and Linux's tar.zst fast path.
  for (const QString& archive : {QStringLiteral("missing.zip"),
                                 QStringLiteral("missing.tar.zst")}) {
    QString reason;
    QVERIFY(!mikai::backend::extractArchive(QStringLiteral("missing-7zip"), archive,
                                             directory.path(), &reason));
    QVERIFY2(reason.contains(QStringLiteral("cancelled"), Qt::CaseInsensitive),
             qPrintable(reason));
    QCOMPARE(readFile(sentinel), QByteArrayLiteral("keep"));
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::NoDotAndDotDot),
             QStringList{QStringLiteral("existing.txt")});
  }
}

#ifndef Q_OS_WIN
void TestDownloads::anArchiveEntryThatEscapesItsDestinationIsRefused() {
  // P0-01: the production code shells out to tar for .tar.zst, so the test
  // builds its crafted archives with the same tool it is guarding against.
  const QString tar = QStandardPaths::findExecutable(QStringLiteral("tar"));
  if (tar.isEmpty()) QSKIP("tar is not available to build the crafted archive");
  QTemporaryDir root;
  QVERIFY(root.isValid());
  const QString destination = QDir(root.path()).filePath(QStringLiteral("dest"));
  QVERIFY(QDir().mkpath(destination));

  const auto pack = [&](const QString& archive, const QStringList& args) {
    QProcess process;
    process.setWorkingDirectory(destination);
    process.start(tar, args);
    QVERIFY2(process.waitForFinished(30000), "tar could not build the crafted archive");
    QCOMPARE(process.exitCode(), 0);
    QVERIFY(QFileInfo::exists(archive));
  };

  // A ".." entry: the listing refuses the archive and the file outside the
  // destination survives untouched.
  const QString outside = QDir(root.path()).filePath(QStringLiteral("outside.txt"));
  QVERIFY(writeFile(outside, QByteArrayLiteral("keep")));
  const QString escapeArchive = QDir(root.path()).filePath(QStringLiteral("escape.tar.zst"));
  pack(escapeArchive, {QStringLiteral("--zstd"), QStringLiteral("-cf"), escapeArchive,
                       QStringLiteral("-P"), QStringLiteral("../outside.txt")});
  QString reason;
  QVERIFY(!mikai::backend::extractArchive(QStringLiteral("missing-7zip"), escapeArchive,
                                           destination, &reason));
  QVERIFY2(reason.contains(QStringLiteral("escapes"), Qt::CaseInsensitive),
           qPrintable(reason));
  QCOMPARE(readFile(outside), QByteArrayLiteral("keep"));
  QVERIFY(QDir(destination).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty());

  // An absolute-path entry is refused the same way.
  const QString absoluteArchive = QDir(root.path()).filePath(QStringLiteral("absolute.tar.zst"));
  pack(absoluteArchive, {QStringLiteral("--zstd"), QStringLiteral("-cf"), absoluteArchive,
                         QStringLiteral("-P"), outside});
  reason.clear();
  QVERIFY(!mikai::backend::extractArchive(QStringLiteral("missing-7zip"), absoluteArchive,
                                           destination, &reason));
  QVERIFY2(reason.contains(QStringLiteral("escapes"), Qt::CaseInsensitive),
           qPrintable(reason));
  QCOMPARE(readFile(outside), QByteArrayLiteral("keep"));

  // A symlink entry pointing outside is refused even though its name is safe.
  const QString stage = QDir(root.path()).filePath(QStringLiteral("stage"));
  QVERIFY(QDir().mkpath(stage));
  QVERIFY(writeFile(QDir(stage).filePath(QStringLiteral("good.txt")),
                    QByteArrayLiteral("good")));
  QVERIFY(QFile::link(QDir(stage).filePath(QStringLiteral("good.txt")),
                      QDir(stage).filePath(QStringLiteral("link.txt"))));
  const QString linkArchive = QDir(root.path()).filePath(QStringLiteral("link.tar.zst"));
  pack(linkArchive, {QStringLiteral("--zstd"), QStringLiteral("-cf"), linkArchive,
                     QStringLiteral("-P"), QStringLiteral("-C"), stage,
                     QStringLiteral("link.txt")});
  reason.clear();
  QVERIFY(!mikai::backend::extractArchive(QStringLiteral("missing-7zip"), linkArchive,
                                           destination, &reason));
  QVERIFY2(reason.contains(QStringLiteral("symbolic link"), Qt::CaseInsensitive),
           qPrintable(reason));
  QVERIFY(QDir(destination).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty());

  // A clean archive still extracts and returns true.
  const QString cleanArchive = QDir(root.path()).filePath(QStringLiteral("clean.tar.zst"));
  pack(cleanArchive, {QStringLiteral("--zstd"), QStringLiteral("-cf"), cleanArchive,
                      QStringLiteral("-P"), QStringLiteral("-C"), stage,
                      QStringLiteral("good.txt")});
  reason.clear();
  QVERIFY(mikai::backend::extractArchive(QStringLiteral("missing-7zip"), cleanArchive,
                                          destination, &reason));
  QCOMPARE(readFile(QDir(destination).filePath(QStringLiteral("good.txt"))),
           QByteArrayLiteral("good"));
}
#endif

void TestDownloads::aQuietFetchReportsItsDeadline() {
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost, 0));
  bool requested = false;
  connect(&server, &QTcpServer::newConnection, &server, [&] {
    while (QTcpSocket* socket = server.nextPendingConnection()) {
      connect(socket, &QTcpSocket::readyRead, &server, [&, socket] {
        socket->readAll();
        requested = true;
      });
    }
  });

  QElapsedTimer elapsed;
  elapsed.start();
  QString failure;
  try {
    mikai::backend::fetchUrlBytes(
        QUrl(QStringLiteral("http://127.0.0.1:%1/quiet").arg(server.serverPort())), {}, 100);
  } catch (const std::runtime_error& error) {
    failure = QString::fromUtf8(error.what());
  }
  QVERIFY(requested);
  QVERIFY2(failure.contains(QStringLiteral("timed out")), qPrintable(failure));
  QVERIFY2(elapsed.elapsed() < 2000, "the deadline did not stop the quiet request");
}

void TestDownloads::cancellingAQuietFetchReturnsWithoutWaitingForAnotherSignal() {
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost, 0));
  std::atomic_bool cancelled{false};
  bool requested = false;
  connect(&server, &QTcpServer::newConnection, &server, [&] {
    while (QTcpSocket* socket = server.nextPendingConnection()) {
      connect(socket, &QTcpSocket::readyRead, &server, [&, socket] {
        socket->readAll();
        requested = true;
        cancelled.store(true);
        // Intentionally no response: cancellation must stop a quiet reply.
      });
    }
  });
  const mikai::backend::WorkCancellationScope scope(&cancelled);
  QElapsedTimer elapsed;
  elapsed.start();
  bool failed = false;
  try {
    mikai::backend::fetchUrlBytes(
        QUrl(QStringLiteral("http://127.0.0.1:%1/quiet").arg(server.serverPort())), {}, 5000);
  } catch (const std::runtime_error&) {
    failed = true;
  }
  QVERIFY(requested);
  QVERIFY(failed);
  QVERIFY2(elapsed.elapsed() < 2000, "cancellation waited for the original request timeout");
}

int runTestDownloads(int argc, char** argv) {
  TestDownloads suite;
  QStringList arguments;
  arguments.reserve(argc + 1);
  arguments << QString::fromLocal8Bit(argv[0]);
  for (int i = 1; i < argc; ++i) arguments << QString::fromLocal8Bit(argv[i]);
  QTemporaryFile report;
  const bool captureReport = !arguments.contains(QStringLiteral("-o"));
  if (captureReport) {
    if (!report.open()) {
      std::fprintf(stderr, "[mikai_tests] cannot create report for TestDownloads\n");
      return 2;
    }
    report.close();
    arguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
  }
  const int rc = QTest::qExec(&suite, arguments);
  if (captureReport && rc != 0) {
    QFile output(report.fileName());
    if (output.open(QIODevice::ReadOnly)) {
      const QByteArray text = output.readAll();
      std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
    } else {
      std::fprintf(stderr, "[mikai_tests] cannot read report for TestDownloads\n");
    }
  }
  std::fflush(stderr);
  return rc;
}

#ifndef Q_OS_WIN
void TestDownloads::hostToolEnvironmentStripsAppImageLoaderPaths() {
  QProcessEnvironment env;
  env.insert(QStringLiteral("MIKAI_APPIMAGE_ROOT"), QStringLiteral("/tmp/.mount_mikai-abc123"));
  env.insert(QStringLiteral("MIKAI_ORIG_LD_LIBRARY_PATH"), QStringLiteral("/opt/host/lib"));
  env.insert(QStringLiteral("LD_LIBRARY_PATH"),
             QStringLiteral("/tmp/.mount_mikai-abc123/usr/lib:/tmp/.mount_mikai-abc123/usr/bin/mpv:/opt/host/lib"));
  env.insert(QStringLiteral("QT_PLUGIN_PATH"),
             QStringLiteral("/tmp/.mount_mikai-abc123/usr/lib/qt6/plugins"));

  const QProcessEnvironment restored = mikai::backend::hostToolEnvironment(env);
  QCOMPARE(restored.value(QStringLiteral("LD_LIBRARY_PATH")), QStringLiteral("/opt/host/lib"));
  QVERIFY(!restored.contains(QStringLiteral("MIKAI_ORIG_LD_LIBRARY_PATH")));
  QVERIFY(!restored.contains(QStringLiteral("MIKAI_APPIMAGE_ROOT")));
  QVERIFY(!restored.contains(QStringLiteral("QT_PLUGIN_PATH")));

  QProcessEnvironment noOrig;
  noOrig.insert(QStringLiteral("MIKAI_APPIMAGE_ROOT"), QStringLiteral("/tmp/.mount_mikai-xyz"));
  noOrig.insert(QStringLiteral("LD_LIBRARY_PATH"),
                QStringLiteral("/tmp/.mount_mikai-xyz/usr/lib:/tmp/.mount_mikai-xyz/usr/bin/mpv"));
  const QProcessEnvironment stripped = mikai::backend::hostToolEnvironment(noOrig);
  QVERIFY(!stripped.contains(QStringLiteral("LD_LIBRARY_PATH")));
}
#endif

void TestDownloads::aPinnedPayloadFollowsAMirrorRedirect() {
    // Opt-in: this is the only case here that needs the network. It records the
    // two mirror behaviours that made a HuggingFace download fail with a bare
    // network_error - the same origin policy refuses the redirect, the pinned
    // payload policy follows it and the bytes are still digest-proved.
    const QString url = qEnvironmentVariable("MIKAI_NETWORK_TEST_URL");
    if (url.isEmpty()) QSKIP("set MIKAI_NETWORK_TEST_URL to a mirror URL that redirects");
    mikai::backend::MikaiClient client(QString(), QStringLiteral("http://127.0.0.1:1"));

    bool sameOriginRefused = false;
    try {
        const QByteArray body = client.fetchBytes(url, 60000, {},
                                                  mikai::backend::MikaiClient::Redirects::SameOrigin);
        QVERIFY2(false, qPrintable(QStringLiteral("the same-origin policy answered with %1 bytes")
                                       .arg(body.size())));
    } catch (const mikai::backend::MikaiApiError& error) {
        sameOriginRefused = error.code == QStringLiteral("network_error");
    }
    QVERIFY2(sameOriginRefused, "the same-origin policy must refuse a cross-origin mirror");

    const QByteArray bytes = client.fetchBytes(url, 60000, {},
                                               mikai::backend::MikaiClient::Redirects::FollowSafe);
    QVERIFY2(bytes.size() > 1000, qPrintable(QStringLiteral("received %1 bytes").arg(bytes.size())));
    // A followed redirect must still land on the pinned graph, not on whatever
    // the mirror served: the digest is the only reason following is allowed.
    for (const mplayer::native::UpscalerModel& model : mplayer::native::upscalerCatalog()) {
        if (model.url != url) continue;
        QString reason;
        QVERIFY2(mplayer::native::verifyUpscalerBytes(model, bytes, &reason),
                 qPrintable(reason));
    }
}


void TestDownloads::anOverallDeadlineStopsATricklingDownload() {
    const QByteArray body = payload();
    LoopbackServer server(body);
    server.setChunkBytes(1);
    server.setDelayMs(5);
    QString reason;
    QVERIFY(server.start(&reason));
    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QString destination = output.filePath(QStringLiteral("graph.onnx"));
    QElapsedTimer elapsed;
    elapsed.start();
    QVERIFY(!downloadToFile(server.url(), destination, body.size(), sha256Of(body),
                            {}, {}, &reason, {}, 80));
    QVERIFY2(reason.contains(QStringLiteral("timed out")), qPrintable(reason));
    QVERIFY(elapsed.elapsed() < 2000);
    QVERIFY(server.chunksServed() < body.size());
    QVERIFY(!QFileInfo::exists(destination));
    QVERIFY(QDir(output.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void TestDownloads::cancellationTakesPrecedenceAfterTheOverallDeadline() {
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    // No response bytes: only the overall deadline can stop this request before
    // the terminal progress callback asks for cancellation.
    connect(&server, &QTcpServer::newConnection, &server, [&] {
        while (QTcpSocket* socket = server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, socket, [socket] { socket->readAll(); });
        }
    });
    QTemporaryDir output;
    QVERIFY(output.isValid());
    std::atomic_bool cancelled{false};
    const mikai::backend::WorkCancellationScope scope(&cancelled);
    int progressCalls = 0;
    QString reason;
    QElapsedTimer elapsed;
    elapsed.start();
    QVERIFY(!downloadToFile(
        QUrl(QStringLiteral("http://127.0.0.1:%1/quiet").arg(server.serverPort())),
        output.filePath(QStringLiteral("graph.onnx")), 4, sha256Of(QByteArrayLiteral("test")),
        [&](qint64, qint64) {
            ++progressCalls;
            cancelled.store(true);
        }, {}, &reason, {}, 80));
    QCOMPARE(progressCalls, 1);
    QVERIFY2(reason.contains(QStringLiteral("cancelled")), qPrintable(reason));
    QVERIFY2(!reason.contains(QStringLiteral("timed out")), qPrintable(reason));
    QVERIFY(elapsed.elapsed() < 2000);
    QVERIFY(QDir(output.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void TestDownloads::aLocalCopyHonorsTheOverallDeadline() {
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QByteArray body = payload();
    const QString source = files.filePath(QStringLiteral("source"));
    const QString destination = files.filePath(QStringLiteral("destination"));
    QVERIFY(writeFile(source, body));
    QString reason;
    QVERIFY(!downloadToFile(QUrl::fromLocalFile(source), destination, body.size(), sha256Of(body),
                            [](qint64, qint64) { QTest::qWait(20); },
                            {}, &reason, {}, 5));
    QVERIFY2(reason.contains(QStringLiteral("timed out")), qPrintable(reason));
    QCOMPARE(readFile(source), body);
    QVERIFY(!QFileInfo::exists(destination));
    QCOMPARE(QDir(files.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("source")});
}

void TestDownloads::aRejectedRedirectNeverContactsTheOtherServer() {
    QTcpServer publisher;
    QTcpServer other;
    QVERIFY(publisher.listen(QHostAddress::LocalHost, 0));
    QVERIFY(other.listen(QHostAddress::LocalHost, 0));
    int rejectedConnections = 0;
    connect(&other, &QTcpServer::newConnection, &other, [&] { ++rejectedConnections; });
    connect(&publisher, &QTcpServer::newConnection, &publisher, [&] {
        while (QTcpSocket* socket = publisher.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, &publisher, [&, socket] {
                socket->readAll();
                socket->write(QByteArrayLiteral("HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:") +
                    QByteArray::number(other.serverPort()) +
                    QByteArrayLiteral("/private\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
                socket->disconnectFromHost();
            });
        }
    });
    const QUrl source(QStringLiteral("http://127.0.0.1:%1/start").arg(publisher.serverPort()));
    QTemporaryDir output;
    QVERIFY(output.isValid());
    QString reason;
    QVERIFY(!downloadToFile(source, output.filePath(QStringLiteral("graph.onnx")), 4,
                            sha256Of(QByteArrayLiteral("test")), {}, {}, &reason,
                            [source](const QUrl& target) { return target.port() == source.port(); }, 2000));
    QVERIFY2(reason.contains(QStringLiteral("unsafe download redirect")), qPrintable(reason));
    QCOMPARE(rejectedConnections, 0);
    QVERIFY(!other.hasPendingConnections());
    QVERIFY(QDir(output.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void TestDownloads::aRedirectLoopStopsAtThePolicyHopLimit() {
    QTcpServer publisher;
    QVERIFY(publisher.listen(QHostAddress::LocalHost, 0));
    int requests = 0;
    connect(&publisher, &QTcpServer::newConnection, &publisher, [&] {
        while (QTcpSocket* socket = publisher.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, &publisher, [&, socket] {
                socket->readAll();
                ++requests;
                socket->write(QByteArrayLiteral(
                    "HTTP/1.1 302 Found\r\nLocation: /again\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
                socket->disconnectFromHost();
            });
        }
    });
    QTemporaryDir output;
    QVERIFY(output.isValid());
    QString reason;
    QVERIFY(!downloadToFile(
        QUrl(QStringLiteral("http://127.0.0.1:%1/start").arg(publisher.serverPort())),
        output.filePath(QStringLiteral("graph.onnx")), 4, sha256Of(QByteArrayLiteral("test")),
        {}, {}, &reason, [](const QUrl&) { return true; }, 2000));
    QVERIFY2(!reason.contains(QStringLiteral("timed out")), qPrintable(reason));
    QVERIFY(requests > 1);
    QVERIFY2(requests <= 6, qPrintable(QStringLiteral("%1 requests escaped the hop limit").arg(requests)));
    QVERIFY(QDir(output.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void TestDownloads::anAllowedRedirectKeepsStreamingAndPinVerification() {
    const QByteArray body = payload();
    LoopbackServer cdn(body);
    QString reason;
    QVERIFY(cdn.start(&reason));
    QTcpServer publisher;
    QVERIFY(publisher.listen(QHostAddress::LocalHost, 0));
    connect(&publisher, &QTcpServer::newConnection, &publisher, [&] {
        while (QTcpSocket* socket = publisher.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, &publisher, [&, socket] {
                socket->readAll();
                socket->write(QByteArrayLiteral("HTTP/1.1 302 Found\r\nLocation: ") +
                    cdn.url().toEncoded() +
                    QByteArrayLiteral("\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
                socket->disconnectFromHost();
            });
        }
    });
    const QUrl source(QStringLiteral("http://127.0.0.1:%1/start").arg(publisher.serverPort()));
    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QString destination = output.filePath(QStringLiteral("graph.onnx"));
    qint64 progress = 0;
    QVERIFY2(downloadToFile(source, destination, body.size(), sha256Of(body),
        [&](qint64 received, qint64) { progress = received; }, {}, &reason,
        [source, &cdn](const QUrl& target) {
            return target.port() == source.port() || target.port() == cdn.url().port();
        }, 2000), qPrintable(reason));
    QCOMPARE(readFile(destination), body);
    QCOMPARE(progress, static_cast<qint64>(body.size()));
    QCOMPARE(cdn.requestsServed(), 1);
}
