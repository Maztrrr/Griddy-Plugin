#include "CPU/CPURenderer.h"
#include "Rendering/PixelProcessor.h"

namespace Griddy
{

PF_Err CPURenderer::Render(
    PF_InData* inData,
    PF_OutData* outData,
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    const PF_EffectWorld* inputWorld,
    const PF_EffectWorld* iconWorld,
    PF_EffectWorld* outputWorld,
    PF_PixelFormat pixelFormat)
{
    return PixelProcessor::RenderWorld(
        inData,
        outData,
        params,
        geom,
        inputWorld,
        iconWorld,
        outputWorld,
        pixelFormat);
}

} // namespace Griddy
