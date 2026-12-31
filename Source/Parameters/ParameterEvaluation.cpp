#include "Parameters/ParameterEvaluation.h"
#include "Parameters/ParameterDefinitions.h"

#include "AE_EffectCB.h"
#include "AE_EffectSuites.h"
#include "AE_Macros.h"
#include "AEFX_SuiteHandlerTemplate.h"

namespace Griddy
{

namespace
{

PF_Err ReadPointParam(
    PF_InData* inData,
    const PF_PointParamSuite1* pointSuite,
    const PF_ParamDef& def,
    double& outX,
    double& outY)
{
    if (pointSuite)
    {
        A_FloatPoint fp = {0.0, 0.0};
        const PF_Err err = pointSuite->PF_GetFloatingPointValueFromPointDef(inData->effect_ref, &def, &fp);
        if (err == PF_Err_NONE)
        {
            outX = fp.x;
            outY = fp.y;
            return PF_Err_NONE;
        }
    }
    outX = static_cast<double>(def.u.td.x_value) / 65536.0;
    outY = static_cast<double>(def.u.td.y_value) / 65536.0;
    return PF_Err_NONE;
}

PF_Err ReadAngleParam(
    PF_InData* inData,
    const PF_AngleParamSuite1* angleSuite,
    const PF_ParamDef& def,
    double& outDegrees)
{
    if (angleSuite)
    {
        A_FpLong fpAngle = 0.0;
        const PF_Err err = angleSuite->PF_GetFloatingPointValueFromAngleDef(inData->effect_ref, &def, &fpAngle);
        if (err == PF_Err_NONE)
        {
            outDegrees = fpAngle;
            return PF_Err_NONE;
        }
    }
    outDegrees = static_cast<double>(def.u.ad.value) / 65536.0;
    return PF_Err_NONE;
}

PF_Err ReadColorParam(
    PF_InData* inData,
    const PF_ColorParamSuite1* colorSuite,
    const PF_ParamDef& def,
    FloatColorRGBA& outColor)
{
    if (colorSuite)
    {
        PF_PixelFloat fpColor = {1.0f, 1.0f, 1.0f, 1.0f};
        const PF_Err err = colorSuite->PF_GetFloatingPointColorFromColorDef(inData->effect_ref, &def, &fpColor);
        if (err == PF_Err_NONE)
        {
            outColor.r = fpColor.red;
            outColor.g = fpColor.green;
            outColor.b = fpColor.blue;
            outColor.a = fpColor.alpha;
            return PF_Err_NONE;
        }
    }
    outColor.r = static_cast<double>(def.u.cd.value.red) / 255.0;
    outColor.g = static_cast<double>(def.u.cd.value.green) / 255.0;
    outColor.b = static_cast<double>(def.u.cd.value.blue) / 255.0;
    outColor.a = static_cast<double>(def.u.cd.value.alpha) / 255.0;
    return PF_Err_NONE;
}

} // namespace

PF_Err EvaluateParamsAtPreRender(PF_InData* inData, PF_OutData* outData, EvaluatedParams& outParams)
{
    PF_Err err = PF_Err_NONE;

    AEFX_SuiteScoper<PF_PointParamSuite1, true> pointSuite(
        inData, kPFPointParamSuite, kPFPointParamSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_AngleParamSuite1, true> angleSuite(
        inData, kPFAngleParamSuite, kPFAngleParamSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_ColorParamSuite1, true> colorSuite(
        inData, kPFColorParamSuite, kPFColorParamSuiteVersion1, outData);

    auto checkout = [&](ParamIndex index, PF_ParamDef& def) -> PF_Err {
        AEFX_CLR_STRUCT(def);
        return PF_CHECKOUT_PARAM(
            inData,
            static_cast<PF_ParamIndex>(index),
            inData->current_time,
            inData->time_step,
            inData->time_scale,
            &def);
    };

    PF_ParamDef def{};

    ERR(checkout(PARAM_GPU_ACCELERATION, def));
    if (!err) outParams.gpuEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_P1, def));
    if (!err) ERR(ReadPointParam(inData, pointSuite.get(), def, outParams.p1X, outParams.p1Y));

    ERR(checkout(PARAM_P2, def));
    if (!err) ERR(ReadPointParam(inData, pointSuite.get(), def, outParams.p2X, outParams.p2Y));

    ERR(checkout(PARAM_SIZE, def));
    if (!err) outParams.sizePercent = def.u.fs_d.value;

    ERR(checkout(PARAM_ROTATION, def));
    if (!err) ERR(ReadAngleParam(inData, angleSuite.get(), def, outParams.rotationDegrees));

    ERR(checkout(PARAM_LINES, def));
    if (!err) outParams.linesEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_LINE_SIZE, def));
    if (!err) outParams.lineSize = def.u.fs_d.value;

    ERR(checkout(PARAM_LINE_COLOR, def));
    if (!err) ERR(ReadColorParam(inData, colorSuite.get(), def, outParams.lineColor));

    ERR(checkout(PARAM_GAP, def));
    if (!err) outParams.gap = def.u.fs_d.value;

    ERR(checkout(PARAM_OUTLINE, def));
    if (!err) outParams.outlineEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_THICCNESS, def));
    if (!err) outParams.outlineThickness = def.u.fs_d.value;

    ERR(checkout(PARAM_OUTLINE_COLOR, def));
    if (!err) ERR(ReadColorParam(inData, colorSuite.get(), def, outParams.outlineColor));

    ERR(checkout(PARAM_TAPER, def));
    if (!err) outParams.taperEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_TAPER_VALUE, def));
    if (!err) outParams.taperValuePercent = def.u.fs_d.value;

    ERR(checkout(PARAM_CORNER_POINTS, def));
    if (!err) outParams.cornerPointsEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_CORNER_SIZE, def));
    if (!err) outParams.cornerSize = def.u.fs_d.value;

    ERR(checkout(PARAM_CORNER_COLOR, def));
    if (!err) ERR(ReadColorParam(inData, colorSuite.get(), def, outParams.cornerColor));

    ERR(checkout(PARAM_BLURRR, def));
    if (!err) outParams.blurAmount = def.u.fs_d.value;

    ERR(checkout(PARAM_INSIDE_FEATHER, def));
    if (!err) outParams.insideFeather = def.u.fs_d.value;

    ERR(checkout(PARAM_FILL, def));
    if (!err) outParams.fillEnabled = (def.u.bd.value != 0);

    ERR(checkout(PARAM_FILL_COLOR, def));
    if (!err) ERR(ReadColorParam(inData, colorSuite.get(), def, outParams.fillColor));

    ERR(checkout(PARAM_FILL_OPACITY, def));
    if (!err) outParams.fillOpacityPercent = def.u.fs_d.value;

    return err;
}

