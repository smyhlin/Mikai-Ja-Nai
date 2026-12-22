#pragma once

#include <QtTest/QTest>

class TestComparePipeline : public QObject {
    Q_OBJECT

private slots:
    void metricsMeasureLevelsAndRefuseMismatchedGeometry();
    void metricsSeparateATexturedFrameFromAFlatOne();
    void detailMeasureSurvivesAUpscaledCanvas();
    void verdictAcceptsAModelEffectAndRejectsAColourShift();
    void verdictRefusesAFlatReferenceFrame();
    void verdictRefusesABlankModelAndADitheredCard();
    void configuredSlotParsesGeometryAndDepth();
    void configuredSlotAcceptsAMissingDepthSuffix();
    void pipelineSpecMatchesThePlayersDecoderAndFilter();
    void pipelineSpecIsEmptyForADisabledPlan();
    void decoderVerdictRequiresADeviceFramesDecoder();
    void spacePeekEndsOnReleaseDeactivateAndHide();
    void recaptureRetriesSelectedRender_data();
    void recaptureRetriesSelectedRender();
    void recapturePreservesCatalogueRefusal();
    void controllerDestructionClosesAuxiliariesBeforeReleasingSession();
    void differenceUsesMatchedCanvasScalingForMismatchedSizes();
    void stationaryHoverUpdatesOnFlickerAndPeekAndClearsOnLeave();
};