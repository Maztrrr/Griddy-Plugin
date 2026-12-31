#pragma once

#include "AE_Effect.h"
#include "AE_EffectPixelFormat.h"
#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

namespace Griddy
{

class CPURenderer
{
public:
    static PF_Err Render(
        PF_InData* inData,
        PF_OutData* outData,
        const EvaluatedParams& params,
        const GeometryOutput& geom,
        const PF_EffectWorld* inputWorld,
        const PF_EffectWorld* iconWorld,
        PF_EffectWorld* outputWorld,
        PF_PixelFormat pixelFormat);
};

} // namespace Griddy
