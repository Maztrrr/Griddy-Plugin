#pragma once

// Griddy semantic version (0.5.0 - Phase 6 GPU Acceleration: CUDA + OpenCL)
#define GRIDDY_NAME             "Griddy"
#define GRIDDY_MATCH_NAME       "MAZT Griddy"
#define GRIDDY_CATEGORY         "Stylize"
#define GRIDDY_SUPPORT_URL      "https://github.com/Maztrrr/Griddy-Plugin"
#define GRIDDY_DESCRIPTION      "Procedural focus grid, directional blur, and matte fill."

#define GRIDDY_MAJOR_VERSION    0
#define GRIDDY_MINOR_VERSION    5
#define GRIDDY_BUG_VERSION      0
#define GRIDDY_STAGE_VERSION    0   // PF_Stage_DEVELOP
#define GRIDDY_BUILD_VERSION    1

// Must equal PF_VERSION(MAJOR, MINOR, BUG, STAGE, BUILD):
// (0 << 19) | (5 << 15) | (0 << 11) | (0 << 9) | 1 = 163841
#define GRIDDY_PIPL_VERSION     163841

// Target minimum AE spec: AE 2020 (17.0) = 13.18
#define GRIDDY_MIN_SPEC_MAJOR   13
#define GRIDDY_MIN_SPEC_MINOR   18

// Global OutFlags & OutFlags2 (must match GriddyPiPL.r)
// PF_OutFlag_USE_OUTPUT_EXTENT (0x40) | PF_OutFlag_CUSTOM_UI (0x8000) | PF_OutFlag_DEEP_COLOR_AWARE (0x02000000)
#define GRIDDY_OUT_FLAGS        0x02008040

// PF_OutFlag2_PARAM_GROUP_START_COLLAPSED_FLAG (0x08)
// | PF_OutFlag2_SUPPORTS_SMART_RENDER (0x0400)
// | PF_OutFlag2_FLOAT_COLOR_AWARE (0x1000)
// | PF_OutFlag2_SUPPORTS_GPU_RENDER_F32 (0x02000000)
// | PF_OutFlag2_SUPPORTS_THREADED_RENDERING (0x08000000)
#define GRIDDY_OUT_FLAGS2       0x0A001408
