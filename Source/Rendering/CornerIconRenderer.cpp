#include "Rendering/CornerIconRenderer.h"

#include "AE_EffectCB.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Griddy
{

namespace
{

inline double Clamp01(double v)
{
    return std::max(0.0, std::min(1.0, v));
}

inline double BoxSDF(double dx, double dy)
{
    const double outDist = std::hypot(std::max(dx, 0.0), std::max(dy, 0.0));
    const double inDist = std::min(std::max(dx, dy), 0.0);
    return outDist + inDist;
}

CornerIconSample SampleCustomIconBilinear(
    const CustomIconBuffer& icon,
    double du,
    double dv,
    double cornerSize)
{
    CornerIconSample out;
    if (!icon.IsValid() || cornerSize <= 1e-4)
    {
        return out;
    }

    const double maxDim = static_cast<double>(std::max(icon.width, icon.height));
    const double scaleToPx = maxDim / cornerSize;

    const double fx = du * scaleToPx + 0.5 * static_cast<double>(icon.width) - 0.5;
    const double fy = dv * scaleToPx + 0.5 * static_cast<double>(icon.height) - 0.5;

    if (fx <= -1.0 || fx >= static_cast<double>(icon.width) ||
        fy <= -1.0 || fy >= static_cast<double>(icon.height))
    {
        return out;
    }

    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const int x1 = x0 + 1;
    const int y1 = y0 + 1;
    const double tx = fx - static_cast<double>(x0);
    const double ty = fy - static_cast<double>(y0);

    auto fetch = [&](int ix, int iy, double weight) {
        if (ix < 0 || ix >= icon.width || iy < 0 || iy >= icon.height)
        {
            return;
        }
        const size_t idx = (static_cast<size_t>(iy) * static_cast<size_t>(icon.width) + static_cast<size_t>(ix)) * 4;
        out.a += weight * static_cast<double>(icon.argbFloat4[idx + 0]);
        out.r += weight * static_cast<double>(icon.argbFloat4[idx + 1]);
        out.g += weight * static_cast<double>(icon.argbFloat4[idx + 2]);
        out.b += weight * static_cast<double>(icon.argbFloat4[idx + 3]);
    };

    fetch(x0, y0, (1.0 - tx) * (1.0 - ty));
    fetch(x1, y0, tx * (1.0 - ty));
    fetch(x0, y1, (1.0 - tx) * ty);
    fetch(x1, y1, tx * ty);
    return out;
}

CornerIconSample EvaluateDefaultPlus(
    const EvaluatedParams& params,
    double du,
    double dv,
    double aaWidthPhysical)
{
    CornerIconSample out;
    const double iconSize = std::max(1.0, params.cornerSize);
    const double halfArm = 0.5 * iconSize;
    // Scale bar thickness proportionally with Corner Size so the entire '+' scales uniformly
    const double barThick = std::max(1.0, iconSize * 0.22);
    const double halfBar = 0.5 * barThick;
    const double outlineThick = params.outlineEnabled ? std::max(0.0, params.outlineThickness) : 0.0;
    const double maxReach = halfArm + outlineThick + aaWidthPhysical;

    const double adx = std::abs(du);
    const double ady = std::abs(dv);
    if (adx > maxReach || ady > maxReach)
    {
        return out;
    }

    const double sdfH = BoxSDF(adx - halfArm, ady - halfBar);
    const double sdfV = BoxSDF(adx - halfBar, ady - halfArm);
    const double sdfInner = std::min(sdfH, sdfV);

    const double aa = std::max(1e-4, aaWidthPhysical);
    const double fillCov = Clamp01(0.5 - sdfInner / aa);
    double outerCov = fillCov;
    if (outlineThick > 1e-6)
    {
        const double sdfOuter = sdfInner - outlineThick;
        outerCov = Clamp01(0.5 - sdfOuter / aa);
    }
    const double outlineCov = std::max(0.0, outerCov - fillCov);

    out.a = outerCov;
    out.r = params.cornerColor.r * fillCov + params.outlineColor.r * outlineCov;
    out.g = params.cornerColor.g * fillCov + params.outlineColor.g * outlineCov;
    out.b = params.cornerColor.b * fillCov + params.outlineColor.b * outlineCov;
    return out;
}

} // namespace

bool CornerIconRenderer::UnpackIconWorld(
    const PF_EffectWorld* iconWorld,
    PF_PixelFormat pixelFormat,
    CustomIconBuffer& outBuffer)
{
    outBuffer.width = 0;
    outBuffer.height = 0;
    outBuffer.argbFloat4.clear();

    if (!iconWorld || !iconWorld->data || iconWorld->width <= 0 || iconWorld->height <= 0)
    {
        return false;
    }

    const int w = iconWorld->width;
    const int h = iconWorld->height;
    outBuffer.width = w;
    outBuffer.height = h;
    outBuffer.argbFloat4.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);

    for (int y = 0; y < h; ++y)
    {
        float* dst = outBuffer.argbFloat4.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
        const uint8_t* srcRow = reinterpret_cast<const uint8_t*>(iconWorld->data) +
            static_cast<size_t>(y) * static_cast<size_t>(iconWorld->rowbytes);

        switch (pixelFormat)
        {
        case PF_PixelFormat_ARGB32: {
            constexpr float inv255 = 1.0f / 255.0f;
            const auto* row = reinterpret_cast<const PF_Pixel8*>(srcRow);
            for (int x = 0; x < w; ++x)
            {
                dst[x * 4 + 0] = static_cast<float>(row[x].alpha) * inv255;
                dst[x * 4 + 1] = static_cast<float>(row[x].red) * inv255;
                dst[x * 4 + 2] = static_cast<float>(row[x].green) * inv255;
                dst[x * 4 + 3] = static_cast<float>(row[x].blue) * inv255;
            }
            break;
        }
        case PF_PixelFormat_ARGB64: {
            constexpr float inv16 = 1.0f / static_cast<float>(PF_MAX_CHAN16);
            const auto* row = reinterpret_cast<const PF_Pixel16*>(srcRow);
            for (int x = 0; x < w; ++x)
            {
                dst[x * 4 + 0] = static_cast<float>(row[x].alpha) * inv16;
                dst[x * 4 + 1] = static_cast<float>(row[x].red) * inv16;
                dst[x * 4 + 2] = static_cast<float>(row[x].green) * inv16;
                dst[x * 4 + 3] = static_cast<float>(row[x].blue) * inv16;
            }
            break;
        }
        case PF_PixelFormat_ARGB128: {
            const auto* row = reinterpret_cast<const PF_PixelFloat*>(srcRow);
            for (int x = 0; x < w; ++x)
            {
                dst[x * 4 + 0] = row[x].alpha;
                dst[x * 4 + 1] = row[x].red;
                dst[x * 4 + 2] = row[x].green;
                dst[x * 4 + 3] = row[x].blue;
            }
            break;
        }
        default:
            outBuffer.width = 0;
            outBuffer.height = 0;
            outBuffer.argbFloat4.clear();
            return false;
        }
    }

    return true;
}

