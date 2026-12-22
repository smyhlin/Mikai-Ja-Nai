#include "TestComparePipeline.hpp"

#include "native/components/AnimeJanaiBuildLog.hpp"
#include "native/components/NativePipelineSpec.hpp"
#include "player/compare/CompareCanvas.hpp"
#include "player/compare/CompareGrid.hpp"
#include "player/compare/ComparePane.hpp"
#include "player/compare/PictureMetrics.hpp"
#include "player/compare/CompareWindow.hpp"
#include "player/quick/PlayerController.hpp"
#include "player/quick/PlayerWindow.hpp"
#include "player/quick/ClipWindow.hpp"
#include "player/shell/MediaInformationDialog.hpp"
#include "../QuickPlayerTestSupport.hpp"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QToolButton>
#include <QWheelEvent>

#include <cmath>
#include <memory>

namespace {

/// A picture with real structure: horizontal bars plus a checkerboard, so its
/// laplacian energy is far above the flat-frame refusal.
QImage texturedFrame(int width = 64, int height = 48) {
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int bar = (y / 4) % 2 == 0 ? 200 : 40;
            const int checker = ((x / 4) + (y / 4)) % 2 == 0 ? 30 : -30;
            const int value = qBound(0, bar + checker, 255);
            image.setPixel(x, y, qRgb(value, value, value));
        }
    }
    return image;
}

QImage flatFrame(int width = 64, int height = 48) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(qRgb(16, 16, 16));
    return image;
}

mplayer::native::AnimeJanaiPlanStage ajiStage(const QString& label, int scale) {
    mplayer::native::AnimeJanaiPlanStage stage;
    stage.kind = mplayer::native::AnimeJanaiPlanStage::Kind::Aji;
    stage.filterLabel = label;
    stage.filterSpec = QByteArrayLiteral("@mikai_aji:conf=example.ini:slot=2001");
    stage.scaleFactor = scale;
    return stage;
}

}  // namespace

void TestComparePipeline::metricsMeasureLevelsAndRefuseMismatchedGeometry() {
    const QImage reference = texturedFrame();
    QVERIFY(mplayer::shell::meanDifference(reference, reference) == 0.0);

    QImage shifted = reference;
    for (int y = 0; y < shifted.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(shifted.scanLine(y));
        for (int x = 0; x < shifted.width(); ++x) {
            const int value = qRed(row[x]);
            row[x] = qRgb(qMin(255, value + 8), qMin(255, value + 8), qMin(255, value + 8));
        }
    }
    const double difference = mplayer::shell::meanDifference(reference, shifted);
    QVERIFY(difference > 1.0);
    QVERIFY(difference < 9.0);

    // Different geometry is not "no difference": it is not comparable at all.
    QVERIFY(mplayer::shell::meanDifference(reference, texturedFrame(32, 24)) < 0.0);
}

void TestComparePipeline::metricsSeparateATexturedFrameFromAFlatOne() {
    const double textured = mplayer::shell::edgeEnergy(texturedFrame());
    const double flat = mplayer::shell::referenceDetail(flatFrame());
    QVERIFY(textured > 5.0);
    QVERIFY(flat < mplayer::shell::kMinimumReferenceDetail);
}

void TestComparePipeline::verdictAcceptsAModelEffectAndRejectsAColourShift() {
    const QImage reference = texturedFrame();
    QImage model = reference;
    for (int y = 0; y < model.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(model.scanLine(y));
        for (int x = 0; x < model.width(); ++x) {
            const int value = qRed(row[x]);
            row[x] = qRgb(qMin(255, value + 6), qMin(255, value + 6), qMin(255, value + 6));
        }
    }
    const mplayer::shell::EffectVerdict accepted =
        mplayer::shell::judgeEffect(reference, model);
    QCOMPARE(accepted.kind, mplayer::shell::EffectVerdict::Kind::Ok);

    // An NV12 round trip plus one resample moves the picture by hundredths.
    const mplayer::shell::EffectVerdict refused =
        mplayer::shell::judgeEffect(reference, reference);
    QCOMPARE(refused.kind, mplayer::shell::EffectVerdict::Kind::NoEffect);
}

void TestComparePipeline::verdictRefusesAFlatReferenceFrame() {
    const QImage flat = flatFrame();
    const mplayer::shell::EffectVerdict verdict = mplayer::shell::judgeEffect(flat, flat);
    QCOMPARE(verdict.kind, mplayer::shell::EffectVerdict::Kind::FlatFrame);

    const mplayer::shell::EffectVerdict mismatch =
        mplayer::shell::judgeEffect(texturedFrame(), texturedFrame(32, 24));
    QCOMPARE(mismatch.kind, mplayer::shell::EffectVerdict::Kind::GeometryMismatch);
}

