#include "TestUpscalerCatalog.hpp"
#include "../../fixtures/IdentityOnnxFixture.hpp"
#include <backend/Cancellation.hpp>
#include <native/models/NativeModelFiles.hpp>
#include <native/models/NativeSpatialAssets.hpp>
#include <native/components/AnimeJanaiConfig.hpp>
#include <QtCore/QBuffer>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QScopeGuard>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTemporaryFile>
#include <chrono>
#include <cstring>
#include <functional>
#include <future>
#include <semaphore>
#include <utility>

#include "native/models/NativeUpscalers.hpp"
#include "native/components/AnimeJanaiRuntime.hpp"

#include <QtCore/QByteArray>
#include <QtCore/QCryptographicHash>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

using namespace mplayer::native;

void TestUpscalerCatalog::theCataloguePinsFourGraphsWithExactDigests() {
    const QVector<UpscalerModel> catalog = upscalerCatalog();
    QCOMPARE(catalog.size(), 4);

    const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    QSet<QString> ids;
    QSet<QString> digests;
    QSet<QString> names;
    for (const UpscalerModel& model : catalog) {
        QVERIFY2(hex.match(model.sha256).hasMatch(), qPrintable(model.sha256));
        QCOMPARE(model.id, QStringLiteral("sha256:") + model.sha256);
        QVERIFY(model.bytes > 0);
        QVERIFY(!model.displayName.isEmpty());
        QVERIFY(model.fileName.endsWith(QStringLiteral(".onnx")));
        QVERIFY(!model.sourceCard.isEmpty());
        // Every download is a pinned file, never a page or an archive: the
        // digest check is worthless if the URL can answer with something else.
        QVERIFY2(model.url.contains(QStringLiteral("/resolve/")), qPrintable(model.url));
        QVERIFY2(model.url.startsWith(QStringLiteral("https://huggingface.co/")),
                 qPrintable(model.url));
        ids.insert(model.id);
        digests.insert(model.sha256);
        names.insert(model.fileName);
    }
    // A duplicated digest would make two menu rows the same bytes, and a
    // duplicated file name would let one download overwrite the other.
    QCOMPARE(ids.size(), catalog.size());
    QCOMPARE(digests.size(), catalog.size());
    QCOMPARE(names.size(), catalog.size());
}

void TestUpscalerCatalog::everyRowResolvesByIdFileNameAndStem() {
    for (const UpscalerModel& model : upscalerCatalog()) {
        const auto byId = upscalerForId(model.id);
        QVERIFY(byId.has_value());
        QCOMPARE(byId->sha256, model.sha256);

        const auto byName = upscalerForId(model.fileName);
        QVERIFY(byName.has_value());
        QCOMPARE(byName->sha256, model.sha256);

        const QString stem = model.fileName.left(model.fileName.size() - 5);
        const auto byStem = upscalerForId(stem);
        QVERIFY(byStem.has_value());
        QCOMPARE(byStem->sha256, model.sha256);
    }
}

void TestUpscalerCatalog::everyRowResolvesByItsOwnDigestAndNoOther() {
    for (const UpscalerModel& model : upscalerCatalog()) {
        const auto resolved = upscalerForDigest(model.sha256.toUpper());
        QVERIFY(resolved.has_value());
        QCOMPARE(resolved->id, model.id);

        for (const UpscalerModel& other : upscalerCatalog()) {
            if (other.sha256 == model.sha256) continue;
            const auto wrong = upscalerForDigest(other.sha256);
            QVERIFY(wrong.has_value());
            QVERIFY(wrong->sha256 != model.sha256);
        }
    }
}

void TestUpscalerCatalog::theScaleAndPrecisionMatchThePublishedGraphs() {
    // The factor is the graph's own: the 4x Real-ESRGAN AnimeVideoV3 models and
    // the two 2x HFA2kCompact variants. A catalogue row that mixed them up would
    // apply the wrong output size before a frame was ever decoded.
    for (const UpscalerModel& model : upscalerCatalog()) {
        const bool realEsr = model.fileName.startsWith(QStringLiteral("realesr-animevideov3"));
        QCOMPARE(model.scale, realEsr ? 4 : 2);
        if (realEsr) {
            QVERIFY(model.precision == QStringLiteral("fp32") ||
                    model.precision == QStringLiteral("fp16"));
            QVERIFY(model.fileName.contains(model.precision));
        } else {
            QCOMPARE(model.precision, QStringLiteral("fp32"));
        }
    }
}

