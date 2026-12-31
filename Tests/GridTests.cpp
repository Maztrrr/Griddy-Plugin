#include "Rendering/GridRenderer.h"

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

Griddy::GeometryOutput MakeTestGeom(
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
    return Griddy::GeometryEngine::Evaluate(input);
}

void TestLinesToggle()
{
    const auto g = MakeTestGeom({480.0, 270.0}, {1440.0, 810.0});
    Griddy::GridStyleParams style;
    style.enabled = false;
    const auto cov = Griddy::GridRenderer::EvaluateCoverage(g, style, {480.0, 540.0}, 1.0);
    ExpectNear(cov.totalAlpha, 0.0, 1e-9, "disabled lines must produce zero alpha");
}

void TestSolidLinesAndThickness()
{
    const auto g = MakeTestGeom({480.0, 270.0}, {1440.0, 810.0});
    Griddy::GridStyleParams style;
    style.enabled = true;
    style.lineSize = 10.0; // half = 5.0
    style.gap = 0.0;       // solid

    // Center of left vertical line (x=480)
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {480.0, 100.0}, 1.0).fillCoverage,
        1.0,
        1e-9,
        "solid line center full coverage");

    // 4px off center (inside 5px half-thickness)
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {484.0, 100.0}, 1.0).fillCoverage,
        1.0,
        1e-9,
        "inside line thickness");

    // Exactly on edge (5px off center) -> 0.5 AA coverage
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {485.0, 100.0}, 1.0).fillCoverage,
        0.5,
        1e-9,
        "edge AA half coverage");

    // Outside AA reach (6px off center) -> 0.0
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {486.0, 100.0}, 1.0).fillCoverage,
        0.0,
        1e-9,
        "outside line thickness");

    // All 4 lines reach across composition bounds
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {1440.0, 1050.0}, 1.0).fillCoverage,
        1.0,
        1e-9,
        "right vertical line reaches bottom comp edge");
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {50.0, 270.0}, 1.0).fillCoverage,
        1.0,
        1e-9,
        "top horizontal line reaches left comp edge");
    ExpectNear(
        Griddy::GridRenderer::EvaluateCoverage(g, style, {1880.0, 810.0}, 1.0).fillCoverage,
        1.0,
        1e-9,
        "bottom horizontal line reaches right comp edge");
}

void TestDashConsistencyAcrossRotationAndSize()
{
    Griddy::GridStyleParams style;
    style.enabled = true;
    style.lineSize = 6.0;
    style.gap = 20.0; // 20px dash, 20px gap, period = 40px

    const auto g0 = MakeTestGeom({500.0, 300.0}, {1000.0, 700.0}, 100.0, 0.0);
    // Line 0 is at u = -250. Along v: t=0 is inside dash [-10, +10]; t=20 is center of gap; t=40 is next dash.
    const Griddy::Vec2 dashPt0 = g0.rotation.LocalToWorld(g0.centerPhysical, {-g0.halfWidth, 0.0});
    const Griddy::Vec2 gapPt0 = g0.rotation.LocalToWorld(g0.centerPhysical, {-g0.halfWidth, 20.0});
    const Griddy::Vec2 nextDash0 = g0.rotation.LocalToWorld(g0.centerPhysical, {-g0.halfWidth, 40.0});

    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(g0, style, dashPt0, 1.0).fillCoverage, 1.0, 1e-9, "t=0 dash");
    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(g0, style, gapPt0, 1.0).fillCoverage, 0.0, 1e-9, "t=20 gap");
    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(g0, style, nextDash0, 1.0).fillCoverage, 1.0, 1e-9, "t=40 dash");

    // Rotate 37 degrees and scale to 180%: dash & gap spacing along the line must remain identical
    const auto gRot = MakeTestGeom({500.0, 300.0}, {1000.0, 700.0}, 180.0, 37.0);
    const Griddy::Vec2 dashPtR = gRot.rotation.LocalToWorld(gRot.centerPhysical, {-gRot.halfWidth, 0.0});
    const Griddy::Vec2 gapPtR = gRot.rotation.LocalToWorld(gRot.centerPhysical, {-gRot.halfWidth, 20.0});
    const Griddy::Vec2 nextDashR = gRot.rotation.LocalToWorld(gRot.centerPhysical, {-gRot.halfWidth, 40.0});

    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(gRot, style, dashPtR, 1.0).fillCoverage, 1.0, 1e-9, "rot t=0 dash");
    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(gRot, style, gapPtR, 1.0).fillCoverage, 0.0, 1e-9, "rot t=20 gap");
    ExpectNear(Griddy::GridRenderer::EvaluateCoverage(gRot, style, nextDashR, 1.0).fillCoverage, 1.0, 1e-9, "rot t=40 dash");
}

