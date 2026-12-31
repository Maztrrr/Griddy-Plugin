#pragma once

#include "AE_Effect.h"
#include "AE_EffectPixelFormat.h"
#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

namespace Griddy
{

class PixelProcessor
{
public:
    /**
     * Full CPU rendering pipeline:
     *   1. Outside-region separable Gaussian blur (when Blurrr > 0)
     *   2. Inside-only feathering & hard-edge masking
     *   3. Outside-region fill compositing (when Fill is enabled)
     *   4. Antialiased grid line + outline + taper compositing (when Lines is enabled)
     */
    static PF_Err RenderWorld(
        PF_InData* inData,
        PF_OutData* outData,
        const EvaluatedParams& params,
        const GeometryOutput& geom,
        const PF_EffectWorld* src,
        PF_EffectWorld* dst,
        PF_PixelFormat pixelFormat);

    /**
     * Pure float4 (interleaved A, R, G, B premultiplied) pipeline for standalone unit testing.
     * `srcARGB` and `dstARGB` must each contain width * height * 4 floats.
     */
    static void RenderFloat4Buffer(
        const EvaluatedParams& params,
        const GeometryOutput& geom,
        const float* srcARGB,
        float* dstARGB,
        int width,
        int height);
};

} // namespace Griddy
