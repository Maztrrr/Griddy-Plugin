#include "Rendering/PixelProcessor.h"
#include "Blur/BlurInterface.h"
#include "Blur/CPUBlur.h"
#include "Rendering/GridRenderer.h"
#include "Rendering/MaskGenerator.h"
#include "Utilities/PixelFormatUtils.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace Griddy
{

namespace
{

inline double Clamp01(double v)
{
    return std::max(0.0, std::min(1.0, v));
}

inline uint8_t FloatToChan8(double v)
{
    return static_cast<uint8_t>(std::lround(Clamp01(v) * 255.0));
}

inline A_u_short FloatToChan16(double v)
{
    return static_cast<A_u_short>(std::lround(Clamp01(v) * static_cast<double>(PF_MAX_CHAN16)));
}

inline double ComputePhysicalAAWidth(const CoordinateMapping& mapping)
{
    const double stepX = mapping.pixelAspectRatio / mapping.downsampleX;
    const double stepY = 1.0 / mapping.downsampleY;
    return std::max(0.75, std::max(stepX, stepY));
}

template <typename Fn>
void ParallelForRows(int height, Fn fn)
{
    if (height <= 0)
    {
        return;
    }
    const unsigned hw = std::thread::hardware_concurrency();
    const int numThreads = std::min(height, std::max(1, static_cast<int>(hw == 0 ? 4 : hw)));
    if (numThreads <= 1 || height < 32)
    {
        fn(0, height);
        return;
    }

    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(numThreads - 1));
    const int chunk = (height + numThreads - 1) / numThreads;
    for (int t = 1; t < numThreads; ++t)
    {
        const int y0 = t * chunk;
        const int y1 = std::min(height, y0 + chunk);
        if (y0 < y1)
        {
            workers.emplace_back(fn, y0, y1);
        }
    }
    fn(0, std::min(height, chunk));
    for (auto& w : workers)
    {
        w.join();
    }
}

struct CompositeParams
{
    bool hasBlur = false;
    bool hasFill = false;
    double fillOpacity = 0.0;
    FloatColorRGBA fillColor;
    double insideFeather = 0.0;
    GridStyleParams gridStyle;
    double aaWidth = 1.0;
    double gridMaxPerpReach = 0.0;
    bool hasCorners = false;
    double cornerMaxReach = 0.0;
    const EvaluatedParams* evalParams = nullptr;
    const CustomIconBuffer* customIcon = nullptr;
};

CompositeParams BuildCompositeParams(
    const EvaluatedParams& params,
    const CoordinateMapping& mapping,
    const CustomIconBuffer* customIcon)
{
    CompositeParams cp;
    cp.hasBlur = (params.blurAmount > 1e-4);
    cp.fillOpacity = Clamp01(params.fillOpacityPercent / 100.0);
    cp.hasFill = params.fillEnabled && (cp.fillOpacity > 1e-6);
    cp.fillColor = params.fillColor;
    cp.insideFeather = std::max(0.0, params.insideFeather);
    cp.gridStyle = GridStyleParams::FromEvaluatedParams(params);
    cp.aaWidth = ComputePhysicalAAWidth(mapping);
    cp.evalParams = &params;
    cp.customIcon = customIcon;

    if (cp.gridStyle.enabled)
    {
        const double halfLine = 0.5 * std::max(0.0, cp.gridStyle.lineSize);
        const double outThick = cp.gridStyle.outlineEnabled ? std::max(0.0, cp.gridStyle.outlineThickness) : 0.0;
        cp.gridMaxPerpReach = halfLine + outThick + cp.aaWidth;
    }

    cp.hasCorners = params.cornerPointsEnabled && (params.cornerSize > 0.0);
    if (cp.hasCorners)
    {
        const double outThick = params.outlineEnabled ? std::max(0.0, params.outlineThickness) : 0.0;
        cp.cornerMaxReach = 0.5 * params.cornerSize + outThick + cp.aaWidth + 1.0;
    }
    return cp;
}

inline void CompositePixel(
    const GeometryOutput& geom,
    const CompositeParams& cp,
    const Vec2& physPt,
    double localU,
    double localV,
    double sharpA,
    double sharpR,
    double sharpG,
    double sharpB,
    double blurA,
    double blurR,
    double blurG,
    double blurB,
    double& outA,
    double& outR,
    double& outG,
    double& outB)
{
    double a = sharpA;
    double r = sharpR;
    double g = sharpG;
    double b = sharpB;

    const double outsideMask = MaskGenerator::EvaluateOutsideMaskFromLocal(
        localU,
        localV,
        geom.halfWidth,
        geom.halfHeight,
        geom.isZeroArea,
        cp.insideFeather);

    if (outsideMask > 0.0)
    {
        if (cp.hasBlur)
        {
            const double invM = 1.0 - outsideMask;
            a = sharpA * invM + blurA * outsideMask;
            r = sharpR * invM + blurR * outsideMask;
            g = sharpG * invM + blurG * outsideMask;
            b = sharpB * invM + blurB * outsideMask;
        }

        if (cp.hasFill)
        {
            const double fAlpha = cp.fillOpacity * outsideMask;
            const double invF = 1.0 - fAlpha;
            r = cp.fillColor.r * fAlpha + r * invF;
            g = cp.fillColor.g * fAlpha + g * invF;
            b = cp.fillColor.b * fAlpha + b * invF;
            a = fAlpha + a * invF;
        }
    }

    if (cp.gridStyle.enabled)
    {
        const bool nearGrid =
            (std::abs(localU + geom.halfWidth) <= cp.gridMaxPerpReach) ||
            (std::abs(localU - geom.halfWidth) <= cp.gridMaxPerpReach) ||
            (std::abs(localV + geom.halfHeight) <= cp.gridMaxPerpReach) ||
            (std::abs(localV - geom.halfHeight) <= cp.gridMaxPerpReach);

        if (nearGrid)
        {
            const GridCoverage cov = GridRenderer::EvaluateCoverage(geom, cp.gridStyle, physPt, cp.aaWidth);
            if (cov.totalAlpha > 0.0)
            {
                const double gridR = cp.gridStyle.lineColor.r * cov.fillCoverage + cp.gridStyle.outlineColor.r * cov.outlineCoverage;
                const double gridG = cp.gridStyle.lineColor.g * cov.fillCoverage + cp.gridStyle.outlineColor.g * cov.outlineCoverage;
                const double gridB = cp.gridStyle.lineColor.b * cov.fillCoverage + cp.gridStyle.outlineColor.b * cov.outlineCoverage;
                const double gridA = cov.totalAlpha;
                const double invG = 1.0 - gridA;

                r = gridR + r * invG;
                g = gridG + g * invG;
                b = gridB + b * invG;
                a = gridA + a * invG;
            }
        }
    }

    if (cp.hasCorners && cp.evalParams)
    {
        const bool nearCorner =
            (std::abs(std::abs(localU) - geom.halfWidth) <= cp.cornerMaxReach) &&
            (std::abs(std::abs(localV) - geom.halfHeight) <= cp.cornerMaxReach);

        if (nearCorner)
        {
            const CornerIconSample iconSample = CornerIconRenderer::EvaluateAtPoint(
                geom,
                *cp.evalParams,
                cp.customIcon,
                physPt,
                cp.aaWidth);

            if (iconSample.a > 0.0)
            {
                const double invI = 1.0 - std::min(1.0, iconSample.a);
                r = iconSample.r + r * invI;
                g = iconSample.g + g * invI;
                b = iconSample.b + b * invI;
                a = iconSample.a + a * invI;
            }
        }
    }

    outA = a;
    outR = r;
    outG = g;
    outB = b;
}

template <typename PixelT, typename LoadFn>
void UnpackWorldToFloat4(const PF_EffectWorld* world, std::vector<float>& outFloat4, LoadFn loadFn)
{
    const int w = world->width;
    const int h = world->height;
    outFloat4.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);

    ParallelForRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
        {
            const auto* srcRow = reinterpret_cast<const PixelT*>(
                reinterpret_cast<const uint8_t*>(world->data) + static_cast<size_t>(y) * world->rowbytes);
            float* dstRow = outFloat4.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
            for (int x = 0; x < w; ++x)
            {
                loadFn(srcRow[x], dstRow[x * 4 + 0], dstRow[x * 4 + 1], dstRow[x * 4 + 2], dstRow[x * 4 + 3]);
            }
        }
    });
}

