#include "TestNativeComponents.hpp"
#include "../../fixtures/IdentityOnnxFixture.hpp"

#include <backend/Cancellation.hpp>
#include <backend/MikaiClient.hpp>

#include "dialogs/ComponentStoreTab.hpp"
#include "dialogs/ComponentStoreTabInternal.hpp"
#include "state/NativeComponentProvisioner.hpp"
#include "workers/Runner.hpp"

#include "native/components/NativeComponentCatalog.hpp"
#include "native/components/AnimeJanaiConfig.hpp"
#include "native/components/AnimeJanaiRuntimeStore.hpp"
#include "native/components/NativeComponentStore.hpp"
#include "native/components/NativeInstallRecovery.hpp"
#include "native/components/NativeComponentProvisioning.hpp"
#include "native/components/NativeComponentToolchain.hpp"
#include "native/models/NativeSpatialAssets.hpp"

#include "native/bundle/NativePaths.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <iterator>
#include <semaphore>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <QtCore/QCryptographicHash>
#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtCore/QElapsedTimer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStringList>
#include <QtCore/QTemporaryDir>
#include <QtCore/QLocale>
#include <QtCore/QTimer>
#include <QtCore/QProcess>
#include <QtCore/qscopeguard.h>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtTest/QSignalSpy>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>

using namespace mplayer::native;

namespace {

constexpr auto kRecordFile = "component.json";
constexpr auto kRecordSchema = "mikai.native.components/1";

QByteArray filePayload(const QString& seed) {
    return QByteArrayLiteral("component fixture bytes for ") + seed.toUtf8() + "\n";
}

bool writeBytes(const QString& path, const QByteArray& bytes) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return file.write(bytes) == bytes.size();
}

QString sha256Of(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QJsonObject packObject(const ComponentPack& pack) {
    QJsonObject object;
    object.insert(QStringLiteral("name"), pack.name);
    object.insert(QStringLiteral("asset"), pack.asset);
    object.insert(QStringLiteral("assetBytes"), pack.assetBytes);
    object.insert(QStringLiteral("assetSha256"), pack.assetSha256);
    object.insert(QStringLiteral("url"), pack.url);
    return object;
}

QJsonObject recordObject(const QVector<ComponentPack>& packs, const QJsonArray& files) {
    QJsonArray packArray;
    for (const ComponentPack& pack : packs) packArray.append(packObject(pack));
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QString::fromLatin1(kRecordSchema));
    root.insert(QStringLiteral("release"), componentReleaseTag());
    root.insert(QStringLiteral("packs"), packArray);
    root.insert(QStringLiteral("files"), files);
    return root;
}

bool writeRecord(const ComponentStore& store, const QJsonObject& root) {
    const QString directory = componentReleaseDirectory(store);
    if (!QDir().mkpath(directory)) return false;
    return writeBytes(QDir(directory).filePath(QString::fromLatin1(kRecordFile)),
                      QJsonDocument(root).toJson(QJsonDocument::Compact));
}
QJsonObject rifeInstallRecord() {
    const RifeArchivePack& pack = rifeArchivePack();
    QJsonObject archive;
    archive.insert(QStringLiteral("name"), pack.name);
    archive.insert(QStringLiteral("asset"), pack.asset);
    archive.insert(QStringLiteral("url"), pack.url);
    archive.insert(QStringLiteral("assetBytes"), pack.assetBytes);
    archive.insert(QStringLiteral("assetSha256"), pack.assetSha256);
    QJsonArray files;
    for (const RifeModelPin& pin : rifeModelPins()) {
        QJsonObject file;
        file.insert(QStringLiteral("path"), pin.fileName);
        file.insert(QStringLiteral("bytes"), pin.bytes);
        file.insert(QStringLiteral("sha256"), pin.graphSha256);
        files.append(file);
    }
    QJsonObject record;
    record.insert(QStringLiteral("schema"), QStringLiteral("mikai.native.rife/1"));
    record.insert(QStringLiteral("release"), componentReleaseTag());
    record.insert(QStringLiteral("archive"), archive);
    record.insert(QStringLiteral("files"), files);
    return record;
}

bool writeRifeFixture(const QString& directory, bool record) {
    if (!QDir().mkpath(directory)) return false;
    for (const RifeModelPin& pin : rifeModelPins()) {
        QFile file(QDir(directory).filePath(pin.fileName));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            !file.resize(pin.bytes)) {
            return false;
        }
    }
    if (!record) return true;
    return writeBytes(QDir(directory).filePath(QStringLiteral("install.json")),
                      QJsonDocument(rifeInstallRecord()).toJson(QJsonDocument::Compact));
}

/// Publishes the given packs into the store the way the installer would: every
/// declared file exists on disk at the size the record states, under the release
/// directory as a flat basename.
bool populateStore(const ComponentStore& store, const QVector<ComponentPack>& packs) {
    const QString directory = componentReleaseDirectory(store);
    if (!QDir().mkpath(directory)) return false;
    QJsonArray files;
    for (const ComponentPack& pack : packs) {
        for (const QString& name : pack.files) {
            const QByteArray payload = filePayload(name);
            if (!writeBytes(QDir(directory).filePath(name), payload)) return false;
            QJsonObject file;
            file.insert(QStringLiteral("path"), name);
            file.insert(QStringLiteral("bytes"), static_cast<qint64>(payload.size()));
            file.insert(QStringLiteral("sha256"), sha256Of(payload));
            files.append(file);
        }
    }
    return writeRecord(store, recordObject(packs, files));
}

const ComponentPack* packNamed(const QString& name) {
    const QVector<ComponentPack>& catalog = tensorRtComponentCatalog();
    for (const ComponentPack& pack : catalog) {
        if (pack.name == name) return &pack;
    }
    return nullptr;
}

QString resourceNameOf(const ComponentPack* pack) {
    return pack == nullptr ? QString() : builderResourceFileName(*pack);
}

ComponentPack sharedFixturePack() {
    ComponentPack pack;
    pack.name = QStringLiteral("trt-runtime");
    pack.version = QStringLiteral("fixture-v1");
    pack.assetSha256 = QString(64, QLatin1Char('1'));
    const QByteArray payload = QByteArrayLiteral("verified runtime fixture\n");
    pack.filePins.append({QStringLiteral("runtime.bin"), payload.size(), sha256Of(payload)});
    return pack;
}

QString sharedFixtureDirectory(const QString& root, const ComponentPack& pack) {
    return QDir(root).filePath(QStringLiteral("packs/%1/%2").arg(pack.name, pack.version));
}

bool populateSharedFixture(const QString& root, const ComponentPack& pack) {
    const QString directory = sharedFixtureDirectory(root, pack);
    const ComponentFilePin& pin = pack.filePins.first();
    const QJsonArray files{QJsonObject{{QStringLiteral("path"), pin.path},
        {QStringLiteral("bytes"), pin.bytes}, {QStringLiteral("sha256"), pin.sha256}}};
    const QJsonObject record{{QStringLiteral("format"), 1},
        {QStringLiteral("name"), pack.name}, {QStringLiteral("version"), pack.version},
        {QStringLiteral("kind"), QStringLiteral("trt")},
#ifdef Q_OS_WIN
        {QStringLiteral("platform"), QStringLiteral("windows-x64")},
#else
        {QStringLiteral("platform"), QStringLiteral("linux-x64")},
#endif
        {QStringLiteral("sha256"), QString(64, QLatin1Char('0'))},
        {QStringLiteral("files"), files}};
    return writeBytes(QDir(directory).filePath(pin.path), QByteArrayLiteral("verified runtime fixture\n")) &&
           writeBytes(QDir(directory).filePath(QStringLiteral(".pack.json")),
                      QJsonDocument(record).toJson(QJsonDocument::Compact));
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

}  // namespace

void TestNativeComponents::sharedPackAcceptsIdenticalFilesAfterArchiveRepack() {
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const auto pack = sharedFixturePack();
    QVERIFY(populateSharedFixture(store.path(), pack));
    const auto present = describeSharedAnimeJanaiRuntimePack(store.path(), pack);
    QVERIFY2(present.installed, qPrintable(present.reason));
    const auto verified = describeSharedAnimeJanaiRuntimePack(store.path(), pack, true);
    QVERIFY2(verified.installed, qPrintable(verified.reason));
}

void TestNativeComponents::sharedPackVerificationCatchesReplacedBytes() {
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const auto pack = sharedFixturePack();
    QVERIFY(populateSharedFixture(store.path(), pack));
    const QString file = QDir(sharedFixtureDirectory(store.path(), pack)).filePath(QStringLiteral("runtime.bin"));
    QVERIFY(writeBytes(file, QByteArray(pack.filePins.first().bytes, 'x')));
    QVERIFY(describeSharedAnimeJanaiRuntimePack(store.path(), pack).installed);
    const auto verified = describeSharedAnimeJanaiRuntimePack(store.path(), pack, true);
    QVERIFY(!verified.installed);
    QVERIFY(verified.reason.contains(QStringLiteral("runtime.bin")));
}