CornerIconSample CornerIconRenderer::EvaluateAtPoint(
    const GeometryOutput& geom,
    const EvaluatedParams& params,
    const CustomIconBuffer* customIcon,
    const Vec2& physicalPt,
    double aaWidthPhysical)
{
    CornerIconSample accum;
    if (!params.cornerPointsEnabled || params.cornerSize <= 0.0)
    {
        return accum;
    }

    const double outlineReach = params.outlineEnabled ? std::max(0.0, params.outlineThickness) : 0.0;
    const double boundRadius = 0.5 * params.cornerSize + outlineReach + aaWidthPhysical + 1.0;

    // Respect clip bounds
    if (physicalPt.x < geom.clipBoundsPhysical.left ||
        physicalPt.x > geom.clipBoundsPhysical.right ||
        physicalPt.y < geom.clipBoundsPhysical.top ||
        physicalPt.y > geom.clipBoundsPhysical.bottom)
    {
        return accum;
    }

    const bool useCustom = (customIcon != nullptr && customIcon->IsValid());

    for (int i = 0; i < 4; ++i)
    {
        const Vec2 delta = physicalPt - geom.cornersPhysical[i];
        if (std::abs(delta.x) > boundRadius * 1.42 || std::abs(delta.y) > boundRadius * 1.42)
        {
            continue;
        }

        const double du = delta.Dot(geom.rotation.axisU);
        const double dv = delta.Dot(geom.rotation.axisV);
        if (std::abs(du) > boundRadius || std::abs(dv) > boundRadius)
        {
            continue;
        }

        const CornerIconSample s = useCustom
            ? SampleCustomIconBilinear(*customIcon, du, dv, params.cornerSize)
            : EvaluateDefaultPlus(params, du, dv, aaWidthPhysical);

        if (s.a > 0.0)
        {
            // Porter-Duff Source Over into accum
            const double invS = 1.0 - std::min(1.0, s.a);
            accum.r = s.r + accum.r * invS;
            accum.g = s.g + accum.g * invS;
            accum.b = s.b + accum.b * invS;
            accum.a = s.a + accum.a * invS;
        }
    }

    return accum;
}

} // namespace Griddy
