#include "Rendering/PixelProcessor.h"
#include "Rendering/MaskGenerator.h"

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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

std::vector<float> MakeCheckerboard(int w, int h)
{
    std::vector<float> buf(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0.0f);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            const bool white = ((x + y) % 2 == 0);
            const float val = white ? 1.0f : 0.0f;
            buf[idx + 0] = 1.0f;
            buf[idx + 1] = val;
            buf[idx + 2] = val;
            buf[idx + 3] = val;
        }
    }
    return buf;
}

Griddy::GeometryOutput MakeGeom(
    int w,
    int h,
    Griddy::Vec2 p1,
    Griddy::Vec2 p2,
    double sizePercent = 100.0,
    double rotDeg = 0.0)
{
    Griddy::GeometryInput in;
    in.p1Layer = p1;
    in.p2Layer = p2;
    in.sizePercent = sizePercent;
    in.rotationDegrees = rotDeg;
    in.clipBoundsLayer = {0.0, 0.0, static_cast<double>(w), static_cast<double>(h)};
    in.mapping = Griddy::CoordinateMapping::Sanitized(1.0, 1.0, 1.0, 0.0, 0.0);
    return Griddy::GeometryEngine::Evaluate(in);
}

Griddy::EvaluatedParams MakeBaseParams()
{
    Griddy::EvaluatedParams p;
    p.linesEnabled = false;
    p.blurAmount = 0.0;
    p.insideFeather = 0.0;
    p.fillEnabled = false;
    p.fillColor = {1.0, 0.0, 0.0, 1.0};
    p.fillOpacityPercent = 100.0;
    return p;
}

void TestBlurOnlyAndHardBoundary()
{
    const int W = 128, H = 128;
    const auto src = MakeCheckerboard(W, H);
    std::vector<float> dst(src.size(), 0.0f);

    const auto geom = MakeGeom(W, H, {32.0, 32.0}, {96.0, 96.0});
    auto p = MakeBaseParams();
    p.blurAmount = 5.0;
    p.insideFeather = 0.0;

    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);

    // Pixel strictly inside (e.g. x=64, y=64 -> even sum -> 1.0) must remain completely sharp
    const size_t inIdx = (64 * W + 64) * 4;
    ExpectNear(dst[inIdx + 1], src[inIdx + 1], 1e-6, "inside center sharp");

    // Pixel 1px inside boundary (x=32, center 32.5 -> inside [32, 96]) must be completely sharp
    const size_t nearInIdx = (64 * W + 32) * 4;
    ExpectNear(dst[nearInIdx + 1], src[nearInIdx + 1], 1e-6, "1px inside hard boundary remains sharp");

    // Pixel outside (x=10, y=10 -> checkerboard blurred toward ~0.5)
    const size_t outIdx = (10 * W + 10) * 4;
    ExpectNear(dst[outIdx + 1], 0.5, 0.05, "outside checkerboard blurred toward 0.5");
}

void TestInsideOnlyFeather()
{
    const int W = 128, H = 128;
    std::vector<float> src(W * H * 4, 0.0f);
    for (int i = 0; i < W * H; ++i)
    {
        src[i * 4 + 0] = 1.0f; // A=1, RGB=0 (black)
    }
    std::vector<float> dst(src.size(), 0.0f);

    const auto geom = MakeGeom(W, H, {32.0, 32.0}, {96.0, 96.0});
    auto p = MakeBaseParams();
    p.fillEnabled = true;
    p.fillColor = {1.0, 1.0, 1.0, 1.0};
    p.fillOpacityPercent = 100.0;
    p.insideFeather = 16.0;

    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);

    // Outside (x=31, center 31.5 < 32): must be 1.0 (never extends outside)
    ExpectNear(dst[(64 * W + 31) * 4 + 1], 1.0, 1e-5, "outside feather stays 1.0");
    // Just inside boundary (x=32, center 32.5, depth=0.5): near 1.0
    const float nearEdge = dst[(64 * W + 32) * 4 + 1];
    ExpectTrue(nearEdge > 0.9f && nearEdge < 1.0f, "just inside boundary starts transitioning");
    // Mid-feather (x=40, center 40.5, depth=8.5): intermediate value
    const float midFeather = dst[(64 * W + 40) * 4 + 1];
    ExpectTrue(midFeather > 0.2f && midFeather < 0.8f, "mid-feather smoothly transitions");
    // Beyond feather (x=50, center 50.5, depth=18.5 >= 16): completely 0.0
    ExpectNear(dst[(64 * W + 50) * 4 + 1], 0.0, 1e-5, "beyond inside feather is completely unaffected");
}

