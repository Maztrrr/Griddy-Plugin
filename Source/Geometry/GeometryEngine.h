#pragma once

#include "Geometry/CoordinateMapping.h"
#include "Geometry/Rectangle.h"
#include "Geometry/Transformations.h"
#include "Geometry/Vec2.h"

namespace Griddy
{

struct GeometryInput
{
    Vec2 p1Layer;
    Vec2 p2Layer;
    double sizePercent = 100.0;
    double rotationDegrees = 0.0;
    Bounds2D clipBoundsLayer;
    CoordinateMapping mapping;
};

struct GridLineGeometry
{
    Vec2 origin;          // Point on line closest to rectangle center (physical space)
    Vec2 direction;       // Unit vector along line (physical space)
    bool intersectsBounds = false;
    double tMin = 0.0;    // Clipped parameter start along origin + t * direction
    double tMax = 0.0;    // Clipped parameter end along origin + t * direction
    Vec2 startPoint;      // Clipped start endpoint (physical space)
    Vec2 endPoint;        // Clipped end endpoint (physical space)
};

struct GeometryOutput
{
    CoordinateMapping mapping;
    NormalizedRectangle unscaledRectPhysical;
    Vec2 centerPhysical;
    double baseHalfWidth = 0.0;
    double baseHalfHeight = 0.0;
    double scaleFactor = 1.0;
    double halfWidth = 0.0;
    double halfHeight = 0.0;
    bool isZeroArea = true;
    RotationBasis rotation;

    // Normalized corners in order: 0=TopLeft, 1=TopRight, 2=BottomRight, 3=BottomLeft
    Vec2 cornersPhysical[4];
    Vec2 cornersLayer[4];

    Bounds2D clipBoundsPhysical;

    // Four rectangle-aligned lines:
    // 0: Vertical-axis line at u = -halfWidth
    // 1: Vertical-axis line at u = +halfWidth
    // 2: Horizontal-axis line at v = -halfHeight
    // 3: Horizontal-axis line at v = +halfHeight
    GridLineGeometry lines[4];

    Vec2 WorldToLocal(const Vec2& physicalPt) const;

    /**
     * Exact signed Euclidean distance in physical pixels to the rotated rectangle boundary:
     *   < 0 : strictly inside
     *   = 0 : on boundary
     *   > 0 : strictly outside
     */
    double SignedDistance(const Vec2& physicalPt) const;

    bool Contains(const Vec2& physicalPt) const;
    double DistanceToBoundary(const Vec2& physicalPt) const;
    double InsideDistanceToBoundary(const Vec2& physicalPt) const;
};

class GeometryEngine
{
public:
    static GeometryOutput Evaluate(const GeometryInput& input);

    static bool ClipInfiniteLineToBounds(
        const Vec2& origin,
        const Vec2& direction,
        const Bounds2D& bounds,
        double& outTMin,
        double& outTMax);

    /**
     * Inverse transform for interactive corner dragging: solves updated reference P1 & P2
     * when transformed corner (0=TL, 1=TR, 2=BR, 3=BL) is dragged to `newCornerPhys`
     * while anchoring `anchorCornerPhys` under current `sizePercent` and `rotationDegrees`.
     */
    static bool SolveP1P2FromCornerDrag(
        int draggedCornerIndex,
        const Vec2& newCornerPhys,
        const Vec2& anchorCornerPhys,
        double sizePercent,
        double rotationDegrees,
        bool p1WasLeft,
        bool p1WasTop,
        Vec2& outP1Phys,
        Vec2& outP2Phys);
};

} // namespace Griddy
