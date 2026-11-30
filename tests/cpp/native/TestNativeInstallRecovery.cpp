#include "TestNativeInstallRecovery.hpp"

#include "backend/Cancellation.hpp"
#include "native/bundle/NativePaths.hpp"
#include "native/components/NativeInstallRecovery.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QUuid>

using namespace mplayer::native;
using detail::NativeInstallTransaction;

namespace {

QString temporaryTemplate() {
    const QString scratch = nativeSubdirectory(QStringLiteral("scratch"));
    QString error;
    if (!ensureOwnedNativeDirectory(scratch, &error))
        qFatal("Cannot create the isolated recovery fixture: %s", qPrintable(error));
    return QDir(scratch).filePath(QStringLiteral("recovery-test-XXXXXX"));
}

bool writeBytes(const QString& path, const QByteArray& bytes) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(bytes) == bytes.size();
}

bool seed(const QString& directory, bool valid = true) {
    return writeBytes(QDir(directory).filePath(QStringLiteral("identity")),
                      valid ? QByteArrayLiteral("verified fixture\n") : QByteArrayLiteral("invalid fixture\n"));
}

QByteArray readIdentity(const QString& directory) {
    QFile file(QDir(directory).filePath(QStringLiteral("identity")));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool validate(const QString& directory, QString* error) {
    const bool valid = readIdentity(directory) == QByteArrayLiteral("verified fixture\n");
    if (error) *error = valid ? QString() : QStringLiteral("fixture digest differs");
    return valid;
}

QString uuidBackup(const QString& target) {
    return target + QStringLiteral(".previous-") +
           QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool createDirectoryLink(const QString& link, const QString& target) {
#ifdef Q_OS_WIN
    QProcess process;
    process.setNativeArguments(QStringLiteral("/d /c mklink /J \"%1\" \"%2\"")
        .arg(QDir::toNativeSeparators(link), QDir::toNativeSeparators(target)));
    process.start(QStringLiteral("cmd.exe"), QStringList{});
    return process.waitForStarted(5000) && process.waitForFinished(5000) &&
           process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
#else
    return QFile::link(target, link);
#endif
}

bool writeOldStage(const QString& path) {
    if (!writeBytes(path, QByteArrayLiteral("abandoned staging fixture"))) return false;
    QFile file(path);
    return file.open(QIODevice::ReadWrite) &&
           file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-3),
                            QFileDevice::FileModificationTime);
}

}  // namespace

void TestNativeInstallRecovery::restoresUniqueBackupAndIsIdempotent() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString backup = target + QStringLiteral(".previous");
    QVERIFY(seed(backup));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto recovered = transaction.recover(validate);
    QVERIFY2(recovered.ok, qPrintable(recovered.error));
    QVERIFY(recovered.recovered);
    QVERIFY(validate(target, nullptr));
    QVERIFY(!QFileInfo::exists(backup));
    QVERIFY(recovered.preserved.isEmpty());
    const auto again = transaction.recover(validate);
    QVERIFY(again.ok);
    QVERIFY(!again.recovered);
    QVERIFY(again.preserved.isEmpty());
}

void TestNativeInstallRecovery::quarantinesInvalidCanonicalBeforeRestoring() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString backup = uuidBackup(target);
    QVERIFY(seed(target, false));
    QVERIFY(seed(backup));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto recovered = transaction.recover(validate);
    QVERIFY2(recovered.ok, qPrintable(recovered.error));
    QVERIFY(recovered.recovered);
    QVERIFY(validate(target, nullptr));
    QCOMPARE(recovered.preserved.size(), 1);
    QVERIFY(recovered.preserved.first().startsWith(target + QStringLiteral(".unusable-")));
    QCOMPARE(readIdentity(recovered.preserved.first()), QByteArrayLiteral("invalid fixture\n"));
    QVERIFY(!QFileInfo::exists(backup));
}

void TestNativeInstallRecovery::preservesAmbiguousOrInvalidCandidates_data() {
    QTest::addColumn<bool>("validBackups");
    QTest::addColumn<int>("count");
    QTest::newRow("invalid-only") << false << 1;
    QTest::newRow("two-valid") << true << 2;
}

void TestNativeInstallRecovery::preservesAmbiguousOrInvalidCandidates() {
    QFETCH(bool, validBackups);
    QFETCH(int, count);
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    QStringList backups;
    for (int index = 0; index < count; ++index) {
        const QString backup = uuidBackup(target);
        QVERIFY(seed(backup, validBackups));
        backups.append(backup);
    }
    // Arbitrary similarly named user data is not a transaction candidate.
    const QString unrelated = target + QStringLiteral(".previous-my-notes");
    QVERIFY(seed(unrelated));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto result = transaction.recover(validate);
    QVERIFY(!result.ok);
    QVERIFY(!result.error.isEmpty());
    QVERIFY(!result.recovered);
    QVERIFY(!QFileInfo::exists(target));
    QCOMPARE(result.preserved.size(), count);
    for (const QString& backup : backups) {
        QVERIFY(result.preserved.contains(backup));
        QVERIFY(QFileInfo::exists(backup));
    }
    QVERIFY(QFileInfo::exists(unrelated));
    QVERIFY(!result.preserved.contains(unrelated));
}