void TestComparePipeline::verdictRefusesABlankModelAndADitheredCard() {
    // A model that emits pure black must never pass, however far it differs.
    const QImage reference = texturedFrame();
    QImage black = flatFrame();
    black.fill(qRgb(0, 0, 0));
    QCOMPARE(mplayer::shell::judgeEffect(reference, black).kind,
             mplayer::shell::EffectVerdict::Kind::BlankModel);

    // A black card with about one level of dither has laplacian energy above the
    // edge floor, so the range - not the edges - is what refuses it.
    QImage dithered = flatFrame();
    for (int y = 0; y < dithered.height(); ++y) {
        for (int x = 0; x < dithered.width(); ++x) {
            const int value = ((x + y) % 3 == 0) ? 17 : 16;
            dithered.setPixel(x, y, qRgb(value, value, value));
        }
    }
    // Dither raises the laplacian above the detail floor; the range is what refuses it.
    QVERIFY(mplayer::shell::referenceDetail(dithered) > mplayer::shell::kMinimumReferenceDetail);
    QCOMPARE(mplayer::shell::judgeEffect(dithered, dithered).kind,
             mplayer::shell::EffectVerdict::Kind::FlatFrame);
}

void TestComparePipeline::detailMeasureSurvivesAUpscaledCanvas() {
    // A 4x canvas halves the per-pixel gradient of the same picture. The gate
    // must see the picture, not the canvas, or every 4x model is refused.
    const QImage source = texturedFrame(320, 240);
    QImage upscaled = source.scaled(1280, 960, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QVERIFY(mplayer::shell::edgeEnergy(source) > mplayer::shell::edgeEnergy(upscaled));
    QVERIFY(mplayer::shell::referenceDetail(source) > mplayer::shell::kMinimumReferenceDetail);
    QVERIFY(mplayer::shell::referenceDetail(upscaled) >
            mplayer::shell::kMinimumReferenceDetail);
    // A flat card stays flat at any canvas size.
    QCOMPARE(mplayer::shell::judgeEffect(upscaled, upscaled).kind,
             mplayer::shell::EffectVerdict::Kind::NoEffect);
    QImage flatLarge = flatFrame(1280, 960);
    QCOMPARE(mplayer::shell::judgeEffect(flatLarge, flatLarge).kind,
             mplayer::shell::EffectVerdict::Kind::FlatFrame);
}

void TestComparePipeline::configuredSlotParsesGeometryAndDepth() {
    const auto parsed = mplayer::native::parseAnimeJanaiConfiguredSlot(
        QStringLiteral("Configured slot 2001: 480x360 -> 960x720 (depth 3)"));
    QVERIFY(parsed.has_value());
    QCOMPARE(parsed->slot, 2001);
    QCOMPARE(parsed->input, QSize(480, 360));
    QCOMPARE(parsed->output, QSize(960, 720));
    QVERIFY(parsed->depth.has_value());
    QCOMPARE(parsed->depth.value_or(0), 3);

    QVERIFY(!mplayer::native::parseAnimeJanaiConfiguredSlot(
                 QStringLiteral("VO: [libmpv] 960x720 nv12"))
                 .has_value());
}

void TestComparePipeline::configuredSlotAcceptsAMissingDepthSuffix() {
    const auto parsed = mplayer::native::parseAnimeJanaiConfiguredSlot(
        QStringLiteral("[animejanai] Configured slot 1: 1920x1080 -> 1920x1080"));
    QVERIFY(parsed.has_value());
    QCOMPARE(parsed->slot, 1);
    QCOMPARE(parsed->output, QSize(1920, 1080));
    QVERIFY(!parsed->depth.has_value());
}

void TestComparePipeline::pipelineSpecMatchesThePlayersDecoderAndFilter() {
    mplayer::native::AnimeJanaiPlan plan;
    plan.enabled = true;
    plan.requiresAji = true;
    plan.backend = mplayer::native::Backend::TensorRTRTX;
    plan.filterSpec = QByteArrayLiteral("@mikai_aji:conf=example.ini:slot=2001");
    plan.stages.append(ajiStage(QStringLiteral("mikai_aji"), 2));

    const mplayer::native::NativePipelineSpec spec =
        mplayer::native::nativePipelineFor(plan, QSize(480, 360));
    // The player attaches this string verbatim and decodes through nvdec; a
    // comparison that builds its own variant measures a different program.
    QCOMPARE(spec.hwdec, QStringLiteral("nvdec"));
    QCOMPARE(spec.vf, QString::fromUtf8(plan.filterSpec));
    QCOMPARE(spec.ajiLabels, QStringList{QStringLiteral("mikai_aji")});
    QCOMPARE(spec.expectedOutput, QSize(960, 720));

    mplayer::native::AnimeJanaiPlan directMl = plan;
    directMl.backend = mplayer::native::Backend::DirectML;
    // The pinned mpv/FFmpeg decoder method is d3d11va; d3d11 is a pixel
    // format name and cannot select the DirectML hardware decoder.
    QCOMPARE(mplayer::native::nativePipelineFor(directMl, QSize(480, 360)).hwdec,
             QStringLiteral("d3d11va"));
}

void TestComparePipeline::pipelineSpecIsEmptyForADisabledPlan() {
    mplayer::native::AnimeJanaiPlan plan;
    plan.enabled = false;
    const mplayer::native::NativePipelineSpec spec =
        mplayer::native::nativePipelineFor(plan, QSize(480, 360));
    QVERIFY(spec.hwdec.isEmpty());
    QVERIFY(spec.vf.isEmpty());
    QVERIFY(spec.ajiLabels.isEmpty());
}

void TestComparePipeline::decoderVerdictRequiresADeviceFramesDecoder() {
    using mplayer::native::Backend;
    using mplayer::native::decoderFeedsNativeBackend;
    QVERIFY(decoderFeedsNativeBackend(QStringLiteral("nvdec"), Backend::TensorRT));
    QVERIFY(decoderFeedsNativeBackend(QStringLiteral("nvdec"), Backend::TensorRTRTX));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("nvdec-copy"), Backend::TensorRT));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("no"), Backend::TensorRT));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("auto-safe"), Backend::TensorRT));
    QVERIFY(decoderFeedsNativeBackend(QStringLiteral("d3d11va"), Backend::DirectML));
    // Preserve compatibility with previously recorded frame-format statuses.
    QVERIFY(decoderFeedsNativeBackend(QStringLiteral("d3d11"), Backend::DirectML));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("d3d11va-copy"), Backend::DirectML));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("d3d11-copy"), Backend::DirectML));
    QVERIFY(!decoderFeedsNativeBackend(QStringLiteral("nvdec"), Backend::DirectML));
}

