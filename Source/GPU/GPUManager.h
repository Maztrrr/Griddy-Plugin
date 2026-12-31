#pragma once

#include "AE_Effect.h"
#include "AE_EffectPixelFormat.h"
#include "AE_EffectGPUSuites.h"
#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

namespace Griddy
{

class GPUManager
{
public:
    static PF_Err DeviceSetup(
        PF_InData* inData,
        PF_OutData* outData,
        PF_GPUDeviceSetupExtra* extra);

    static PF_Err DeviceSetdown(
        PF_InData* inData,
        PF_OutData* outData,
        PF_GPUDeviceSetdownExtra* extra);

    static bool IsDeviceReady(
        PF_GPU_Framework framework,
        const void* gpuData);

    static PF_Err RenderGPU(
        PF_InData* inData,
        PF_OutData* outData,
        const EvaluatedParams& params,
        const GeometryOutput& geom,
        PF_EffectWorld* inputWorld,
        PF_EffectWorld* iconWorld,
        PF_EffectWorld* outputWorld,
        PF_PixelFormat pixelFormat,
        PF_SmartRenderExtra* extra);
};

} // namespace Griddy
