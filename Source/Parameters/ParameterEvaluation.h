#pragma once

#include "AE_Effect.h"

namespace Griddy
{

struct FloatColorRGBA
{
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;
    double a = 1.0;
};

struct EvaluatedParams
{
    bool gpuEnabled = true;

    // Transform
    double p1X = 0.0;
    double p1Y = 0.0;
    double p2X = 0.0;
    double p2Y = 0.0;
    double sizePercent = 100.0;
    double rotationDegrees = 0.0;

    // Grid Settings
    bool linesEnabled = true;
    double lineSize = 5.0;
    FloatColorRGBA lineColor = {1.0, 1.0, 1.0, 1.0};
    double gap = 12.0;
    bool outlineEnabled = false;
    double outlineThickness = 0.0;
    FloatColorRGBA outlineColor = {0.0, 0.0, 0.0, 1.0};
    bool taperEnabled = false;
    double taperValuePercent = 0.0;
    bool cornerPointsEnabled = false;
    double cornerSize = 20.0;
    FloatColorRGBA cornerColor = {0.0, 0.0, 0.0, 1.0};

    // Blur & Feather
    double blurAmount = 5.0;
    double insideFeather = 0.0;

    // Fill
    bool fillEnabled = false;
    FloatColorRGBA fillColor = {1.0, 1.0, 1.0, 1.0};
    double fillOpacityPercent = 100.0;
};

/**
 * Evaluates all effect parameters at inData->current_time during SmartFX PreRender.
 * Uses PF_PointParamSuite1, PF_AngleParamSuite1, and PF_ColorParamSuite1 when available.
 */
PF_Err EvaluateParamsAtPreRender(PF_InData* inData, PF_OutData* outData, EvaluatedParams& outParams);

/**
 * Evaluates all effect parameters directly from the params[] array (legacy Render fallback).
 */
PF_Err EvaluateParamsFromArray(PF_InData* inData, PF_OutData* outData, PF_ParamDef* params[], EvaluatedParams& outParams);

} // namespace Griddy
