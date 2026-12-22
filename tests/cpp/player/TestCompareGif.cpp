#include "TestCompareGif.hpp"
#include "CompareExportDialog.hpp"
#include "CompareGif.hpp"

#include <QComboBox>
#include <QFile>
#include <QImageReader>
#include <QLabel>
#include <QPointer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <array>

using mplayer::shell::saveComparisonGif;

void TestCompareGif::exportAlternatesBothImagesWithTimingAndInfiniteLoop() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("comparison.gif"));
    QImage a(511, 257, QImage::Format_RGB32);
    QImage b(a.size(), a.format());
    uint32_t random = 12345;
    for (int y = 0; y < a.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(a.scanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            random = random * 1664525u + 1013904223u;
            row[x] = qRgb(random >> 24, (random >> 16) & 255, (random >> 8) & 255);
        }
    }
    b.fill(Qt::blue);
    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY2(saveComparisonGif(path, a, b, 333, cancelled, &error), qPrintable(error));
    QImageReader reader(path);
    QVERIFY(reader.supportsAnimation());
    QCOMPARE(reader.imageCount(), 2);
    const QImage decoded = reader.read();
    QVERIFY2(!decoded.isNull(), qPrintable(reader.errorString()));
    QCOMPARE(reader.nextImageDelay(), 330);
    QCOMPARE(reader.loopCount(), -1);
    for (const QPoint sample : {QPoint(0, 0), QPoint(255, 128), QPoint(510, 256)}) {
        const QColor source = a.pixelColor(sample);
        const QColor actual = decoded.pixelColor(sample);
        QVERIFY(std::abs(source.red() - actual.red()) <= 36);
        QVERIFY(std::abs(source.green() - actual.green()) <= 36);
        QVERIFY(std::abs(source.blue() - actual.blue()) <= 84);
    }
    const QImage second = reader.read();
    QCOMPARE(second.size(), b.size());
    QCOMPARE(second.pixelColor(255, 128), QColor(Qt::blue));
    QCOMPARE(reader.nextImageDelay(), 330);
    QVERIFY(!reader.canRead());
}

void TestCompareGif::adaptivePalettePreservesSourceColorsAndFrameDifferences() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("adaptive.gif"));
    const std::array<QRgb, 10> colors = {
        qRgb(17, 52, 86), qRgb(211, 74, 119), qRgb(39, 181, 143), qRgb(232, 167, 43),
        qRgb(91, 36, 207), qRgb(18, 203, 226), qRgb(193, 119, 28), qRgb(74, 149, 31),
        qRgb(226, 41, 55), qRgb(33, 96, 173)};
    QImage a(200, 100, QImage::Format_RGB32);
    QImage b(a.size(), a.format());
    for (int y = 0; y < a.height(); ++y) {
        auto* rowA = reinterpret_cast<QRgb*>(a.scanLine(y));
        auto* rowB = reinterpret_cast<QRgb*>(b.scanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const size_t band = static_cast<size_t>(x / 20);
            rowA[x] = colors[band];
            rowB[x] = colors[(band + 3) % colors.size()];
        }
    }

    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY2(saveComparisonGif(path, a, b, 400, cancelled, &error), qPrintable(error));
    QImageReader reader(path);
    const QImage first = reader.read();
    QVERIFY2(!first.isNull(), qPrintable(reader.errorString()));
    for (int band = 0; band < static_cast<int>(colors.size()); ++band) {
        QCOMPARE(first.pixel(band * 20 + 10, 50), colors[band]);
    }
    const QImage second = reader.read();
    QVERIFY(!second.isNull());
    for (int band = 0; band < static_cast<int>(colors.size()); ++band) {
        QCOMPARE(second.pixel(band * 20 + 10, 50), colors[(band + 3) % colors.size()]);
    }
}

void TestCompareGif::differentlySizedImagesShareOneCanvasWithoutCropping() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("comparison.gif"));
    QImage a(40, 20, QImage::Format_RGB32);
    QImage b(80, 80, QImage::Format_RGB32);
    a.fill(Qt::red);
    b.fill(Qt::green);
    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY2(saveComparisonGif(path, a, b, 1000, cancelled, &error), qPrintable(error));
    QImageReader reader(path);
    const QImage first = reader.read();
    QCOMPARE(first.size(), QSize(80, 80));
    QCOMPARE(first.pixelColor(40, 40), QColor(Qt::red));
    QCOMPARE(first.pixelColor(40, 5), QColor(Qt::black));
    const QImage second = reader.read();
    QCOMPARE(second.size(), first.size());
    QCOMPARE(second.pixelColor(40, 5), QColor(Qt::green));
}

void TestCompareGif::cancellationPreservesExistingDestination() {
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("comparison.gif"));
    QFile existing(path);
    QVERIFY(existing.open(QIODevice::WriteOnly));
    const QByteArray original("previous export");
    QCOMPARE(existing.write(original), original.size());
    existing.close();
    QImage image(64, 64, QImage::Format_RGB32);
    image.fill(Qt::red);
    std::atomic_bool cancelled{true};
    QString error;
    QVERIFY(!saveComparisonGif(path, image, image, 500, cancelled, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), original);
}

