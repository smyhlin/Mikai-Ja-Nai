#pragma once

#include <QLockFile>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace mplayer::native {

struct NativeInstallRecoveryReport {
    QStringList recovered;
    QStringList preserved;
    QStringList errors;
    bool cancelled = false;
};

// Blocking: run on a worker. Normal startup only enumerates backup names;
// interrupted transactions are checked against their runtime/graph validators.
// Cancellation never discards a candidate or interrupts the two rename steps.
NativeInstallRecoveryReport recoverNativeInstallations(
    const std::function<bool()>& cancelled = {});

namespace detail {

using NativeInstallValidator = std::function<bool(const QString&, QString*)>;
using NativeInstallRename = std::function<bool(const QString&, const QString&)>;

struct NativeTargetRecovery {
    bool ok = true;
    bool recovered = false;
    bool cancelled = false;
    QStringList preserved;
    QString error;
};

// The same lock spans acquisition/import staging, recovery and publication.
// AJI backends share their release directory's lock; RIFE uses a release-sibling
// lock. All targets, stages, locks and backups stay under nativeRoot().
class NativeInstallTransaction final {
public:
    explicit NativeInstallTransaction(QString target, QString lockPath = {});
    bool tryLock(QString* error);
    bool isLocked() const;
    const QString& target() const { return target_; }

    static QStringList backupCandidates(const QString& target);
    NativeTargetRecovery recover(const NativeInstallValidator& validate,
                                  const NativeInstallRename& rename = {});
    bool publish(const QString& stage, const NativeInstallValidator& validate,
                 QString* error, const NativeInstallRename& rename = {});

private:
    QString target_;
    QString lockPath_;
    std::unique_ptr<QLockFile> lock_;
};

void appendRecoveryResult(NativeInstallRecoveryReport* report, const QString& target,
                           const NativeTargetRecovery& result);
void recoverAnimeJanaiInstallations(NativeInstallRecoveryReport* report);
void recoverRifeInstallation(NativeInstallRecoveryReport* report);

}  // namespace detail
}  // namespace mplayer::native
