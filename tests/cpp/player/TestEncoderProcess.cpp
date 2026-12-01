#include "cast/EncoderProcess.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QScopeGuard>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <cstdio>
#include <cstdlib>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_UNIX)
#include <unistd.h>
#endif

namespace {
using namespace mplayer::cast::detail;

QJsonObject identity(qint64 pid) {
    QString start;
#ifdef Q_OS_WIN
    HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                                    static_cast<DWORD>(pid));
    if (process) {
        FILETIME creation{}, exit{}, kernel{}, user{};
        if (::GetProcessTimes(process, &creation, &exit, &kernel, &user)) {
            ULARGE_INTEGER value{};
            value.LowPart = creation.dwLowDateTime;
            value.HighPart = creation.dwHighDateTime;
            start = QString::number(value.QuadPart);
        }
        ::CloseHandle(process);
    }
#elif defined(Q_OS_LINUX)
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (stat.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = stat.read(4096);
        const auto close = bytes.lastIndexOf(')');
        const auto fields = bytes.mid(close + 2).simplified().split(' ');
        if (close >= 0 && fields.size() > 19) start = QString::fromLatin1(fields.at(19));
    }
#else
    start = QString::number(pid);
#endif
    return {{QStringLiteral("pid"), QString::number(pid)},
            {QStringLiteral("start"), start}};
}

bool alive(const QJsonObject& recorded) {
    const qint64 pid = recorded.value(QStringLiteral("pid")).toString().toLongLong();
    if (pid <= 0 || recorded.value(QStringLiteral("start")).toString().isEmpty()) return false;
    if (identity(pid) != recorded) return false; // Includes PID reuse.
#ifdef Q_OS_WIN
    HANDLE process = ::OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!process) return false;
    const bool running = ::WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    ::CloseHandle(process);
    return running;
#elif defined(Q_OS_LINUX)
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!stat.open(QIODevice::ReadOnly)) return false;
    const auto bytes = stat.read(4096);
    const auto fields = bytes.mid(bytes.lastIndexOf(')') + 2).simplified().split(' ');
    return !fields.isEmpty() && fields.first() != "Z" && fields.first() != "X";
#else
    return false;
#endif
}

void send(const QJsonObject& message) {
    const QByteArray bytes = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
    std::fflush(stdout);
}

int fixture(const QStringList& arguments) {
    if (arguments.contains(QStringLiteral("--encoder-child"))) {
        send({{QStringLiteral("identity"), identity(QCoreApplication::applicationPid())}});
        for (;;) QThread::msleep(100);
    }
    QByteArray request;
    if (!readEncoderRequest(&request)) return 70;
    const auto mode = QJsonDocument::fromJson(request).object()
                          .value(QStringLiteral("mode")).toString();
    if (mode == QLatin1String("duplex")) {
        send({{QStringLiteral("kind"), QStringLiteral("admission")}});
        QByteArray reply;
        if (!readEncoderRequest(&reply) ||
            !QJsonDocument::fromJson(reply).object().value(QStringLiteral("accepted")).toBool())
            return 71;
        send({{QStringLiteral("kind"), QStringLiteral("complete")}});
        return 0;
    }
    if (!monitorEncoderParent()) return 72;
    // Deliberately not scope-owned: a normal helper exit must leave a live
    // descendant for the production supervisor to retire, rather than letting
    // QProcess's destructor make a broken tree implementation appear correct.
    auto* descendant = new QProcess;
    descendant->start(QCoreApplication::applicationFilePath(),
                       {QStringLiteral("--encoder-child")});
    if (!descendant->waitForStarted(3000) || !descendant->waitForReadyRead(3000)) return 73;
    QByteArray childBytes = descendant->readAllStandardOutput();
    QElapsedTimer handshake;
    handshake.start();
    while (!childBytes.contains('\n') && handshake.elapsed() < 3000) {
        descendant->waitForReadyRead(50);
        childBytes += descendant->readAllStandardOutput();
        if (childBytes.size() > 4096) return 74;
    }
    const auto child = QJsonDocument::fromJson(childBytes.trimmed()).object()
                           .value(QStringLiteral("identity")).toObject();
    if (child.value(QStringLiteral("start")).toString().isEmpty()) return 75;
    send({{QStringLiteral("kind"), QStringLiteral("ready")},
          {QStringLiteral("parent"), identity(QCoreApplication::applicationPid())},
          {QStringLiteral("descendant"), child}});
    // Exercise normal C/C++ and Qt teardown while the parent pipe remains open.
    // _Exit would hide a monitor that holds a stdio lock during its blocking read.
    if (mode == QLatin1String("exit")) return 0;
    if (mode == QLatin1String("oversized")) {
        const QByteArray oversized(9000, 'x');
        std::fwrite(oversized.constData(), 1, static_cast<size_t>(oversized.size()), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
    for (;;) QThread::msleep(100);
}

EncoderProcessRequest requestFor(const QString& directory, const QString& mode) {
    EncoderProcessRequest request;
    request.program = QCoreApplication::applicationFilePath();
    request.arguments = {QStringLiteral("--encoder-fixture")};
    request.directory = directory;
    request.environment = QProcessEnvironment::systemEnvironment();
    request.message = QJsonDocument(QJsonObject{{QStringLiteral("mode"), mode}})
                          .toJson(QJsonDocument::Compact);
    request.deadlineMs = 8000;
    return request;
}
} // namespace

class TestEncoderProcess : public QObject {
    Q_OBJECT
private slots:
    void duplexRepliesAreFramedAndDelivered();
    void retirement_data();
    void retirement();
    void closedParentPipeRetiresItsGroup();
    void retainedWindowsHandleDoesNotBlockRetirement();
};

void TestEncoderProcess::duplexRepliesAreFramedAndDelivered() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    std::atomic_bool cancelled = false;
    bool admitted = false;
    bool completed = false;
    const auto result = runEncoderProcess(requestFor(directory.path(), QStringLiteral("duplex")),
        cancelled, [&](const QByteArray& bytes, const auto& reply) {
            const auto kind = QJsonDocument::fromJson(bytes).object()
                                  .value(QStringLiteral("kind")).toString();
            if (kind == QLatin1String("admission")) {
                admitted = true;
                return reply("{\"accepted\":true}");
            }
            completed = kind == QLatin1String("complete");
            return completed;
        });
    QVERIFY(result.succeeded);
    QVERIFY(result.treeRetired);
    QVERIFY(admitted);
    QVERIFY(completed);
}

