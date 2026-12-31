#include "Parameters/ParameterSetup.h"
#include "Parameters/ParameterDefinitions.h"

#include "AEConfig.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"
#include "Param_Utils.h"

#include <Windows.h>

namespace Griddy
{

PF_Err SetupParameters(PF_InData* inData, PF_OutData* outData)
{
    PF_InData* in_data = inData; // Required by SDK PF_ADD_* macros
    PF_Err err = PF_Err_NONE;
    PF_ParamDef def;

    // Top-level GPU Acceleration toggle
    PF_ADD_CHECKBOXX(
        "GPU Acceleration",
        TRUE,
        PF_ParamFlag_CANNOT_TIME_VARY,
        DISK_ID_GPU_ACCELERATION);

    // Transform Group
    PF_ADD_TOPICX("Transform", PF_ParamFlag_NONE, DISK_ID_TRANSFORM_GROUP_START);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("P1", 25.0f, 25.0f, FALSE, DISK_ID_P1);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("P2", 75.0f, 75.0f, FALSE, DISK_ID_P2);

    PF_ADD_FLOAT_SLIDERX(
        "Size",
        0.0f,
        10000.0f,
        0.0f,
        500.0f,
        100.0f,
        PF_Precision_HUNDREDTHS,
        PF_ValueDisplayFlag_PERCENT,
        PF_ParamFlag_NONE,
        DISK_ID_SIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Rotation", 0.0f, DISK_ID_ROTATION);

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(DISK_ID_TRANSFORM_GROUP_END);

    // Grid Settings Group
    PF_ADD_TOPICX("Grid Settings", PF_ParamFlag_NONE, DISK_ID_GRID_GROUP_START);

    PF_ADD_CHECKBOXX("Lines", TRUE, PF_ParamFlag_NONE, DISK_ID_LINES);

    PF_ADD_FLOAT_SLIDERX(
        "Line Size",
        0.0f,
        500.0f,
        0.0f,
        50.0f,
        5.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_LINE_SIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Color", 255, 255, 255, DISK_ID_LINE_COLOR);

    PF_ADD_FLOAT_SLIDERX(
        "Gap",
        0.0f,
        5000.0f,
        0.0f,
        100.0f,
        12.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_GAP);

    PF_ADD_CHECKBOXX("Outline", FALSE, PF_ParamFlag_NONE, DISK_ID_OUTLINE);

    PF_ADD_FLOAT_SLIDERX(
        "Thiccness",
        0.0f,
        500.0f,
        0.0f,
        50.0f,
        0.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_THICCNESS);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Outline Color", 0, 0, 0, DISK_ID_OUTLINE_COLOR);

    PF_ADD_CHECKBOXX("Taper", FALSE, PF_ParamFlag_NONE, DISK_ID_TAPER);

    PF_ADD_FLOAT_SLIDERX(
        "Taper Value",
        0.0f,
        100.0f,
        0.0f,
        100.0f,
        0.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_PERCENT,
        PF_ParamFlag_NONE,
        DISK_ID_TAPER_VALUE);

    PF_ADD_CHECKBOXX("Corner Points", FALSE, PF_ParamFlag_NONE, DISK_ID_CORNER_POINTS);

    PF_ADD_FLOAT_SLIDERX(
        "Corner Size",
        1.0f,
        500.0f,
        4.0f,
        100.0f,
        20.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_CORNER_SIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Corner Color", 0, 0, 0, DISK_ID_CORNER_COLOR);

    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Corner Icon", PF_LayerDefault_NONE, DISK_ID_CORNER_ICON);

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(DISK_ID_GRID_GROUP_END);

    // Pixel Processing (Blur & Feather)
    PF_ADD_FLOAT_SLIDERX(
        "Blurrr",
        0.0f,
        500.0f,
        0.0f,
        100.0f,
        5.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_BLURRR);

    PF_ADD_FLOAT_SLIDERX(
        "Inside Feather",
        0.0f,
        500.0f,
        0.0f,
        500.0f,
        0.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_NONE,
        PF_ParamFlag_NONE,
        DISK_ID_INSIDE_FEATHER);

    // Fill System
    PF_ADD_CHECKBOXX("Fill", FALSE, PF_ParamFlag_NONE, DISK_ID_FILL);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fill Color", 255, 255, 255, DISK_ID_FILL_COLOR);

    PF_ADD_FLOAT_SLIDERX(
        "Fill Opacity",
        0.0f,
        100.0f,
        0.0f,
        100.0f,
        100.0f,
        PF_Precision_TENTHS,
        PF_ValueDisplayFlag_PERCENT,
        PF_ParamFlag_NONE,
        DISK_ID_FILL_OPACITY);

    outData->num_params = PARAM_COUNT;
    return err;
}

} // namespace Griddy
