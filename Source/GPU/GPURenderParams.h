#pragma once

#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

namespace Griddy
{

/**
 * Plain-C POD parameter block shared verbatim between Host C++, CUDA, and OpenCL kernels.
 * Keeps 4-byte float alignment and zero STL/AE types.
 */
struct GriddyGPUParams
{
    // Geometry in physical square-pixel space
    float centerX;
    float centerY;
    float halfWidth;
    float halfHeight;
    float axisUx;
    float axisUy;
    float axisVx;
    float axisVy;
    int isZeroArea;

    // Coordinate mapping
    float downsampleX;
    float downsampleY;
    float pixelAspectRatio;
    float aaWidthPhysical;

    // Buffer dimensions & SmartFX origins
    int dstOriginX;
    int dstOriginY;
    int dstWidth;
    int dstHeight;
    int dstPitch;

    int srcOriginX;
    int srcOriginY;
    int srcWidth;
    int srcHeight;
    int srcPitch;
    int blurPitch;
    int hasInput;

    // Clip bounds in physical space
    float clipLeft;
    float clipTop;
    float clipRight;
    float clipBottom;

    // Clipped line parameters along local axis for lines 0..3
    float lineTMin[4];
    float lineTMax[4];
    int lineIntersects[4];

    // Grid styling
    int linesEnabled;
    float lineSize;
    float lineR;
    float lineG;
    float lineB;
    float gap;

    int outlineEnabled;
    float outlineThickness;
    float outlineR;
    float outlineG;
    float outlineB;

    int taperEnabled;
    float taperValuePercent;

    // Corner points
    int cornerPointsEnabled;
    float cornerSize;
    float cornerR;
    float cornerG;
    float cornerB;
    float cornerPhysX[4];
    float cornerPhysY[4];

    int hasCustomIcon;
    int iconWidth;
    int iconHeight;
    int iconPitch;

    // Blur, Feather, Fill
    int hasBlur;
    float insideFeather;
    int hasFill;
    float fillOpacity;
    float fillR;
    float fillG;
    float fillB;
};

inline GriddyGPUParams BuildGPUParams(
    const EvaluatedParams& p,
    const GeometryOutput& geom,
    int dstOriginX,
    int dstOriginY,
    int dstWidth,
    int dstHeight,
    int dstPitch,
    int srcOriginX,
    int srcOriginY,
    int srcWidth,
    int srcHeight,
    int srcPitch,
    int blurPitch,
    bool hasInput,
    bool hasBlur,
    int iconWidth,
    int iconHeight,
    int iconPitch,
    bool hasCustomIcon)
{
    GriddyGPUParams g{};
    g.centerX = static_cast<float>(geom.centerPhysical.x);
    g.centerY = static_cast<float>(geom.centerPhysical.y);
    g.halfWidth = static_cast<float>(geom.halfWidth);
    g.halfHeight = static_cast<float>(geom.halfHeight);
    g.axisUx = static_cast<float>(geom.rotation.axisU.x);
    g.axisUy = static_cast<float>(geom.rotation.axisU.y);
    g.axisVx = static_cast<float>(geom.rotation.axisV.x);
    g.axisVy = static_cast<float>(geom.rotation.axisV.y);
    g.isZeroArea = geom.isZeroArea ? 1 : 0;

    g.downsampleX = static_cast<float>(geom.mapping.downsampleX);
    g.downsampleY = static_cast<float>(geom.mapping.downsampleY);
    g.pixelAspectRatio = static_cast<float>(geom.mapping.pixelAspectRatio);
    const float stepX = g.pixelAspectRatio / g.downsampleX;
    const float stepY = 1.0f / g.downsampleY;
    g.aaWidthPhysical = (stepX > stepY ? stepX : stepY);
    if (g.aaWidthPhysical < 0.75f) g.aaWidthPhysical = 0.75f;

    g.dstOriginX = dstOriginX;
    g.dstOriginY = dstOriginY;
    g.dstWidth = dstWidth;
    g.dstHeight = dstHeight;
    g.dstPitch = dstPitch;

    g.srcOriginX = srcOriginX;
    g.srcOriginY = srcOriginY;
    g.srcWidth = srcWidth;
    g.srcHeight = srcHeight;
    g.srcPitch = srcPitch;
    g.blurPitch = blurPitch;
    g.hasInput = hasInput ? 1 : 0;

    g.clipLeft = static_cast<float>(geom.clipBoundsPhysical.left);
    g.clipTop = static_cast<float>(geom.clipBoundsPhysical.top);
    g.clipRight = static_cast<float>(geom.clipBoundsPhysical.right);
    g.clipBottom = static_cast<float>(geom.clipBoundsPhysical.bottom);

    for (int i = 0; i < 4; ++i)
    {
        g.lineTMin[i] = static_cast<float>(geom.lines[i].tMin);
        g.lineTMax[i] = static_cast<float>(geom.lines[i].tMax);
        g.lineIntersects[i] = geom.lines[i].intersectsBounds ? 1 : 0;
        g.cornerPhysX[i] = static_cast<float>(geom.cornersPhysical[i].x);
        g.cornerPhysY[i] = static_cast<float>(geom.cornersPhysical[i].y);
    }

    g.linesEnabled = p.linesEnabled ? 1 : 0;
    g.lineSize = static_cast<float>(p.lineSize);
    g.lineR = static_cast<float>(p.lineColor.r);
    g.lineG = static_cast<float>(p.lineColor.g);
    g.lineB = static_cast<float>(p.lineColor.b);
    g.gap = static_cast<float>(p.gap);

    g.outlineEnabled = p.outlineEnabled ? 1 : 0;
    g.outlineThickness = static_cast<float>(p.outlineThickness);
    g.outlineR = static_cast<float>(p.outlineColor.r);
    g.outlineG = static_cast<float>(p.outlineColor.g);
    g.outlineB = static_cast<float>(p.outlineColor.b);

    g.taperEnabled = p.taperEnabled ? 1 : 0;
    g.taperValuePercent = static_cast<float>(p.taperValuePercent);

    g.cornerPointsEnabled = p.cornerPointsEnabled ? 1 : 0;
    g.cornerSize = static_cast<float>(p.cornerSize);
    g.cornerR = static_cast<float>(p.cornerColor.r);
    g.cornerG = static_cast<float>(p.cornerColor.g);
    g.cornerB = static_cast<float>(p.cornerColor.b);

    g.hasCustomIcon = hasCustomIcon ? 1 : 0;
    g.iconWidth = iconWidth;
    g.iconHeight = iconHeight;
    g.iconPitch = iconPitch;

    g.hasBlur = hasBlur ? 1 : 0;
    g.insideFeather = static_cast<float>(p.insideFeather);
    const float fillOp = static_cast<float>(p.fillOpacityPercent / 100.0);
    const float clampedFillOp = (fillOp < 0.0f) ? 0.0f : ((fillOp > 1.0f) ? 1.0f : fillOp);
    g.hasFill = (p.fillEnabled && clampedFillOp > 1e-6f) ? 1 : 0;
    g.fillOpacity = clampedFillOp;
    g.fillR = static_cast<float>(p.fillColor.r);
    g.fillG = static_cast<float>(p.fillColor.g);
    g.fillB = static_cast<float>(p.fillColor.b);

    return g;
}

} // namespace Griddy
