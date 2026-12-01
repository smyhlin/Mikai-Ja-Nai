#include "EncoderProcess.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QThread>

#include <algorithm>
#include <cstdlib>
#include <thread>
#include <limits>
#include <vector>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#include <tlhelp32.h>
#else
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

namespace mplayer::cast::detail {
namespace {

constexpr qsizetype kMessageLimit = 1024 * 1024;
constexpr qsizetype kLineLimit = 8192;
constexpr int kPollMs = 100;

class ProcessTree final {
public:
    explicit ProcessTree(QProcess& child) : child_(child) {}
    ~ProcessTree() {
        retire();
#ifdef Q_OS_WIN
        if (job_) ::CloseHandle(job_);
#endif
    }

    bool configure() {
#ifdef Q_OS_WIN
        job_ = ::CreateJobObjectW(nullptr, nullptr);
        if (!job_) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!::SetInformationJobObject(job_, JobObjectExtendedLimitInformation,
                                       &limits, sizeof(limits))) return false;
        child_.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            // No user code may run before assignment to the private job.
            args->flags |= CREATE_SUSPENDED | DETACHED_PROCESS;
        });
#else
        child_.setChildProcessModifier([] {
            // Every ordinary inference/builder descendant inherits this session
            // and group. No shell, global process name or unrelated PID is used.
            if (::setsid() < 0) std::_Exit(127);
        });
#endif
        return true;
    }

    bool adopt() {
        pid_ = child_.processId();
        if (pid_ <= 0) return false;
#ifdef Q_OS_WIN
        HANDLE process = ::OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE |
                                            PROCESS_QUERY_LIMITED_INFORMATION,
                                        FALSE, static_cast<DWORD>(pid_));
        if (!process) return false;
        const bool joined = ::AssignProcessToJobObject(job_, process) != FALSE;
        ::CloseHandle(process);
        if (!joined) return false;
        HANDLE snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return false;
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        bool resumed = false;
        if (::Thread32First(snapshot, &entry)) {
            do {
                if (entry.th32OwnerProcessID != static_cast<DWORD>(pid_)) continue;
                HANDLE thread = ::OpenThread(THREAD_SUSPEND_RESUME, FALSE, entry.th32ThreadID);
                if (thread) {
                    resumed = ::ResumeThread(thread) == 1;
                    ::CloseHandle(thread);
                }
                break;
            } while (::Thread32Next(snapshot, &entry));
        }
        ::CloseHandle(snapshot);
        return resumed;
#else
        return true;
#endif
    }

    bool retire() {
        if (retired_) return true;
        if (pid_ <= 0 && child_.processId() > 0) pid_ = child_.processId();
#ifdef Q_OS_WIN
        if (job_) retireJobMembers();
#else
        if (pid_ > 0) ::kill(-static_cast<pid_t>(pid_), SIGKILL);
#endif
        // Also covers a Windows child whose job assignment failed while its
        // only thread was suspended, and Unix failure before setsid completed.
        if (child_.state() != QProcess::NotRunning) {
            child_.kill();
            child_.waitForFinished(5000);
        }
        // Retirement is deliberately on this worker. Do not release model/cache
        // ownership while an OS process can still write into those paths.
        while (child_.state() != QProcess::NotRunning) {
            child_.kill();
            child_.waitForFinished(kPollMs);
        }
#if defined(Q_OS_LINUX)
        // Orphaned zombies have relinquished files/GPU resources and cannot
        // mutate a cache; PID 1 owns their final wait. Live descendants must
        // disappear before the caller may release its cache lease.
        while (pid_ > 0 && hasLiveGroupMember()) {
            ::kill(-static_cast<pid_t>(pid_), SIGKILL);
            QThread::msleep(kPollMs);
        }
#endif
        retired_ = true;
        return true;
    }

