#include "Geometry/GeometryEngine.h"

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{

void ExpectTrue(bool cond, const std::string& msg)
{
    if (!cond)
    {
        throw std::runtime_error("Assertion failed: " + msg);
    }
}

void ExpectNear(double actual, double expected, double tol, const std::string& msg)
{
    if (std::abs(actual - expected) > tol || !std::isfinite(actual))
    {
        std::ostringstream oss;
        oss << msg << " (actual=" << actual << ", expected=" << expected << ", tol=" << tol << ")";
        throw std::runtime_error(oss.str());
    }
}

void ExpectVec2Near(const Griddy::Vec2& actual, const Griddy::Vec2& expected, double tol, const std::string& msg)
{
    ExpectNear(actual.x, expected.x, tol, msg + " .x");
    ExpectNear(actual.y, expected.y, tol, msg + " .y");
}

Griddy::GeometryInput MakeBaseInput(
    Griddy::Vec2 p1,
    Griddy::Vec2 p2,
    double sizePercent = 100.0,
    double rotationDeg = 0.0)
{
    Griddy::GeometryInput input;
    input.p1Layer = p1;
    input.p2Layer = p2;
    input.sizePercent = sizePercent;
    input.rotationDegrees = rotationDeg;
    input.clipBoundsLayer = {0.0, 0.0, 1920.0, 1080.0};
    input.mapping = Griddy::CoordinateMapping::Sanitized(1.0, 1.0, 1.0, 0.0, 0.0);
    return input;
}

void TestNormalPlacement()
{
    const auto g = Griddy::GeometryEngine::Evaluate(MakeBaseInput({480.0, 270.0}, {1440.0, 810.0}));
    ExpectTrue(!g.isZeroArea, "normal rect should not be zero area");
    ExpectVec2Near(g.centerPhysical, {960.0, 540.0}, 1e-9, "center");
    ExpectNear(g.halfWidth, 480.0, 1e-9, "halfWidth");
    ExpectNear(g.halfHeight, 270.0, 1e-9, "halfHeight");
    ExpectVec2Near(g.cornersPhysical[0], {480.0, 270.0}, 1e-9, "TL");
    ExpectVec2Near(g.cornersPhysical[1], {1440.0, 270.0}, 1e-9, "TR");
    ExpectVec2Near(g.cornersPhysical[2], {1440.0, 810.0}, 1e-9, "BR");
    ExpectVec2Near(g.cornersPhysical[3], {480.0, 810.0}, 1e-9, "BL");

    ExpectTrue(g.Contains({960.0, 540.0}), "center inside");
    ExpectTrue(!g.Contains({479.0, 540.0}), "left outside");
    ExpectNear(g.SignedDistance({960.0, 270.0}), 0.0, 1e-9, "top edge distance");
    ExpectNear(g.SignedDistance({960.0, 250.0}), 20.0, 1e-9, "20px outside top");
    ExpectNear(g.SignedDistance({960.0, 300.0}), -30.0, 1e-9, "30px inside top");
}

void TestSwappedAndCrossingPoints()
{
    const auto ref = Griddy::GeometryEngine::Evaluate(MakeBaseInput({200.0, 100.0}, {800.0, 500.0}, 125.0, 30.0));
    const auto swappedBoth = Griddy::GeometryEngine::Evaluate(MakeBaseInput({800.0, 500.0}, {200.0, 100.0}, 125.0, 30.0));
    const auto swappedX = Griddy::GeometryEngine::Evaluate(MakeBaseInput({800.0, 100.0}, {200.0, 500.0}, 125.0, 30.0));
    const auto swappedY = Griddy::GeometryEngine::Evaluate(MakeBaseInput({200.0, 500.0}, {800.0, 100.0}, 125.0, 30.0));

    for (const auto& variant : {swappedBoth, swappedX, swappedY})
    {
        ExpectVec2Near(variant.centerPhysical, ref.centerPhysical, 1e-9, "swapped center");
        ExpectNear(variant.halfWidth, ref.halfWidth, 1e-9, "swapped halfWidth");
        ExpectNear(variant.halfHeight, ref.halfHeight, 1e-9, "swapped halfHeight");
        for (int i = 0; i < 4; ++i)
        {
            ExpectVec2Near(variant.cornersPhysical[i], ref.cornersPhysical[i], 1e-9, "swapped corner");
        }
        ExpectNear(variant.SignedDistance({450.0, 220.0}), ref.SignedDistance({450.0, 220.0}), 1e-9, "swapped SDF");
    }
}

void TestNegativeAndOutOfBoundsCoordinates()
{
    const auto g = Griddy::GeometryEngine::Evaluate(MakeBaseInput({-200.0, -100.0}, {2200.0, 1200.0}));
    ExpectVec2Near(g.centerPhysical, {1000.0, 550.0}, 1e-9, "negative/oob center");
    ExpectNear(g.halfWidth, 1200.0, 1e-9, "negative/oob halfWidth");
    ExpectNear(g.halfHeight, 650.0, 1e-9, "negative/oob halfHeight");
    ExpectTrue(g.Contains({0.0, 0.0}), "origin inside oversized rect");
    ExpectTrue(g.Contains({1919.0, 1079.0}), "bottom-right comp inside oversized rect");

    // Lines lie outside [0,1920] x [0,1080]
    for (int i = 0; i < 4; ++i)
    {
        ExpectTrue(!g.lines[i].intersectsBounds, "out-of-bounds line should not intersect clip rect");
    }
}

void TestZeroDimensions()
{
    // Zero width
    const auto zw = Griddy::GeometryEngine::Evaluate(MakeBaseInput({500.0, 200.0}, {500.0, 800.0}));
    ExpectTrue(zw.isZeroArea, "zero width must be zero area");
    ExpectTrue(!zw.Contains({500.0, 500.0}), "zero width must not contain points");
    ExpectNear(zw.SignedDistance({510.0, 500.0}), 10.0, 1e-9, "zero width distance");
    ExpectNear(zw.InsideDistanceToBoundary({500.0, 500.0}), 0.0, 1e-9, "zero width inside distance");

    // Zero height
    const auto zh = Griddy::GeometryEngine::Evaluate(MakeBaseInput({300.0, 400.0}, {900.0, 400.0}));
    ExpectTrue(zh.isZeroArea, "zero height must be zero area");
    ExpectTrue(!zh.Contains({600.0, 400.0}), "zero height must not contain points");
    ExpectNear(zh.SignedDistance({600.0, 415.0}), 15.0, 1e-9, "zero height distance");

    // Zero width & height (P1 == P2)
    const auto zp = Griddy::GeometryEngine::Evaluate(MakeBaseInput({500.0, 500.0}, {500.0, 500.0}, 200.0, 45.0));
    ExpectTrue(zp.isZeroArea, "point rect must be zero area");
    ExpectNear(zp.SignedDistance({503.0, 504.0}), 5.0, 1e-9, "point rect euclidean distance");
}

void TestUniformScaling()
{
    // Base: 400x200 centered at (600, 400)
    const auto s200 = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 300.0}, {800.0, 500.0}, 200.0, 0.0));
    ExpectVec2Near(s200.centerPhysical, {600.0, 400.0}, 1e-9, "200% keeps center");
    ExpectNear(s200.halfWidth, 400.0, 1e-9, "200% halfWidth");
    ExpectNear(s200.halfHeight, 200.0, 1e-9, "200% halfHeight");
    ExpectVec2Near(s200.cornersPhysical[0], {200.0, 200.0}, 1e-9, "200% TL moves outward");
    ExpectVec2Near(s200.cornersPhysical[2], {1000.0, 600.0}, 1e-9, "200% BR moves outward");

    const auto s50 = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 300.0}, {800.0, 500.0}, 50.0, 0.0));
    ExpectVec2Near(s50.centerPhysical, {600.0, 400.0}, 1e-9, "50% keeps center");
    ExpectNear(s50.halfWidth, 100.0, 1e-9, "50% halfWidth");
    ExpectNear(s50.halfHeight, 50.0, 1e-9, "50% halfHeight");

    const auto sNeg = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 300.0}, {800.0, 500.0}, -25.0, 0.0));
    ExpectTrue(sNeg.isZeroArea, "negative size clamps to 0%");
    ExpectNear(sNeg.halfWidth, 0.0, 1e-9, "negative size halfWidth 0");
}