void TestNativeInstallRecovery::validCanonicalRemovesOnlyVerifiedBackups() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString good = uuidBackup(target);
    const QString bad = uuidBackup(target);
    QVERIFY(seed(target));
    QVERIFY(seed(good));
    QVERIFY(seed(bad, false));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto result = transaction.recover(validate);
    QVERIFY(result.ok);
    QVERIFY(!result.recovered);
    QVERIFY(validate(target, nullptr));
    QVERIFY(!QFileInfo::exists(good));
    QCOMPARE(result.preserved, QStringList{bad});
    QVERIFY(QFileInfo::exists(bad));
}

void TestNativeInstallRecovery::rejectsRedirectedTargetsAndBackupMembers() {
    QTemporaryDir fixture(temporaryTemplate());
    QTemporaryDir outside;
    QVERIFY(fixture.isValid());
    QVERIFY(outside.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString backup = uuidBackup(target);
    QVERIFY(seed(backup));
    QVERIFY(seed(outside.path()));
    if (!createDirectoryLink(target, outside.path())) QSKIP("Cannot create a directory link on this host");
    QString reason;
    {
        NativeInstallTransaction redirected(target);
        QVERIFY(!redirected.tryLock(&reason));
        QVERIFY(!reason.isEmpty());
        QVERIFY(QFileInfo::exists(backup));
        QVERIFY(validate(outside.path(), nullptr));
    }
    // Remove only the link, never the linked directory.
#ifdef Q_OS_WIN
    QVERIFY(QDir().rmdir(target));
#else
    QVERIFY(QFile::remove(target));
#endif
    const QString link = QDir(backup).filePath(QStringLiteral("foreign"));
    QVERIFY(createDirectoryLink(link, outside.path()));
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto result = transaction.recover(validate);
    QVERIFY(!result.ok);
    QVERIFY(!QFileInfo::exists(target));
    QVERIFY(QFileInfo::exists(backup));
    QVERIFY(validate(outside.path(), nullptr));
#ifdef Q_OS_WIN
    QVERIFY(QDir().rmdir(link));
#else
    QVERIFY(QFile::remove(link));
#endif
}

void TestNativeInstallRecovery::cancellationDuringValidationLeavesTreesUntouched() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString backup = uuidBackup(target);
    QVERIFY(seed(target, false));
    QVERIFY(seed(backup));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    bool stop = false;
    const std::function<bool()> cancelled = [&] { return stop; };
    mikai::backend::WorkCancellationScope scope(cancelled);
    const auto result = transaction.recover([&](const QString& directory, QString* error) {
        const bool valid = validate(directory, error);
        if (directory == backup) stop = true;
        return valid;
    });
    QVERIFY(!result.ok);
    QVERIFY(result.cancelled);
    QVERIFY(!result.recovered);
    QCOMPARE(readIdentity(target), QByteArrayLiteral("invalid fixture\n"));
    QVERIFY(validate(backup, nullptr));
}

void TestNativeInstallRecovery::failedRecoveryPreservesEverySurvivingCopy_data() {
    QTest::addColumn<bool>("rollbackFails");
    QTest::newRow("rollback-succeeds") << false;
    QTest::newRow("rollback-also-fails") << true;
}

void TestNativeInstallRecovery::failedRecoveryPreservesEverySurvivingCopy() {
    QFETCH(bool, rollbackFails);
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString backup = uuidBackup(target);
    QVERIFY(seed(target, false));
    QVERIFY(seed(backup));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    const auto result = transaction.recover(validate, [&](const QString& from, const QString& to) {
        if (from == backup || (rollbackFails && to == target)) return false;
        return QDir().rename(from, to);
    });
    QVERIFY(!result.ok);
    QVERIFY(!result.error.isEmpty());
    QVERIFY(validate(backup, nullptr));
    if (rollbackFails) {
        QVERIFY(!QFileInfo::exists(target));
        QCOMPARE(result.preserved.size(), 2);
        const QString displaced = result.preserved.first() == backup
            ? result.preserved.last() : result.preserved.first();
        QCOMPARE(readIdentity(displaced), QByteArrayLiteral("invalid fixture\n"));
    } else {
        QCOMPARE(readIdentity(target), QByteArrayLiteral("invalid fixture\n"));
        QCOMPARE(result.preserved, QStringList{backup});
    }
    // Retrying without injected I/O failure completes the same transaction.
    const auto retry = transaction.recover(validate);
    QVERIFY2(retry.ok, qPrintable(retry.error));
    QVERIFY(retry.recovered);
    QVERIFY(validate(target, nullptr));
}