void TestOutlineAndIntersection()
{
    const auto g = MakeTestGeom({480.0, 270.0}, {1440.0, 810.0});
    Griddy::GridStyleParams style;
    style.enabled = true;
    style.lineSize = 6.0; // half = 3
    style.gap = 0.0;
    style.outlineEnabled = true;
    style.outlineThickness = 4.0; // outer half = 3 + 4 = 7

    // Inside inner line (x=480) -> fill=1, outline=0
    const auto innerCov = Griddy::GridRenderer::EvaluateCoverage(g, style, {480.0, 100.0}, 1.0);
    ExpectNear(innerCov.fillCoverage, 1.0, 1e-9, "outline test inner fill");
    ExpectNear(innerCov.outlineCoverage, 0.0, 1e-9, "outline test inner has no outline");

    // In outline band (x=485, 5px from line center) -> fill=0, outline=1
    const auto outCov = Griddy::GridRenderer::EvaluateCoverage(g, style, {485.0, 100.0}, 1.0);
    ExpectNear(outCov.fillCoverage, 0.0, 1e-9, "outline band fill is 0");
    ExpectNear(outCov.outlineCoverage, 1.0, 1e-9, "outline band outline is 1");

    // At corner intersection (480, 270) -> fill=1, outline=0 (clean merged intersection!)
    const auto cornerCov = Griddy::GridRenderer::EvaluateCoverage(g, style, {480.0, 270.0}, 1.0);
    ExpectNear(cornerCov.fillCoverage, 1.0, 1e-9, "corner intersection fill merged");
    ExpectNear(cornerCov.outlineCoverage, 0.0, 1e-9, "corner intersection has no internal outline seam");
}

void TestTaperWithRotation()
{
    const auto g = MakeTestGeom({480.0, 270.0}, {1440.0, 810.0}, 100.0, 25.0);
    const auto& line = g.lines[0];
    ExpectTrue(line.intersectsBounds, "rotated line hits bounds");

    const double tMid = 0.5 * (line.tMin + line.tMax);
    const double tNearEdge = line.tMax - 20.0;
    const double tAtEdge = line.tMax;

    const double fMid = Griddy::GridRenderer::ComputeTaperFactor(line, tMid, true, 50.0);
    const double fNear = Griddy::GridRenderer::ComputeTaperFactor(line, tNearEdge, true, 50.0);
    const double fEdge = Griddy::GridRenderer::ComputeTaperFactor(line, tAtEdge, true, 50.0);

    ExpectNear(fMid, 1.0, 1e-9, "midpoint unaffected by 50% taper");
    ExpectTrue(fNear > 0.0 && fNear < 1.0, "near endpoint partially tapered");
    ExpectNear(fEdge, 0.0, 1e-9, "at composition boundary tapers to 0");

    // Taper disabled or 0% -> always 1.0
    ExpectNear(Griddy::GridRenderer::ComputeTaperFactor(line, tAtEdge, false, 50.0), 1.0, 1e-9, "taper off");
    ExpectNear(Griddy::GridRenderer::ComputeTaperFactor(line, tAtEdge, true, 0.0), 1.0, 1e-9, "taper 0%");
}

} // namespace

int main()
{
    try
    {
        TestLinesToggle();
        TestSolidLinesAndThickness();
        TestDashConsistencyAcrossRotationAndSize();
        TestOutlineAndIntersection();
        TestTaperWithRotation();

        std::cout << "All Griddy GridRenderer tests passed." << std::endl;
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "TEST FAILURE: " << ex.what() << std::endl;
        return 1;
    }
}
