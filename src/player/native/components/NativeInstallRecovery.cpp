#include "NativeInstallRecovery.hpp"

#include "backend/Cancellation.hpp"
#include "native/bundle/NativePaths.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUuid>

#include <utility>

namespace mplayer::native {
namespace {

bool cancelled() {
    return mikai::backend::WorkCancellationScope::cancellationRequested();
}

QString translated(const char* message) {
    return QCoreApplication::translate("NativeInstallRecovery", message);
}

bool exists(const QString& path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool safeOwnedPath(const QString& path) {
    const QString root = nativeRoot();
    const QString anchor = QFileInfo(root).absolutePath();
    const NativePathTrust trust = nativePathTrust(path, true);
    const QString ancestor = nearestExistingAncestor(path);
    return !root.isEmpty() && path != root && trust.trusted &&
        trust.form == NativePathForm::Local && pathWithinRoot(root, path) &&
        !ancestor.isEmpty() && pathHasNoReparsePoints(anchor, ancestor);
}

bool safeOwnedTree(const QString& directory) {
    if (!safeOwnedPath(directory) || !QFileInfo(directory).isDir()) return false;
    QDirIterator entries(directory, QDir::AllEntries | QDir::NoDotAndDotDot |
                                     QDir::Hidden | QDir::System,
                         QDirIterator::Subdirectories);
    while (entries.hasNext()) {
        if (cancelled()) return false;
        const QString path = entries.next();
        if (!safeOwnedPath(path)) return false;
    }
    return true;
}

bool moveDirectory(const QString& from, const QString& to,
                   const detail::NativeInstallRename& rename) {
    if (!safeOwnedPath(from) || !safeOwnedPath(to) || exists(to)) return false;
    return rename ? rename(from, to) : QDir().rename(from, to);
}

}  // namespace

namespace detail {

NativeInstallTransaction::NativeInstallTransaction(QString target, QString lockPath)
    : target_(QDir::cleanPath(std::move(target))),
      lockPath_(lockPath.isEmpty() ? target_ + QStringLiteral(".install.lock")
                                  : QDir::cleanPath(std::move(lockPath))) {}

bool NativeInstallTransaction::tryLock(QString* error) {
    if (error) error->clear();
    if (isLocked()) return true;
    if (cancelled()) {
        if (error) *error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native installation recovery was cancelled."));
        return false;
    }
    const QString parent = QFileInfo(target_).absolutePath();
    if (!safeOwnedPath(target_) || !safeOwnedPath(lockPath_) ||
        QFileInfo(lockPath_).absolutePath() != parent ||
        !ensureOwnedNativeDirectory(parent, error)) {
        if (error && error->isEmpty()) *error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The native installation transaction path is unsafe."));
        return false;
    }
    const QFileInfo lockInfo(lockPath_);
    if ((lockInfo.exists() && !lockInfo.isFile()) || !safeOwnedPath(lockPath_)) {
        if (error) *error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The native installation lock path is unsafe."));
        return false;
    }
    lock_ = std::make_unique<QLockFile>(lockPath_);
    // Long downloads and hashes must not be stolen merely because their lock
    // file is old. QLockFile can still identify an exited owning process.
    lock_->setStaleLockTime(0);
    if (!lock_->tryLock(0)) {
        if (error) *error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Another process is installing or recovering this native component."));
        lock_.reset();
        return false;
    }
    return true;
}

bool NativeInstallTransaction::isLocked() const {
    return lock_ && lock_->isLocked();
}

QStringList NativeInstallTransaction::backupCandidates(const QString& target) {
    QStringList result;
    const QFileInfo targetInfo(target);
    const QString parentPath = targetInfo.absolutePath();
    if (!targetInfo.isAbsolute() || !pathWithinRoot(nativeRoot(), target) ||
        !safeOwnedPath(parentPath) || !QFileInfo(parentPath).isDir()) return result;
    const QDir parent(parentPath);
    const QString fixed = targetInfo.fileName() + QStringLiteral(".previous");
    static const QRegularExpression uuid(QStringLiteral(
        "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));
    for (const QFileInfo& entry : parent.entryInfoList(
             {fixed, fixed + QStringLiteral("-*")},
             QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
             QDir::Name)) {
        const QString name = entry.fileName();
        if (name == fixed || uuid.match(name.mid(fixed.size() + 1)).hasMatch())
            result.append(entry.absoluteFilePath());
    }
    return result;
}

NativeTargetRecovery NativeInstallTransaction::recover(const NativeInstallValidator& validate,
                                                        const NativeInstallRename& rename) {
    NativeTargetRecovery result;
    const QStringList candidates = backupCandidates(target_);
    result.preserved = candidates;
    auto refuse = [&](const QString& message) {
        result.ok = false;
        result.cancelled = cancelled();
        result.error = message.isEmpty() && result.cancelled
            ? translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native installation recovery was cancelled.")) : message;
        return result;
    };
    if (!isLocked()) return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native installation recovery requires its transaction lock.")));
    if (!safeOwnedPath(target_)) return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The native installation target is redirected or unsafe.")));
    if (cancelled()) return refuse({});
    if (candidates.isEmpty()) return result;

    QString currentReason;
    const bool currentValid = safeOwnedTree(target_) && validate(target_, &currentReason);
    if (cancelled()) return refuse({});
    QStringList valid;
    for (const QString& backup : candidates) {
        if (cancelled()) return refuse({});
        QString reason;
        if (safeOwnedTree(backup) && validate(backup, &reason)) valid.append(backup);
    }
    if (cancelled()) return refuse({});

    if (currentValid) {
        // A complete, hash-verified canonical installation is established.
        // Remove only backups that independently verify as this same component.
        for (const QString& backup : valid) {
            if (cancelled()) return refuse({});
            if (safeOwnedTree(backup) && QDir(backup).removeRecursively())
                result.preserved.removeAll(backup);
        }
        if (!result.preserved.isEmpty())
            result.error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Unverified or unreadable native backups were preserved for inspection."));
        return result;
    }
    if (valid.size() != 1) {
        return refuse(valid.isEmpty()
            ? translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "No native backup passed verification; all candidates were preserved."))
            : translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Several native backups passed verification; recovery requires an explicit choice.")));
    }
    const QString backup = valid.first();
    QString displaced;
    if (exists(target_)) {
        if (!safeOwnedPath(target_) ||
            !(QFileInfo(target_).isFile() || safeOwnedTree(target_)))
            return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The unusable native installation is redirected or unsafe; backups were preserved.")));
        displaced = target_ + QStringLiteral(".unusable-") +
                    QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!moveDirectory(target_, displaced, rename))
            return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The unusable native installation could not be preserved before recovery.")));
        result.preserved.append(displaced);
    }
    // Once mutation begins, finish publication/rollback even if cancellation
    // arrives. Stopping between these renames would recreate the original bug.
    if (!moveDirectory(backup, target_, rename)) {
        if (!displaced.isEmpty() && !moveDirectory(displaced, target_, rename))
            return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native recovery and rollback failed; the backup and unusable installation were preserved.")));
        result.preserved.removeAll(displaced);
        return refuse(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The verified native backup could not be restored; its files were preserved.")));
    }
    result.preserved.removeAll(backup);
    result.recovered = true;
    if (!result.preserved.isEmpty())
        result.error = translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The native installation was restored; other candidates were preserved for inspection."));
    return result;
}

bool NativeInstallTransaction::publish(const QString& stage, const NativeInstallValidator& validate,
                                       QString* error, const NativeInstallRename& rename) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (!isLocked()) return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native publication requires its transaction lock.")));
    QString stageReason;
    if (!safeOwnedTree(stage) || QFileInfo(stage).absolutePath() != QFileInfo(target_).absolutePath() ||
        stage == target_ || !validate(stage, &stageReason)) {
        return fail(stageReason.isEmpty() ? translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The staged native installation did not pass verification.")) : stageReason);
    }
    if (cancelled()) return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native installation recovery was cancelled.")));
    const NativeTargetRecovery recovered = recover(validate, rename);
    if (!recovered.ok) return fail(recovered.error);
    const bool hadTarget = exists(target_);
    QString previousReason;
    const bool previousValid = hadTarget && safeOwnedTree(target_) && validate(target_, &previousReason);
    if (cancelled()) return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native installation recovery was cancelled.")));
    if (hadTarget && !safeOwnedTree(target_))
        return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The previous native installation is redirected or unsafe.")));
    const QString backup = target_ + QStringLiteral(".previous-") +
                           QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (hadTarget && !moveDirectory(target_, backup, rename))
        return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The previous native installation could not be preserved.")));
    if (!moveDirectory(stage, target_, rename)) {
        if (hadTarget && !moveDirectory(backup, target_, rename))
            return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "Native publication and rollback failed; the previous installation was preserved in its backup.")));
        return fail(translated(QT_TRANSLATE_NOOP("NativeInstallRecovery", "The verified native installation could not be published.")));
    }
    // Rename keeps the fully verified stage's file identity. Unknown or invalid
    // prior trees are retained; only a verified superseded installation is removed.
    if (previousValid && safeOwnedTree(backup)) QDir(backup).removeRecursively();
    if (error) error->clear();
    return true;
}

void appendRecoveryResult(NativeInstallRecoveryReport* report, const QString& target,
                           const NativeTargetRecovery& result) {
    if (result.recovered) report->recovered.append(target);
    report->preserved.append(result.preserved);
    if (!result.error.isEmpty()) report->errors.append(target + QStringLiteral(": ") + result.error);
    report->cancelled = report->cancelled || result.cancelled;
}

}  // namespace detail

NativeInstallRecoveryReport recoverNativeInstallations(const std::function<bool()>& stop) {
    mikai::backend::WorkCancellationScope cancellationScope(stop);
    NativeInstallRecoveryReport report;
    if (cancelled()) {
        report.cancelled = true;
        return report;
    }
    detail::recoverAnimeJanaiInstallations(&report);
    if (!cancelled()) detail::recoverRifeInstallation(&report);
    report.cancelled = report.cancelled || cancelled();
    report.preserved.removeDuplicates();
    return report;
}

}  // namespace mplayer::native