void TestComparePipeline::spacePeekEndsOnReleaseDeactivateAndHide() {
    using namespace mplayer::shell;
    CompareWindow window(nullptr, QStringLiteral("off"));
    auto* canvas = window.findChild<CompareCanvas*>();
    auto* modeBox = window.findChild<QComboBox*>(QStringLiteral("compareMode"));
    QVERIFY(canvas && modeBox);
    const int splitMode = modeBox->findData(QString::fromLatin1(modeKey(CompareMode::SplitV)));
    QVERIFY(splitMode >= 0);
    modeBox->setCurrentIndex(splitMode);
    window.show();
    QCoreApplication::processEvents();

    QImage a(200, 160, QImage::Format_RGB32);
    QImage b(a.size(), a.format());
    QImage originalFrame(a.size(), a.format());
    a.fill(Qt::red);
    b.fill(Qt::blue);
    originalFrame.fill(Qt::green);
    // Publish controlled pictures without a playback session. The window still
    // receives the real key and lifecycle events.
    canvas->setMode(CompareMode::SplitV);
    canvas->setOriginalImage(originalFrame);
    canvas->setSideImages(a, b, {});
    canvas->setSplit(0.35);
    QWidget* viewport = canvas->viewport();
    const QPoint anchor = canvas->mapFromScene(QPointF(80, 60));
    QWheelEvent wheel(anchor, viewport->mapToGlobal(anchor), {}, QPoint(0, 240),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &wheel);
    const Camera original = canvas->camera();
    const QTransform transform = canvas->transform();
    QVERIFY(original.zoom > original.fitZoom);
    QVERIFY(original.panX != 0.0 && original.panY != 0.0);

    const auto pixel = [&] {
        int x = 0;
        int y = 0;
        uchar blue = 0;
        uchar green = 0;
        uchar red = 0;
        QRgb rgb = 0;
        canvas->pixelAt(canvas->mapFromScene(QPointF(150, 70)), x, y, blue, green, red, &rgb);
        return rgb;
    };
    const auto verifySplit = [&] {
        QCOMPARE(pixel(), qRgb(0, 0, 255));
        QCOMPARE(modeBox->currentIndex(), splitMode);
        QCOMPARE(canvas->mode(), CompareMode::SplitV);
        QCOMPARE(canvas->camera().split, original.split);
        QCOMPARE(canvas->transform(), transform);
    };

    verifySplit();
    QTest::keyPress(&window, Qt::Key_Space);
    QCOMPARE(pixel(), qRgb(0, 255, 0));
    QTest::keyRelease(&window, Qt::Key_Space);
    verifySplit();

    QTest::keyPress(&window, Qt::Key_Space);
    QCOMPARE(pixel(), qRgb(0, 255, 0));
    QEvent deactivate(QEvent::WindowDeactivate);
    QApplication::sendEvent(&window, &deactivate);
    QWidget otherWindow;
    QTest::keyRelease(&otherWindow, Qt::Key_Space);
    QEvent activate(QEvent::WindowActivate);
    QApplication::sendEvent(&window, &activate);
    verifySplit();

    QTest::keyPress(&window, Qt::Key_Space);
    QCOMPARE(pixel(), qRgb(0, 255, 0));
    window.hide();
    window.show();
    canvas->setOriginalImage(originalFrame);
    canvas->setSideImages(a, b, {});
    verifySplit();

    const QPoint seam = canvas->mapFromScene(QPointF(70, 70));
    const QPoint moved = canvas->mapFromScene(QPointF(125, 70));
    QTest::mousePress(viewport, Qt::LeftButton, Qt::NoModifier, seam);
    QMouseEvent drag(QEvent::MouseMove, moved, viewport->mapToGlobal(moved),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &drag);
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::NoModifier, moved);
    QVERIFY(std::abs(canvas->camera().split - 0.625) < 0.01);
    QCOMPARE(canvas->transform(), transform);

    // Closed-selector arrow-key navigation must keep focus on Mode and Filter
    // so keyboard users can scan adjacent modes without re-tabbing (#520).
    const int sideMode = modeBox->findData(QStringLiteral("side_by_side"));
    QVERIFY(sideMode >= 0);
    window.activateWindow();
    modeBox->setFocus();
    modeBox->setCurrentIndex(sideMode);
    QCOMPARE(window.focusWidget(), modeBox);
    QTest::keyClick(modeBox, Qt::Key_Down);
    QCOMPARE(window.focusWidget(), modeBox);
    const int afterFirstDown = modeBox->currentIndex();
    QVERIFY(afterFirstDown != sideMode);
    QTest::keyClick(modeBox, Qt::Key_Down);
    QCOMPARE(window.focusWidget(), modeBox);
    QVERIFY(modeBox->currentIndex() != afterFirstDown);
    if (auto* filterBox = window.findChild<QComboBox*>(QStringLiteral("compareFilterBox"))) {
        filterBox->setFocus();
        const int beforeFilter = filterBox->currentIndex();
        QTest::keyClick(filterBox, beforeFilter == 0 ? Qt::Key_Down : Qt::Key_Up);
        QCOMPARE(window.focusWidget(), filterBox);
    }

    // Switching to Horizontal split via modeBox_ must return focus off the
    // combobox so Space triggers Original peek instead of reopening the popup.
    const int splitHMode = modeBox->findData(QStringLiteral("split_h"));
    QVERIFY(splitHMode >= 0);
    modeBox->setFocus();
    modeBox->setCurrentIndex(splitHMode);
    QMetaObject::invokeMethod(modeBox, "activated", Q_ARG(int, splitHMode));
    QVERIFY(QApplication::focusWidget() != modeBox);
    canvas->setMode(CompareMode::SplitH);
    canvas->setOriginalImage(originalFrame);
    canvas->setSideImages(a, b, {});
    const auto splitHPixel = [&] {
        int x = 0, y = 0;
        uchar blue = 0, green = 0, red = 0;
        QRgb rgb = 0;
        canvas->pixelAt(canvas->mapFromScene(QPointF(80, 130)), x, y, blue, green, red, &rgb);
        return rgb;
    };
    QCOMPARE(splitHPixel(), qRgb(0, 0, 255));
    QTest::keyPress(QApplication::focusWidget() ? QApplication::focusWidget() : &window,
                    Qt::Key_Space);
    QCOMPARE(splitHPixel(), qRgb(0, 255, 0));
    QTest::keyRelease(QApplication::focusWidget() ? QApplication::focusWidget() : &window,
                      Qt::Key_Space);
    QCOMPARE(splitHPixel(), qRgb(0, 0, 255));

    // Side-by-side mode (CompareGrid / ComparePane) must also peek Original on Space.
    auto* grid = window.findChild<CompareGrid*>();
    QVERIFY(grid != nullptr);
    QVERIFY(grid->focusPolicy() != Qt::NoFocus);
    modeBox->setFocus();
    modeBox->setCurrentIndex(sideMode);
    QMetaObject::invokeMethod(modeBox, "activated", Q_ARG(int, sideMode));
    QVERIFY(QApplication::focusWidget() != modeBox);
    grid->setOriginalImage(originalFrame);
    grid->setItems({QStringLiteral("a"), QStringLiteral("b")}, {a, b},
                   {QStringLiteral("A"), QStringLiteral("B")});
    QCoreApplication::processEvents();
    const auto panes = grid->findChildren<ComparePane*>();
    QCOMPARE(panes.size(), 2);
    QSignalSpy hoverA(panes[0], &ComparePane::hoverPixel);
    QSignalSpy hoverB(panes[1], &ComparePane::hoverPixel);
    const auto sendPaneMove = [](ComparePane* pane) {
        const QPoint center = pane->viewport()->rect().center();
        QMouseEvent move(QEvent::MouseMove, center, pane->viewport()->mapToGlobal(center),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(pane->viewport(), &move);
    };
    sendPaneMove(panes[0]);
    sendPaneMove(panes[1]);
    QVERIFY(!hoverA.isEmpty() && !hoverB.isEmpty());
    QCOMPARE(hoverA.last().at(3).value<QRgb>(), qRgb(255, 0, 0));
    QCOMPARE(hoverB.last().at(3).value<QRgb>(), qRgb(0, 0, 255));

    QTest::keyPress(QApplication::focusWidget() ? QApplication::focusWidget() : &window,
                    Qt::Key_Space);
    sendPaneMove(panes[0]);
    sendPaneMove(panes[1]);
    QCOMPARE(hoverA.last().at(3).value<QRgb>(), qRgb(0, 255, 0));
    QCOMPARE(hoverB.last().at(3).value<QRgb>(), qRgb(0, 255, 0));

    QTest::keyRelease(QApplication::focusWidget() ? QApplication::focusWidget() : &window,
                      Qt::Key_Space);
    sendPaneMove(panes[0]);
    sendPaneMove(panes[1]);
    QCOMPARE(hoverA.last().at(3).value<QRgb>(), qRgb(255, 0, 0));
    QCOMPARE(hoverB.last().at(3).value<QRgb>(), qRgb(0, 0, 255));
}

