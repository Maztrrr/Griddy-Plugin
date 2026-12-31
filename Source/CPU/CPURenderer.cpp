#include "CPU/CPURenderer.h"
#include "Rendering/GridRenderer.h"
#include "Utilities/PixelFormatUtils.h"

#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AEFX_SuiteHandlerTemplate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Griddy
{

namespace
{

inline double ComputePhysicalAAWidth(const CoordinateMapping& mapping)
{
    const double stepX = mapping.pixelAspectRatio / mapping.downsampleX;
    const double stepY = 1.0 / mapping.downsampleY;
    return std::max(0.75, std::max(stepX, stepY));
}

inline uint8_t FloatToChan8(double v)
{
    const double clamped = std::max(0.0, std::min(1.0, v));
    return static_cast<uint8_t>(std::lround(clamped * 255.0));
}

inline A_u_short FloatToChan16(double v)
{
    const double clamped = std::max(0.0, std::min(1.0, v));
    return static_cast<A_u_short>(std::lround(clamped * static_cast<double>(PF_MAX_CHAN16)));
}

struct CPURenderContext
{
    PF_InData* inData = nullptr;
    const PF_EffectWorld* src = nullptr;
    PF_EffectWorld* dst = nullptr;
    PF_PixelFormat format = PF_PixelFormat_INVALID;
    const GeometryOutput* geom = nullptr;
    GridStyleParams gridStyle;
    double aaWidthPhysical = 1.0;
};

template <typename PixelT, typename LoadFn, typename StoreFn>
void RenderScanlineTyped(
    const CPURenderContext& ctx,
    A_long y,
    LoadFn loadPixel,
    StoreFn storePixel)
{
    const A_long dstW = ctx.dst->width;
    const A_long dstOriginX = ctx.dst->origin_x;
    const A_long dstOriginY = ctx.dst->origin_y;
    const A_long layerY = y + dstOriginY;

    const bool hasSrc = (ctx.src != nullptr && ctx.src->data != nullptr);
    const bool srcRowInBounds = hasSrc &&
        (layerY >= ctx.src->origin_y) &&
        (layerY < ctx.src->origin_y + ctx.src->height);

    const PixelT* srcRow = nullptr;
    if (srcRowInBounds)
    {
        const A_long sy = layerY - ctx.src->origin_y;
        srcRow = reinterpret_cast<const PixelT*>(
            reinterpret_cast<const uint8_t*>(ctx.src->data) + static_cast<size_t>(sy) * ctx.src->rowbytes);
    }

    PixelT* dstRow = reinterpret_cast<PixelT*>(
        reinterpret_cast<uint8_t*>(ctx.dst->data) + static_cast<size_t>(y) * ctx.dst->rowbytes);

    const FloatColorRGBA& lineCol = ctx.gridStyle.lineColor;
    const FloatColorRGBA& outCol = ctx.gridStyle.outlineColor;

    for (A_long x = 0; x < dstW; ++x)
    {
        double a = 0.0;
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;

        if (srcRowInBounds)
        {
            const A_long sx = (x + dstOriginX) - ctx.src->origin_x;
            if (sx >= 0 && sx < ctx.src->width)
            {
                loadPixel(srcRow[sx], a, r, g, b);
            }
        }

        if (ctx.gridStyle.enabled)
        {
            const Vec2 physPt = ctx.geom->mapping.BufferPixelCenterToPhysical(
                static_cast<double>(x),
                static_cast<double>(y));

            const GridCoverage cov = GridRenderer::EvaluateCoverage(
                *ctx.geom,
                ctx.gridStyle,
                physPt,
                ctx.aaWidthPhysical);

            if (cov.totalAlpha > 0.0)
            {
                const double gridR = lineCol.r * cov.fillCoverage + outCol.r * cov.outlineCoverage;
                const double gridG = lineCol.g * cov.fillCoverage + outCol.g * cov.outlineCoverage;
                const double gridB = lineCol.b * cov.fillCoverage + outCol.b * cov.outlineCoverage;
                const double gridA = cov.totalAlpha;
                const double invA = 1.0 - gridA;

                r = gridR + r * invA;
                g = gridG + g * invA;
                b = gridB + b * invA;
                a = gridA + a * invA;
            }
        }

        storePixel(dstRow[x], a, r, g, b);
    }
}

PF_Err RenderScanlineGeneric(
    void* refconPV,
    A_long threadIndexL,
    A_long y,
    A_long /*iterationsL*/)
{
    const auto* ctx = reinterpret_cast<const CPURenderContext*>(refconPV);
    if (!ctx || !ctx->dst || !ctx->dst->data || !ctx->geom)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    if (threadIndexL == 0 && ctx->inData)
    {
        const PF_Err abortErr = PF_ABORT(ctx->inData);
        if (abortErr != PF_Err_NONE)
        {
            return abortErr;
        }
    }

    switch (ctx->format)
    {
    case PF_PixelFormat_ARGB32:
        RenderScanlineTyped<PF_Pixel8>(
            *ctx,
            y,
            [](const PF_Pixel8& p, double& a, double& r, double& g, double& b) {
                constexpr double inv255 = 1.0 / 255.0;
                a = static_cast<double>(p.alpha) * inv255;
                r = static_cast<double>(p.red) * inv255;
                g = static_cast<double>(p.green) * inv255;
                b = static_cast<double>(p.blue) * inv255;
            },
            [](PF_Pixel8& p, double a, double r, double g, double b) {
                p.alpha = FloatToChan8(a);
                p.red = FloatToChan8(r);
                p.green = FloatToChan8(g);
                p.blue = FloatToChan8(b);
            });
        return PF_Err_NONE;

    case PF_PixelFormat_ARGB64:
        RenderScanlineTyped<PF_Pixel16>(
            *ctx,
            y,
            [](const PF_Pixel16& p, double& a, double& r, double& g, double& b) {
                constexpr double inv16 = 1.0 / static_cast<double>(PF_MAX_CHAN16);
                a = static_cast<double>(p.alpha) * inv16;
                r = static_cast<double>(p.red) * inv16;
                g = static_cast<double>(p.green) * inv16;
                b = static_cast<double>(p.blue) * inv16;
            },
            [](PF_Pixel16& p, double a, double r, double g, double b) {
                p.alpha = FloatToChan16(a);
                p.red = FloatToChan16(r);
                p.green = FloatToChan16(g);
                p.blue = FloatToChan16(b);
            });
        return PF_Err_NONE;

    case PF_PixelFormat_ARGB128:
        RenderScanlineTyped<PF_PixelFloat>(
            *ctx,
            y,
            [](const PF_PixelFloat& p, double& a, double& r, double& g, double& b) {
                a = static_cast<double>(p.alpha);
                r = static_cast<double>(p.red);
                g = static_cast<double>(p.green);
                b = static_cast<double>(p.blue);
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

} // namespace

PF_Err CPURenderer::Render(
    PF_InData* inData,
    PF_OutData* outData,
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    const PF_EffectWorld* inputWorld,
    PF_EffectWorld* outputWorld,
    PF_PixelFormat pixelFormat)
{
    if (!outputWorld || !outputWorld->data)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    if (BytesPerPixelForFormat(pixelFormat) == 0)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const GridStyleParams gridStyle = GridStyleParams::FromEvaluatedParams(params);
    if (!gridStyle.enabled)
    {
        return CopyWorldWithOrigin(inputWorld, outputWorld, pixelFormat);
    }

    CPURenderContext ctx;
    ctx.inData = inData;
    ctx.src = inputWorld;
    ctx.dst = outputWorld;
    ctx.format = pixelFormat;
    ctx.geom = &geom;
    ctx.gridStyle = gridStyle;
    ctx.aaWidthPhysical = ComputePhysicalAAWidth(geom.mapping);

    if (inData && inData->pica_basicP)
    {
        AEFX_SuiteScoper<PF_Iterate8Suite1, true> iterate8Suite(
            inData, kPFIterate8Suite, kPFIterate8SuiteVersion1, outData);
        if (iterate8Suite.get() && iterate8Suite->iterate_generic)
        {
            return iterate8Suite->iterate_generic(
                outputWorld->height,
                &ctx,
                RenderScanlineGeneric);
        }
    }

    for (A_long y = 0; y < outputWorld->height; ++y)
    {
        const PF_Err err = RenderScanlineGeneric(&ctx, 0, y, outputWorld->height);
        if (err != PF_Err_NONE)
        {
            return err;
        }
    }

    return PF_Err_NONE;
}

} // namespace Griddy