void TestNativeComponents::sharedPackRefusesUnexpectedInventory() {
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const auto pack = sharedFixturePack();
    QVERIFY(populateSharedFixture(store.path(), pack));
    const QString directory = sharedFixtureDirectory(store.path(), pack);
    const QString extra = QDir(directory).filePath(QStringLiteral("unpinned.dll"));
    QVERIFY(writeBytes(extra, QByteArrayLiteral("untrusted library")));
    const auto unexpected = describeSharedAnimeJanaiRuntimePack(store.path(), pack);
    QVERIFY(!unexpected.installed);
    QVERIFY(!unexpected.reason.isEmpty());
    QVERIFY(QFile::remove(extra));
    const QString metadata = QDir(directory).filePath(QStringLiteral(".pack.json"));
    QFile file(metadata);
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto record = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    auto files = record.value(QStringLiteral("files")).toArray();
    auto identity = files.first().toObject();
    identity.insert(QStringLiteral("sha256"), QString(64, QLatin1Char('f')));
    files.replace(0, identity);
    record.insert(QStringLiteral("files"), files);
    QVERIFY(writeBytes(metadata, QJsonDocument(record).toJson(QJsonDocument::Compact)));
    const auto changedIdentity = describeSharedAnimeJanaiRuntimePack(store.path(), pack);
    QVERIFY(!changedIdentity.installed);
    QVERIFY(changedIdentity.reason.contains(QStringLiteral("runtime.bin")));
}

void TestNativeComponents::sharedStoreRootMayRelocateButPackDirectoriesCannot() {
    QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
    const auto pack = sharedFixturePack();
    const QString physical = fixture.filePath(QStringLiteral("physical"));
    const QString logical = fixture.filePath(QStringLiteral("logical"));
    QVERIFY(populateSharedFixture(physical, pack));
    QVERIFY(writeBytes(QDir(physical).filePath(QStringLiteral("store.json")), QByteArrayLiteral("{\"format\":1}")));
    QVERIFY(createDirectoryLink(logical, physical));
    const auto relocated = describeSharedAnimeJanaiRuntimePack(logical, pack, true);
    QVERIFY2(relocated.installed, qPrintable(relocated.reason));
    const QByteArray previousStore = qgetenv("AJI_RUNTIME_STORE");
    const auto restoreEnvironment = qScopeGuard([&] {
        if (previousStore.isNull()) qunsetenv("AJI_RUNTIME_STORE");
        else qputenv("AJI_RUNTIME_STORE", previousStore);
    });
    qputenv("AJI_RUNTIME_STORE", logical.toUtf8());
    const auto location = describeAnimeJanaiRuntimeStorage();
    QVERIFY2(location.available, qPrintable(location.reason));
    QVERIFY(location.moved);
    QCOMPARE(location.location, QDir(physical).absolutePath());

    const QString untrusted = fixture.filePath(QStringLiteral("untrusted"));
    const QString linkedPack = sharedFixtureDirectory(untrusted, pack);
    QVERIFY(QDir().mkpath(QFileInfo(linkedPack).absolutePath()));
    QVERIFY(createDirectoryLink(linkedPack, sharedFixtureDirectory(physical, pack)));
    const auto escaped = describeSharedAnimeJanaiRuntimePack(untrusted, pack);
    QVERIFY(!escaped.installed);
    QVERIFY(!escaped.reason.isEmpty());
}

void TestNativeComponents::ownedDirectoryCreationRefusesForeignAndRedirectedPaths() {
    QTemporaryDir foreign;
    QVERIFY(foreign.isValid());
    QString reason;
    const QString outside = foreign.filePath(QStringLiteral("must-not-exist"));
    QVERIFY(!ensureOwnedNativeDirectory(outside, &reason));
    QVERIFY(!reason.isEmpty());
    QVERIFY(!QFileInfo::exists(outside));

    const QString scratch = nativeSubdirectory(QStringLiteral("scratch"));
    QVERIFY2(ensureOwnedNativeDirectory(scratch, &reason), qPrintable(reason));
    QTemporaryDir owned(QDir(scratch).filePath(QStringLiteral("directory-policy-XXXXXX")));
    QVERIFY(owned.isValid());
    const QString link = owned.filePath(QStringLiteral("redirect"));
    QVERIFY(createDirectoryLink(link, foreign.path()));
    QVERIFY(!ensureOwnedNativeDirectory(QDir(link).filePath(QStringLiteral("must-not-exist")), &reason));
    QVERIFY(!reason.isEmpty());
    QVERIFY(!QFileInfo::exists(outside));
}

void TestNativeComponents::componentProgressSeparatesCardsAndAggregatesSpatialGraphs() {
    mikai::app::Runner runner;
    mikai::app::NativeComponentProvisioner provisioner(runner);
    QWidget reparentedHost;
    mikai::app::ComponentStoreTab tab;
    tab.setComponentProvisioner(&provisioner);

    auto* runtimeBar =
        tab.findChild<QProgressBar*>(QStringLiteral("tensorRtRuntimeCardProgress"));
    auto* runtimeStatus =
        tab.findChild<QLabel*>(QStringLiteral("tensorRtRuntimeCardProgressStatus"));
    auto* kernelsBar =
        tab.findChild<QProgressBar*>(QStringLiteral("tensorRtKernelsCardProgress"));
    auto* kernelsStatus =
        tab.findChild<QLabel*>(QStringLiteral("tensorRtKernelsCardProgressStatus"));
    auto* spatialBar =
        tab.findChild<QProgressBar*>(QStringLiteral("animeJanaiModelsCardProgress"));
    auto* spatialStatus =
        tab.findChild<QLabel*>(QStringLiteral("animeJanaiModelsCardProgressStatus"));
    auto* rifeBar =
        tab.findChild<QProgressBar*>(QStringLiteral("rifeModelsCardProgress"));
    auto* rifeStatus =
        tab.findChild<QLabel*>(QStringLiteral("rifeModelsCardProgressStatus"));
    QVERIFY(runtimeBar != nullptr);
    QVERIFY(runtimeStatus != nullptr);
    QVERIFY(kernelsBar != nullptr);
    QVERIFY(kernelsStatus != nullptr);
    QVERIFY(spatialBar != nullptr);
    QVERIFY(spatialStatus != nullptr);
    QVERIFY(rifeBar != nullptr);
    QVERIFY(rifeStatus != nullptr);
    QVERIFY(tab.findChild<QProgressBar*>(QStringLiteral("nativeComponentTabProgress")) == nullptr);

    const auto publish = [&provisioner](const QString& pack, qint64 received, qint64 total,
                                        ComponentProvisionStage stage) {
        emit provisioner.progress(ComponentProvisionProgress{pack, received, total, stage});
    };
    publish(QStringLiteral("trt-runtime"), 25, 100, ComponentProvisionStage::Downloading);
    publish(QStringLiteral("trt-sm120"), 80, 100, ComponentProvisionStage::Verifying);
    QCOMPARE(runtimeBar->value(), 25);
    // A live verification is indeterminate, never a percentage that could read
    // as completion.
    QCOMPARE(kernelsBar->maximum(), 0);
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("trt-runtime")));
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("Verifying")));
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("trt-sm120")));

    // Terminal bytes without a disk inventory that confirms them are not 100 %:
    // this is the "0/5 installed beside a full bar" contradiction.
    publish(QStringLiteral("trt-sm120"), 100, 100, ComponentProvisionStage::Installed);
    QCOMPARE(kernelsBar->value(), 0);
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("Installed")));
    QCOMPARE(runtimeBar->value(), 25);
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Downloading")));

    publish(QStringLiteral("trt-runtime"), 100, 100, ComponentProvisionStage::Downloading);
    // Every byte arrived but the item is not published yet: still in flight,
    // so it cannot read as complete.
    QCOMPARE(runtimeBar->value(), 99);
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Downloading")));
    QVERIFY(!runtimeStatus->text().contains(QStringLiteral("Installed")));
    publish(QStringLiteral("trt-runtime"), 0, 0, ComponentProvisionStage::Verifying);
    QCOMPARE(runtimeBar->maximum(), 0);
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Verifying")));
    QVERIFY(!runtimeStatus->text().contains(QStringLiteral("Installed")));
    publish(QStringLiteral("trt-runtime"), 100, 100, ComponentProvisionStage::Installed);
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Installed")));
    QCOMPARE(runtimeBar->value(), 0);

    const RifeArchivePack& rifePack = rifeArchivePack();
    publish(rifePack.name, 40, 100, ComponentProvisionStage::Downloading);
    QCOMPARE(rifeBar->value(), 40);
    QCOMPARE(runtimeBar->value(), 0);
    QCOMPARE(kernelsBar->value(), 0);
    QVERIFY(rifeStatus->text().contains(rifePack.asset));
    publish(rifePack.name, 40, 100, ComponentProvisionStage::Extracting);
    QVERIFY(rifeStatus->text().contains(QStringLiteral("Extracting")));
    publish(rifePack.name, 100, 100, ComponentProvisionStage::Installed);
    QCOMPARE(rifeBar->value(), 0);
    QVERIFY(rifeStatus->text().contains(QStringLiteral("Installed")));

    const QVector<SpatialAsset> assets = spatialAssetCatalog();
    QCOMPARE(assets.size(), 5);
    qint64 aggregateReceived = 0;
    qint64 aggregateTotal = 0;
    for (int index = 0; index < assets.size(); ++index) {
        const SpatialAsset& asset = assets.at(index);
        const qint64 received = asset.bytes * (index + 1) / 10;
        aggregateReceived += received;
        aggregateTotal += asset.bytes;
        publish(asset.id, received, asset.bytes, ComponentProvisionStage::Downloading);
    }
    QCOMPARE(spatialBar->value(),
             static_cast<int>(aggregateReceived * 100 / aggregateTotal));
    for (const SpatialAsset& asset : assets)
        QVERIFY(spatialStatus->text().contains(asset.name));

    tab.setParent(&reparentedHost);
    QApplication::processEvents();
    // Terminal items without a confirming inventory stay at zero after the
    // relayout, exactly as they did before it.
    QCOMPARE(runtimeBar->value(), 0);
    QCOMPARE(kernelsBar->value(), 0);
    QCOMPARE(spatialBar->value(),
             static_cast<int>(aggregateReceived * 100 / aggregateTotal));

    const SpatialAsset& completedAsset = assets.first();
    publish(completedAsset.id, completedAsset.bytes, completedAsset.bytes,
            ComponentProvisionStage::Installed);
    const qint64 afterOneInstalled =
        aggregateReceived - completedAsset.bytes / 10 + completedAsset.bytes;
    QCOMPARE(spatialBar->value(),
             static_cast<int>(afterOneInstalled * 100 / aggregateTotal));
    QVERIFY(spatialStatus->text().contains(
        QStringLiteral("Installed: ") + completedAsset.name));

    tab.cancelAcquisition();
    QVERIFY(spatialStatus->text().contains(QStringLiteral("Cancelled")));
    QVERIFY(spatialStatus->text().contains(
        QStringLiteral("Installed: ") + completedAsset.name));
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Installed")));
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("Installed")));
    // Cancelling resets the cancelled bytes: an abandoned run can never add up
    // to a complete bar.
    QVERIFY(spatialBar->value() < 100);
    QVERIFY(runtimeBar->value() < 100);
    QVERIFY(kernelsBar->value() < 100);

    emit provisioner.finished(false, true, QString());
    publish(QStringLiteral("trt-runtime"), 100, 100, ComponentProvisionStage::Downloading);
    publish(QStringLiteral("trt-sm120"), 80, 100, ComponentProvisionStage::Installing);
    publish(QStringLiteral("trt-runtime"), 100, 100, ComponentProvisionStage::Installed);
    emit provisioner.finished(false, false, QStringLiteral("kernel digest failed"));
    QVERIFY(runtimeStatus->text().contains(QStringLiteral("Installed")));
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("Failed")));
    QVERIFY(kernelsStatus->text().contains(QStringLiteral("kernel digest failed")));
    QVERIFY(rifeStatus->text().contains(QStringLiteral("Installed")));
    QVERIFY(spatialStatus->text().contains(QStringLiteral("Cancelled")));
    QVERIFY(spatialStatus->text().contains(
        QStringLiteral("Installed: ") + completedAsset.name));
}