template <typename PixelT, typename LoadFn, typename StoreFn>
void RenderWorldTyped(
    const GeometryOutput& geom,
    const CompositeParams& cp,
    const PF_EffectWorld* src,
    PF_EffectWorld* dst,
    const float* blurredFloat4,
    LoadFn loadFn,
    StoreFn storeFn)
{
    const int dstW = dst->width;
    const int dstH = dst->height;
    const bool hasSrc = (src != nullptr && src->data != nullptr && src->width > 0 && src->height > 0);
    const int srcW = hasSrc ? src->width : 0;
    const int srcH = hasSrc ? src->height : 0;
    const int srcOriginX = hasSrc ? src->origin_x : 0;
    const int srcOriginY = hasSrc ? src->origin_y : 0;
    const int dstOriginX = dst->origin_x;
    const int dstOriginY = dst->origin_y;

    const double stepPhysX = geom.mapping.pixelAspectRatio / geom.mapping.downsampleX;
    const Vec2 physOrigin = geom.mapping.BufferPixelCenterToPhysical(0.0, 0.0);
    const double stepPhysY = 1.0 / geom.mapping.downsampleY;

    const double duDx = stepPhysX * geom.rotation.axisU.x;
    const double dvDx = stepPhysX * geom.rotation.axisV.x;

    ParallelForRows(dstH, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
        {
            const int layerY = y + dstOriginY;
            const bool srcRowValid = hasSrc && (layerY >= srcOriginY) && (layerY < srcOriginY + srcH);
            const PixelT* srcRow = srcRowValid
                ? reinterpret_cast<const PixelT*>(
                    reinterpret_cast<const uint8_t*>(src->data) +
                    static_cast<size_t>(layerY - srcOriginY) * src->rowbytes)
                : nullptr;

            const float* blurRow = (blurredFloat4 && hasSrc)
                ? blurredFloat4 + static_cast<size_t>(std::max(0, std::min(srcH - 1, layerY - srcOriginY))) * static_cast<size_t>(srcW) * 4
                : nullptr;

            PixelT* dstRow = reinterpret_cast<PixelT*>(
                reinterpret_cast<uint8_t*>(dst->data) + static_cast<size_t>(y) * dst->rowbytes);

            const double py = physOrigin.y + static_cast<double>(y) * stepPhysY;
            Vec2 pt = {physOrigin.x, py};
            const Vec2 local0 = geom.WorldToLocal(pt);
            double u = local0.x;
            double v = local0.y;

            for (int x = 0; x < dstW; ++x)
            {
                const int sx = (x + dstOriginX) - srcOriginX;
                const bool srcPixelValid = srcRowValid && (sx >= 0) && (sx < srcW);

                // Fast-path: deep inside rectangle with no grid near this pixel -> exact copy
                const bool strictlyInside = !geom.isZeroArea
                    && (std::abs(u) < geom.halfWidth - cp.insideFeather)
                    && (std::abs(v) < geom.halfHeight - cp.insideFeather);
                const bool nearGrid = cp.gridStyle.enabled && (
                    (std::abs(u + geom.halfWidth) <= cp.gridMaxPerpReach) ||
                    (std::abs(u - geom.halfWidth) <= cp.gridMaxPerpReach) ||
                    (std::abs(v + geom.halfHeight) <= cp.gridMaxPerpReach) ||
                    (std::abs(v - geom.halfHeight) <= cp.gridMaxPerpReach));
                const bool nearCorner = cp.hasCorners && (
                    (std::abs(std::abs(u) - geom.halfWidth) <= cp.cornerMaxReach) &&
                    (std::abs(std::abs(v) - geom.halfHeight) <= cp.cornerMaxReach));

                if (strictlyInside && !nearGrid && !nearCorner)
                {
                    if (srcPixelValid)
                    {
                        dstRow[x] = srcRow[sx];
                    }
                    else
                    {
                        storeFn(dstRow[x], 0.0, 0.0, 0.0, 0.0);
                    }
                }
                else
                {
                    double sa = 0.0, sr = 0.0, sg = 0.0, sb = 0.0;
                    if (srcPixelValid)
                    {
                        float fa = 0.0f, fr = 0.0f, fg = 0.0f, fb = 0.0f;
                        loadFn(srcRow[sx], fa, fr, fg, fb);
                        sa = fa; sr = fr; sg = fg; sb = fb;
                    }

                    double ba = sa, br = sr, bg = sg, bb = sb;
                    if (blurRow)
                    {
                        const int clampedSX = std::max(0, std::min(srcW - 1, sx));
                        ba = blurRow[clampedSX * 4 + 0];
                        br = blurRow[clampedSX * 4 + 1];
                        bg = blurRow[clampedSX * 4 + 2];
                        bb = blurRow[clampedSX * 4 + 3];
                    }

                    double oa = 0.0, orr = 0.0, og = 0.0, ob = 0.0;
                    CompositePixel(geom, cp, pt, u, v, sa, sr, sg, sb, ba, br, bg, bb, oa, orr, og, ob);
                    storeFn(dstRow[x], oa, orr, og, ob);
                }

                pt.x += stepPhysX;
                u += duDx;
                v += dvDx;
            }
        }
    });
}

} // namespace

