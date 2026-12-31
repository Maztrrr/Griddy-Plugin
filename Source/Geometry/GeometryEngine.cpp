#include "Geometry/GeometryEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Griddy
{

Vec2 GeometryOutput::WorldToLocal(const Vec2& physicalPt) const
{
    return rotation.WorldToLocal(centerPhysical, physicalPt);
}

double GeometryOutput::SignedDistance(const Vec2& physicalPt) const
{
    const Vec2 local = WorldToLocal(physicalPt);
    const double dx = std::abs(local.x) - halfWidth;
    const double dy = std::abs(local.y) - halfHeight;

    const double outDist = std::hypot(std::max(dx, 0.0), std::max(dy, 0.0));
    const double inDist = std::min(std::max(dx, dy), 0.0);
    return outDist + inDist;
}

bool GeometryOutput::Contains(const Vec2& physicalPt) const
{
    if (isZeroArea)
    {
        return false;
    }
    const Vec2 local = WorldToLocal(physicalPt);
    return std::abs(local.x) <= halfWidth && std::abs(local.y) <= halfHeight;
}

double GeometryOutput::DistanceToBoundary(const Vec2& physicalPt) const
{
    return std::abs(SignedDistance(physicalPt));
}

double GeometryOutput::InsideDistanceToBoundary(const Vec2& physicalPt) const
{
    if (isZeroArea)
    {
        return 0.0;
    }
    return std::max(0.0, -SignedDistance(physicalPt));
}

bool GeometryEngine::ClipInfiniteLineToBounds(
    const Vec2& origin,
    const Vec2& direction,
    const Bounds2D& bounds,
    double& outTMin,
    double& outTMax)
{
    if (bounds.IsEmpty())
    {
        return false;
    }

    const Vec2 dir = direction.Normalized({0.0, 0.0});
    if (dir.LengthSq() <= 1e-12)
    {
        return false;
    }

    double tMin = -std::numeric_limits<double>::infinity();
    double tMax = std::numeric_limits<double>::infinity();
    constexpr double kAxisEps = 1e-12;

    auto clipAxis = [&](double o, double d, double bMin, double bMax) -> bool {
        if (std::abs(d) <= kAxisEps)
        {
            return o >= bMin && o <= bMax;
        }
        double t0 = (bMin - o) / d;
        double t1 = (bMax - o) / d;
        if (t0 > t1)
        {
            std::swap(t0, t1);
        }
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        return tMin <= tMax;
    };

    if (!clipAxis(origin.x, dir.x, bounds.left, bounds.right))
    {
        return false;
    }
    if (!clipAxis(origin.y, dir.y, bounds.top, bounds.bottom))
    {
        return false;
    }

    if (!std::isfinite(tMin) || !std::isfinite(tMax))
    {
        return false;
    }

    outTMin = tMin;
    outTMax = tMax;
    return true;
}

GeometryOutput GeometryEngine::Evaluate(const GeometryInput& input)
{
    GeometryOutput out;
    out.mapping = input.mapping;

    // 1. Convert input points and clip bounds to canonical square-pixel physical space
    const Vec2 p1Phys = input.mapping.LayerToPhysical(input.p1Layer);
    const Vec2 p2Phys = input.mapping.LayerToPhysical(input.p2Layer);
    out.clipBoundsPhysical = input.mapping.LayerBoundsToPhysical(input.clipBoundsLayer);

    // 2. Normalize corner coordinates (guarantees left <= right, top <= bottom regardless of P1/P2 order)
    out.unscaledRectPhysical = NormalizedRectangle::FromPoints(p1Phys, p2Phys);
    out.centerPhysical = out.unscaledRectPhysical.Center();
    const Vec2 baseHalf = out.unscaledRectPhysical.HalfExtents();
    out.baseHalfWidth = baseHalf.x;
    out.baseHalfHeight = baseHalf.y;

    // 3. Apply uniform scaling around geometric center
    out.scaleFactor = std::max(0.0, input.sizePercent / 100.0);
    out.halfWidth = out.baseHalfWidth * out.scaleFactor;
    out.halfHeight = out.baseHalfHeight * out.scaleFactor;
    out.isZeroArea = (out.halfWidth <= 1e-9 || out.halfHeight <= 1e-9);

    // 4. Compute rotation basis around geometric center
    out.rotation = RotationBasis::FromDegrees(input.rotationDegrees);

    // 5. Generate transformed rectangle corners (TL, TR, BR, BL)
    const Vec2 localCorners[4] = {
        {-out.halfWidth, -out.halfHeight},
        {+out.halfWidth, -out.halfHeight},
        {+out.halfWidth, +out.halfHeight},
        {-out.halfWidth, +out.halfHeight},
    };
    for (int i = 0; i < 4; ++i)
    {
        out.cornersPhysical[i] = out.rotation.LocalToWorld(out.centerPhysical, localCorners[i]);
        out.cornersLayer[i] = out.mapping.PhysicalToLayer(out.cornersPhysical[i]);
    }

    // 6. Generate the 4 rectangle-attached lines extending infinitely and clipped to bounds
    const Vec2 lineOrigins[4] = {
        out.rotation.LocalToWorld(out.centerPhysical, {-out.halfWidth, 0.0}),
        out.rotation.LocalToWorld(out.centerPhysical, {+out.halfWidth, 0.0}),
        out.rotation.LocalToWorld(out.centerPhysical, {0.0, -out.halfHeight}),
        out.rotation.LocalToWorld(out.centerPhysical, {0.0, +out.halfHeight}),
    };
    const Vec2 lineDirs[4] = {
        out.rotation.axisV,
        out.rotation.axisV,
        out.rotation.axisU,
        out.rotation.axisU,
    };

    for (int i = 0; i < 4; ++i)
    {
        GridLineGeometry& line = out.lines[i];
        line.origin = lineOrigins[i];
        line.direction = lineDirs[i];
        double t0 = 0.0;
        double t1 = 0.0;
        line.intersectsBounds = ClipInfiniteLineToBounds(
            line.origin,
            line.direction,
            out.clipBoundsPhysical,
            t0,
            t1);
        if (line.intersectsBounds)
        {
            line.tMin = t0;
            line.tMax = t1;
            line.startPoint = line.origin + line.direction * t0;
            line.endPoint = line.origin + line.direction * t1;
        }
    }

    return out;
}

bool GeometryEngine::SolveP1P2FromCornerDrag(
    int draggedCornerIndex,
    const Vec2& newCornerPhys,
    const Vec2& anchorCornerPhys,
    double sizePercent,
    double rotationDegrees,
    bool p1WasLeft,
    bool p1WasTop,
    Vec2& outP1Phys,
    Vec2& outP2Phys)
{
    const double scale = sizePercent / 100.0;
    if (scale <= 1e-4 || draggedCornerIndex < 0 || draggedCornerIndex > 3)
    {
        return false;
    }

    const double sx = (draggedCornerIndex == 1 || draggedCornerIndex == 2) ? 1.0 : -1.0;
    const double sy = (draggedCornerIndex == 2 || draggedCornerIndex == 3) ? 1.0 : -1.0;

    const RotationBasis rot = RotationBasis::FromDegrees(rotationDegrees);
    const Vec2 newCenter = 0.5 * (newCornerPhys + anchorCornerPhys);
    const Vec2 deltaHalf = 0.5 * (newCornerPhys - anchorCornerPhys);

    const double signedBaseHalfW = (deltaHalf.Dot(rot.axisU) * sx) / scale;
    const double signedBaseHalfH = (deltaHalf.Dot(rot.axisV) * sy) / scale;

    const double p1SignX = p1WasLeft ? -1.0 : 1.0;
    const double p1SignY = p1WasTop ? -1.0 : 1.0;

    outP1Phys = {
        newCenter.x + p1SignX * signedBaseHalfW,
        newCenter.y + p1SignY * signedBaseHalfH
    };
    outP2Phys = {
        newCenter.x - p1SignX * signedBaseHalfW,
        newCenter.y - p1SignY * signedBaseHalfH
    };
    return true;
}

} // namespace Griddy