void TestComparePipeline::recaptureRetriesSelectedRender_data() {
    QTest::addColumn<bool>("flatFailure");
    QTest::newRow("cancelled-build-button") << false;
    QTest::newRow("flat-frame-key") << true;
}

void TestComparePipeline::recaptureRetriesSelectedRender() {
    using namespace mplayer::shell;
    QFETCH(bool, flatFailure);
    QString error;
    if (!mikai_test::quick::loadExplicitMpvRuntime(&error)) {
        if (qEnvironmentVariableIsEmpty("MIKAI_MPV_MODULE")) QSKIP(qPrintable(error));
        QFAIL(qPrintable(error));
    }
    const QString media = QStringLiteral(
        MIKAI_SOURCE_DIR "/tests/fixtures/media/cut_saturated_black_320x180_24fps_8bit_hevc.mp4");
    QVERIFY2(QFileInfo(media).isFile(), qPrintable(media));

    mplayer::quick::PlayerController controller(QStringLiteral("Compare retry"), media);
    controller.window()->resize(640, 400);
    controller.window()->showWindowed();
    controller.startPlayer();
    auto* session = controller.session();
    QVERIFY(session);
    session->setMuted(true);
    QTRY_VERIFY_WITH_TIMEOUT(session->hasVideo() && session->hasVisibleOutputFrame(), 5000);
    session->setPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(session->pauseObserved() && !session->isPlaying(), 5000);
    session->seek(0.5);
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(session->position() - 0.5) < 0.1, 5000);

    const QString model = QStringLiteral("fast_a");
    const QString original = QStringLiteral("off");
    CompareWindow compare(session, model);
    compare.show();
    QCOMPARE(compare.selectedCandidateId(0), model);
    QCOMPARE(compare.selectedCandidateId(1), original);
    QVERIFY2(!compare.frozenFrame().isNull(), qPrintable(compare.captureError()));
    QVERIFY2(!compare.renderedSideA().isNull(), qPrintable(compare.candidateError(model)));
    // The clip's near-black segment still contains a moving box. Use a
    // uniform cached frame to make the flat verdict independent of decoding.
    if (flatFailure) {
        const QSize size = compare.frozenFrame().size();
        compare.isolatedOriginal_ = flatFrame(size.width(), size.height());
        compare.renderedB_ = compare.isolatedOriginal_;
    }
    const QImage failedFrame = compare.frozenFrame();

    // Seed what the native builder/verdict would cache, so the retry itself
    // exercises real capture and isolated rendering without an installed AI engine.
    const QString failure =
        flatFailure ? CompareWindow::tr(
                          "This frame has too little detail to compare models. Pick another frame.")
                    : CompareWindow::tr("Comparison engine build cancelled.");
    if (flatFailure) {
        QCOMPARE(judgeEffect(failedFrame, failedFrame).kind, EffectVerdict::Kind::FlatFrame);
    }
    compare.renderErrors_.insert(model, failure);
    compare.render();
    QCOMPARE(compare.candidateError(model), failure);
    QVERIFY(compare.renderedSideA().isNull());
    QCOMPARE(compare.renderedSideB(), failedFrame);

    if (flatFailure) {
        session->seek(1.0);
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(session->position() - 1.0) < 0.1, 5000);
        QCOMPARE(compare.candidateError(model), failure);
        QTest::keyClick(&compare, Qt::Key_R);
    } else {
        auto* recapture = compare.findChild<QPushButton*>(QStringLiteral("compareRecapture"));
        QVERIFY(recapture && recapture->isVisible());
        QTest::mouseClick(recapture, Qt::LeftButton);
    }

    QCOMPARE(compare.selectedCandidateId(0), model);
    QCOMPARE(compare.selectedCandidateId(1), original);
    QVERIFY2(compare.candidateError(model).isEmpty(), qPrintable(compare.candidateError(model)));
    QVERIFY2(!compare.renderedSideA().isNull(), qPrintable(compare.captureError()));
    QCOMPARE(compare.renderedSideB(), compare.frozenFrame());
    if (flatFailure) {
        QVERIFY(compare.frozenFrame() != failedFrame);
        QVERIFY(judgeEffect(compare.frozenFrame(), compare.frozenFrame()).kind !=
                EffectVerdict::Kind::FlatFrame);
    }
}