PF_Err PixelProcessor::RenderWorld(
    PF_InData* /*inData*/,
    PF_OutData* /*outData*/,
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    const PF_EffectWorld* src,
    const PF_EffectWorld* iconWorld,
    PF_EffectWorld* dst,
    PF_PixelFormat pixelFormat)
{
    if (!dst || !dst->data || BytesPerPixelForFormat(pixelFormat) == 0)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    CustomIconBuffer customIcon;
    const CustomIconBuffer* customIconPtr = nullptr;
    if (params.cornerPointsEnabled && iconWorld)
    {
        if (CornerIconRenderer::UnpackIconWorld(iconWorld, pixelFormat, customIcon))
        {
            customIconPtr = &customIcon;
        }
    }

    const CompositeParams cp = BuildCompositeParams(params, geom.mapping, customIconPtr);

    // Pure pass-through when blur, fill, grid lines, and corner icons are all inactive
    if (!cp.hasBlur && !cp.hasFill && !cp.gridStyle.enabled && !cp.hasCorners)
    {
        return CopyWorldWithOrigin(src, dst, pixelFormat);
    }

    const bool hasSrc = (src != nullptr && src->data != nullptr && src->width > 0 && src->height > 0);
    std::vector<float> blurIn;
    std::vector<float> blurOut;
    std::vector<float> blurScratch;

    const float* blurredPtr = nullptr;
    if (cp.hasBlur && hasSrc)
    {
        const double sigmaX = params.blurAmount * (geom.mapping.downsampleX / geom.mapping.pixelAspectRatio);
        const double sigmaY = params.blurAmount * geom.mapping.downsampleY;

        switch (pixelFormat)
        {
        case PF_PixelFormat_ARGB32:
            UnpackWorldToFloat4<PF_Pixel8>(src, blurIn, [](const PF_Pixel8& p, float& a, float& r, float& g, float& b) {
                constexpr float inv255 = 1.0f / 255.0f;
                a = static_cast<float>(p.alpha) * inv255;
                r = static_cast<float>(p.red) * inv255;
                g = static_cast<float>(p.green) * inv255;
                b = static_cast<float>(p.blue) * inv255;
            });
            break;

        case PF_PixelFormat_ARGB64:
            UnpackWorldToFloat4<PF_Pixel16>(src, blurIn, [](const PF_Pixel16& p, float& a, float& r, float& g, float& b) {
                constexpr float inv16 = 1.0f / static_cast<float>(PF_MAX_CHAN16);
                a = static_cast<float>(p.alpha) * inv16;
                r = static_cast<float>(p.red) * inv16;
                g = static_cast<float>(p.green) * inv16;
                b = static_cast<float>(p.blue) * inv16;
            });
            break;

        case PF_PixelFormat_ARGB128:
            UnpackWorldToFloat4<PF_PixelFloat>(src, blurIn, [](const PF_PixelFloat& p, float& a, float& r, float& g, float& b) {
                a = p.alpha;
                r = p.red;
                g = p.green;
                b = p.blue;
            });
            break;

        default:
            return PF_Err_BAD_CALLBACK_PARAM;
        }

        blurOut.resize(blurIn.size());
        blurScratch.resize(blurIn.size());
        CPUBlur::GaussianBlurFloat4(
            blurIn.data(),
            blurOut.data(),
            blurScratch.data(),
            src->width,
            src->height,
            sigmaX,
            sigmaY);
        blurredPtr = blurOut.data();
    }

    switch (pixelFormat)
    {
    case PF_PixelFormat_ARGB32:
        RenderWorldTyped<PF_Pixel8>(
            geom,
            cp,
            src,
            dst,
            blurredPtr,
            [](const PF_Pixel8& p, float& a, float& r, float& g, float& b) {
                constexpr float inv255 = 1.0f / 255.0f;
                a = static_cast<float>(p.alpha) * inv255;
                r = static_cast<float>(p.red) * inv255;
                g = static_cast<float>(p.green) * inv255;
                b = static_cast<float>(p.blue) * inv255;
            },
            [](PF_Pixel8& p, double a, double r, double g, double b) {
                p.alpha = FloatToChan8(a);
                p.red = FloatToChan8(r);
                p.green = FloatToChan8(g);
                p.blue = FloatToChan8(b);
            });
        return PF_Err_NONE;

    case PF_PixelFormat_ARGB64:
        RenderWorldTyped<PF_Pixel16>(
            geom,
            cp,
            src,
            dst,
            blurredPtr,
            [](const PF_Pixel16& p, float& a, float& r, float& g, float& b) {
                constexpr float inv16 = 1.0f / static_cast<float>(PF_MAX_CHAN16);
                a = static_cast<float>(p.alpha) * inv16;
                r = static_cast<float>(p.red) * inv16;
                g = static_cast<float>(p.green) * inv16;
                b = static_cast<float>(p.blue) * inv16;
            },
            [](PF_Pixel16& p, double a, double r, double g, double b) {
                p.alpha = FloatToChan16(a);
                p.red = FloatToChan16(r);
                p.green = FloatToChan16(g);
                p.blue = FloatToChan16(b);
            });
        return PF_Err_NONE;

    case PF_PixelFormat_ARGB128:
        RenderWorldTyped<PF_PixelFloat>(
            geom,
            cp,
            src,
            dst,
            blurredPtr,
            [](const PF_PixelFloat& p, float& a, float& r, float& g, float& b) {
                a = p.alpha;
                r = p.red;
                g = p.green;
                b = p.blue;
            },
            [](PF_PixelFloat& p, double a, double r, double g, double b) {
                p.alpha = static_cast<PF_FpShort>(a);
                p.red = static_cast<PF_FpShort>(r);
                p.green = static_cast<PF_FpShort>(g);
                p.blue = static_cast<PF_FpShort>(b);
            });
        return PF_Err_NONE;

    default:
        return PF_Err_BAD_CALLBACK_PARAM;
    }
}