void TestFillOnlyAndOpacity()
{
    const int W = 64, H = 64;
    std::vector<float> src(W * H * 4, 0.0f);
    for (int i = 0; i < W * H; ++i)
    {
        src[i * 4 + 0] = 1.0f;
        src[i * 4 + 2] = 0.4f; // green = 0.4
    }
    std::vector<float> dst(src.size(), 0.0f);
    const auto geom = MakeGeom(W, H, {16.0, 16.0}, {48.0, 48.0});

    auto p = MakeBaseParams();
    p.fillEnabled = true;
    p.fillColor = {1.0, 0.0, 0.0, 1.0}; // red

    // 0% opacity -> underlying image
    p.fillOpacityPercent = 0.0;
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);
    ExpectNear(dst[(4 * W + 4) * 4 + 1], 0.0, 1e-5, "0% fill R");
    ExpectNear(dst[(4 * W + 4) * 4 + 2], 0.4, 1e-5, "0% fill G");

    // 50% opacity -> 50/50 blend outside, untouched inside
    p.fillOpacityPercent = 50.0;
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);
    ExpectNear(dst[(4 * W + 4) * 4 + 1], 0.5, 1e-5, "50% fill outside R");
    ExpectNear(dst[(4 * W + 4) * 4 + 2], 0.2, 1e-5, "50% fill outside G");
    ExpectNear(dst[(32 * W + 32) * 4 + 1], 0.0, 1e-5, "50% fill inside untouched R");
    ExpectNear(dst[(32 * W + 32) * 4 + 2], 0.4, 1e-5, "50% fill inside untouched G");

    // 100% opacity -> solid fill outside
    p.fillOpacityPercent = 100.0;
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);
    ExpectNear(dst[(4 * W + 4) * 4 + 1], 1.0, 1e-5, "100% fill outside R");
    ExpectNear(dst[(4 * W + 4) * 4 + 2], 0.0, 1e-5, "100% fill outside G");
}

void TestBlurAndFillSimultaneous()
{
    const int W = 128, H = 128;
    const auto src = MakeCheckerboard(W, H);
    std::vector<float> dst(src.size(), 0.0f);
    const auto geom = MakeGeom(W, H, {32.0, 32.0}, {96.0, 96.0});

    auto p = MakeBaseParams();
    p.blurAmount = 5.0;
    p.fillEnabled = true;
    p.fillColor = {0.0, 0.0, 1.0, 1.0}; // blue
    p.fillOpacityPercent = 50.0;

    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);

    // Outside blurred (~0.5, 0.5, 0.5) blended 50% with blue (0, 0, 1) -> (~0.25, ~0.25, ~0.75)
    const size_t outIdx = (10 * W + 10) * 4;
    ExpectNear(dst[outIdx + 1], 0.25, 0.03, "blur+fill R");
    ExpectNear(dst[outIdx + 2], 0.25, 0.03, "blur+fill G");
    ExpectNear(dst[outIdx + 3], 0.75, 0.03, "blur+fill B");

    // Inside remains sharp and unfilled
    const size_t inIdx = (64 * W + 64) * 4;
    ExpectNear(dst[inIdx + 1], src[inIdx + 1], 1e-6, "blur+fill inside sharp");
}

void TestTransparentAlphaAndHDRPreservation()
{
    const int W = 64, H = 64;
    // Left half opaque HDR white (2.5), right half fully transparent (0)
    std::vector<float> src(W * H * 4, 0.0f);
    for (int y = 0; y < H; ++y)
    {
        for (int x = 0; x < W / 2; ++x)
        {
            const size_t idx = (y * W + x) * 4;
            src[idx + 0] = 1.0f;
            src[idx + 1] = 2.5f;
            src[idx + 2] = 2.5f;
            src[idx + 3] = 2.5f;
        }
    }
    std::vector<float> dst(src.size(), 0.0f);

    // No blur, no fill -> HDR pass-through preserved without clamping
    const auto geom = MakeGeom(W, H, {16.0, 16.0}, {48.0, 48.0}, 100.0, 45.0);
    auto p = MakeBaseParams();
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);
    ExpectNear(dst[(32 * W + 8) * 4 + 1], 2.5, 1e-6, "HDR preserved when effects off");
    ExpectNear(dst[(32 * W + 56) * 4 + 0], 0.0, 1e-6, "transparent alpha preserved");

    // With blur ON, transparent far corner keeps A=0 and RGB=0 (no halos), inside HDR untouched
    p.blurAmount = 4.0;
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H);
    ExpectNear(dst[(32 * W + 60) * 4 + 0], 0.0, 1e-5, "far transparent corner stays alpha 0");
    ExpectNear(dst[(32 * W + 60) * 4 + 1], 0.0, 1e-5, "far transparent corner stays RGB 0");
    ExpectNear(dst[(32 * W + 24) * 4 + 1], 2.5, 1e-5, "inside rotated rect preserves HDR 2.5");
}