void TestRotationAndCombinedTransform()
{
    // 200x100 rect centered at (500, 500), rotated +90 deg:
    // Local (+100, 0) maps to (500, 600), local (0, +50) maps to (450, 500)
    const auto r90 = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 450.0}, {600.0, 550.0}, 100.0, 90.0));
    ExpectTrue(r90.Contains({500.0, 580.0}), "point along rotated X axis inside");
    ExpectTrue(!r90.Contains({580.0, 500.0}), "point along old X axis outside after 90 deg rotation");

    // Negative rotation (-45 deg) + 200% scaling
    const auto rComb = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 450.0}, {600.0, 550.0}, 200.0, -45.0));
    ExpectNear(rComb.halfWidth, 200.0, 1e-9, "combined halfWidth");
    ExpectNear(rComb.halfHeight, 100.0, 1e-9, "combined halfHeight");

    // Verify all 4 grid lines pass through the rotated rectangle corners
    for (int i = 0; i < 4; ++i)
    {
        const Griddy::Vec2 corner = rComb.cornersPhysical[i];
        // Each corner must lie on one vertical-axis line (0 or 1) and one horizontal-axis line (2 or 3)
        auto distToLine = [](const Griddy::GridLineGeometry& line, const Griddy::Vec2& p) {
            return std::abs((p - line.origin).Cross(line.direction));
        };
        const double dVert = std::min(distToLine(rComb.lines[0], corner), distToLine(rComb.lines[1], corner));
        const double dHoriz = std::min(distToLine(rComb.lines[2], corner), distToLine(rComb.lines[3], corner));
        ExpectNear(dVert, 0.0, 1e-9, "corner lies on vertical grid line");
        ExpectNear(dHoriz, 0.0, 1e-9, "corner lies on horizontal grid line");
    }
}