private:
#ifdef Q_OS_WIN
    void retireJobMembers() {
        for (;;) {
            std::vector<HANDLE> processes;
            const bool scanned = captureLiveJobMembers(&processes);
            // Windows termination is asynchronous, and a job PID snapshot can
            // stop listing a terminated member before its process is signaled.
            // Retain verified handles BEFORE requesting termination, and never
            // use a later membership/count snapshot to release those handles.
            //
            // Terminate only the captured members instead of blanket-killing
            // the job: a child created during this snapshot must remain visible
            // for the next scan, so it too gets its own actual-exit wait.
            for (HANDLE process : processes) ::TerminateProcess(process, 125);
            for (HANDLE process : processes) {
                for (;;) {
                    const DWORD state = ::WaitForSingleObject(process, kPollMs);
                    if (state == WAIT_OBJECT_0) break;
                    ::TerminateProcess(process, 125);
                    if (state != WAIT_TIMEOUT) QThread::msleep(kPollMs);
                }
                ::CloseHandle(process);
            }
            if (scanned && processes.empty()) return;
            if (!scanned) QThread::msleep(kPollMs);
        }
    }

    bool captureLiveJobMembers(std::vector<HANDLE>* processes) const {
        size_t capacity = 1;
        std::vector<unsigned char> storage;
        JOBOBJECT_BASIC_PROCESS_ID_LIST* list = nullptr;
        bool listed = false;
        for (int attempt = 0; attempt < 8; ++attempt) {
            const size_t bytes = FIELD_OFFSET(JOBOBJECT_BASIC_PROCESS_ID_LIST, ProcessIdList) +
                                 capacity * sizeof(ULONG_PTR);
            if (bytes > std::numeric_limits<DWORD>::max()) return false;
            storage.resize(std::max(bytes, sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST)));
            list = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(storage.data());
            if (::QueryInformationJobObject(job_, JobObjectBasicProcessIdList, list,
                                            static_cast<DWORD>(storage.size()), nullptr)) {
                listed = true;
                break;
            }
            if (::GetLastError() != ERROR_MORE_DATA) return false;
            const size_t assigned = list->NumberOfAssignedProcesses;
            capacity = assigned > capacity ? assigned : capacity * 2;
        }
        if (!listed) return false;
        for (ULONG index = 0; index < list->NumberOfProcessIdsInList; ++index) {
            const DWORD pid = static_cast<DWORD>(list->ProcessIdList[index]);
            HANDLE process = ::OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE |
                                               PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process) {
                if (::GetLastError() == ERROR_INVALID_PARAMETER) continue; // already gone
                return false;
            }
            const DWORD firstWait = ::WaitForSingleObject(process, 0);
            if (firstWait == WAIT_OBJECT_0) {
                ::CloseHandle(process);
                continue;
            }
            if (firstWait != WAIT_TIMEOUT) {
                ::CloseHandle(process);
                return false;
            }
            BOOL member = FALSE;
            if (!::IsProcessInJob(process, job_, &member)) {
                ::CloseHandle(process);
                return false;
            }
            const DWORD finalWait = ::WaitForSingleObject(process, 0);
            // The PID list is a snapshot. A reused PID outside our job is
            // unrelated; a signaled process has finished even if referenced.
            if (!member || finalWait == WAIT_OBJECT_0) {
                ::CloseHandle(process);
                continue;
            }
            if (finalWait != WAIT_TIMEOUT) {
                ::CloseHandle(process);
                return false;
            }
            processes->push_back(process);
        }
        return true;
    }
#endif
#ifdef Q_OS_LINUX
    bool hasLiveGroupMember() const {
        const auto entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto& name : entries) {
            bool numeric = false;
            name.toLongLong(&numeric);
            if (!numeric) continue;
            QFile stat(QStringLiteral("/proc/") + name + QStringLiteral("/stat"));
            if (!stat.open(QIODevice::ReadOnly)) continue;
            const auto bytes = stat.read(4096);
            const auto close = bytes.lastIndexOf(')');
            if (close < 0) continue;
            const auto fields = bytes.mid(close + 2).simplified().split(' ');
            if (fields.size() < 3 || fields.at(0) == "Z" || fields.at(0) == "X") continue;
            bool ok = false;
            const auto group = fields.at(2).toLongLong(&ok);
            if (ok && group == pid_) return true;
        }
        return false;
    }
#endif
    QProcess& child_;
    qint64 pid_ = -1;
    bool retired_ = false;
#ifdef Q_OS_WIN
    HANDLE job_ = nullptr;
#endif
};

} // namespace