void TestNativeInstallRecovery::invalidStageCannotReplaceTheCanonical() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString stage = fixture.filePath(QStringLiteral("stage"));
    QVERIFY(seed(target));
    QVERIFY(seed(stage, false));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    QVERIFY(!transaction.publish(stage, validate, &reason));
    QVERIFY(!reason.isEmpty());
    QVERIFY(validate(target, nullptr));
    QCOMPARE(readIdentity(stage), QByteArrayLiteral("invalid fixture\n"));
    QVERIFY(NativeInstallTransaction::backupCandidates(target).isEmpty());
}

void TestNativeInstallRecovery::failedPublicationRollsBackOrKeepsThePreviousCopy_data() {
    QTest::addColumn<bool>("rollbackFails");
    QTest::newRow("rollback-succeeds") << false;
    QTest::newRow("rollback-also-fails") << true;
}

void TestNativeInstallRecovery::failedPublicationRollsBackOrKeepsThePreviousCopy() {
    QFETCH(bool, rollbackFails);
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString stage = fixture.filePath(QStringLiteral("stage"));
    QVERIFY(seed(target));
    QVERIFY(seed(stage));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    QVERIFY(!transaction.publish(stage, validate, &reason, [&](const QString& from, const QString& to) {
        if (from == stage || (rollbackFails && to == target)) return false;
        return QDir().rename(from, to);
    }));
    QVERIFY(!reason.isEmpty());
    QVERIFY(validate(stage, nullptr));
    const auto backups = NativeInstallTransaction::backupCandidates(target);
    if (rollbackFails) {
        QVERIFY(!QFileInfo::exists(target));
        QCOMPARE(backups.size(), 1);
        QVERIFY(validate(backups.first(), nullptr));
        const auto retry = transaction.recover(validate);
        QVERIFY2(retry.ok, qPrintable(retry.error));
        QVERIFY(retry.recovered);
    } else {
        QVERIFY(backups.isEmpty());
    }
    QVERIFY(validate(target, nullptr));
}

void TestNativeInstallRecovery::publicationPreservesAnUnverifiedPreviousTree() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString stage = fixture.filePath(QStringLiteral("stage"));
    QVERIFY(seed(target, false));
    QVERIFY(seed(stage));
    QString reason;
    NativeInstallTransaction transaction(target);
    QVERIFY2(transaction.tryLock(&reason), qPrintable(reason));
    QVERIFY2(transaction.publish(stage, validate, &reason), qPrintable(reason));
    QVERIFY(validate(target, nullptr));
    QVERIFY(!QFileInfo::exists(stage));
    const auto backups = NativeInstallTransaction::backupCandidates(target);
    QCOMPARE(backups.size(), 1);
    QCOMPARE(readIdentity(backups.first()), QByteArrayLiteral("invalid fixture\n"));
}

void TestNativeInstallRecovery::competingTransactionsCannotAcquireTheSameLock() {
    QTemporaryDir fixture(temporaryTemplate());
    QVERIFY(fixture.isValid());
    const QString target = fixture.filePath(QStringLiteral("runtime"));
    const QString otherBackend = fixture.filePath(QStringLiteral("other-backend"));
    const QString sharedLock = fixture.filePath(QStringLiteral(".install.lock"));
    QString reason;
    {
        NativeInstallTransaction first(target, sharedLock);
        QVERIFY2(first.tryLock(&reason), qPrintable(reason));
        NativeInstallTransaction second(otherBackend, sharedLock);
        QVERIFY(!second.tryLock(&reason));
        QVERIFY(!reason.isEmpty());
        QVERIFY(!second.isLocked());
    }
    NativeInstallTransaction retry(otherBackend, sharedLock);
    QVERIFY2(retry.tryLock(&reason), qPrintable(reason));
    QVERIFY(retry.isLocked());
}

void TestNativeInstallRecovery::pruningSkipsStagesProtectedByInstallLocks() {
    QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
    const QString ajiRelease = fixture.filePath(QStringLiteral("components/aji/fixture-release"));
    const QString rifeTarget = fixture.filePath(QStringLiteral("components/rife/fixture-release"));
    const QString ajiStage = QDir(ajiRelease).filePath(QStringLiteral("aji-stage-old"));
    const QString rifeStage = rifeTarget + QStringLiteral(".staging-01234567-89ab-cdef-0123-456789abcdef");
    QVERIFY(writeOldStage(ajiStage));
    QVERIFY(writeOldStage(rifeStage));
    {
        QLockFile ajiLock(QDir(ajiRelease).filePath(QStringLiteral(".install.lock")));
        QLockFile rifeLock(rifeTarget + QStringLiteral(".install.lock"));
        ajiLock.setStaleLockTime(0);
        rifeLock.setStaleLockTime(0);
        QVERIFY(ajiLock.tryLock(0));
        QVERIFY(rifeLock.tryLock(0));
        QVERIFY(pruneNativeStore(fixture.path()).isEmpty());
        QVERIFY(QFileInfo::exists(ajiStage));
        QVERIFY(QFileInfo::exists(rifeStage));
    }
    const QStringList removed = pruneNativeStore(fixture.path());
    QCOMPARE(removed.size(), 2);
    QVERIFY(!QFileInfo::exists(ajiStage));
    QVERIFY(!QFileInfo::exists(rifeStage));
}