void TestUpscalerCatalog::theUrlsStayOnTheirPinnedHosts() {
    for (const UpscalerModel& model : upscalerCatalog()) {
        if (model.url.contains(QStringLiteral("nesaorg"))) {
            QVERIFY2(model.url.startsWith(QStringLiteral("https://huggingface.co/nesaorg/")),
                     qPrintable(model.url));
            QVERIFY(model.url.endsWith(model.fileName) ||
                    model.url.contains(QStringLiteral("_fp32_opset17.onnx")) ||
                    model.url.contains(QStringLiteral("multijpg_fp32_opset17.onnx")));
        } else {
            QVERIFY2(model.url.startsWith(
                         QStringLiteral("https://huggingface.co/buckets/smyhlin/")),
                     qPrintable(model.url));
        }
    }
}

void TestUpscalerCatalog::anUnknownIdentifierResolvesNothing() {
    QVERIFY(!upscalerForId(QString()).has_value());
    QVERIFY(!upscalerForId(QStringLiteral("not-a-model")).has_value());
    QVERIFY(!upscalerForId(QStringLiteral("sha256:00")).has_value());
    QVERIFY(!upscalerForDigest(QString()).has_value());
    QVERIFY(!upscalerForDigest(QStringLiteral("00")).has_value());
}