PF_Err EvaluateParamsFromArray(PF_InData* inData, PF_OutData* outData, PF_ParamDef* params[], EvaluatedParams& outParams)
{
    PF_Err err = PF_Err_NONE;

    AEFX_SuiteScoper<PF_PointParamSuite1, true> pointSuite(
        inData, kPFPointParamSuite, kPFPointParamSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_AngleParamSuite1, true> angleSuite(
        inData, kPFAngleParamSuite, kPFAngleParamSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_ColorParamSuite1, true> colorSuite(
        inData, kPFColorParamSuite, kPFColorParamSuiteVersion1, outData);

    outParams.gpuEnabled = (params[PARAM_GPU_ACCELERATION]->u.bd.value != 0);

    ERR(ReadPointParam(inData, pointSuite.get(), *params[PARAM_P1], outParams.p1X, outParams.p1Y));
    ERR(ReadPointParam(inData, pointSuite.get(), *params[PARAM_P2], outParams.p2X, outParams.p2Y));
    outParams.sizePercent = params[PARAM_SIZE]->u.fs_d.value;
    ERR(ReadAngleParam(inData, angleSuite.get(), *params[PARAM_ROTATION], outParams.rotationDegrees));

    outParams.linesEnabled = (params[PARAM_LINES]->u.bd.value != 0);
    outParams.lineSize = params[PARAM_LINE_SIZE]->u.fs_d.value;
    ERR(ReadColorParam(inData, colorSuite.get(), *params[PARAM_LINE_COLOR], outParams.lineColor));
    outParams.gap = params[PARAM_GAP]->u.fs_d.value;

    outParams.outlineEnabled = (params[PARAM_OUTLINE]->u.bd.value != 0);
    outParams.outlineThickness = params[PARAM_THICCNESS]->u.fs_d.value;
    ERR(ReadColorParam(inData, colorSuite.get(), *params[PARAM_OUTLINE_COLOR], outParams.outlineColor));

    outParams.taperEnabled = (params[PARAM_TAPER]->u.bd.value != 0);
    outParams.taperValuePercent = params[PARAM_TAPER_VALUE]->u.fs_d.value;
    outParams.cornerPointsEnabled = (params[PARAM_CORNER_POINTS]->u.bd.value != 0);
    outParams.cornerSize = params[PARAM_CORNER_SIZE]->u.fs_d.value;
    ERR(ReadColorParam(inData, colorSuite.get(), *params[PARAM_CORNER_COLOR], outParams.cornerColor));

    outParams.blurAmount = params[PARAM_BLURRR]->u.fs_d.value;
    outParams.insideFeather = params[PARAM_INSIDE_FEATHER]->u.fs_d.value;

    outParams.fillEnabled = (params[PARAM_FILL]->u.bd.value != 0);
    ERR(ReadColorParam(inData, colorSuite.get(), *params[PARAM_FILL_COLOR], outParams.fillColor));
    outParams.fillOpacityPercent = params[PARAM_FILL_OPACITY]->u.fs_d.value;

    return err;
}

} // namespace Griddy
