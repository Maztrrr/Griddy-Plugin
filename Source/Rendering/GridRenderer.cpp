#include "Rendering/GridRenderer.h"

#include <algorithm>
#include <cmath>

namespace Griddy
{

namespace
{

inline double Clamp01(double v)
{
    return std::max(0.0, std::min(1.0, v));
}

inline double Smoothstep01(double x)
{
    const double t = Clamp01(x);
    return t * t * (3.0 - 2.0 * t);
}

inline double BoxSDF(double dx, double dy)
{
    const double outDist = std::hypot(std::max(dx, 0.0), std::max(dy, 0.0));
    const double inDist = std::min(std::max(dx, dy), 0.0);
    return outDist + inDist;
}

} // namespace

double GridRenderer::ComputeTaperFactor(
    const GridLineGeometry& line,
    double tAlongLine,
    bool taperEnabled,
    double taperValuePercent)
{
    if (!taperEnabled || taperValuePercent <= 1e-6 || !line.intersectsBounds)
    {
        return 1.0;
    }

    const double span = line.tMax - line.tMin;
    if (span <= 1e-6)
    {
        return 0.0;
    }

    const double halfSpan = 0.5 * span;
    const double taperFraction = Clamp01(taperValuePercent / 100.0);
    const double taperLen = taperFraction * halfSpan;
    if (taperLen <= 1e-6)
    {
        return 1.0;
    }

    const double distToStart = std::max(0.0, tAlongLine - line.tMin);
    const double distToEnd = std::max(0.0, line.tMax - tAlongLine);
    const double distToEndpoint = std::min(distToStart, distToEnd);

    if (distToEndpoint >= taperLen)
    {
        return 1.0;
    }

    return Smoothstep01(distToEndpoint / taperLen);
}

GridCoverage GridRenderer::EvaluateCoverage(
    const GeometryOutput& geom,
    const GridStyleParams& style,
    const Vec2& physicalPt,
    double aaWidthPhysical)
{
    GridCoverage result;
    if (!style.enabled)
    {
        return result;
    }

    const double baseThickness = std::max(0.0, style.lineSize);
    const double baseOutline = style.outlineEnabled ? std::max(0.0, style.outlineThickness) : 0.0;
    if (baseThickness <= 1e-6 && baseOutline <= 1e-6)
    {
        return result;
    }

    // Respect composition/output clip bounds
    if (physicalPt.x < geom.clipBoundsPhysical.left ||
        physicalPt.x > geom.clipBoundsPhysical.right ||
        physicalPt.y < geom.clipBoundsPhysical.top ||
        physicalPt.y > geom.clipBoundsPhysical.bottom)
    {
        return result;
    }

    const double aa = std::max(1e-4, aaWidthPhysical);
    const Vec2 local = geom.WorldToLocal(physicalPt);

    // Line coordinates in the rotated rectangle frame:
    // Line 0 & 1: perpendicular distance to u = ±halfWidth, along-line parameter t = v
    // Line 2 & 3: perpendicular distance to v = ±halfHeight, along-line parameter t = u
    const double dPerp[4] = {
        std::abs(local.x + geom.halfWidth),
        std::abs(local.x - geom.halfWidth),
        std::abs(local.y + geom.halfHeight),
        std::abs(local.y - geom.halfHeight)
    };
    const double tAlong[4] = {
        local.y,
        local.y,
        local.x,
        local.x
    };

    const bool dashed = (style.gap > 1e-4);
    const double dashLen = dashed ? style.gap : 0.0;
    const double gapLen = dashed ? style.gap : 0.0;
    const double period = dashLen + gapLen;
    const double halfDash = 0.5 * dashLen;

    double maxFillCov = 0.0;
    double maxOuterCov = 0.0;

    for (int i = 0; i < 4; ++i)
    {
        const GridLineGeometry& line = geom.lines[i];
        if (!line.intersectsBounds)
        {
            continue;
        }

        const double taper = ComputeTaperFactor(
            line,
            tAlong[i],
            style.taperEnabled,
            style.taperValuePercent);

        const double effThickness = baseThickness * taper;
        const double effOutline = baseOutline * taper;
        if (effThickness <= 1e-6 && effOutline <= 1e-6)
        {
            continue;
        }

        const double halfInner = 0.5 * effThickness;
        const double halfOuter = halfInner + effOutline;

        double dAlongEdge = 0.0;
        if (dashed)
        {
            const double cellCenter = std::round(tAlong[i] / period) * period;
            const double distFromDashCenter = std::abs(tAlong[i] - cellCenter);
            dAlongEdge = distFromDashCenter - halfDash;
        }

        // Fast cull beyond AA + outline radius
        const double maxPerpReach = halfOuter + aa;
        if (dPerp[i] > maxPerpReach)
        {
            continue;
        }
        if (dashed && dAlongEdge > effOutline + aa)
        {
            continue;
        }

        double fillCov = 0.0;
        double outerCov = 0.0;

        if (!dashed)
        {
            if (effThickness > 1e-6)
            {
                const double sdfInner = dPerp[i] - halfInner;
                fillCov = Clamp01(0.5 - sdfInner / aa);
            }
            if (effOutline > 1e-6)
            {
                const double sdfOuter = dPerp[i] - halfOuter;
                outerCov = Clamp01(0.5 - sdfOuter / aa);
            }
            else
            {
                outerCov = fillCov;
            }
        }
        else
        {
            if (effThickness > 1e-6)
            {
                const double sdfInner = BoxSDF(dPerp[i] - halfInner, dAlongEdge);
                fillCov = Clamp01(0.5 - sdfInner / aa);
            }
            if (effOutline > 1e-6)
            {
                const double sdfOuter = BoxSDF(dPerp[i] - halfOuter, dAlongEdge - effOutline);
                outerCov = Clamp01(0.5 - sdfOuter / aa);
            }
            else
            {
                outerCov = fillCov;
            }
        }

        maxFillCov = std::max(maxFillCov, fillCov);
        maxOuterCov = std::max(maxOuterCov, outerCov);
    }

    result.fillCoverage = maxFillCov;
    result.outlineCoverage = std::max(0.0, maxOuterCov - maxFillCov);
    result.totalAlpha = maxOuterCov;
    return result;
}

} // namespace Griddy
