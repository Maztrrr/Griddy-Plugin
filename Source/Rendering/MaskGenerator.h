#pragma once

#include "Geometry/GeometryEngine.h"

#include <algorithm>
#include <cmath>

namespace Griddy
{

class MaskGenerator
{
public:
    static inline double Smoothstep01(double x)
    {
        const double t = std::max(0.0, std::min(1.0, x));
        return t * t * (3.0 - 2.0 * t);
    }

    /**
     * Computes the outside-region effect weight in [0, 1] at a physical-space point:
     *   - Outside or on boundary (sdf >= 0): 1.0
     *   - Inside with Inside Feather == 0: 0.0 (hard edge)
     *   - Inside with Inside Feather > 0: smooth inside-only transition from 1.0 at
     *     boundary to 0.0 at depth >= insideFeather. Never extends outside rectangle.
     */
    static inline double EvaluateOutsideMaskFromLocal(
        double localU,
        double localV,
        double halfWidth,
        double halfHeight,
        bool isZeroArea,
        double insideFeatherPhysical)
    {
        if (isZeroArea)
        {
            return 1.0;
        }

        const double dx = std::abs(localU) - halfWidth;
        const double dy = std::abs(localV) - halfHeight;

        // Outside or exactly on the boundary
        if (dx >= 0.0 || dy >= 0.0)
        {
            return 1.0;
        }

        // Strictly inside (dx < 0 && dy < 0)
        if (insideFeatherPhysical <= 1e-6)
        {
            return 0.0;
        }

        // Shortest distance inward to the nearest rectangle edge
        const double distInside = -std::max(dx, dy);
        if (distInside >= insideFeatherPhysical)
        {
            return 0.0;
        }

        return 1.0 - Smoothstep01(distInside / insideFeatherPhysical);
    }

    static inline double EvaluateOutsideMask(
        const GeometryOutput& geom,
        const Vec2& physicalPt,
        double insideFeatherPhysical)
    {
        const Vec2 local = geom.WorldToLocal(physicalPt);
        return EvaluateOutsideMaskFromLocal(
            local.x,
            local.y,
            geom.halfWidth,
            geom.halfHeight,
            geom.isZeroArea,
            insideFeatherPhysical);
    }
};

} // namespace Griddy
