#pragma once

namespace Griddy
{

// OpenCL C kernel source matching GriddyKernel.cu and GriddyGPUParams byte-for-byte.
inline constexpr const char* kGriddyOpenCLKernelSource = R"CL(
typedef struct __attribute__((aligned(4)))
{
    float centerX;
    float centerY;
    float halfWidth;
    float halfHeight;
    float axisUx;
    float axisUy;
    float axisVx;
    float axisVy;
    int isZeroArea;

    float downsampleX;
    float downsampleY;
    float pixelAspectRatio;
    float aaWidthPhysical;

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

    float clipLeft;
    float clipTop;
    float clipRight;
    float clipBottom;

    float lineTMin[4];
    float lineTMax[4];
    int lineIntersects[4];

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

    int hasBlur;
    float insideFeather;
    int hasFill;
    float fillOpacity;
    float fillR;
    float fillG;
    float fillB;
} GriddyGPUParams;

inline float Clamp01(float v)
{
    return fmin(1.0f, fmax(0.0f, v));
}

inline float Smoothstep01(float x)
{
    float t = Clamp01(x);
    return t * t * (3.0f - 2.0f * t);
}

inline float BoxSDF(float dx, float dy)
{
    float ox = fmax(dx, 0.0f);
    float oy = fmax(dy, 0.0f);
    float outDist = hypot(ox, oy);
    float inDist = fmin(fmax(dx, dy), 0.0f);
    return outDist + inDist;
}

inline float4 SampleClamped1D_H(__global const float4* src, int y, float fx, int width, int pitch)
{
    int x0 = clamp((int)floor(fx), 0, width - 1);
    int x1 = clamp(x0 + 1, 0, width - 1);
    float t = fx - floor(fx);
    float4 p0 = src[y * pitch + x0];
    float4 p1 = src[y * pitch + x1];
    return p0 + (p1 - p0) * t;
}

inline float4 SampleClamped1D_V(__global const float4* src, int x, float fy, int height, int pitch)
{
    int y0 = clamp((int)floor(fy), 0, height - 1);
    int y1 = clamp(y0 + 1, 0, height - 1);
    float t = fy - floor(fy);
    float4 p0 = src[y0 * pitch + x];
    float4 p1 = src[y1 * pitch + x];
    return p0 + (p1 - p0) * t;
}

__kernel void GaussianBlurHorizontalKernel(
    __global const float4* src,
    __global float4* dst,
    int width,
    int height,
    int srcPitch,
    int dstPitch,
    int radius,
    float step,
    float invTwoSigmaSq)
{
    int x = get_global_id(0);
    int y = get_global_id(1);
    if (x >= width || y >= height)
    {
        return;
    }

    float4 accum = src[y * srcPitch + x];
    float weightSum = 1.0f;

    for (int k = 1; k <= radius; ++k)
    {
        float d = (float)k * step;
        float w = exp(-(d * d) * invTwoSigmaSq);
        float4 sL = (step == 1.0f)
            ? src[y * srcPitch + max(0, x - k)]
            : SampleClamped1D_H(src, y, (float)x - d, width, srcPitch);
        float4 sR = (step == 1.0f)
            ? src[y * srcPitch + min(width - 1, x + k)]
            : SampleClamped1D_H(src, y, (float)x + d, width, srcPitch);
        accum += w * (sL + sR);
        weightSum += 2.0f * w;
    }

    dst[y * dstPitch + x] = accum / weightSum;
}

__kernel void GaussianBlurVerticalKernel(
    __global const float4* src,
    __global float4* dst,
    int width,
    int height,
    int srcPitch,
    int dstPitch,
    int radius,
    float step,
    float invTwoSigmaSq)
{
    int x = get_global_id(0);
    int y = get_global_id(1);
    if (x >= width || y >= height)
    {
        return;
    }

    float4 accum = src[y * srcPitch + x];
    float weightSum = 1.0f;

    for (int k = 1; k <= radius; ++k)
    {
        float d = (float)k * step;
        float w = exp(-(d * d) * invTwoSigmaSq);
        float4 sT = (step == 1.0f)
            ? src[max(0, y - k) * srcPitch + x]
            : SampleClamped1D_V(src, x, (float)y - d, height, srcPitch);
        float4 sB = (step == 1.0f)
            ? src[min(height - 1, y + k) * srcPitch + x]
            : SampleClamped1D_V(src, x, (float)y + d, height, srcPitch);
        accum += w * (sT + sB);
        weightSum += 2.0f * w;
    }

    dst[y * dstPitch + x] = accum / weightSum;
}

inline float ComputeTaperFactorGPU(
    float tMin,
    float tMax,
    int intersects,
    float tAlong,
    int taperEnabled,
    float taperValuePercent)
{
    if (!taperEnabled || taperValuePercent <= 1e-6f || !intersects)
    {
        return 1.0f;
    }
    float span = tMax - tMin;
    if (span <= 1e-6f)
    {
        return 0.0f;
    }
    float halfSpan = 0.5f * span;
    float taperLen = Clamp01(taperValuePercent / 100.0f) * halfSpan;
    if (taperLen <= 1e-6f)
    {
        return 1.0f;
    }
    float distToEndpoint = fmin(fmax(0.0f, tAlong - tMin), fmax(0.0f, tMax - tAlong));
    if (distToEndpoint >= taperLen)
    {
        return 1.0f;
    }
    return Smoothstep01(distToEndpoint / taperLen);
}

__kernel void GriddyCompositeKernel(
    __global const float4* src,
    __global const float4* blurred,
    __global const float4* icon,
    __global float4* dst,
    __constant GriddyGPUParams* pPtr)
{
    GriddyGPUParams p = *pPtr;
    int x = get_global_id(0);
    int y = get_global_id(1);
    if (x >= p.dstWidth || y >= p.dstHeight)
    {
        return;
    }

    int lx = x + p.dstOriginX;
    int ly = y + p.dstOriginY;
    int sx = lx - p.srcOriginX;
    int sy = ly - p.srcOriginY;

    float4 sharp = (float4)(0.0f, 0.0f, 0.0f, 0.0f);
    if (p.hasInput && sx >= 0 && sx < p.srcWidth && sy >= 0 && sy < p.srcHeight)
    {
        sharp = src[sy * p.srcPitch + sx];
    }

    float4 blurPx = sharp;
    if (p.hasBlur && p.hasInput)
    {
        int csx = clamp(sx, 0, p.srcWidth - 1);
        int csy = clamp(sy, 0, p.srcHeight - 1);
        blurPx = blurred[csy * p.blurPitch + csx];
    }

    float px = (((float)lx + 0.5f) / p.downsampleX) * p.pixelAspectRatio;
    float py = ((float)ly + 0.5f) / p.downsampleY;

    float relX = px - p.centerX;
    float relY = py - p.centerY;
    float u = relX * p.axisUx + relY * p.axisUy;
    float v = relX * p.axisVx + relY * p.axisVy;

    float outsideMask = 1.0f;
    if (!p.isZeroArea)
    {
        float dxBox = fabs(u) - p.halfWidth;
        float dyBox = fabs(v) - p.halfHeight;
        if (dxBox < 0.0f && dyBox < 0.0f)
        {
            if (p.insideFeather <= 1e-6f)
            {
                outsideMask = 0.0f;
            }
            else
            {
                float distInside = -fmax(dxBox, dyBox);
                outsideMask = (distInside >= p.insideFeather)
                    ? 0.0f
                    : (1.0f - Smoothstep01(distInside / p.insideFeather));
            }
        }
    }

    float4 out = sharp;
    if (outsideMask > 0.0f)
    {
        if (p.hasBlur)
        {
            float invM = 1.0f - outsideMask;
            out = sharp * invM + blurPx * outsideMask;
        }
        if (p.hasFill)
        {
            float fAlpha = p.fillOpacity * outsideMask;
            float invF = 1.0f - fAlpha;
            out.x = p.fillB * fAlpha + out.x * invF;
            out.y = p.fillG * fAlpha + out.y * invF;
            out.z = p.fillR * fAlpha + out.z * invF;
            out.w = fAlpha + out.w * invF;
        }
    }

    int inClip = (px >= p.clipLeft && px <= p.clipRight && py >= p.clipTop && py <= p.clipBottom);

    if (p.linesEnabled && inClip)
    {
        float baseThickness = fmax(0.0f, p.lineSize);
        float baseOutline = p.outlineEnabled ? fmax(0.0f, p.outlineThickness) : 0.0f;
        if (baseThickness > 1e-6f || baseOutline > 1e-6f)
        {
            float dPerp[4];
            dPerp[0] = fabs(u + p.halfWidth);
            dPerp[1] = fabs(u - p.halfWidth);
            dPerp[2] = fabs(v + p.halfHeight);
            dPerp[3] = fabs(v - p.halfHeight);

            float tAlong[4];
            tAlong[0] = v;
            tAlong[1] = v;
            tAlong[2] = u;
            tAlong[3] = u;

            int dashed = (p.gap > 1e-4f);
            float period = dashed ? (2.0f * p.gap) : 0.0f;
            float halfDash = dashed ? (0.5f * p.gap) : 0.0f;
            float aa = fmax(1e-4f, p.aaWidthPhysical);

            float maxFillCov = 0.0f;
            float maxOuterCov = 0.0f;

            for (int i = 0; i < 4; ++i)
            {
                if (!p.lineIntersects[i])
                {
                    continue;
                }
                float taper = ComputeTaperFactorGPU(
                    p.lineTMin[i], p.lineTMax[i], p.lineIntersects[i],
                    tAlong[i], p.taperEnabled, p.taperValuePercent);

                float effThickness = baseThickness * taper;
                float effOutline = baseOutline * taper;
                if (effThickness <= 1e-6f && effOutline <= 1e-6f)
                {
                    continue;
                }

                float halfInner = 0.5f * effThickness;
                float halfOuter = halfInner + effOutline;
                if (dPerp[i] > halfOuter + aa)
                {
                    continue;
                }

                float dAlongEdge = 0.0f;
                if (dashed)
                {
                    float cellCenter = round(tAlong[i] / period) * period;
                    dAlongEdge = fabs(tAlong[i] - cellCenter) - halfDash;
                    if (dAlongEdge > effOutline + aa)
                    {
                        continue;
                    }
                }

                float fillCov = 0.0f;
                float outerCov = 0.0f;
                if (!dashed)
                {
                    if (effThickness > 1e-6f)
                    {
                        fillCov = Clamp01(0.5f - (dPerp[i] - halfInner) / aa);
                    }
                    outerCov = (effOutline > 1e-6f)
                        ? Clamp01(0.5f - (dPerp[i] - halfOuter) / aa)
                        : fillCov;
                }
                else
                {
                    if (effThickness > 1e-6f)
                    {
                        fillCov = Clamp01(0.5f - BoxSDF(dPerp[i] - halfInner, dAlongEdge) / aa);
                    }
                    outerCov = (effOutline > 1e-6f)
                        ? Clamp01(0.5f - BoxSDF(dPerp[i] - halfOuter, dAlongEdge - effOutline) / aa)
                        : fillCov;
                }

                maxFillCov = fmax(maxFillCov, fillCov);
                maxOuterCov = fmax(maxOuterCov, outerCov);
            }

            if (maxOuterCov > 0.0f)
            {
                float outCov = fmax(0.0f, maxOuterCov - maxFillCov);
                float invG = 1.0f - maxOuterCov;
                out.x = p.lineB * maxFillCov + p.outlineB * outCov + out.x * invG;
                out.y = p.lineG * maxFillCov + p.outlineG * outCov + out.y * invG;
                out.z = p.lineR * maxFillCov + p.outlineR * outCov + out.z * invG;
                out.w = maxOuterCov + out.w * invG;
            }
        }
    }

    if (p.cornerPointsEnabled && p.cornerSize > 0.0f && inClip)
    {
        float outlineReach = p.outlineEnabled ? fmax(0.0f, p.outlineThickness) : 0.0f;
        float boundRadius = 0.5f * p.cornerSize + outlineReach + p.aaWidthPhysical + 1.0f;
        float aa = fmax(1e-4f, p.aaWidthPhysical);
        int useCustom = (p.hasCustomIcon && p.iconWidth > 0 && p.iconHeight > 0);

        float4 accum = (float4)(0.0f, 0.0f, 0.0f, 0.0f);

        for (int i = 0; i < 4; ++i)
        {
            float dcx = px - p.cornerPhysX[i];
            float dcy = py - p.cornerPhysY[i];
            if (fabs(dcx) > boundRadius * 1.42f || fabs(dcy) > boundRadius * 1.42f)
            {
                continue;
            }
            float du = dcx * p.axisUx + dcy * p.axisUy;
            float dv = dcx * p.axisVx + dcy * p.axisVy;
            if (fabs(du) > boundRadius || fabs(dv) > boundRadius)
            {
                continue;
            }

            float4 s = (float4)(0.0f, 0.0f, 0.0f, 0.0f);
            if (useCustom)
            {
                float maxDim = (float)max(p.iconWidth, p.iconHeight);
                float scaleToPx = maxDim / fmax(1.0f, p.cornerSize);
                float fx = du * scaleToPx + 0.5f * (float)p.iconWidth - 0.5f;
                float fy = dv * scaleToPx + 0.5f * (float)p.iconHeight - 0.5f;
                if (fx > -1.0f && fx < (float)p.iconWidth && fy > -1.0f && fy < (float)p.iconHeight)
                {
                    int x0 = (int)floor(fx);
                    int y0 = (int)floor(fy);
                    float tx = fx - (float)x0;
                    float ty = fy - (float)y0;
                    for (int oy = 0; oy <= 1; ++oy)
                    {
                        int iy = y0 + oy;
                        float wy = (oy == 0) ? (1.0f - ty) : ty;
                        for (int ox = 0; ox <= 1; ++ox)
                        {
                            int ix = x0 + ox;
                            float wx = (ox == 0) ? (1.0f - tx) : tx;
                            if (ix >= 0 && ix < p.iconWidth && iy >= 0 && iy < p.iconHeight)
                            {
                                s += (wx * wy) * icon[iy * p.iconPitch + ix];
                            }
                        }
                    }
                }
            }
            else
            {
                float iconSize = fmax(1.0f, p.cornerSize);
                float halfArm = 0.5f * iconSize;
                float halfBar = 0.5f * fmax(1.0f, iconSize * 0.22f);
                float adx = fabs(du);
                float ady = fabs(dv);
                float sdfInner = fmin(BoxSDF(adx - halfArm, ady - halfBar), BoxSDF(adx - halfBar, ady - halfArm));
                float fillCov = Clamp01(0.5f - sdfInner / aa);
                float outerCov = (outlineReach > 1e-6f)
                    ? Clamp01(0.5f - (sdfInner - outlineReach) / aa)
                    : fillCov;
                float outCov = fmax(0.0f, outerCov - fillCov);

                s.x = p.cornerB * fillCov + p.outlineB * outCov;
                s.y = p.cornerG * fillCov + p.outlineG * outCov;
                s.z = p.cornerR * fillCov + p.outlineR * outCov;
                s.w = outerCov;
            }

            if (s.w > 0.0f)
            {
                float invS = 1.0f - fmin(1.0f, s.w);
                accum = s + accum * invS;
            }
        }

        if (accum.w > 0.0f)
        {
            float invI = 1.0f - fmin(1.0f, accum.w);
            out = accum + out * invI;
        }
    }

    dst[y * p.dstPitch + x] = out;
}
)CL";

} // namespace Griddy