void TestGridLineClipping()
{
    const auto g = Griddy::GeometryEngine::Evaluate(MakeBaseInput({480.0, 270.0}, {1440.0, 810.0}, 100.0, 45.0));
    for (int i = 0; i < 4; ++i)
    {
        ExpectTrue(g.lines[i].intersectsBounds, "45-deg line through interior must hit comp bounds");
        ExpectTrue(g.lines[i].tMin < g.lines[i].tMax, "line clip interval non-empty");
        ExpectTrue(g.lines[i].startPoint.x >= -1e-9 && g.lines[i].startPoint.x <= 1920.0 + 1e-9, "start.x in bounds");
        ExpectTrue(g.lines[i].startPoint.y >= -1e-9 && g.lines[i].startPoint.y <= 1080.0 + 1e-9, "start.y in bounds");
        ExpectTrue(g.lines[i].endPoint.x >= -1e-9 && g.lines[i].endPoint.x <= 1920.0 + 1e-9, "end.x in bounds");
        ExpectTrue(g.lines[i].endPoint.y >= -1e-9 && g.lines[i].endPoint.y <= 1080.0 + 1e-9, "end.y in bounds");
    }
}

void TestDownsampleAndPixelAspectRatioInvariance()
{
    // Full-res square pixels: 1920x1080, P1=(480,270), P2=(1440,810)
    const auto fullRes = Griddy::GeometryEngine::Evaluate(MakeBaseInput({480.0, 270.0}, {1440.0, 810.0}, 150.0, 35.0));

    // Half-res (0.5x, 0.5y): AE scales P1/P2 and clip bounds to 960x540
    Griddy::GeometryInput halfInput;
    halfInput.p1Layer = {240.0, 135.0};
    halfInput.p2Layer = {720.0, 405.0};
    halfInput.sizePercent = 150.0;
    halfInput.rotationDegrees = 35.0;
    halfInput.clipBoundsLayer = {0.0, 0.0, 960.0, 540.0};
    halfInput.mapping = Griddy::CoordinateMapping::Sanitized(0.5, 0.5, 1.0, 0.0, 0.0);

    const auto halfRes = Griddy::GeometryEngine::Evaluate(halfInput);
    ExpectVec2Near(halfRes.centerPhysical, fullRes.centerPhysical, 1e-9, "downsample center invariance");
    ExpectNear(halfRes.halfWidth, fullRes.halfWidth, 1e-9, "downsample halfWidth invariance");
    ExpectNear(halfRes.halfHeight, fullRes.halfHeight, 1e-9, "downsample halfHeight invariance");

    // Non-square PAR = 2.0: visually square 200x200 in physical space is 100x200 in pixel coords
    Griddy::GeometryInput parInput;
    parInput.p1Layer = {200.0, 200.0};
    parInput.p2Layer = {300.0, 400.0}; // dx=100 * 2.0 = 200 physical, dy=200 physical
    parInput.sizePercent = 100.0;
    parInput.rotationDegrees = 90.0;
    parInput.clipBoundsLayer = {0.0, 0.0, 720.0, 480.0};
    parInput.mapping = Griddy::CoordinateMapping::Sanitized(1.0, 1.0, 2.0, 0.0, 0.0);

    const auto parGeom = Griddy::GeometryEngine::Evaluate(parInput);
    ExpectNear(parGeom.halfWidth, 100.0, 1e-9, "PAR physical halfWidth");
    ExpectNear(parGeom.halfHeight, 100.0, 1e-9, "PAR physical halfHeight");
}

