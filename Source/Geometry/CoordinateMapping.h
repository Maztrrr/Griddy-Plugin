#pragma once

#include "Geometry/Rectangle.h"
#include "Geometry/Vec2.h"

#include <algorithm>

namespace Griddy
{

/**
 * Maps coordinates between:
 *  - Buffer pixel space: (x, y) indices into PF_EffectWorld data, pixel center at (x + 0.5, y + 0.5)
 *  - Downsampled layer space: (lx, ly) used by PF_PointDef and SmartFX origin_x / origin_y
 *  - Physical (canonical full-resolution, square-pixel) space: (px, py) where
 *    rotations, uniform scaling, distances, blur radii, and line thicknesses are isotropic.
 */
struct CoordinateMapping
{
    double downsampleX = 1.0;
    double downsampleY = 1.0;
    double pixelAspectRatio = 1.0; // pixel width / pixel height
    double bufferOriginX = 0.0;    // outputWorld->origin_x in downsampled layer coords
    double bufferOriginY = 0.0;    // outputWorld->origin_y in downsampled layer coords

    static CoordinateMapping Sanitized(
        double dsX,
        double dsY,
        double par,
        double originX = 0.0,
        double originY = 0.0)
    {
        CoordinateMapping m;
        m.downsampleX = (dsX > 1e-6) ? dsX : 1.0;
        m.downsampleY = (dsY > 1e-6) ? dsY : 1.0;
        m.pixelAspectRatio = (par > 1e-6) ? par : 1.0;
        m.bufferOriginX = originX;
        m.bufferOriginY = originY;
        return m;
    }

    Vec2 LayerToPhysical(const Vec2& layerPt) const
    {
        return {
            (layerPt.x / downsampleX) * pixelAspectRatio,
            (layerPt.y / downsampleY)
        };
    }

    Vec2 PhysicalToLayer(const Vec2& physPt) const
    {
        return {
            (physPt.x / pixelAspectRatio) * downsampleX,
            physPt.y * downsampleY
        };
    }

    Vec2 BufferPixelCenterToLayer(double bufX, double bufY) const
    {
        return {
            bufX + bufferOriginX + 0.5,
            bufY + bufferOriginY + 0.5
        };
    }

    Vec2 BufferPixelCenterToPhysical(double bufX, double bufY) const
    {
        return LayerToPhysical(BufferPixelCenterToLayer(bufX, bufY));
    }

    Bounds2D LayerBoundsToPhysical(const Bounds2D& layerBounds) const
    {
        const Vec2 tl = LayerToPhysical({layerBounds.left, layerBounds.top});
        const Vec2 br = LayerToPhysical({layerBounds.right, layerBounds.bottom});
        return {
            std::min(tl.x, br.x),
            std::min(tl.y, br.y),
            std::max(tl.x, br.x),
            std::max(tl.y, br.y)
        };
    }
};

} // namespace Griddy