void TestNativeComponents::runtimeCardNeverClaimsAnInstallItsInventoryDoesNotConfirm() {
    // The reported defect: the runtime card printed "Installed: <closure>" at
    // 100 % while its own badge said the runtime was not installed - a stored
    // pack is a download, not readiness. One card must state one truth, so the
    // terminal line and the bar are withdrawn whenever the card's inventory
    // finds nothing installed.
    mikai::app::Runner runner;
    mikai::app::NativeComponentProvisioner provisioner(runner);
    mikai::app::ComponentStoreTab tab;
    tab.setComponentProvisioner(&provisioner);
    tab.setRunner(&runner);

    QElapsedTimer inventoryDeadline;
    inventoryDeadline.start();
    while (!tab.inventoryReady() && inventoryDeadline.elapsed() < 10000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(tab.inventoryReady());

    auto* badge = tab.findChild<QLabel*>(QStringLiteral("tensorRtRuntimeCardState"));
    auto* bar = tab.findChild<QProgressBar*>(QStringLiteral("tensorRtRuntimeCardProgress"));
    auto* status =
        tab.findChild<QLabel*>(QStringLiteral("tensorRtRuntimeCardProgressStatus"));
    QVERIFY(badge != nullptr);
    QVERIFY(bar != nullptr);
    QVERIFY(status != nullptr);

    // This isolated store holds no AnimeJaNai runtime record, so the badge is
    // the authority for "not installed"; whichever wording it chose, it must
    // not read as installed.
    QVERIFY2(badge->text().compare(QStringLiteral("installed"), Qt::CaseInsensitive) != 0,
             qPrintable(QStringLiteral("badge read '%1' on an empty store").arg(badge->text())));

    QSignalSpy updated(&tab, &mikai::app::ComponentStoreTab::inventoryUpdated);
    const auto progress = [&provisioner](qint64 received, qint64 total,
                                         ComponentProvisionStage stage) {
        Q_EMIT provisioner.progress(
            ComponentProvisionProgress{QStringLiteral("trt-runtime"), received, total, stage});
    };
    progress(100, 100, ComponentProvisionStage::Installed);
    QApplication::processEvents();
    QVERIFY2(!status->text().contains(QStringLiteral("Installed")),
             qPrintable(QStringLiteral("line read '%1' under a not-installed badge")
                            .arg(status->text())));
    QVERIFY(!bar->isVisibleTo(&tab));

    // The same claim must not survive a refresh either: the reconcile pass uses
    // the same predicate, so a terminal row cannot outlive the inventory.
    updated.clear();
    tab.refresh();
    inventoryDeadline.restart();
    while (updated.isEmpty() && inventoryDeadline.elapsed() < 10000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(!updated.isEmpty());
    QVERIFY2(!status->text().contains(QStringLiteral("Installed")),
             qPrintable(QStringLiteral("line read '%1' after a refresh").arg(status->text())));
    QVERIFY(!bar->isVisibleTo(&tab));
    QVERIFY(badge->text().compare(QStringLiteral("installed"), Qt::CaseInsensitive) != 0);
}

void TestNativeComponents::upscalingPackReviewsAndQueuesMissingGraphs_data() {
    QTest::addColumn<bool>("corruptRow");
    QTest::newRow("all-five-absent") << false;
    QTest::newRow("one-corrupt-four-absent") << true;
}

void TestNativeComponents::upscalingPackReviewsAndQueuesMissingGraphs() {
    QFETCH(bool, corruptRow);
    const QVector<SpatialAsset> catalog = spatialAssetCatalog();
    QCOMPARE(catalog.size(), 5);
    // The parent launcher supplies a physically isolated application directory.
    // Never replace or delete an existing graph to arrange this consumer test.
    QVERIFY(storedSpatialAssets().isEmpty());
    const QString root = spatialAssetRoot();
    const bool rootExisted = QFileInfo::exists(root);
    const QString corruptDirectory =
        QDir(root).filePath(SpatialAssetStore::directoryName(catalog.first().id));
    QVERIFY(!QFileInfo::exists(corruptDirectory));
    const auto cleanup = qScopeGuard([&] {
        if (corruptRow) QDir(corruptDirectory).removeRecursively();
        if (!rootExisted) QDir().rmdir(root);
    });
    if (corruptRow) {
        QVERIFY(writeBytes(QDir(corruptDirectory).filePath(
                               SpatialAssetStore::manifestFileName()),
                           QByteArrayLiteral("{}")));
        QVERIFY(writeBytes(QDir(corruptDirectory).filePath(
                               SpatialAssetStore::graphFileName()),
                           QByteArrayLiteral("not a pinned graph")));
        const QVector<StoredSpatialAsset> stored = storedSpatialAssets();
        QCOMPARE(stored.size(), 1);
        QVERIFY(!stored.first().verified);
    }

    mikai::app::Runner runner;
    mikai::app::ComponentStoreTab tab;
    tab.setRunner(&runner);
    auto* pack = tab.findChild<QCheckBox*>(QStringLiteral("animeJanaiModelsCardCheck"));
    auto* status = tab.findChild<QLabel*>(QStringLiteral("nativeComponentStatus"));
    auto* apply = tab.findChild<QPushButton*>(QStringLiteral("componentDownloadButton"));
    auto* cancel = tab.findChild<QPushButton*>(QStringLiteral("nativeComponentTabCancelButton"));
    QVERIFY(pack != nullptr);
    QVERIFY(status != nullptr);
    // The inventory now lands on a worker; the card state and the recommended
    // selections are published only when it does. Constructions must read that
    // state, so the first assertions wait for the snapshot with a bounded
    // deadline rather than reading whatever the constructor rendered.
    QElapsedTimer inventoryDeadline;
    inventoryDeadline.start();
    while (!tab.inventoryReady() && inventoryDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(tab.inventoryReady());
    auto* packState = tab.findChild<QLabel*>(QStringLiteral("animeJanaiModelsCardState"));
    auto* packCount = tab.findChild<QLabel*>(QStringLiteral("animeJanaiModelsCardCount"));
    auto* packSize = tab.findChild<QLabel*>(QStringLiteral("animeJanaiModelsCardSize"));
    QVERIFY(packState != nullptr);
    QVERIFY(packCount != nullptr);
    QVERIFY(packSize != nullptr);
    const QString installedCount =
        QStringLiteral("%1/%2").arg(corruptRow ? 1 : 0).arg(catalog.size());
    const QString verifiedCount = QStringLiteral("0/%1").arg(catalog.size());
    QVERIFY2(packCount->text().contains(installedCount), qPrintable(packCount->text()));
    QVERIFY2(packCount->text().contains(verifiedCount), qPrintable(packCount->text()));
    QVERIFY2(!packState->accessibleName().contains(QLatin1Char('/')),
             qPrintable(packState->accessibleName()));
    QCOMPARE(packState->accessibleName(),
             corruptRow ? QStringLiteral("installed") : QStringLiteral("not installed"));
    QVERIFY(apply != nullptr);
    QVERIFY(cancel != nullptr);
    QVERIFY(pack->isChecked());
    QVERIFY(!pack->accessibleName().isEmpty());
    QVERIFY(pack->focusPolicy() != Qt::NoFocus);
    QVERIFY(!pack->testAttribute(Qt::WA_TransparentForMouseEvents));
    QVERIFY(status->text().isEmpty());  // Construction never initiates acquisition.
    for (QCheckBox* box : tab.findChildren<QCheckBox*>()) {
        if (box->isChecked()) box->click();
    }
    QVERIFY(!pack->isChecked());
    pack->click();
    QVERIFY(pack->isChecked());
    // The "Select all" box is tristate by design: with exactly one pack
    // selected it reads PartiallyChecked, and Qt's isChecked() is true for
    // that state, so it is asserted on its check state, not on isChecked().
    auto* selectAll = tab.findChild<QCheckBox*>(QStringLiteral("componentSelectAll"));
    QVERIFY(selectAll != nullptr);
    QCOMPARE(selectAll->checkState(), Qt::PartiallyChecked);
    for (QCheckBox* box : tab.findChildren<QCheckBox*>()) {
        if (box != pack && box != selectAll) QVERIFY(!box->isChecked());
    }

    qint64 expectedBytes = 0;
    for (const SpatialAsset& asset : catalog) expectedBytes += asset.bytes;
    QCOMPARE(packSize->text(), QLocale().formattedDataSize(expectedBytes));
    bool reviewTimedOut = false;
    auto review = [&](QMessageBox::StandardButton answer) {
        QString prompt;
        reviewTimedOut = false;
        QElapsedTimer elapsed;
        elapsed.start();
        QTimer modalResponse;
        connect(&modalResponse, &QTimer::timeout, &tab, [&] {
            // Ownership identifies this real review even when Windows has not
            // registered it as the application's active modal widget yet.
            auto* dialog = tab.findChild<QMessageBox*>();
            if (elapsed.hasExpired(5000)) {
                reviewTimedOut = true;
                if (dialog != nullptr) {
                    modalResponse.stop();
                    dialog->reject();
                }
                return;
            }
            if (dialog == nullptr || !dialog->isVisible() || !prompt.isEmpty()) return;
            QAbstractButton* button = dialog->button(answer);
            if (button == nullptr) return;
            prompt = dialog->text();
            // Keep the deadline armed until the synchronous review returns:
            // a click that fails to close the dialog must fail, not hang.
            button->click();
        });
        modalResponse.start(10);
        tab.downloadMissing();
        QElapsedTimer checkDeadline;
        checkDeadline.start();
        while (prompt.isEmpty() && !reviewTimedOut && checkDeadline.elapsed() < 5000) {
            QApplication::processEvents();
            QTest::qWait(10);
        }
        return prompt;
    };

    for (QMessageBox::StandardButton answer : {QMessageBox::Cancel, QMessageBox::Yes}) {
        const QString prompt = review(answer);
        QVERIFY2(!reviewTimedOut, "The Components installation review could not be answered within 5 seconds.");
        QVERIFY(!prompt.isEmpty());
        for (const SpatialAsset& asset : catalog) {
            QVERIFY2(prompt.contains(asset.name), qPrintable(prompt));
        }
        QVERIFY2(prompt.contains(QLocale().formattedDataSize(expectedBytes)), qPrintable(prompt));
        if (answer == QMessageBox::Cancel) {
            QVERIFY(tab.statusKey().isEmpty());
            // The transient "Checking selected components..." label must be
            // gone after the user declines the review.
            QVERIFY(status->text().isEmpty());
            QVERIFY(pack->isChecked());
        }
    }
    QElapsedTimer idleDeadline;
    idleDeadline.start();
    while (tab.acquisitionRunning() && idleDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(!tab.acquisitionRunning());
    runner.waitForDone(5000);
    // A null client stops before any network request, but only after the real
    // consumer has reviewed and queued the selected pinned models.
    QCOMPARE(tab.statusKey(), QStringLiteral("native.components.noClient"));
    QVERIFY(!status->text().isEmpty());
    QCOMPARE(status->text(), tab.statusReason());
    QCOMPARE(status->accessibleDescription(), QStringLiteral("failure"));
    QVERIFY(apply->isEnabled());
    QVERIFY(pack->isEnabled());
    QVERIFY(!cancel->isEnabled());

    apply->click();
    // Apply re-checks the selection on the worker before it can refuse, so the
    // click first publishes the muted "checking" line. The refusal is the state
    // the surface settles on, so wait for that delivery instead of reading the
    // transient line.
    QTRY_COMPARE_WITH_TIMEOUT(tab.statusKey(), QStringLiteral("native.components.noClient"), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(status->accessibleDescription(), QStringLiteral("failure"), 5000);
    QVERIFY(!status->text().isEmpty());
    QCOMPARE(status->text(), tab.statusReason());
    QVERIFY(pack->isChecked());
}

void TestNativeComponents::concurrentUnitsSettleOnceEachAndCancelArmsEveryUnit() {
    // The acquisition units now run side by side instead of as one chain, so
    // the run's lifecycle has its own public shape: one Apply starts the
    // selected work, the run settles exactly once through its own finalizer,
    // and while a run is up the Cancel action is armed. A null client makes
    // the spatial unit refuse before any network, which is what this test
    // watches without touching a mirror.
    mikai::app::Runner runner;
    mikai::app::ComponentStoreTab tab;
    tab.setRunner(&runner);
    auto* pack = tab.findChild<QCheckBox*>(QStringLiteral("animeJanaiModelsCardCheck"));
    auto* status = tab.findChild<QLabel*>(QStringLiteral("nativeComponentStatus"));
    auto* cancel = tab.findChild<QPushButton*>(QStringLiteral("nativeComponentTabCancelButton"));
    QVERIFY(pack != nullptr);
    QVERIFY(status != nullptr);
    QVERIFY(cancel != nullptr);
    QElapsedTimer inventoryDeadline;
    inventoryDeadline.start();
    while (!tab.inventoryReady() && inventoryDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(tab.inventoryReady());

    // Only the spatial unit refuses hermetically; the backend and RIFE units
    // would hit the network, so the coordination contract is exercised with
    // the spatial unit and the null client.
    for (QCheckBox* box : tab.findChildren<QCheckBox*>()) {
        if (box->isChecked()) box->click();
    }
    pack->setChecked(true);
    bool answered = false;
    QTimer modalResponse;
    connect(&modalResponse, &QTimer::timeout, &tab, [&] {
        auto* dialog = tab.findChild<QMessageBox*>();
        if (dialog == nullptr || !dialog->isVisible()) return;
        QAbstractButton* button = dialog->button(QMessageBox::Yes);
        if (button == nullptr) return;
        answered = true;
        button->click();
    });
    modalResponse.start(10);
    tab.downloadMissing();
    QElapsedTimer settleDeadline;
    settleDeadline.start();
    while (tab.acquisitionRunning() && settleDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(answered);
    QVERIFY(!tab.acquisitionRunning());
    runner.waitForDone(5000);
    QVERIFY(!cancel->isEnabled());
    QCOMPARE(tab.statusKey(), QStringLiteral("native.components.noClient"));
    QVERIFY(!status->text().isEmpty());

    // A second Apply must be accepted after the run settled: the finalizer
    // cleared every busy latch, so the surface is not permanently stuck.
    tab.downloadMissing();
    QElapsedTimer refill;
    refill.start();
    while (!tab.acquisitionRunning() && refill.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(tab.acquisitionRunning());
    QVERIFY(cancel->isEnabled());
    cancel->click();
    QElapsedTimer idleDeadline;
    idleDeadline.start();
    while (tab.acquisitionRunning() && idleDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(!tab.acquisitionRunning());
    QVERIFY(!cancel->isEnabled());
    runner.waitForDone(5000);
}

void TestNativeComponents::upscalingSelectionSurvivesRefreshAndMissingGraphsFailVerification() {
    QVERIFY(storedSpatialAssets().isEmpty());
    mikai::app::Runner inventoryRunner;
    mikai::app::ComponentStoreTab tab;
    tab.setRunner(&inventoryRunner);
    auto* pack = tab.findChild<QCheckBox*>(QStringLiteral("animeJanaiModelsCardCheck"));
    auto* status = tab.findChild<QLabel*>(QStringLiteral("nativeComponentStatus"));
    QVERIFY(pack != nullptr);
    QVERIFY(status != nullptr);
    QElapsedTimer inventoryDeadline;
    inventoryDeadline.start();
    while (!tab.inventoryReady() && inventoryDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(tab.inventoryReady());
    QVERIFY(pack->isChecked());
    pack->click();
    QVERIFY(!pack->isChecked());
    tab.refresh();
    QVERIFY(!pack->isChecked());
    QEvent languageChange(QEvent::LanguageChange);
    QCoreApplication::sendEvent(&tab, &languageChange);
    QVERIFY(!pack->isChecked());
    QVERIFY(!pack->accessibleName().isEmpty());

    // Verify is off-GUI: the inventories are hashed on a worker and the verdict
    // is published on the GUI thread. The refresh above starts its own
    // inventory scan, which disables the Verify action until it lands, so the
    // click below waits for the surface to be idle again. Every assertion then
    // waits with a bounded deadline for the publication, so a run that never
    // completes fails the test instead of hanging it.
    QElapsedTimer idleDeadline;
    idleDeadline.start();
    while (tab.acquisitionRunning() && idleDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY(!tab.acquisitionRunning());
    mikai::app::Runner verifyRunner;
    tab.setRunner(&verifyRunner);
    auto* verifyButton = tab.findChild<QPushButton*>(QStringLiteral("nativeComponentVerifyButton"));
    QVERIFY(verifyButton != nullptr);
    QVERIFY(verifyButton->isEnabled());
    verifyButton->click();
    QElapsedTimer verifyDeadline;
    verifyDeadline.start();
    while (tab.statusKey().isEmpty() && verifyDeadline.elapsed() < 5000) {
        QApplication::processEvents();
        QTest::qWait(10);
    }
    QApplication::processEvents();
    QCOMPARE(tab.statusKey(), QStringLiteral("native.components.digest"));
    QCOMPARE(status->accessibleDescription(), QStringLiteral("failure"));
    QVERIFY(!status->text().isEmpty());
    QVERIFY(!pack->isChecked());
    QVERIFY(pack->isEnabled());
    QVERIFY(verifyButton->isEnabled());
    verifyRunner.waitForDone(5000);

    // A separate, explicit setup confirmation re-evaluates recommendations;
    // refresh, retranslation and the normal Apply action never do so.
    // The check it starts is a tracked busy line now, not a leftover verdict:
    // the status pipeline replaces the previous failure with the muted
    // operation line.
    tab.installRecommended();
    QVERIFY(pack->isChecked());
    QCOMPARE(status->accessibleDescription(), QStringLiteral("busy"));
    QVERIFY(status->text().contains(QStringLiteral("Checking selected components")));
}

void TestNativeComponents::upscalerQueueContinuesAfterIndividualCancellation() {
    using namespace std::chrono_literals;
    struct Publisher {
        UpscalerModel model;
        QByteArray graph;
        std::binary_semaphore entered{0};
        std::binary_semaphore release{0};
        std::future<QString> subscriber;
        std::atomic_int requests{0};
        bool released = false;
    };
    std::array<Publisher, 3> publishers;
    const QDir store(customAnimeJanaiModelsDir());
    for (qsizetype i = 0; i < qsizetype(publishers.size()); ++i) {
        auto& publisher = publishers[i];
        publisher.graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
        mikai::tests::fixtures::detail::appendBytes(publisher.graph, 3, QByteArray::number(i));
        auto& model = publisher.model;
        model.displayName = QStringLiteral("Components fixture graph %1").arg(i);
        model.fileName = QStringLiteral("components-upscaler-fixture-%1.onnx").arg(i);
        model.sha256 = sha256Of(publisher.graph);
        model.id = QStringLiteral("sha256:") + model.sha256;
        model.bytes = publisher.graph.size();
        QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
    }
    const auto cleanup = qScopeGuard([&] {
        for (const auto& publisher : publishers) {
            const QString target = store.filePath(publisher.model.fileName);
            QFile::remove(target + QStringLiteral(".source.json"));
            QFile::remove(target);
        }
    });

    mikai::backend::MikaiClient client({}, QStringLiteral("http://127.0.0.1:1"));
    mikai::app::Runner runner;
    mikai::app::ComponentStoreTab tab;
    tab.setClient(&client);
    tab.setRunner(&runner);
    QTRY_VERIFY_WITH_TIMEOUT(tab.inventoryReady(), 5000);

    std::atomic_bool individualCancelled{false};
    const auto release = [](Publisher& publisher) {
        if (!publisher.released) {
            publisher.released = true;
            publisher.release.release();
        }
    };
    const auto releaseFixtures = qScopeGuard([&] {
        if (tab.downloadActive()) tab.cancelAcquisition();
        for (auto& publisher : publishers) release(publisher);
        for (auto& publisher : publishers) {
            if (publisher.subscriber.valid()) publisher.subscriber.wait();
        }
        runner.waitForDone(5000);
    });
    for (auto& publisher : publishers) {
        auto* fixture = &publisher;
        publisher.subscriber = std::async(std::launch::async, [fixture, &publishers, &individualCancelled] {
            const mikai::backend::WorkCancellationScope scope(
                fixture == &publishers.front() ? &individualCancelled : nullptr);
            const detail::UpscalerFetch fetch = [fixture](const QString& path, const auto&, QString* reason) {
                if (fixture->requests.fetch_add(1) != 0) {
                    *reason = QStringLiteral("duplicate fixture publisher request");
                    return false;
                }
                fixture->entered.release();
                const auto deadline = std::chrono::steady_clock::now() + 8s;
                while (!fixture->release.try_acquire_for(10ms)) {
                    if (mikai::backend::WorkCancellationScope::cancellationRequested() ||
                        std::chrono::steady_clock::now() >= deadline) {
                        *reason = QStringLiteral("fixture publisher stopped");
                        return false;
                    }
                }
                return writeBytes(path, fixture->graph);
            };
            return detail::acquireUpscaler(fixture->model, {}, nullptr, fetch);
        });
        QVERIFY(publisher.entered.try_acquire_for(3s));
    }

    // Substitute small pinned graphs at the entry to the actual Components
    // queue. Each controlled publisher stays blocked until Components asks for
    // that graph; an independent fixture cannot make an unvisited item pass.
    tab.selectedPacks_.clear();
    tab.acquisitionSequenceActive_ = true;
    for (const auto& publisher : publishers) tab.pendingUpscalers_.append(publisher.model);
    tab.downloadRemainingComponents();
    const auto isDownloading = [&](const UpscalerModel& model) {
        const auto progress = tab.progressItems_.constFind(model.sha256);
        return progress != tab.progressItems_.cend() && !progress->queued &&
               progress->outcome == mikai::app::ComponentStoreTab::ProgressItem::Outcome::Active;
    };
    QTRY_VERIFY_WITH_TIMEOUT(isDownloading(publishers.front().model), 3000);
    individualCancelled.store(true);
    QTRY_VERIFY_WITH_TIMEOUT(publishers.front().subscriber.wait_for(0s) == std::future_status::ready,
                             3000);
    QVERIFY(publishers.front().subscriber.get().isEmpty());
    QCOMPARE(verifyInstalledUpscaler(publishers.front().model).state, UpscalerState::Absent);
    release(publishers.front());

    for (auto& publisher : publishers) {
        if (&publisher == &publishers.front()) continue;
        QTRY_VERIFY_WITH_TIMEOUT(isDownloading(publisher.model), 3000);
        release(publisher);
        QVERIFY(!publisher.subscriber.get().isEmpty());
    }
    QTRY_VERIFY_WITH_TIMEOUT(!tab.acquisitionRunning(), 5000);
    QCOMPARE(tab.statusReason(), QStringLiteral("Every selected pack is installed and verified."));
    for (const auto& publisher : publishers) {
        QCOMPARE(publisher.requests.load(), 1);
        QCOMPARE(verifyInstalledUpscaler(publisher.model).state, UpscalerState::Verified);
    }
}

void TestNativeComponents::cancelledTensorRtProvisioningDoesNotTouchItsFixtures() {
    QTemporaryDir storeRoot;
    QTemporaryDir scratch;
    QVERIFY(storeRoot.isValid());
    QVERIFY(scratch.isValid());
    const QStringList scratchBefore = QDir(scratch.path()).entryList(QDir::NoDotAndDotDot);
    const QVector<ComponentPack> packs{*tensorRtRuntimePack()};
    const auto result = provisionTensorRtComponents(
        ComponentStore{storeRoot.path()}, packs, scratch.path(), {},
        [] { return true; });
    QVERIFY(result.cancelled);
    QVERIFY(!result.ok);
    QCOMPARE(result.reasonKey, QStringLiteral("native.components.cancelled"));
    QCOMPARE(QDir(storeRoot.path()).entryList(QDir::NoDotAndDotDot), QStringList{});
    QCOMPARE(QDir(scratch.path()).entryList(QDir::NoDotAndDotDot), scratchBefore);
}

void TestNativeComponents::cancelledRifeProvisioningDoesNotTouchItsFixtures() {
    QTemporaryDir storeRoot;
    QVERIFY(storeRoot.isValid());
    const auto result = provisionRifeArchive(
        RifeArchiveStore{storeRoot.path()}, rifeModelPins(), {}, [] { return true; });
    QVERIFY(result.cancelled);
    QVERIFY(!result.ok);
    QCOMPARE(result.reasonKey, QStringLiteral("native.components.cancelled"));
    QCOMPARE(QDir(storeRoot.path()).entryList(QDir::NoDotAndDotDot), QStringList{});
}
void TestNativeComponents::selectionUsesTheExactPack() {
    struct Generation {
        int smMajor;
        int smMinor;
        const char* pack;
    };
    const Generation generations[] = {{12, 0, "trt-sm120"}, {7, 5, "trt-sm75"}, {8, 6, "trt-sm86"},
                                     {9, 0, "trt-sm90"},  {10, 0, "trt-sm100"}};
#ifdef Q_OS_WIN
    const QString pattern = QStringLiteral("nvinfer_builder_resource_sm%1%2_11.dll");
#else
    const QString pattern = QStringLiteral("libnvinfer_builder_resource_sm%1%2.so.11.4.0");
#endif
    for (const Generation& generation : generations) {
        const ComponentPack* selected =
            tensorRtResourcePackFor(generation.smMajor, generation.smMinor);
        QVERIFY2(selected != nullptr, generation.pack);
        QCOMPARE(selected->name, QString::fromLatin1(generation.pack));
        QCOMPARE(resourceNameOf(selected),
                 pattern.arg(generation.smMajor).arg(generation.smMinor));
    }
    QCOMPARE(tensorRtWindowsComponentCatalog().size(), 9);
    QCOMPARE(tensorRtLinuxComponentCatalog().size(), 9);
    QCOMPARE(rifeWindowsArchivePack().asset, QStringLiteral("component-rife.7z"));
    QCOMPARE(rifeLinuxArchivePack().asset, QStringLiteral("component-rife-linux-x64.7z"));
}

void TestNativeComponents::selectionFallsBackToPtxWhenTheReleasePublishesNoPack() {
    struct Shape {
        int smMajor;
        int smMinor;
    };
    const Shape shapes[] = {{10, 1}, {12, 1}};
#ifdef Q_OS_WIN
    const QString expectedPtx = QStringLiteral("nvinfer_builder_resource_ptx_11.dll");
#else
    const QString expectedPtx = QStringLiteral("libnvinfer_builder_resource_ptx.so.11.4.0");
#endif
    for (const Shape& shape : shapes) {
        const ComponentPack* selected = tensorRtResourcePackFor(shape.smMajor, shape.smMinor);
        QVERIFY(selected != nullptr);
        QCOMPARE(selected->name, QStringLiteral("trt-ptx"));
        QCOMPARE(selected->resourceFile, expectedPtx);
    }
}

void TestNativeComponents::selectionRefusesUnsupportedComputeCapabilities() {
    QVERIFY(tensorRtResourcePackFor(12, 10) == nullptr);
    QVERIFY(tensorRtResourcePackFor(0, 0) == nullptr);
    QVERIFY(tensorRtResourcePackFor(6, 1) == nullptr);
    QVERIFY(tensorRtResourcePackFor(7, 0) == nullptr);
    QVERIFY(tensorRtResourcePackFor(7, 4) == nullptr);
}

static QStringList packNameOf(const QVector<const ComponentPack*>& packs) {
    QStringList names;
    for (const ComponentPack* pack : packs) {
        if (pack != nullptr) names.append(pack->name);
    }
    return names;
}

void TestNativeComponents::compatiblePacksNameRuntimeAndThisGpuOnly() {
    QCOMPARE(packNameOf(compatiblePacksFor(12, 0)),
             QStringList({QStringLiteral("trt-runtime"), QStringLiteral("trt-sm120")}));
    QCOMPARE(packNameOf(compatiblePacksFor(10, 1)),
             QStringList({QStringLiteral("trt-runtime"), QStringLiteral("trt-ptx")}));
}

void TestNativeComponents::compatiblePacksAreEmptyWhenTheShapeIsUnusable() {
    QVERIFY(compatiblePacksFor(0, 0).isEmpty());
    QVERIFY(compatiblePacksFor(6, 1).isEmpty());
    QVERIFY(compatiblePacksFor(7, 0).isEmpty());
    QVERIFY(compatiblePacksFor(12, 10).isEmpty());
}

void TestNativeComponents::storeRecordRoundTrips() {
    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);

    QTemporaryDir extraction;
    QVERIFY(extraction.isValid());
    for (const QString& name : pack->files) {
        QVERIFY(writeBytes(QDir(extraction.path()).filePath(
                               QStringLiteral("animejanai/inference/") + name),
                           filePayload(name)));
    }

    QTemporaryDir store;
    QVERIFY(store.isValid());
    const ComponentStore target{store.path()};

    QString reasonKey;
    QString reason;
    QVERIFY2(installPack(target, *pack, extraction.path(), &reasonKey, &reason),
             qPrintable(reasonKey + QLatin1String(": ") + reason));

    const StoredPack installed = storedPack(target, *pack);
    QVERIFY2(installed.installed, qPrintable(installed.reason));
    QCOMPARE(installed.pack, pack->name);
    QCOMPARE(installed.directory, componentReleaseDirectory(target));
    QVERIFY(installed.bytes > 0);
    QVERIFY(installed.reasonKey.isEmpty());

    // One byte-level absence under the record: the same record now describes a
    // directory that cannot serve the pack.
    const QString victim = QDir(componentReleaseDirectory(target)).filePath(pack->files.first());
    QVERIFY(QFile::remove(victim));
    const StoredPack damaged = storedPack(target, *pack);
    QVERIFY(!damaged.installed);
    QVERIFY(!damaged.reason.isEmpty());
}

void TestNativeComponents::storeRefusesAnUnknownRecordKey() {
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const ComponentStore target{store.path()};

    QJsonObject root = recordObject(QVector<ComponentPack>(), QJsonArray());
    root.insert(QStringLiteral("installedBy"), QStringLiteral("something-else"));
    QVERIFY(writeRecord(target, root));

    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    const StoredPack result = storedPack(target, *pack);
    QVERIFY(!result.installed);
    QCOMPARE(result.reasonKey, QStringLiteral("native.components.record"));
}

void TestNativeComponents::storeRefusesAnUnsafeRecordPath() {
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const ComponentStore target{store.path()};

    const QByteArray payload = filePayload(QStringLiteral("evil.dll"));
    QJsonObject file;
    file.insert(QStringLiteral("path"), QStringLiteral("../evil.dll"));
    file.insert(QStringLiteral("bytes"), static_cast<qint64>(payload.size()));
    file.insert(QStringLiteral("sha256"), sha256Of(payload));
    QJsonArray files;
    files.append(file);
    QVERIFY(writeRecord(target, recordObject(QVector<ComponentPack>(), files)));

    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    const StoredPack result = storedPack(target, *pack);
    QVERIFY(!result.installed);
    QCOMPARE(result.reasonKey, QStringLiteral("native.components.record"));
}

void TestNativeComponents::toolchainPrefersTheBundleResource() {
    QTemporaryDir bundle;
    QVERIFY(bundle.isValid());
    QTemporaryDir store;
    QVERIFY(store.isValid());

    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const QString trtDir = QStringLiteral("trt");
    const ComponentPack* sm120 = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(sm120 != nullptr);
    const ComponentBinDirs dirs =
        componentBinDirs(bundle.path(), trtDir, QStringLiteral("cuda"),
                         {trtDir + QLatin1Char('/') + sm120->resourceFile},
                         gpu, ComponentStore{store.path()});
    QCOMPARE(dirs.trtBinDir, QDir(bundle.path()).filePath(trtDir));
    QVERIFY(!dirs.fromStore);
    QVERIFY(dirs.packName.isEmpty());
    QVERIFY(dirs.reasonKey.isEmpty());
}

void TestNativeComponents::toolchainUsesTheStoreWhenTheBundleCarriesNoResourceForThisGpu() {
    QTemporaryDir bundle;
    QVERIFY(bundle.isValid());
    QTemporaryDir store;
    QVERIFY(store.isValid());
    const ComponentStore target{store.path()};

    const ComponentPack* runtime = tensorRtRuntimePack();
    const ComponentPack* resource = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(runtime != nullptr);
    QVERIFY(resource != nullptr);
    QVERIFY2(populateStore(target, {*runtime, *resource}), qPrintable(target.root));

    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const ComponentBinDirs dirs =
        componentBinDirs(bundle.path(), QStringLiteral("trt"), QStringLiteral("cuda"),
                         {QStringLiteral("trt/nvinfer_11.dll")}, gpu, target);
    QVERIFY2(dirs.fromStore, qPrintable(dirs.reason));
    QCOMPARE(dirs.trtBinDir, componentReleaseDirectory(target));
    QCOMPARE(dirs.cudaBinDir, componentReleaseDirectory(target));
    QCOMPARE(dirs.packName, QStringLiteral("trt-sm120"));
    QVERIFY(dirs.reasonKey.isEmpty());
}

void TestNativeComponents::toolchainRefusesWhenNeitherSourceHasTheResource() {
    QTemporaryDir bundle;
    QVERIFY(bundle.isValid());
    QTemporaryDir store;
    QVERIFY(store.isValid());

    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const ComponentBinDirs dirs =
        componentBinDirs(bundle.path(), QStringLiteral("trt"), QStringLiteral("cuda"),
                         {QStringLiteral("trt/nvinfer_11.dll")}, gpu, ComponentStore{store.path()});
    QVERIFY(!dirs.fromStore);
    QVERIFY(dirs.trtBinDir.isEmpty());
    QVERIFY(dirs.cudaBinDir.isEmpty());
    QCOMPARE(dirs.reasonKey, QStringLiteral("native.components.missing"));
    QVERIFY(!dirs.reason.isEmpty());
}

void TestNativeComponents::verifyPackAcceptsTheRecordedBytes() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const ComponentStore store{root.path()};
    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    QVERIFY(populateStore(store, {*pack}));

    const StoredPack verified = verifyPack(store, *pack);
    QVERIFY(verified.installed);
    QVERIFY(verified.reasonKey.isEmpty());
    QVERIFY(verified.bytes > 0);
}

void TestNativeComponents::storeRejectsSymlinkedComponentFiles() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const ComponentStore store{root.path()};
    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    QVERIFY(populateStore(store, {*pack}));

    const QString name = pack->files.first();
    const QByteArray content = filePayload(name);
    const QString componentPath = QDir(componentReleaseDirectory(store)).filePath(name);
    QTemporaryDir externalDirectory;
    QVERIFY(externalDirectory.isValid());
    const QString externalPath = QDir(externalDirectory.path()).filePath(name);
    QVERIFY(writeBytes(externalPath, content));
    QVERIFY(QFile::remove(componentPath));

#ifdef Q_OS_WIN
    if (!CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(componentPath.utf16()),
                              reinterpret_cast<LPCWSTR>(externalPath.utf16()),
                              SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        QSKIP("Windows refused creation of the component symlink");
    }
#else
    if (!QFile::link(externalPath, componentPath)) {
        QSKIP("Unable to create the component symlink");
    }
#endif

    // QFileInfo::size() reports the reparse point itself (0) for a symlink on
    // Windows; the fixture check must read through the link instead.
    QFile linked(componentPath);
    QVERIFY(linked.open(QIODevice::ReadOnly));
    QCOMPARE(linked.readAll().size(), content.size());
    const StoredPack stored = storedPack(store, *pack);
    QVERIFY(!stored.installed);
    const StoredPack verified = verifyPack(store, *pack);
    QVERIFY(!verified.installed);

    QFile external(externalPath);
    QVERIFY(external.open(QIODevice::ReadOnly));
    QCOMPARE(external.readAll(), content);
    external.close();

    QVERIFY(QFile::remove(componentPath));
    QVERIFY(writeBytes(componentPath, content));
    QVERIFY(storedPack(store, *pack).installed);
    const QString recordPath = QDir(componentReleaseDirectory(store))
                                   .filePath(QStringLiteral("component.json"));
    QFile record(recordPath);
    QVERIFY(record.open(QIODevice::ReadOnly));
    const QByteArray recordContent = record.readAll();
    record.close();
    const QString externalRecord = QDir(externalDirectory.path()).filePath(QStringLiteral("component.json"));
    QVERIFY(writeBytes(externalRecord, recordContent));
    QVERIFY(QFile::remove(recordPath));
#ifdef Q_OS_WIN
    if (!CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(recordPath.utf16()),
                              reinterpret_cast<LPCWSTR>(externalRecord.utf16()),
                              SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        QSKIP("Windows refused creation of the component record symlink");
    }
#else
    if (!QFile::link(externalRecord, recordPath)) {
        QSKIP("Unable to create the component record symlink");
    }
#endif
    const StoredPack redirectedRecord = storedPack(store, *pack);
    QVERIFY(!redirectedRecord.installed);
    QCOMPARE(redirectedRecord.reasonKey, QStringLiteral("native.components.record"));
    QFile externalRecordFile(externalRecord);
    QVERIFY(externalRecordFile.open(QIODevice::ReadOnly));
    QCOMPARE(externalRecordFile.readAll(), recordContent);
}

void TestNativeComponents::verifyPackCatchesReplacedBytes() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const ComponentStore store{root.path()};
    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    QVERIFY(populateStore(store, {*pack}));

    // Same length, different bytes: the size check a status read performs still
    // passes, so only re-hashing can catch this.
    const QString name = pack->files.first();
    const QByteArray original = filePayload(name);
    QByteArray replacement = original;
    replacement[0] = static_cast<char>(replacement.at(0) ^ 0x5A);
    const QString path = QDir(componentReleaseDirectory(store)).filePath(name);
    QVERIFY(writeBytes(path, replacement));
    QCOMPARE(QFileInfo(path).size(), static_cast<qint64>(original.size()));
    QVERIFY(storedPack(store, *pack).installed);

    const StoredPack verified = verifyPack(store, *pack);
    QVERIFY(!verified.installed);
    QCOMPARE(verified.reasonKey, QStringLiteral("native.components.digest"));
}

void TestNativeComponents::installedPackNamesFollowTheRecord() {
    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    QVERIFY(installedPackNames(ComponentStore{empty.path()}).isEmpty());

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const ComponentStore store{root.path()};
    const ComponentPack* runtime = tensorRtRuntimePack();
    const ComponentPack* resource = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(runtime != nullptr);
    QVERIFY(resource != nullptr);
    QVERIFY(populateStore(store, {*runtime, *resource}));
    QCOMPARE(installedPackNames(store),
             QStringList({runtime->name, resource->name}));

    QString removeKey;
    QString removeReason;
    QVERIFY2(removePack(store, *resource, &removeKey, &removeReason),
             qPrintable(removeKey + QLatin1String(": ") + removeReason));
    QCOMPARE(installedPackNames(store), QStringList({runtime->name}));
    QVERIFY(!storedPack(store, *resource).installed);
    QVERIFY(storedPack(store, *runtime).installed);
}

void TestNativeComponents::rifeRecoveryRehashesRecordedGraphBytes() {
    const QString target = rifeArchiveStore().root;
    QVERIFY2(!QFileInfo::exists(target), "RIFE recovery fixture target is already occupied");
    QVERIFY(detail::NativeInstallTransaction::backupCandidates(target).isEmpty());
    const QString backup = target + QStringLiteral(".previous-01234567-89ab-cdef-0123-456789abcdef");
    const auto cleanupBackup = qScopeGuard([&] { QDir(backup).removeRecursively(); });
    // Sparse zero-filled files have the correct compiled sizes and record
    // identity, but deliberately do not have the release's graph digests.
    QVERIFY(writeRifeFixture(backup, true));
    const auto stored = storedRifeGraph(RifeArchiveStore{backup}, rifeModelPins().first());
    QVERIFY2(stored.installed, qPrintable(stored.reason));
    NativeInstallRecoveryReport result;
    detail::recoverRifeInstallation(&result);
    QVERIFY(result.recovered.isEmpty());
    QVERIFY(!result.errors.isEmpty());
    QVERIFY(result.preserved.contains(backup));
    QVERIFY(QFileInfo::exists(backup));
    QVERIFY(!QFileInfo::exists(target));
}

void TestNativeComponents::rifeGraphWithoutInstallRecordIsMissing() {
    QDir().mkpath(nativeRoot());
    QTemporaryDir root(QDir(nativeRoot()).filePath(QStringLiteral("rife-store-test-XXXXXX")));
    QVERIFY(root.isValid());
    QVERIFY(writeRifeFixture(root.path(), false));

    const StoredRifeGraph stored = storedRifeGraph(
        RifeArchiveStore{root.path()}, rifeModelPins().first());
    QVERIFY(!stored.installed);
    QVERIFY(!stored.reason.isEmpty());
}

void TestNativeComponents::rifeGraphRecordTrustsVerifiedIdentityUntilManualVerify() {
    QDir().mkpath(nativeRoot());
    QTemporaryDir root(QDir(nativeRoot()).filePath(QStringLiteral("rife-store-test-XXXXXX")));
    QVERIFY(root.isValid());
    QVERIFY(writeRifeFixture(root.path(), true));

    const RifeModelPin& pin = rifeModelPins().first();
    const QString path = QDir(root.path()).filePath(pin.fileName);
    QFile graph(path);
    QVERIFY(graph.open(QIODevice::ReadWrite));
    QVERIFY(graph.seek(0));
    const char corrupt = 'X';
    QCOMPARE(graph.write(&corrupt, 1), qint64(1));
    graph.close();

    const StoredRifeGraph stored = storedRifeGraph(RifeArchiveStore{root.path()}, pin);
    QVERIFY(stored.installed);
    QCOMPARE(stored.bytes, pin.bytes);

    const StoredRifeGraph verified = verifyRifeGraph(RifeArchiveStore{root.path()}, pin);
    QVERIFY(!verified.installed);
    QVERIFY(verified.reason.contains(QStringLiteral("SHA-256")));
}

void TestNativeComponents::rifeGraphRecordRequiresTheExactInventory() {
    QDir().mkpath(nativeRoot());
    QTemporaryDir root(QDir(nativeRoot()).filePath(QStringLiteral("rife-store-test-XXXXXX")));
    QVERIFY(root.isValid());
    QVERIFY(writeRifeFixture(root.path(), true));
    QVERIFY(writeBytes(QDir(root.path()).filePath(QStringLiteral("unexpected.onnx")),
                       QByteArrayLiteral("extra")));

    const StoredRifeGraph stored = storedRifeGraph(
        RifeArchiveStore{root.path()}, rifeModelPins().first());
    QVERIFY(!stored.installed);
}

void TestNativeComponents::gpuResourceStatusRequiresACompatiblePack() {
    const StoredPack missing;
    const ComponentPack* pack = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(pack != nullptr);
    QVERIFY(!gpuResourceInstalledForThisDevice(nullptr, missing));
    QVERIFY(!gpuResourceInstalledForThisDevice(pack, missing));

    StoredPack installed;
    installed.installed = true;
    // Store truth only: a usable closure elsewhere does not turn a pack the
    // record does not contain into an installed pack.
    QVERIFY(gpuResourceInstalledForThisDevice(pack, installed));
    QVERIFY(!gpuResourceInstalledForThisDevice(nullptr, installed));
}

void TestNativeComponents::closureStatusNamesTheMissingPack() {
    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const ComponentPack* runtime = tensorRtRuntimePack();
    const ComponentPack* kernels = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(runtime != nullptr);
    QVERIFY(kernels != nullptr);

    QTemporaryDir onlyKernels;
    QVERIFY(onlyKernels.isValid());
    const ComponentStore kernelsStore{onlyKernels.path()};
    QVERIFY(populateStore(kernelsStore, {*kernels}));
    const TensorRtClosureStatus kernelsOnly =
        tensorRtClosureStatus(kernelsStore, nullptr, gpu.smMajor, gpu.smMinor);
    QVERIFY(kernelsOnly.kernelsStored);
    QVERIFY(!kernelsOnly.runtimeStored);
    QVERIFY(!kernelsOnly.dirsAvailable);
    QCOMPARE(kernelsOnly.missing, QStringList({runtime->name}));

    // The red line names the environment, not a generic "component pack".
    const QStringList named =
        mikai::app::component_store_detail::tensorRtClosureFailureLines(
            kernelsOnly, true, true, kernels->name);
    QCOMPARE(named.size(), 1);
    QVERIFY2(named.first().contains(QStringLiteral("trt-runtime")),
             qPrintable(named.first()));
    QVERIFY(!named.first().contains(QStringLiteral("component pack is not installed")));

    QTemporaryDir both;
    QVERIFY(both.isValid());
    const ComponentStore bothStore{both.path()};
    QVERIFY(populateStore(bothStore, {*runtime, *kernels}));
    // No bundle at all: the two store packs are the whole closure, so the
    // early `no bundle => empty dirs` answer must not survive.
    const TensorRtClosureStatus stored =
        tensorRtClosureStatus(bothStore, nullptr, gpu.smMajor, gpu.smMinor);
    QVERIFY(stored.runtimeStored);
    QVERIFY(stored.kernelsStored);
    QVERIFY(stored.dirsAvailable);
    QVERIFY(stored.missing.isEmpty());
    QVERIFY(mikai::app::component_store_detail::tensorRtClosureFailureLines(
                stored, true, true, kernels->name)
                .isEmpty());
}

void TestNativeComponents::acquisitionAcceptsVerifiedSharedTensorRtClosure() {
    const QString kernelsName = QStringLiteral("trt-sm120");
    // A verified managed backend supplies the whole closure through its shared
    // mapping. Its packs do not have records in the private Native component store.
    TensorRtClosureStatus closure;
    QVERIFY(!closure.runtimeStored);
    QVERIFY(!closure.kernelsStored);
    QVERIFY(!closure.bundleProvidesDirs);
    closure.dirsAvailable = true;
    const auto failureLines = [&](bool runtimeSelected, bool kernelsSelected) {
        return mikai::app::component_store_detail::tensorRtClosureFailureLines(
            closure, runtimeSelected, kernelsSelected, kernelsName);
    };

    QVERIFY(failureLines(true, false).isEmpty());
    QVERIFY(failureLines(false, true).isEmpty());
    QVERIFY(failureLines(true, true).isEmpty());

    // Unavailable closure still reports both missing packs if selected.
    closure.dirsAvailable = false;
    const QStringList missing = failureLines(true, true);
    QCOMPARE(missing.size(), 2);
    QVERIFY(missing.contains(QStringLiteral(
        "GPU kernels for this device (trt-sm120) are not installed.")));
    QVERIFY(missing.join(QLatin1Char(' ')).contains(QStringLiteral("trt-runtime")));
}

void TestNativeComponents::closureStatusAcceptsTheBundleDeclaredResource() {
    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const ComponentPack* kernels = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(kernels != nullptr);

    Bundle bundle;
    bundle.kind = BundleKind::Native;
    BundlePreparation preparation;
    preparation.runtime.trt = QStringLiteral("trt");
    preparation.runtime.cuda = QStringLiteral("cuda");
    bundle.preparation = preparation;
    bundle.files.append(BundleFile{
        QStringLiteral("trt/") + builderResourceFileName(*kernels), kernels->assetBytes,
        QStringLiteral("0")});

    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    const TensorRtClosureStatus status =
        tensorRtClosureStatus(ComponentStore{empty.path()}, &bundle, gpu.smMajor, gpu.smMinor);
    QVERIFY(status.bundleProvidesDirs);
    QVERIFY(status.dirsAvailable);
    QVERIFY(!status.runtimeStored);
    QVERIFY(status.missing.isEmpty());
    // A valid bundle-provided closure satisfies the selection; it must not
    // report a missing trt-runtime pack.
    QVERIFY(mikai::app::component_store_detail::tensorRtClosureFailureLines(
                status, true, true, kernels->name)
                .isEmpty());

    // A bundle that declares some other GPU's resource does not satisfy this
    // machine: the missing pack is named again.
    bundle.files.clear();
    const TensorRtClosureStatus other =
        tensorRtClosureStatus(ComponentStore{empty.path()}, &bundle, gpu.smMajor, gpu.smMinor);
    QVERIFY(!other.bundleProvidesDirs);
    QVERIFY(!other.dirsAvailable);
    QCOMPARE(other.missing, QStringList({QStringLiteral("trt-runtime"), kernels->name}));
}

void TestNativeComponents::componentDirectoryAvailabilityTracksMissingAndInstalledResources() {
    const ComponentBinDirs noBundle;
    QVERIFY(!componentBinDirsAvailable(noBundle));

    QTemporaryDir bundle;
    QVERIFY(bundle.isValid());
    QTemporaryDir store;
    QVERIFY(store.isValid());
    GpuComputeCapability gpu;
    gpu.nvidia = true;
    gpu.smMajor = 12;
    gpu.smMinor = 0;
    const ComponentPack* resource = packNamed(QStringLiteral("trt-sm120"));
    QVERIFY(resource != nullptr);

    const ComponentBinDirs missing =
        componentBinDirs(bundle.path(), QStringLiteral("trt"), QStringLiteral("cuda"),
                         {QStringLiteral("trt/nvinfer_11.dll")}, gpu,
                         ComponentStore{store.path()});
    QVERIFY(!componentBinDirsAvailable(missing));

    const ComponentPack* runtime = tensorRtRuntimePack();
    QVERIFY(runtime != nullptr);
    const ComponentStore target{store.path()};
    QVERIFY(populateStore(target, {*runtime, *resource}));
    const ComponentBinDirs installed =
        componentBinDirs(bundle.path(), QStringLiteral("trt"), QStringLiteral("cuda"),
                         {QStringLiteral("trt/nvinfer_11.dll")}, gpu, target);
    QVERIFY(componentBinDirsAvailable(installed));
}

void TestNativeComponents::toolchainKeepsTheBundleDirsWithoutAnNvidiaDevice() {
    QTemporaryDir bundle;
    QVERIFY(bundle.isValid());

    GpuComputeCapability gpu;
    const QString trtDir = QStringLiteral("trt");
    const ComponentBinDirs dirs =
        componentBinDirs(bundle.path(), trtDir, QStringLiteral("cuda"), {}, gpu,
                         ComponentStore{QString()});
    QCOMPARE(dirs.trtBinDir, QDir(bundle.path()).filePath(trtDir));
    QCOMPARE(dirs.cudaBinDir, QDir(bundle.path()).filePath(QStringLiteral("cuda")));
    QVERIFY(!dirs.fromStore);
    QVERIFY(dirs.reasonKey.isEmpty());
}