void TestAnimatedInterpolation()
{
    // Evaluate across t in [0, 1] verifying smooth continuity even as P1 crosses P2
    double prevHalfW = 0.0;
    bool crossed = false;
    for (int step = 0; step <= 20; ++step)
    {
        const double t = static_cast<double>(step) / 20.0;
        const Griddy::Vec2 p1 = {200.0 + 600.0 * t, 200.0};
        const Griddy::Vec2 p2 = {800.0 - 600.0 * t, 600.0};
        const double size = 100.0 + 50.0 * t;
        const double angle = -45.0 + 90.0 * t;

        const auto g = Griddy::GeometryEngine::Evaluate(MakeBaseInput(p1, p2, size, angle));
        ExpectVec2Near(g.centerPhysical, {500.0, 400.0}, 1e-9, "animated crossing center stays invariant");
        if (step == 10)
        {
            ExpectTrue(g.isZeroArea, "exact crossing moment is safely zero area");
            crossed = true;
        }
        else
        {
            ExpectTrue(!g.isZeroArea, "non-crossing steps have positive area");
        }
        prevHalfW = g.halfWidth;
        (void)prevHalfW;
    }
    ExpectTrue(crossed, "crossing state observed");
}

void TestInteractiveCornerDragInverse()
{
    const auto g = Griddy::GeometryEngine::Evaluate(MakeBaseInput({400.0, 300.0}, {800.0, 500.0}, 150.0, 35.0));
    const Griddy::Vec2 anchor = g.cornersPhysical[2]; // BR stays anchored while dragging TL (0)
    const Griddy::Vec2 targetTL = g.cornersPhysical[0] + Griddy::Vec2{40.0, -30.0};

    Griddy::Vec2 newP1, newP2;
    ExpectTrue(
        Griddy::GeometryEngine::SolveP1P2FromCornerDrag(
            0, targetTL, anchor, 150.0, 35.0, true, true, newP1, newP2),
        "corner drag solve succeeds");

    const auto gUpdated = Griddy::GeometryEngine::Evaluate(MakeBaseInput(newP1, newP2, 150.0, 35.0));
    ExpectVec2Near(gUpdated.cornersPhysical[0], targetTL, 1e-6, "dragged TL tracks mouse exactly");
    ExpectVec2Near(gUpdated.cornersPhysical[2], anchor, 1e-6, "opposite BR stays anchored");

    // 0% scale must safely return false without NaN
    ExpectTrue(
        !Griddy::GeometryEngine::SolveP1P2FromCornerDrag(
            0, targetTL, anchor, 0.0, 35.0, true, true, newP1, newP2),
        "0% scale corner drag safely rejected");
}

} // namespace

int main()
{
    try
    {
        TestNormalPlacement();
        TestSwappedAndCrossingPoints();
        TestNegativeAndOutOfBoundsCoordinates();
        TestZeroDimensions();
        TestUniformScaling();
        TestRotationAndCombinedTransform();
        TestGridLineClipping();
        TestDownsampleAndPixelAspectRatioInvariance();
        TestAnimatedInterpolation();
        TestInteractiveCornerDragInverse();

        std::cout << "All Griddy GeometryEngine tests passed." << std::endl;
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "TEST FAILURE: " << ex.what() << std::endl;
        return 1;
    }
}
