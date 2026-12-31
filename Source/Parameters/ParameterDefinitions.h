#pragma once

#include "AE_Effect.h"

namespace Griddy
{

/**
 * Parameter indices matching the exact PF_ADD_PARAM order in ParamsSetup.
 * Never reorder existing entries once projects may be saved with them.
 */
enum ParamIndex
{
    PARAM_INPUT = 0,
    PARAM_GPU_ACCELERATION,

    PARAM_TRANSFORM_GROUP_START,
    PARAM_P1,
    PARAM_P2,
    PARAM_SIZE,
    PARAM_ROTATION,
    PARAM_TRANSFORM_GROUP_END,

    PARAM_GRID_GROUP_START,
    PARAM_LINES,
    PARAM_LINE_SIZE,
    PARAM_LINE_COLOR,
    PARAM_GAP,
    PARAM_OUTLINE,
    PARAM_THICCNESS,
    PARAM_OUTLINE_COLOR,
    PARAM_TAPER,
    PARAM_TAPER_VALUE,
    PARAM_GRID_GROUP_END,

    PARAM_BLURRR,
    PARAM_INSIDE_FEATHER,

    PARAM_FILL,
    PARAM_FILL_COLOR,
    PARAM_FILL_OPACITY,

    PARAM_COUNT
};

/**
 * Stable Disk IDs for serialization across plugin versions.
 */
enum ParamDiskId
{
    DISK_ID_GPU_ACCELERATION = 1,

    DISK_ID_TRANSFORM_GROUP_START = 10,
    DISK_ID_P1 = 11,
    DISK_ID_P2 = 12,
    DISK_ID_SIZE = 13,
    DISK_ID_ROTATION = 14,
    DISK_ID_TRANSFORM_GROUP_END = 19,

    DISK_ID_GRID_GROUP_START = 20,
    DISK_ID_LINES = 21,
    DISK_ID_LINE_SIZE = 22,
    DISK_ID_LINE_COLOR = 23,
    DISK_ID_GAP = 24,
    DISK_ID_OUTLINE = 25,
    DISK_ID_THICCNESS = 26,
    DISK_ID_OUTLINE_COLOR = 27,
    DISK_ID_TAPER = 28,
    DISK_ID_TAPER_VALUE = 29,
    DISK_ID_GRID_GROUP_END = 39,

    DISK_ID_BLURRR = 40,
    DISK_ID_INSIDE_FEATHER = 41,

    DISK_ID_FILL = 50,
    DISK_ID_FILL_COLOR = 51,
    DISK_ID_FILL_OPACITY = 52
};

} // namespace Griddy