void TestComparePipeline::recapturePreservesCatalogueRefusal() {
    using namespace mplayer::shell;
    const QString missing = QStringLiteral("spatial:custom:compare-test-removed");
    CompareWindow compare(nullptr, missing);
    auto* badge = compare.findChild<QToolButton*>(QStringLiteral("compareBadgeA"));
    auto* info = compare.findChild<QLabel*>(QStringLiteral("compareInfo"));
    auto* recapture = compare.findChild<QPushButton*>(QStringLiteral("compareRecapture"));
    QVERIFY(badge && badge->menu() && info && recapture);
    const QString reason = compare.candidateError(missing);
    QVERIFY(!reason.isEmpty());
    const QString otherId = compare.selectedCandidateId(1);
    compare.renderErrors_.insert(missing, QStringLiteral("Old engine error"));
    QCOMPARE(compare.candidateError(missing), reason);
    recapture->click();

    QCOMPARE(compare.selectedCandidateId(0), missing);
    QCOMPARE(compare.selectedCandidateId(1), otherId);
    QVERIFY(!compare.candidateAvailable(missing));
    QCOMPARE(compare.candidateError(missing), reason);
    QVERIFY(info->text().contains(reason));
    QAction* disabledChoice = nullptr;
    for (QAction* action : badge->menu()->actions()) {
        if (action->data().toString() == missing) disabledChoice = action;
    }
    QVERIFY(disabledChoice && !disabledChoice->isEnabled());
    QCOMPARE(disabledChoice->toolTip(), reason);
}