void TestZeroAreaAndRotatedMask()
{
    const int W = 64, H = 64;
    const auto src = MakeCheckerboard(W, H);
    std::vector<float> dst(src.size(), 0.0f);

    const auto zeroGeom = MakeGeom(W, H, {32.0, 32.0}, {32.0, 32.0}, 100.0, 30.0);
    auto p = MakeBaseParams();
    p.blurAmount = 4.0;
    p.fillEnabled = true;
    p.fillColor = {0.2, 0.4, 0.6, 1.0};
    p.fillOpacityPercent = 100.0;

    Griddy::PixelProcessor::RenderFloat4Buffer(p, zeroGeom, src.data(), dst.data(), W, H);
    // Entire image is outside zero-area rect -> all pixels filled
    ExpectNear(dst[(32 * W + 32) * 4 + 1], 0.2, 1e-5, "zero-area rect fills center too");
}

void TestCornerIconsDefaultPlusAndCustomLayer()
{
    const int W = 128, H = 128;
    std::vector<float> src(W * H * 4, 0.0f);
    for (int i = 0; i < W * H; ++i)
    {
        src[i * 4 + 0] = 1.0f; // opaque black
    }
    std::vector<float> dst(src.size(), 0.0f);

    const auto geom = MakeGeom(W, H, {32.0, 32.0}, {96.0, 96.0});
    auto p = MakeBaseParams();
    p.linesEnabled = false;
    p.lineSize = 2.0;
    p.lineColor = {1.0, 1.0, 1.0, 1.0};
    p.cornerPointsEnabled = true;
    p.cornerSize = 40.0; // proportional barThick = 40 * 0.22 = 8.8 (halfBar = 4.4)
    p.cornerColor = {0.0, 1.0, 0.5, 1.0};

    // 1. Default '+' icon uses cornerColor (NOT lineColor) and scales bar thickness with cornerSize
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H, nullptr);
    // Corner 0 is at (32, 32); pixel (32, 32) center (32.5, 32.5) is inside the '+'
    const size_t cIdx = (32 * W + 32) * 4;
    ExpectNear(dst[cIdx + 1], 0.0, 1e-4, "default + R matches cornerColor");
    ExpectNear(dst[cIdx + 2], 1.0, 1e-4, "default + G matches cornerColor");
    ExpectNear(dst[cIdx + 3], 0.5, 1e-4, "default + B matches cornerColor");
    // Pixel at (32, 35) is 3px off horizontal arm center -> inside 4.4px proportional halfBar!
    const size_t thickIdx = (35 * W + 32) * 4;
    ExpectNear(dst[thickIdx + 2], 1.0, 1e-4, "proportional + thickness scales with cornerSize");
    // Pixel (32 + 12, 32 + 12) is in the diagonal quadrant outside the '+' arms -> black
    const size_t diagIdx = (44 * W + 44) * 4;
    ExpectNear(dst[diagIdx + 2], 0.0, 1e-4, "outside + diagonal quadrant stays black");

    // 2. Custom icon buffer (solid red 8x8) stamps cleanly at all 4 corners
    Griddy::CustomIconBuffer customIcon;
    customIcon.width = 8;
    customIcon.height = 8;
    customIcon.argbFloat4.resize(8 * 8 * 4);
    for (int i = 0; i < 64; ++i)
    {
        customIcon.argbFloat4[i * 4 + 0] = 1.0f;
        customIcon.argbFloat4[i * 4 + 1] = 1.0f;
        customIcon.argbFloat4[i * 4 + 2] = 0.0f;
        customIcon.argbFloat4[i * 4 + 3] = 0.0f;
    }

    std::fill(dst.begin(), dst.end(), 0.0f);
    Griddy::PixelProcessor::RenderFloat4Buffer(p, geom, src.data(), dst.data(), W, H, &customIcon);
    // Bottom-right corner (96, 96) pixel (96, 96) center (96.5, 96.5) is red
    const size_t brIdx = (96 * W + 96) * 4;
    ExpectNear(dst[brIdx + 1], 1.0, 1e-4, "custom icon stamped at BR corner R");
    ExpectNear(dst[brIdx + 2], 0.0, 1e-4, "custom icon stamped at BR corner G");
}

} // namespace

int main()
{
    try
    {
        TestBlurOnlyAndHardBoundary();
        TestInsideOnlyFeather();
        TestFillOnlyAndOpacity();
        TestBlurAndFillSimultaneous();
        TestTransparentAlphaAndHDRPreservation();
        TestZeroAreaAndRotatedMask();
        TestCornerIconsDefaultPlusAndCustomLayer();

        std::cout << "All Griddy PixelProcessor tests passed." << std::endl;
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "TEST FAILURE: " << ex.what() << std::endl;
        return 1;
    }
}