void TestCompareGif::invalidDestinationReportsFailure() {
    QTemporaryDir directory;
    QImage image(32, 32, QImage::Format_RGB32);
    image.fill(Qt::red);
    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY(!saveComparisonGif(directory.path(), image, image, 500, cancelled, &error));
    QVERIFY(!error.isEmpty());
}

void TestCompareGif::backgroundExportLetsGuiTimersRun() {
    QTemporaryDir directory;
    QImage image(4096, 2160, QImage::Format_RGB32);
    image.fill(Qt::red);
    QPointer<mplayer::shell::CompareGifExport> job = new mplayer::shell::CompareGifExport();
    QSignalSpy done(job, &mplayer::shell::CompareGifExport::finished);
    bool guiServiced = false;
    QTimer::singleShot(0, this, [&] {
        guiServiced = true;
        if (job) job->cancel();
    });
    job->start(directory.filePath(QStringLiteral("comparison.gif")), image, image, 1000);
    QVERIFY(!guiServiced);
    QTRY_VERIFY_WITH_TIMEOUT(guiServiced && !done.isEmpty(), 10000);
    QVERIFY(!done.first().at(0).toBool());
    QVERIFY(!QFile::exists(directory.filePath(QStringLiteral("comparison.gif"))));
}

void TestCompareGif::sameBinLowColorPairPreservesExactColorsWithoutFlicker() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("same-bin.gif"));
    QImage a(160, 80, QImage::Format_RGB32);
    a.fill(qRgb(128, 128, 128));
    QImage b = a.copy();
    for (int y = 0; y < b.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(b.scanLine(y));
        for (int x = b.width() / 2; x < b.width(); ++x) row[x] = qRgb(135, 135, 135);
    }
    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY2(saveComparisonGif(path, a, b, 500, cancelled, &error), qPrintable(error));

    QImageReader reader(path);
    const QImage f0 = reader.read();
    const QImage f1 = reader.read();
    QVERIFY(!f0.isNull() && !f1.isNull());
    // Unchanged left half stays exact 128 -> 128 (zero flicker)
    QCOMPARE(f0.pixel(40, 40), qRgb(128, 128, 128));
    QCOMPARE(f1.pixel(40, 40), qRgb(128, 128, 128));
    // Changed right half preserves exact 128 -> 135 (change not collapsed into bin mean)
    QCOMPARE(f0.pixel(120, 40), qRgb(128, 128, 128));
    QCOMPARE(f1.pixel(120, 40), qRgb(135, 135, 135));
}

void TestCompareGif::nearestNeighborExportPreservesSharpStripes() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("nearest.gif"));
    QImage a(12, 8, QImage::Format_RGB32);
    for (int y = 0; y < a.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(a.scanLine(y));
        for (int x = 0; x < a.width(); ++x) row[x] = (x & 1) ? qRgb(255, 255, 255) : qRgb(0, 0, 0);
    }
    QImage b(48, 32, QImage::Format_RGB32);
    b.fill(qRgb(0, 0, 0));
    std::atomic_bool cancelled{false};
    QString error;
    QVERIFY2(saveComparisonGif(path, a, b, 200, cancelled, &error, {}, /*smooth=*/false), qPrintable(error));

    QImageReader reader(path);
    const QImage f0 = reader.read();
    QCOMPARE(f0.size(), QSize(48, 32));
    for (int x = 4; x < 44; ++x) {
        const int level = qRed(f0.pixel(x, 16));
        QVERIFY2(level == 0 || level == 255,
                 qPrintable(QStringLiteral("unexpected interpolated level %1 at x=%2").arg(level).arg(x)));
    }
}

void TestCompareGif::exportDialogDisclosesGifCentisecondRounding() {
    mplayer::shell::CompareExportDialog dialog28(nullptr, {}, 28);
    auto* note28 = dialog28.findChild<QLabel*>(QStringLiteral("compareExportCadenceNote"));
    QVERIFY(note28 != nullptr);
    QVERIFY(!note28->text().isEmpty());
    QVERIFY(note28->text().contains(QStringLiteral("40 ms")));

    auto* combo28 = dialog28.findChild<QComboBox*>(QStringLiteral("compareExportFormat"));
    QVERIFY(combo28 != nullptr);
    const int webpIdx = combo28->findData(static_cast<int>(mplayer::shell::CompareExportFormat::AnimatedWebP));
    QVERIFY(webpIdx >= 0);
    combo28->setCurrentIndex(webpIdx);
    QVERIFY(note28->text().isEmpty());

    mplayer::shell::CompareExportDialog dialog29(nullptr, {}, 29);
    auto* note29 = dialog29.findChild<QLabel*>(QStringLiteral("compareExportCadenceNote"));
    QVERIFY(note29 != nullptr);
    QVERIFY(note29->text().contains(QStringLiteral("30 ms")));

    mplayer::shell::CompareExportDialog dialog25(nullptr, {}, 25);
    auto* note25 = dialog25.findChild<QLabel*>(QStringLiteral("compareExportCadenceNote"));
    QVERIFY(note25 != nullptr);
    QVERIFY(note25->text().isEmpty());
}