void TestComparePipeline::controllerDestructionClosesAuxiliariesBeforeReleasingSession() {
    QString error;
    if (!mikai_test::quick::loadExplicitMpvRuntime(&error)) {
        QSKIP(qPrintable(error));
    }

    const QString media = mikai_test::quick::benchmarkVideoPath();
    QVERIFY2(QFileInfo::exists(media), qPrintable(media));
    auto controller = std::make_unique<mplayer::quick::PlayerController>(
        QStringLiteral("Compare teardown test"), media);
    mplayer::VideoSession* session = controller->session();
    QVERIFY(session != nullptr);
    QPointer<mplayer::VideoSession> guardedSession(session);
    QPointer<mplayer::shell::CompareWindow> compare;
    QPointer<mplayer::quick::ClipWindow> clip;
    QPointer<QWidget> information;
    bool compareReleasedBeforeSession = false;
    bool clipClosedBeforeSession = false;
    bool informationClosedBeforeSession = false;

    auto* playerWindow = controller->window();
    QVERIFY(playerWindow != nullptr);
    playerWindow->showWindowed();
    controller->startPlayer();
    QTRY_VERIFY_WITH_TIMEOUT(session->hasVideo(), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(std::isfinite(session->duration()) && session->duration() > 0.0,
                             15000);

    controller->openMediaInformation();
    controller->openClipWindow();
    controller->openCompare();
    QTRY_VERIFY_WITH_TIMEOUT([&] {
        for (QWidget* window : QApplication::topLevelWidgets()) {
            if (auto* candidate = qobject_cast<mplayer::shell::CompareWindow*>(window)) {
                compare = candidate;
            } else if (window->objectName() == QStringLiteral("playerMediaInformation")) {
                information = window;
            }
        }
        for (QWindow* window : QGuiApplication::topLevelWindows()) {
            if (auto* candidate = qobject_cast<mplayer::quick::ClipWindow*>(window)) clip = candidate;
        }
        return compare != nullptr && clip != nullptr && information != nullptr;
    }(), 15000);
    QObject::connect(clip, &mplayer::quick::ClipWindow::dismissed, qApp,
                     [&] { clipClosedBeforeSession = guardedSession != nullptr; });
    QObject::connect(qobject_cast<QDialog*>(information.data()), &QDialog::finished, qApp,
                     [&](int) { informationClosedBeforeSession = guardedSession != nullptr; });

    QTRY_VERIFY_WITH_TIMEOUT(session->nativePlanLocked(), 5000);
    compare->close();
    QTRY_VERIFY_WITH_TIMEOUT(compare == nullptr, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!session->nativePlanLocked(), 5000);

    controller->openCompare();
    QTRY_VERIFY_WITH_TIMEOUT([&] {
        for (QWidget* window : QApplication::topLevelWidgets()) {
            if (auto* candidate = qobject_cast<mplayer::shell::CompareWindow*>(window)) {
                compare = candidate;
                return true;
            }
        }
        return false;
    }(), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(session->nativePlanLocked(), 5000);
    QObject::connect(compare, &QObject::destroyed, qApp, [&] {
        compareReleasedBeforeSession =
            guardedSession != nullptr && !guardedSession->nativePlanLocked();
    });

    controller.reset();
    QTRY_VERIFY_WITH_TIMEOUT(compare == nullptr, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(clip == nullptr, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(information == nullptr, 5000);
    QVERIFY2(compareReleasedBeforeSession,
             "Compare's native plan lock and renderer must be released before the session");
    QVERIFY(clipClosedBeforeSession);
    QVERIFY(informationClosedBeforeSession);
    QTRY_VERIFY_WITH_TIMEOUT(guardedSession == nullptr, 5000);
}

void TestComparePipeline::differenceUsesMatchedCanvasScalingForMismatchedSizes() {
    using namespace mplayer::shell;
    const QImage a = texturedFrame(64, 36);
    const QImage bSmooth = fitFrame(a, QSize(128, 72), true);
    const QImage bNearest = fitFrame(a, QSize(128, 72), false);

    CompareWindow window(nullptr, QStringLiteral("off"));
    QVERIFY(window.filterBox_ != nullptr);
    QVERIFY(window.gain_ != nullptr);
    QVERIFY(window.canvas_ != nullptr);
    const int smoothIndex = window.filterBox_->findData(true);
    const int nearestIndex = window.filterBox_->findData(false);
    QVERIFY(smoothIndex >= 0 && nearestIndex >= 0);

    const int diffIndex = window.modeBox_->findData(QString::fromLatin1(modeKey(CompareMode::Difference)));
    QVERIFY(diffIndex >= 0);
    window.modeBox_->setCurrentIndex(diffIndex);
    QCOMPARE(window.mode_, CompareMode::Difference);
    window.canvas_->setMode(CompareMode::Difference);
    window.gain_->setValue(64);
    window.renderedA_ = a;
    window.renderedB_ = bSmooth;
    window.filterBox_->setCurrentIndex(smoothIndex);
    window.updateCanvasImages();

    const auto countNonBlack = [&] {
        int sampled = 0;
        int nonBlack = 0;
        for (int y = 0; y < 72; y += 3) {
            for (int x = 0; x < 128; x += 3) {
                int px = 0, py = 0;
                uchar b = 0, g = 0, r = 0;
                QRgb rgb = 0;
                if (window.canvas_->pixelAt(window.canvas_->mapFromScene(QPointF(x + 0.5, y + 0.5)),
                                            px, py, b, g, r, &rgb)) {
                    ++sampled;
                    if (rgb != qRgb(0, 0, 0)) ++nonBlack;
                }
            }
        }
        return std::pair<int, int>{sampled, nonBlack};
    };
    // Matching Bilinear filter must produce zero ghost edges at Gain 64.
    const auto [smoothSampled, smoothNonBlack] = countNonBlack();
    QVERIFY(smoothSampled > 100);
    QCOMPARE(smoothNonBlack, 0);

    // Switching to Nearest Neighbor via filterBox_ against Bilinear B must reveal differences
    // automatically via the signal handler, proving the filter selector updates Difference live.
    window.filterBox_->setCurrentIndex(nearestIndex);
    const auto [mismatchSampled, mismatchNonBlack] = countNonBlack();
    QVERIFY(mismatchSampled > 100);
    QVERIFY(mismatchNonBlack > 0);

    // Matching Nearest Neighbor against a Nearest-scaled B must again be exact zero.
    window.renderedB_ = bNearest;
    window.updateCanvasImages();
    const auto [nearestSampled, nearestNonBlack] = countNonBlack();
    QVERIFY(nearestSampled > 100);
    QCOMPARE(nearestNonBlack, 0);
}

void TestComparePipeline::stationaryHoverUpdatesOnFlickerAndPeekAndClearsOnLeave() {
    using namespace mplayer::shell;
    QImage red(160, 120, QImage::Format_RGB32);
    red.fill(qRgb(255, 0, 0));
    QImage blue(160, 120, QImage::Format_RGB32);
    blue.fill(qRgb(0, 0, 255));
    QImage green(160, 120, QImage::Format_RGB32);
    green.fill(qRgb(0, 255, 0));

    CompareCanvas canvas;
    canvas.resize(240, 200);
    canvas.show();
    canvas.setOriginalImage(green);
    canvas.setSideImages(red, blue, {});
    canvas.setMode(CompareMode::Flicker);
    canvas.setFlickerShowA(true);
    canvas.fitToContent();
    QCoreApplication::processEvents();

    QSignalSpy hover(&canvas, &CompareCanvas::hoverPixel);
    const QPoint center = canvas.viewport()->rect().center();
    QMouseEvent move(QEvent::MouseMove, center, canvas.viewport()->mapToGlobal(center),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(canvas.viewport(), &move);
    QVERIFY(!hover.isEmpty());
    QVERIFY(hover.last().at(2).toBool());
    QCOMPARE(hover.last().at(3).value<QRgb>(), qRgb(255, 0, 0));

    // Without moving the cursor, toggling Flicker and Original peek must refresh hoverPixel.
    const int beforeToggle = hover.count();
    canvas.setFlickerShowA(false);
    QVERIFY(hover.count() > beforeToggle);
    QVERIFY(hover.last().at(2).toBool());
    QCOMPARE(hover.last().at(3).value<QRgb>(), qRgb(0, 0, 255));

    const int beforePeek = hover.count();
    canvas.setHeldSide(CompareCanvas::kHeldOriginal);
    QVERIFY(hover.count() > beforePeek);
    QVERIFY(hover.last().at(2).toBool());
    QCOMPARE(hover.last().at(3).value<QRgb>(), qRgb(0, 255, 0));

    const int beforeRelease = hover.count();
    canvas.setHeldSide(-1);
    QVERIFY(hover.count() > beforeRelease);
    QVERIFY(hover.last().at(2).toBool());
    QCOMPARE(hover.last().at(3).value<QRgb>(), qRgb(0, 0, 255));

    // After Leave, hover must clear and stationary updates must not resurrect stale coordinates.
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(&canvas, &leave);
    QVERIFY(!hover.last().at(2).toBool());
    const int afterLeave = hover.count();
    canvas.setFlickerShowA(true);
    for (int i = afterLeave; i < hover.count(); ++i) {
        QVERIFY(!hover.at(i).at(2).toBool());
    }
}
