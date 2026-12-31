#pragma once

#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

#include "AE_Effect.h"
#include "AE_EffectPixelFormat.h"

#include <vector>

namespace Griddy
{

struct CustomIconBuffer
{
    int width = 0;
    int height = 0;
    std::vector<float> argbFloat4; // premultiplied A, R, G, B

    bool IsValid() const
    {
        return width > 0 && height > 0 &&
            argbFloat4.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    }
};

struct CornerIconSample
{
    double a = 0.0;
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

class CornerIconRenderer
{
public:
    static bool UnpackIconWorld(
        const PF_EffectWorld* iconWorld,
        PF_PixelFormat pixelFormat,
        CustomIconBuffer& outBuffer);

    /**
     * Evaluates premultiplied ARGB contribution of corner icons at `physicalPt`
     * across the 4 corners of `geom`.
     * Uses `customIcon` if valid, otherwise renders the default '+' icon in `lineColor`.
     */
    static CornerIconSample EvaluateAtPoint(
        const GeometryOutput& geom,
        const EvaluatedParams& params,
        const CustomIconBuffer* customIcon,
        const Vec2& physicalPt,
        double aaWidthPhysical);
};

} // namespace Griddy