void PixelProcessor::RenderFloat4Buffer(
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    const float* srcARGB,
    float* dstARGB,
    int width,
    int height,
    const CustomIconBuffer* customIcon)
{
    if (!srcARGB || !dstARGB || width <= 0 || height <= 0)
    {
        return;
    }

    const CompositeParams cp = BuildCompositeParams(params, geom.mapping, customIcon);

    std::vector<float> blurOut;
    std::vector<float> blurScratch;
    const float* blurredPtr = nullptr;

    if (cp.hasBlur)
    {
        const double sigmaX = params.blurAmount * (geom.mapping.downsampleX / geom.mapping.pixelAspectRatio);
        const double sigmaY = params.blurAmount * geom.mapping.downsampleY;
        const size_t totalFloats = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
        blurOut.resize(totalFloats);
        blurScratch.resize(totalFloats);
        CPUBlur::GaussianBlurFloat4(
            srcARGB,
            blurOut.data(),
            blurScratch.data(),
            width,
            height,
            sigmaX,
            sigmaY);
        blurredPtr = blurOut.data();
    }

    const double stepPhysX = geom.mapping.pixelAspectRatio / geom.mapping.downsampleX;
    const Vec2 physOrigin = geom.mapping.BufferPixelCenterToPhysical(0.0, 0.0);
    const double stepPhysY = 1.0 / geom.mapping.downsampleY;
    const double duDx = stepPhysX * geom.rotation.axisU.x;
    const double dvDx = stepPhysX * geom.rotation.axisV.x;

    for (int y = 0; y < height; ++y)
    {
        const double py = physOrigin.y + static_cast<double>(y) * stepPhysY;
        Vec2 pt = {physOrigin.x, py};
        const Vec2 local0 = geom.WorldToLocal(pt);
        double u = local0.x;
        double v = local0.y;

        for (int x = 0; x < width; ++x)
        {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
            const double sa = srcARGB[idx + 0];
            const double sr = srcARGB[idx + 1];
            const double sg = srcARGB[idx + 2];
            const double sb = srcARGB[idx + 3];

            const double ba = blurredPtr ? blurredPtr[idx + 0] : sa;
            const double br = blurredPtr ? blurredPtr[idx + 1] : sr;
            const double bg = blurredPtr ? blurredPtr[idx + 2] : sg;
            const double bb = blurredPtr ? blurredPtr[idx + 3] : sb;

            double oa = 0.0, orr = 0.0, og = 0.0, ob = 0.0;
            CompositePixel(geom, cp, pt, u, v, sa, sr, sg, sb, ba, br, bg, bb, oa, orr, og, ob);

            dstARGB[idx + 0] = static_cast<float>(oa);
            dstARGB[idx + 1] = static_cast<float>(orr);
            dstARGB[idx + 2] = static_cast<float>(og);
            dstARGB[idx + 3] = static_cast<float>(ob);

            pt.x += stepPhysX;
            u += duDx;
            v += dvDx;
        }
    }
}

} // namespace Griddy