void TestUpscalerCatalog::onlyThePinnedBytesVerify() {
    // A synthetic graph with the pin rebuilt around those exact bytes: the check
    // is the rule, not the four published files.
    const QByteArray payload = QByteArray("synthetic upscaler bytes for the rule");
    UpscalerModel model;
    model.bytes = payload.size();
    model.sha256 = QString::fromLatin1(
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
    QString reason;
    QVERIFY(verifyUpscalerBytes(model, payload, &reason));
    QVERIFY(reason.isEmpty());
}

void TestUpscalerCatalog::aTruncatedOrForeignDownloadIsRefusedByName() {
    const QByteArray payload = QByteArray("synthetic upscaler bytes for the rule");
    UpscalerModel model;
    model.bytes = payload.size();
    model.sha256 = QString::fromLatin1(
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());

    QString reason;
    QVERIFY(!verifyUpscalerBytes(model, payload.left(payload.size() - 1), &reason));
    QVERIFY2(reason.contains(QStringLiteral("bytes")), qPrintable(reason));

    QByteArray foreign = payload;
    foreign[0] = 'S';
    QVERIFY(!verifyUpscalerBytes(model, foreign, &reason));
    QVERIFY2(reason.contains(QStringLiteral("digest")), qPrintable(reason));
}

void TestUpscalerCatalog::anUpscalerSelectionIsNotTreatedAsAPreset() {
    // A recognized ID reaches runtime availability in the empty isolated store;
    // an unknown ID is refused as an invalid preset.
    const mplayer::native::AnimeJanaiPlan plan = mplayer::native::prepareAnimeJanaiPlan(
        QStringLiteral("upscaler:2xHFA2kCompact-fp32-opset17.onnx"),
        mplayer::native::Backend::TensorRT, {}, {}, {});
    QVERIFY(!plan.available);
    QCOMPARE(plan.reasonKey, QStringLiteral("animejanai.installation.recordMissing"));

    const mplayer::native::AnimeJanaiPlan unknown = mplayer::native::prepareAnimeJanaiPlan(
        QStringLiteral("upscaler:not-a-model"), mplayer::native::Backend::TensorRT, {}, {}, {});
    QVERIFY(!unknown.available);
    QCOMPARE(unknown.reasonKey, QStringLiteral("animejanai.preset.invalid"));
}


namespace {

bool writeModelFile(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

QByteArray readModelFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

UpscalerModel modelForFixture(const QByteArray& bytes, const QString& name) {
    UpscalerModel model;
    model.fileName = name;
    model.bytes = bytes.size();
    model.sha256 = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    model.id = QStringLiteral("sha256:") + model.sha256;
    return model;
}

class ZeroModelSource : public QIODevice {
public:
    explicit ZeroModelSource(qint64 bytes) : total_(bytes) { open(QIODevice::ReadOnly | QIODevice::Unbuffered); }
    bool isSequential() const override { return true; }
    bool atEnd() const override { return read_ == total_; }
    qint64 largestRead = 0;
    qint64 consumed() const { return read_; }
protected:
    qint64 readData(char* output, qint64 requested) override {
        largestRead = qMax(largestRead, requested);
        const qint64 count = qMin(requested, total_ - read_);
        std::memset(output, 0, static_cast<size_t>(count));
        read_ += count;
        return count;
    }
    qint64 writeData(const char*, qint64) override { return -1; }
private:
    qint64 total_;
    qint64 read_ = 0;
};

}  // namespace

void TestUpscalerCatalog::modelPublisherHostsAreExplicitAndHttpsOnly() {
    const QUrl hf(QStringLiteral("https://huggingface.co/owner/repo/resolve/main/model.onnx"));
    for (const QString& host : {QStringLiteral("huggingface.co"), QStringLiteral("us.aws.cdn.hf.co"),
                               QStringLiteral("us-west-2.aws.cdn.hf.co"), QStringLiteral("us.gcp.cdn.hf.co"),
                               QStringLiteral("cdn-lfs-eu-1.hf.co"), QStringLiteral("transfer.xethub-eu.hf.co")}) {
        QVERIFY(modelDownloadUrlAllowed(hf, QUrl(QStringLiteral("https://%1/file?signature=fixture").arg(host))));
    }
    const QUrl github(QStringLiteral("https://raw.githubusercontent.com/owner/repo/commit/model.onnx"));
    QVERIFY(modelDownloadUrlAllowed(github, github));
    QVERIFY(!modelDownloadUrlAllowed(github, hf));
    QVERIFY(!modelDownloadUrlAllowed(hf, github));
    for (const QString& url : {
             QStringLiteral("http://huggingface.co/file"),
             QStringLiteral("https://huggingface.co:444/file"),
             QStringLiteral("https://user@huggingface.co/file"),
             QStringLiteral("https://huggingface.co.evil.example/file"),
             QStringLiteral("https://arbitrary.hf.co/file"),
             QStringLiteral("https://s3.us-east-1.amazonaws.com/file"),
             QStringLiteral("https://127.0.0.1/file"),
             QStringLiteral("https://[::1]/file"),
             QStringLiteral("file:///tmp/file"),
             QStringLiteral("https://huggingface.co/file#fragment")}) {
        QVERIFY2(!modelDownloadUrlAllowed(hf, QUrl(url)), qPrintable(url));
    }
    QVERIFY(!modelDownloadUrlAllowed(QUrl(QStringLiteral("https://other.example/model")), hf));
}

void TestUpscalerCatalog::modelCopyReadsBoundedChunksAndStopsAtThePin() {
    constexpr qint64 expected = 1024 * 1024;
    const QByteArray zeros(64 * 1024, '\0');
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (qint64 done = 0; done < expected; done += zeros.size()) hash.addData(zeros);
    const QString digest = QString::fromLatin1(hash.result().toHex());

    QTemporaryFile staged;
    QVERIFY(staged.open());
    ZeroModelSource valid(expected);
    QString reason;
    QVERIFY2(detail::copyPinnedModel(valid, &staged, expected, digest, &reason), qPrintable(reason));
    QCOMPARE(staged.size(), expected);
    QVERIFY(valid.largestRead <= 64 * 1024);

    QTemporaryFile rejected;
    QVERIFY(rejected.open());
    ZeroModelSource oversized(128 * expected);
    QVERIFY(!detail::copyPinnedModel(oversized, &rejected, expected, digest, &reason));
    QCOMPARE(oversized.consumed(), expected + 1);
    QVERIFY(oversized.largestRead <= 64 * 1024);
    QVERIFY(rejected.size() <= expected);
    QVERIFY(reason.contains(QStringLiteral("size")));
}

void TestUpscalerCatalog::aModelFileIsPublishedWithoutConsumingItsSource() {
    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    const QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-streamed-model.onnx"));
    const QString source = inputs.filePath(QStringLiteral("graph.onnx"));
    const QString target = QDir(customAnimeJanaiModelsDir()).filePath(model.fileName);
    const auto cleanup = qScopeGuard([&] {
        QFile::remove(target + QStringLiteral(".source.json"));
        QFile::remove(target);
    });
    QVERIFY(writeModelFile(source, graph));
    QString reason;
    const QString id = installUpscalerFile(model, source, &reason);
    QVERIFY2(!id.isEmpty(), qPrintable(reason));
    QCOMPARE(readModelFile(target), graph);
    QCOMPARE(readModelFile(source), graph);
    const QByteArray record = readModelFile(target + QStringLiteral(".source.json"));
    QVERIFY(!record.isEmpty());
    QCOMPARE(installUpscalerFile(model, source, &reason), id);
    QCOMPARE(installUpscalerBytes(model, graph, &reason), id);
    QCOMPARE(readModelFile(target + QStringLiteral(".source.json")), record);

    // Neither a different pin under this name nor an invalid integrity record
    // may turn a repeated installation into an overwrite or an implicit repair.
    QByteArray changed = graph;
    changed[changed.size() - 1] ^= 1;
    const UpscalerModel other = modelForFixture(changed, model.fileName);
    QVERIFY(writeModelFile(source, changed));
    QVERIFY(installUpscalerFile(other, source, &reason).isEmpty());
    QCOMPARE(readModelFile(target), graph);
    QCOMPARE(readModelFile(target + QStringLiteral(".source.json")), record);
    QVERIFY(writeModelFile(source, graph));
    QVERIFY(writeModelFile(target + QStringLiteral(".source.json"), QByteArrayLiteral("{}")));
    QVERIFY(installUpscalerFile(model, source, &reason).isEmpty());
    QCOMPARE(readModelFile(target), graph);
    QCOMPARE(readModelFile(target + QStringLiteral(".source.json")), QByteArrayLiteral("{}"));
}

void TestUpscalerCatalog::installedUpscalersDistinguishVerificationCorruptionAndAbsence() {
    const QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-upscaler-verification.onnx"));
    const QString target = QDir(customAnimeJanaiModelsDir()).filePath(model.fileName);
    const QString record = target + QStringLiteral(".source.json");
    const auto cleanup = qScopeGuard([&] {
        QFile::remove(record);
        QFile::remove(target);
    });
    QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
    QString reason;
    const QString id = installUpscalerBytes(model, graph, &reason);
    QVERIFY2(!id.isEmpty(), qPrintable(reason));
    const UpscalerInstallation verified = verifyInstalledUpscaler(model);
    QCOMPARE(verified.state, UpscalerState::Verified);
    QCOMPARE(verified.registeredId, id);
    QVERIFY(!discardInvalidUpscaler(model));
    QCOMPARE(readModelFile(target), graph);

    QByteArray corrupt = graph;
    corrupt[corrupt.size() - 1] ^= 1;
    QVERIFY(writeModelFile(target, corrupt));
    QCOMPARE(QFileInfo(target).size(), model.bytes);
    const UpscalerInstallation badDigest = verifyInstalledUpscaler(model);
    QCOMPARE(badDigest.state, UpscalerState::Invalid);
    QVERIFY2(badDigest.reason.contains(QStringLiteral("digest")), qPrintable(badDigest.reason));

    // A repaired byte stream still cannot satisfy the catalogue without its
    // matching owned registration, and explicitly discarding it recovers cleanly.
    QVERIFY(writeModelFile(target, graph));
    QVERIFY(writeModelFile(record, QByteArrayLiteral("{}")));
    const UpscalerInstallation badRecord = verifyInstalledUpscaler(model);
    QCOMPARE(badRecord.state, UpscalerState::Invalid);
    QVERIFY2(badRecord.reason.contains(QStringLiteral("integrity record")), qPrintable(badRecord.reason));
    QVERIFY2(discardInvalidUpscaler(model, &reason), qPrintable(reason));
    QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
    QVERIFY(!QFileInfo::exists(record));
}

void TestUpscalerCatalog::concurrentAndQueuedRequestsReuseOneUpscalerTransfer() {
    using namespace std::chrono_literals;
    const QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-upscaler-joined.onnx"));
    const QString target = QDir(customAnimeJanaiModelsDir()).filePath(model.fileName);
    const auto cleanup = qScopeGuard([&] {
        QFile::remove(target + QStringLiteral(".source.json"));
        QFile::remove(target);
    });
    QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);

    std::binary_semaphore publisherEntered(0), releasePublisher(0), followerJoined(0);
    std::atomic_int requests{0};
    const detail::UpscalerFetch fetch = [&](const QString& path, const auto&, QString* reason) {
        if (requests.fetch_add(1) != 0) {
            *reason = QStringLiteral("duplicate request");
            return false;
        }
        publisherEntered.release();
        if (!releasePublisher.try_acquire_for(5s)) {
            *reason = QStringLiteral("fixture transfer timed out");
            return false;
        }
        if (writeModelFile(path, graph)) return true;
        *reason = QStringLiteral("cannot write fixture graph");
        return false;
    };

    QString ownerReason, followerReason, queuedReason;
    auto owner = std::async(std::launch::async, [&] {
        return detail::acquireUpscaler(model, {}, &ownerReason, fetch);
    });
    std::future<QString> follower;
    auto unblock = qScopeGuard([&] { releasePublisher.release(); });
    QVERIFY(publisherEntered.try_acquire_for(3s));
    follower = std::async(std::launch::async, [&] {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        const std::function<bool()> expired = [&] { return std::chrono::steady_clock::now() >= deadline; };
        const mikai::backend::WorkCancellationScope scope(expired);
        return detail::acquireUpscaler(model, [&](UpscalerTransferStage stage, qint64, qint64) {
            if (stage == UpscalerTransferStage::Joining) followerJoined.release();
        }, &followerReason, fetch);
    });
    QVERIFY(followerJoined.try_acquire_for(3s));
    releasePublisher.release();
    unblock.dismiss();
    const QString installed = owner.get();
    QVERIFY2(!installed.isEmpty(), qPrintable(ownerReason));
    const QString joined = follower.get();
    QVERIFY2(joined == installed, qPrintable(followerReason));

    // The queued caller first saw an absent store, but the other surface
    // finished before its worker reached this model.
    QCOMPARE(detail::acquireUpscaler(model, {}, &queuedReason, fetch), installed);
    QCOMPARE(requests.load(), 1);
    QCOMPARE(readModelFile(target), graph);
}

void TestUpscalerCatalog::upscalerCancellationBelongsToEachSubscriber_data() {
    QTest::addColumn<bool>("cancelStarter");
    QTest::addColumn<bool>("cancelJoiner");
    QTest::newRow("upscalers-started-first") << true << false;
    QTest::newRow("components-started-first") << false << true;
    QTest::newRow("both-cancelled") << true << true;
}

void TestUpscalerCatalog::upscalerCancellationBelongsToEachSubscriber() {
    using mikai::backend::WorkCancellationScope;
    using namespace std::chrono_literals;
    QFETCH(bool, cancelStarter);
    QFETCH(bool, cancelJoiner);

    const QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-upscaler-cancelled.onnx"));
    QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
    const QDir store(customAnimeJanaiModelsDir());
    const QString target = store.filePath(model.fileName);
    const auto cleanup = qScopeGuard([&] {
        QFile::remove(target + QStringLiteral(".source.json"));
        QFile::remove(target);
    });

    std::atomic_bool starterCancelled{false}, joinerCancelled{false}, publisherInterrupted{false};
    std::atomic_int requests{0};
    std::binary_semaphore publisherStaged(0), joinerJoined(0), releasePublisher(0);
    QString stagedPath;
    const detail::UpscalerFetch fetch = [&](const QString& path, const auto&, QString* reason) {
        if (requests.fetch_add(1) != 0) {
            *reason = QStringLiteral("duplicate publisher request");
            return false;
        }
        if (!writeModelFile(path, graph.left(graph.size() / 2))) {
            *reason = QStringLiteral("cannot stage partial fixture graph");
            return false;
        }
        stagedPath = path;
        publisherStaged.release();
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        while (!releasePublisher.try_acquire_for(10ms)) {
            if (WorkCancellationScope::cancellationRequested()) {
                publisherInterrupted.store(true);
                *reason = QStringLiteral("fixture publisher interrupted");
                return false;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                *reason = QStringLiteral("fixture publisher timed out");
                return false;
            }
        }
        if (writeModelFile(path, graph)) return true;
        *reason = QStringLiteral("cannot finish fixture graph");
        return false;
    };

    const auto acquire = [&](const std::atomic_bool& flag, const UpscalerProgress& progress) {
        const auto deadline = std::chrono::steady_clock::now() + 8s;
        const std::function<bool()> expired = [&] { return std::chrono::steady_clock::now() >= deadline; };
        const WorkCancellationScope timeout(expired);
        const WorkCancellationScope scope(&flag);
        QString reason;
        const QString id = detail::acquireUpscaler(model, progress, &reason, fetch);
        return std::pair{id, reason};
    };
    auto starter = std::async(std::launch::async, [&] { return acquire(starterCancelled, {}); });
    std::future<std::pair<QString, QString>> joiner;
    auto unblock = qScopeGuard([&] { releasePublisher.release(); });
    QVERIFY(publisherStaged.try_acquire_for(3s));
    QVERIFY(QFileInfo::exists(stagedPath));
    joiner = std::async(std::launch::async, [&] {
        return acquire(joinerCancelled, [&](UpscalerTransferStage stage, qint64, qint64) {
            if (stage == UpscalerTransferStage::Joining) joinerJoined.release();
        });
    });
    QVERIFY(joinerJoined.try_acquire_for(3s));

    starterCancelled.store(cancelStarter);
    joinerCancelled.store(cancelJoiner);
    if (cancelStarter) {
        QVERIFY(starter.wait_for(3s) == std::future_status::ready);
        const auto [id, reason] = starter.get();
        QVERIFY(id.isEmpty());
        QVERIFY(!reason.isEmpty());
    }
    if (cancelJoiner) {
        QVERIFY(joiner.wait_for(3s) == std::future_status::ready);
        const auto [id, reason] = joiner.get();
        QVERIFY(id.isEmpty());
        QVERIFY(!reason.isEmpty());
    }

    if (cancelStarter && cancelJoiner) {
        QVERIFY(publisherInterrupted.load());
        QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
        QVERIFY(!QFileInfo::exists(QFileInfo(stagedPath).absolutePath()));
        QVERIFY(store.entryList({QStringLiteral(".%1.part-*").arg(model.fileName)},
                                QDir::Files | QDir::Hidden).isEmpty());
    } else {
        auto& survivor = cancelStarter ? joiner : starter;
        QVERIFY(survivor.wait_for(0s) == std::future_status::timeout);
        QCOMPARE(verifyInstalledUpscaler(model).state, UpscalerState::Absent);
        unblock.dismiss();
        releasePublisher.release();
        const auto [id, reason] = survivor.get();
        QVERIFY2(!id.isEmpty(), qPrintable(reason));
        QCOMPARE(verifyInstalledUpscaler(model).registeredId, id);
        QCOMPARE(readModelFile(target), graph);
        QVERIFY(!publisherInterrupted.load());
    }
    QCOMPARE(requests.load(), 1);

    if (cancelStarter && cancelJoiner) {
        QString reason;
        const QString retry = detail::acquireUpscaler(
            model, {}, &reason, [&](const QString& path, const auto&, QString*) {
                requests.fetch_add(1);
                return writeModelFile(path, graph);
            });
        QVERIFY2(!retry.isEmpty(), qPrintable(reason));
        QCOMPARE(verifyInstalledUpscaler(model).registeredId, retry);
        QCOMPARE(requests.load(), 2);
    }
}

void TestUpscalerCatalog::invalidModelFilesLeaveNoPublishedGraphOrPartial() {
    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    const QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-invalid-streamed-model.onnx"));
    const QString target = QDir(customAnimeJanaiModelsDir()).filePath(model.fileName);
    const QString source = inputs.filePath(QStringLiteral("graph.onnx"));
    const QStringList before = QDir(customAnimeJanaiModelsDir()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    QByteArray wrong = graph;
    wrong[0] ^= 1;
    for (const QByteArray& invalid : {graph.left(graph.size() - 1), graph + 'x', wrong}) {
        QVERIFY(writeModelFile(source, invalid));
        QString reason;
        QVERIFY(installUpscalerFile(model, source, &reason).isEmpty());
        QVERIFY(!reason.isEmpty());
        QCOMPARE(readModelFile(source), invalid);
        QVERIFY(!QFileInfo::exists(target));
        QVERIFY(!QFileInfo::exists(target + QStringLiteral(".source.json")));
    }
    const QByteArray malformed(2048, '\0');
    QVERIFY(writeModelFile(source, malformed));
    QString reason;
    QVERIFY(installUpscalerFile(modelForFixture(malformed, model.fileName), source, &reason).isEmpty());
    QVERIFY(!QFileInfo::exists(target));
    QCOMPARE(QDir(customAnimeJanaiModelsDir()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), before);

    UpscalerModel escaping = model;
    escaping.fileName = QStringLiteral("../escaped.onnx");
    QVERIFY(writeModelFile(source, graph));
    QVERIFY(installUpscalerFile(escaping, source, &reason).isEmpty());
    QVERIFY(!QFileInfo::exists(QDir(customAnimeJanaiModelsDir()).filePath(escaping.fileName)));
}

void TestUpscalerCatalog::cancellingWhileStagingAModelRemovesOnlyTheNewCopy() {
    QTemporaryDir inputs;
    QVERIFY(inputs.isValid());
    QByteArray graph = mikai::tests::fixtures::makeTestIdentityOnnxGraph();
    mikai::tests::fixtures::detail::appendBytes(graph, 3, QByteArray(2 * 1024 * 1024, 'x'));
    const UpscalerModel model = modelForFixture(graph, QStringLiteral("audit-cancelled-streamed-model.onnx"));
    const QString source = inputs.filePath(QStringLiteral("graph.onnx"));
    QVERIFY(writeModelFile(source, graph));
    const QDir owned(customAnimeJanaiModelsDir());
    const QStringList before = owned.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    QTemporaryDir stagingOwner;
    QVERIFY(stagingOwner.isValid());
    QString reason;
    {
        QFile input(source);
        QVERIFY(input.open(QIODevice::ReadOnly));
        QTemporaryFile staged(stagingOwner.filePath(QStringLiteral("model-part-XXXXXX")));
        QVERIFY(staged.open());
        const QString partial = staged.fileName();
        const std::function<bool()> cancelAfterStagingWrite = [&] { return staged.size() > 0; };
        const mikai::backend::WorkCancellationScope scope(cancelAfterStagingWrite);
        QVERIFY(!detail::copyPinnedModel(input, &staged, model.bytes, model.sha256, &reason));
        QVERIFY(staged.size() > 0);
        QVERIFY(staged.size() <= 64 * 1024);
        QVERIFY(QFileInfo::exists(partial));
        QVERIFY2(reason.contains(QStringLiteral("cancelled")), qPrintable(reason));
    }
    QVERIFY(QDir(stagingOwner.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    // The public file entry point observes the same work scope before touching
    // an installed graph; the mid-copy case above checks the shared primitive
    // without assuming that the OS exposes an unnamed temporary file in QDir.
    std::atomic_bool cancelled{true};
    {
        const mikai::backend::WorkCancellationScope scope(&cancelled);
        QVERIFY(installUpscalerFile(model, source, &reason).isEmpty());
    }
    QVERIFY(!QFileInfo::exists(owned.filePath(model.fileName)));
    QCOMPARE(readModelFile(source), graph);
    QCOMPARE(owned.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), before);
}

void TestUpscalerCatalog::spatialFilePublicationRejectsWrongPinsAndCancellation() {
    QTemporaryDir owned;
    QTemporaryDir inputs;
    QVERIFY(owned.isValid());
    QVERIFY(inputs.isValid());
    const SpatialAsset asset = spatialAssetCatalog().first();
    const QString source = inputs.filePath(QStringLiteral("graph.onnx"));
    SpatialAssetStore store(owned.path());
    QVERIFY(writeModelFile(source, QByteArrayLiteral("truncated")));
    QVERIFY(!store.publishFile(asset, source).ok);
    QVERIFY(QDir(owned.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(asset.bytes));  // Exact length is not identity.
    }
    QVERIFY(!store.publishFile(asset, source).ok);
    QVERIFY(QDir(owned.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    std::atomic_bool cancelled{true};
    {
        const mikai::backend::WorkCancellationScope scope(&cancelled);
        const auto result = publishSpatialAssetFile(asset, source, owned.path());
        QVERIFY(!result.ok);
        QVERIFY(result.reason.contains(QStringLiteral("cancelled")));
    }
    QVERIFY(QFileInfo::exists(source));
    QVERIFY(QDir(owned.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}