void TestEncoderProcess::retirement_data() {
    QTest::addColumn<QString>("mode");
    QTest::newRow("cancel") << QStringLiteral("cancel");
    QTest::newRow("normal-exit-with-live-descendant") << QStringLiteral("exit");
    QTest::newRow("deadline") << QStringLiteral("deadline");
    QTest::newRow("oversized-protocol") << QStringLiteral("oversized");
    QTest::newRow("callback-refusal") << QStringLiteral("refuse");
}

void TestEncoderProcess::retirement() {
    QFETCH(QString, mode);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    auto request = requestFor(directory.path(), mode);
    if (mode == QLatin1String("deadline")) request.deadlineMs = 1500;
    std::atomic_bool cancelled = false;
    QJsonObject parent;
    QJsonObject descendant;
    QElapsedTimer elapsed;
    elapsed.start();
    const auto result = runEncoderProcess(request, cancelled,
        [&](const QByteArray& bytes, const auto&) {
            const auto message = QJsonDocument::fromJson(bytes).object();
            if (message.value(QStringLiteral("kind")) != QLatin1String("ready")) return false;
            parent = message.value(QStringLiteral("parent")).toObject();
            descendant = message.value(QStringLiteral("descendant")).toObject();
            if (mode == QLatin1String("cancel")) cancelled.store(true);
            return mode != QLatin1String("refuse");
        });
    QVERIFY(result.started);
    QVERIFY(result.treeRetired);
    QVERIFY2(!parent.isEmpty() && !descendant.isEmpty(), result.diagnostic.constData());
    QVERIFY(!alive(parent));
    QVERIFY(!alive(descendant));
    QVERIFY2(elapsed.elapsed() < 7000, "The isolated encoder tree did not retire promptly.");
    if (mode == QLatin1String("exit")) QVERIFY(result.succeeded);
    else QVERIFY(!result.succeeded);
    if (mode == QLatin1String("cancel")) QVERIFY(result.cancelled);
    if (mode == QLatin1String("deadline")) QVERIFY(result.timedOut);
    if (mode == QLatin1String("oversized") || mode == QLatin1String("refuse"))
        QVERIFY(result.protocolFailed);
}

