#pragma once

#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterEvaluation.h"

namespace Griddy
{

struct GridStyleParams
{
    bool enabled = true;
    double lineSize = 5.0;
    FloatColorRGBA lineColor = {1.0, 1.0, 1.0, 1.0};
    double gap = 12.0;
    bool outlineEnabled = false;
    double outlineThickness = 0.0;
    FloatColorRGBA outlineColor = {0.0, 0.0, 0.0, 1.0};
    bool taperEnabled = false;
    double taperValuePercent = 0.0;

    static GridStyleParams FromEvaluatedParams(const EvaluatedParams& params)
    {
        GridStyleParams s;
        s.enabled = params.linesEnabled;
        s.lineSize = params.lineSize;
        s.lineColor = params.lineColor;
        s.gap = params.gap;
        s.outlineEnabled = params.outlineEnabled;
        s.outlineThickness = params.outlineThickness;
        s.outlineColor = params.outlineColor;
        s.taperEnabled = params.taperEnabled;
        s.taperValuePercent = params.taperValuePercent;
        return s;
    }
};

struct GridCoverage
{
    double fillCoverage = 0.0;    // [0, 1]
    double outlineCoverage = 0.0; // [0, 1]
    double totalAlpha = 0.0;      // [0, 1] = fillCoverage + outlineCoverage
};

class GridRenderer
{
public:
    /**
     * Evaluates antialiased fill + outline coverage of all 4 rectangle-attached lines
     * at a single point in physical square-pixel space.
     */
    static GridCoverage EvaluateCoverage(
        const GeometryOutput& geom,
        const GridStyleParams& style,
        const Vec2& physicalPt,
        double aaWidthPhysical);

    /**
     * Computes physical-space taper multiplier in [0, 1] at parameter t along lineIndex [0..3].
     */
    static double ComputeTaperFactor(
        const GridLineGeometry& line,
        double tAlongLine,
        bool taperEnabled,
        double taperValuePercent);
};

} // namespace Griddy