EncoderProcessResult runEncoderProcess(
    const EncoderProcessRequest& request, const std::atomic_bool& cancelled,
    const std::function<bool(const QByteArray&, const std::function<bool(const QByteArray&)>&)>& message,
    const std::function<bool()>& tick) {
    EncoderProcessResult result;
    if (cancelled.load()) { result.cancelled = true; result.treeRetired = true; return result; }
    if (request.message.isEmpty() || request.message.size() > kMessageLimit ||
        request.message.contains('\n') || request.deadlineMs <= 0 ||
        !QFileInfo(request.program).isAbsolute() || !QFileInfo(request.program).isFile() ||
        !QFileInfo(request.directory).isDir()) return result;
    QProcess child;
    ProcessTree tree(child);
    if (!tree.configure()) return result;
    child.setWorkingDirectory(request.directory);
    child.setProcessEnvironment(request.environment);
    child.start(request.program, request.arguments);
    if (!child.waitForStarted(8000) || !tree.adopt()) {
        result.treeRetired = tree.retire();
        return result;
    }
    result.started = true;
    const auto reply = [&](const QByteArray& bytes) {
        return !bytes.isEmpty() && bytes.size() <= kMessageLimit && !bytes.contains('\n') &&
            child.write(bytes + '\n') == bytes.size() + 1;
    };
    if (!reply(request.message)) {
        result.protocolFailed = true;
        result.treeRetired = tree.retire();
        return result;
    }
    QByteArray lines;
    QElapsedTimer elapsed;
    elapsed.start();
    const auto drain = [&] {
        result.diagnostic = (result.diagnostic + child.readAllStandardError()).right(kLineLimit);
        lines += child.readAllStandardOutput();
        for (auto newline = lines.indexOf('\n'); newline >= 0; newline = lines.indexOf('\n')) {
            if (newline > kLineLimit || (message && !message(lines.first(newline), reply))) return false;
            lines.remove(0, newline + 1);
        }
        return lines.size() <= kLineLimit;
    };
    while (child.state() != QProcess::NotRunning) {
        if (cancelled.load()) { result.cancelled = true; break; }
        if (elapsed.elapsed() > request.deadlineMs) { result.timedOut = true; break; }
        child.waitForFinished(kPollMs);
        if (!drain() || (tick && !tick())) { result.protocolFailed = true; break; }
    }
    if (!drain() || !lines.trimmed().isEmpty()) result.protocolFailed = true;
    const bool exited = child.state() == QProcess::NotRunning;
    if (exited) result.exitCode = child.exitCode();
    const bool normal = exited && child.exitStatus() == QProcess::NormalExit;
    result.treeRetired = tree.retire();
    result.succeeded = normal && result.exitCode == 0 && result.treeRetired &&
        !result.cancelled && !result.timedOut && !result.protocolFailed;
    return result;
}

bool readEncoderRequest(QByteArray* message) {
    if (!message) return false;
    message->clear();
    // The parent monitor can remain blocked here when main returns normally.
    // stdio input holds the FILE lock across its blocking read, which makes
    // process-exit stdio cleanup deadlock while the parent keeps its lease open.
    // Read the raw pipe instead; this also avoids Windows CRT text translation.
#ifdef Q_OS_WIN
    const HANDLE input = ::GetStdHandle(STD_INPUT_HANDLE);
    if (!input || input == INVALID_HANDLE_VALUE) return false;
#endif
    for (;;) {
        char ch = 0;
#ifdef Q_OS_WIN
        DWORD received = 0;
        if (!::ReadFile(input, &ch, 1, &received, nullptr) || received != 1) return false;
#else
        ssize_t received;
        do {
            received = ::read(STDIN_FILENO, &ch, 1);
        } while (received < 0 && errno == EINTR);
        if (received != 1) return false;
#endif
        if (ch == '\n') return !message->isEmpty();
        if (message->size() == kMessageLimit || ch == '\0') return false;
        message->append(ch);
    }
}

bool monitorEncoderParent(const std::function<bool(const QByteArray&)>& control) {
#ifndef Q_OS_WIN
    // Never issue a group kill when manually invoked inside someone else's
    // terminal group. Only the dedicated parent launcher creates this session.
    if (::getpgrp() != ::getpid() || ::getsid(0) != ::getpid()) return false;
#endif
    std::thread([control] {
        // Keeping the pipe open is the parent's liveness lease. Admission
        // replies may be queued for the core owner; unknown control or EOF
        // cancels the isolated tree without PID-reuse-sensitive polling.
        QByteArray message;
        while (readEncoderRequest(&message) && control && control(message)) {}
#ifdef Q_OS_WIN
        ::TerminateProcess(::GetCurrentProcess(), 125);
#else
        ::kill(-::getpid(), SIGKILL);
#endif
        std::_Exit(125);
    }).detach();
    return true;
}

} // namespace mplayer::cast::detail