void TestEncoderProcess::closedParentPipeRetiresItsGroup() {
#ifndef Q_OS_LINUX
    QSKIP("Linux session/pipe-death contract; Windows descendant ownership is covered by JobObject retirement.");
#else
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QProcess child;
    child.setWorkingDirectory(directory.path());
    child.setChildProcessModifier([] { if (::setsid() < 0) ::_exit(127); });
    child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--encoder-fixture")});
    QVERIFY(child.waitForStarted(3000));
    child.write("{\"mode\":\"pipe-death\"}\n");
    QByteArray output;
    QElapsedTimer ready;
    ready.start();
    while (!output.contains('\n') && ready.elapsed() < 5000) {
        child.waitForReadyRead(50);
        output += child.readAllStandardOutput();
    }
    const auto message = QJsonDocument::fromJson(output.trimmed()).object();
    const auto descendant = message.value(QStringLiteral("descendant")).toObject();
    QVERIFY(!descendant.isEmpty());
    child.closeWriteChannel();
    QVERIFY(child.waitForFinished(3000));
    QTRY_VERIFY_WITH_TIMEOUT(!alive(descendant), 2000);
#endif
}

void TestEncoderProcess::retainedWindowsHandleDoesNotBlockRetirement() {
#ifndef Q_OS_WIN
    QSKIP("Windows job accounting retains exited processes while external handles remain open.");
#else
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    std::atomic_bool cancelled = false;
    HANDLE retained = nullptr;
    const auto closeHandle = qScopeGuard([&] { if (retained) ::CloseHandle(retained); });
    QElapsedTimer elapsed;
    elapsed.start();
    const auto result = runEncoderProcess(requestFor(directory.path(), QStringLiteral("exit")),
        cancelled, [&](const QByteArray& bytes, const auto&) {
            const auto message = QJsonDocument::fromJson(bytes).object();
            if (message.value(QStringLiteral("kind")) != QLatin1String("ready")) return false;
            const auto descendant = message.value(QStringLiteral("descendant")).toObject();
            const auto pid = descendant.value(QStringLiteral("pid")).toString().toULongLong();
            // Keep a real process reference alive across production retirement.
            // The Job Object counter can remain nonzero after its threads exit.
            retained = ::OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                      FALSE, static_cast<DWORD>(pid));
            return retained != nullptr;
        });
    QVERIFY2(retained != nullptr, result.diagnostic.constData());
    QVERIFY(result.succeeded);
    QVERIFY(result.treeRetired);
    QCOMPARE(::WaitForSingleObject(retained, 0), DWORD(WAIT_OBJECT_0));
    QVERIFY2(elapsed.elapsed() < 15000,
        "Exited job members with retained process handles must not hold the encoder worker or cache lease.");
#endif
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const auto arguments = QCoreApplication::arguments();
    if (arguments.contains(QStringLiteral("--encoder-fixture")) ||
        arguments.contains(QStringLiteral("--encoder-child"))) return fixture(arguments);
    TestEncoderProcess tests;
    QTEST_SET_MAIN_SOURCE_PATH
    // Detached Windows tests do not reliably forward QTest's default output.
    // Use the main suite's report capture without overriding an explicit -o.
    QStringList suiteArguments = arguments;
    QTemporaryFile report;
    const bool captureReport = !arguments.contains(QStringLiteral("-o"));
    if (captureReport) {
        if (!report.open()) {
            std::fprintf(stderr, "[mikai_encoder_process_tests] cannot create QTest report\n");
            std::fprintf(stderr, "[mikai_encoder_process_tests] TestEncoderProcess: FAIL (rc=2)\n");
            std::fflush(stderr);
            return 2;
        }
        report.close();
        suiteArguments << QStringLiteral("-o") << report.fileName() + QStringLiteral(",txt");
    }
    const int rc = QTest::qExec(&tests, suiteArguments);
    if (captureReport && rc != 0) {
        QFile output(report.fileName());
        if (output.open(QIODevice::ReadOnly)) {
            const QByteArray text = output.readAll();
            std::fwrite(text.constData(), 1, static_cast<size_t>(text.size()), stderr);
        } else {
            std::fprintf(stderr, "[mikai_encoder_process_tests] cannot read QTest report\n");
        }
    }
    std::fprintf(stderr, "[mikai_encoder_process_tests] TestEncoderProcess: %s (rc=%d)\n",
                 rc == 0 ? "PASS" : "FAIL", rc);
    std::fflush(stderr);
    return rc;
}

#include "TestEncoderProcess.moc"
