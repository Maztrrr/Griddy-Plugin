#include "GPU/GPUBackendInterface.h"

#include <cuda_runtime.h>
#include <math.h>

namespace
{

__device__ __forceinline__ float Clamp01(float v)
{
    return fminf(1.0f, fmaxf(0.0f, v));
}

__device__ __forceinline__ float Smoothstep01(float x)
{
    const float t = Clamp01(x);
    return t * t * (3.0f - 2.0f * t);
}

__device__ __forceinline__ float BoxSDF(float dx, float dy)
{
    const float outDist = hypotf(fmaxf(dx, 0.0f), fmaxf(dy, 0.0f));
    const float inDist = fminf(fmaxf(dx, dy), 0.0f);
    return outDist + inDist;
}

__device__ __forceinline__ float4 SampleClamped1D_H(
    const float4* src,
    int y,
    float fx,
    int width,
    int pitch)
{
    const int x0 = max(0, min(width - 1, (int)floorf(fx)));
    const int x1 = max(0, min(width - 1, x0 + 1));
    const float t = fx - floorf(fx);
    const float4 p0 = src[y * pitch + x0];
    const float4 p1 = src[y * pitch + x1];
    return make_float4(
        p0.x + (p1.x - p0.x) * t,
        p0.y + (p1.y - p0.y) * t,
        p0.z + (p1.z - p0.z) * t,
        p0.w + (p1.w - p0.w) * t);
}

__device__ __forceinline__ float4 SampleClamped1D_V(
    const float4* src,
    int x,
    float fy,
    int height,
    int pitch)
{
    const int y0 = max(0, min(height - 1, (int)floorf(fy)));
    const int y1 = max(0, min(height - 1, y0 + 1));
    const float t = fy - floorf(fy);
    const float4 p0 = src[y0 * pitch + x];
    const float4 p1 = src[y1 * pitch + x];
    return make_float4(
        p0.x + (p1.x - p0.x) * t,
        p0.y + (p1.y - p0.y) * t,
        p0.z + (p1.z - p0.z) * t,
        p0.w + (p1.w - p0.w) * t);
}

__global__ void GaussianBlurHorizontalKernel(
    const float4* __restrict__ src,
    float4* __restrict__ dst,
    int width,
    int height,
    int srcPitch,
    int dstPitch,
    int radius,
    float step,
    float invTwoSigmaSq)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= width || y >= height)
    {
        return;
    }

    float4 accum = src[y * srcPitch + x];
    float weightSum = 1.0f;

    for (int k = 1; k <= radius; ++k)
    {
        const float d = (float)k * step;
        const float w = expf(-(d * d) * invTwoSigmaSq);
        const float4 sL = (step == 1.0f)
            ? src[y * srcPitch + max(0, x - k)]
            : SampleClamped1D_H(src, y, (float)x - d, width, srcPitch);
        const float4 sR = (step == 1.0f)
            ? src[y * srcPitch + min(width - 1, x + k)]
            : SampleClamped1D_H(src, y, (float)x + d, width, srcPitch);

        accum.x += w * (sL.x + sR.x);
        accum.y += w * (sL.y + sR.y);
        accum.z += w * (sL.z + sR.z);
        accum.w += w * (sL.w + sR.w);
        weightSum += 2.0f * w;
    }

    const float invW = 1.0f / weightSum;
    dst[y * dstPitch + x] = make_float4(accum.x * invW, accum.y * invW, accum.z * invW, accum.w * invW);
}

__global__ void GaussianBlurVerticalKernel(
    const float4* __restrict__ src,
    float4* __restrict__ dst,
    int width,
    int height,
    int srcPitch,
    int dstPitch,
    int radius,
    float step,
    float invTwoSigmaSq)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= width || y >= height)
    {
        return;
    }

    float4 accum = src[y * srcPitch + x];
    float weightSum = 1.0f;

    for (int k = 1; k <= radius; ++k)
    {
        const float d = (float)k * step;
        const float w = expf(-(d * d) * invTwoSigmaSq);
        const float4 sT = (step == 1.0f)
            ? src[max(0, y - k) * srcPitch + x]
            : SampleClamped1D_V(src, x, (float)y - d, height, srcPitch);
        const float4 sB = (step == 1.0f)
            ? src[min(height - 1, y + k) * srcPitch + x]
            : SampleClamped1D_V(src, x, (float)y + d, height, srcPitch);

        accum.x += w * (sT.x + sB.x);
        accum.y += w * (sT.y + sB.y);
        accum.z += w * (sT.z + sB.z);
        accum.w += w * (sT.w + sB.w);
        weightSum += 2.0f * w;
    }

    const float invW = 1.0f / weightSum;
    dst[y * dstPitch + x] = make_float4(accum.x * invW, accum.y * invW, accum.z * invW, accum.w * invW);
}

__device__ __forceinline__ float ComputeTaperFactorGPU(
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
    const float span = tMax - tMin;
    if (span <= 1e-6f)
    {
        return 0.0f;
    }
    const float halfSpan = 0.5f * span;
    const float taperLen = Clamp01(taperValuePercent / 100.0f) * halfSpan;
    if (taperLen <= 1e-6f)
    {
        return 1.0f;
    }
    const float distToEndpoint = fminf(fmaxf(0.0f, tAlong - tMin), fmaxf(0.0f, tMax - tAlong));
    if (distToEndpoint >= taperLen)
    {
        return 1.0f;
    }
    return Smoothstep01(distToEndpoint / taperLen);
}

__global__ void GriddyCompositeKernel(
    const float4* __restrict__ src,
    const float4* __restrict__ blurred,
    const float4* __restrict__ icon,
    float4* __restrict__ dst,
    Griddy::GriddyGPUParams p)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= p.dstWidth || y >= p.dstHeight)
    {
        return;
    }

    const int lx = x + p.dstOriginX;
    const int ly = y + p.dstOriginY;
    const int sx = lx - p.srcOriginX;
    const int sy = ly - p.srcOriginY;

    float4 sharp = make_float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (p.hasInput && src != nullptr && sx >= 0 && sx < p.srcWidth && sy >= 0 && sy < p.srcHeight)
    {
        sharp = src[sy * p.srcPitch + sx];
    }

    float4 blurPx = sharp;
    if (p.hasBlur && p.hasInput && blurred != nullptr)
    {
        const int csx = max(0, min(p.srcWidth - 1, sx));
        const int csy = max(0, min(p.srcHeight - 1, sy));
        blurPx = blurred[csy * p.blurPitch + csx];
    }

    const float px = (((float)lx + 0.5f) / p.downsampleX) * p.pixelAspectRatio;
    const float py = ((float)ly + 0.5f) / p.downsampleY;

    const float relX = px - p.centerX;
    const float relY = py - p.centerY;
    const float u = relX * p.axisUx + relY * p.axisUy;
    const float v = relX * p.axisVx + relY * p.axisVy;

    // Outside mask (BGRA order: .x=B, .y=G, .z=R, .w=A)
    float outsideMask = 1.0f;
    if (!p.isZeroArea)
    {
        const float dxBox = fabsf(u) - p.halfWidth;
        const float dyBox = fabsf(v) - p.halfHeight;
        if (dxBox < 0.0f && dyBox < 0.0f)
        {
            if (p.insideFeather <= 1e-6f)
            {
                outsideMask = 0.0f;
            }
            else
            {
                const float distInside = -fmaxf(dxBox, dyBox);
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
            const float invM = 1.0f - outsideMask;
            out.x = sharp.x * invM + blurPx.x * outsideMask;
            out.y = sharp.y * invM + blurPx.y * outsideMask;
            out.z = sharp.z * invM + blurPx.z * outsideMask;
            out.w = sharp.w * invM + blurPx.w * outsideMask;
        }
        if (p.hasFill)
        {
            const float fAlpha = p.fillOpacity * outsideMask;
            const float invF = 1.0f - fAlpha;
            out.x = p.fillB * fAlpha + out.x * invF;
            out.y = p.fillG * fAlpha + out.y * invF;
            out.z = p.fillR * fAlpha + out.z * invF;
            out.w = fAlpha + out.w * invF;
        }
    }

    const bool inClip =
        (px >= p.clipLeft && px <= p.clipRight && py >= p.clipTop && py <= p.clipBottom);

    if (p.linesEnabled && inClip)
    {
        const float baseThickness = fmaxf(0.0f, p.lineSize);
        const float baseOutline = p.outlineEnabled ? fmaxf(0.0f, p.outlineThickness) : 0.0f;
        if (baseThickness > 1e-6f || baseOutline > 1e-6f)
        {
            const float dPerp[4] = {
                fabsf(u + p.halfWidth),
                fabsf(u - p.halfWidth),
                fabsf(v + p.halfHeight),
                fabsf(v - p.halfHeight)
            };
            const float tAlong[4] = {v, v, u, u};
            const bool dashed = (p.gap > 1e-4f);
            const float period = dashed ? (2.0f * p.gap) : 0.0f;
            const float halfDash = dashed ? (0.5f * p.gap) : 0.0f;
            const float aa = fmaxf(1e-4f, p.aaWidthPhysical);

            float maxFillCov = 0.0f;
            float maxOuterCov = 0.0f;

            for (int i = 0; i < 4; ++i)
            {
                if (!p.lineIntersects[i])
                {
                    continue;
                }
                const float taper = ComputeTaperFactorGPU(
                    p.lineTMin[i], p.lineTMax[i], p.lineIntersects[i],
                    tAlong[i], p.taperEnabled, p.taperValuePercent);

                const float effThickness = baseThickness * taper;
                const float effOutline = baseOutline * taper;
                if (effThickness <= 1e-6f && effOutline <= 1e-6f)
                {
                    continue;
                }

                const float halfInner = 0.5f * effThickness;
                const float halfOuter = halfInner + effOutline;
                if (dPerp[i] > halfOuter + aa)
                {
                    continue;
                }

                float dAlongEdge = 0.0f;
                if (dashed)
                {
                    const float cellCenter = roundf(tAlong[i] / period) * period;
                    dAlongEdge = fabsf(tAlong[i] - cellCenter) - halfDash;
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

                maxFillCov = fmaxf(maxFillCov, fillCov);
                maxOuterCov = fmaxf(maxOuterCov, outerCov);
            }

            if (maxOuterCov > 0.0f)
            {
                const float outCov = fmaxf(0.0f, maxOuterCov - maxFillCov);
                const float invG = 1.0f - maxOuterCov;
                out.x = p.lineB * maxFillCov + p.outlineB * outCov + out.x * invG;
                out.y = p.lineG * maxFillCov + p.outlineG * outCov + out.y * invG;
                out.z = p.lineR * maxFillCov + p.outlineR * outCov + out.z * invG;
                out.w = maxOuterCov + out.w * invG;
            }
        }
    }

    if (p.cornerPointsEnabled && p.cornerSize > 0.0f && inClip)
    {
        const float outlineReach = p.outlineEnabled ? fmaxf(0.0f, p.outlineThickness) : 0.0f;
        const float boundRadius = 0.5f * p.cornerSize + outlineReach + p.aaWidthPhysical + 1.0f;
        const float aa = fmaxf(1e-4f, p.aaWidthPhysical);
        const bool useCustom = (p.hasCustomIcon && icon != nullptr && p.iconWidth > 0 && p.iconHeight > 0);

        float4 accum = make_float4(0.0f, 0.0f, 0.0f, 0.0f);

        for (int i = 0; i < 4; ++i)
        {
            const float dcx = px - p.cornerPhysX[i];
            const float dcy = py - p.cornerPhysY[i];
            if (fabsf(dcx) > boundRadius * 1.42f || fabsf(dcy) > boundRadius * 1.42f)
            {
                continue;
            }
            const float du = dcx * p.axisUx + dcy * p.axisUy;
            const float dv = dcx * p.axisVx + dcy * p.axisVy;
            if (fabsf(du) > boundRadius || fabsf(dv) > boundRadius)
            {
                continue;
            }

            float4 s = make_float4(0.0f, 0.0f, 0.0f, 0.0f);
            if (useCustom)
            {
                const float maxDim = (float)max(p.iconWidth, p.iconHeight);
                const float scaleToPx = maxDim / fmaxf(1.0f, p.cornerSize);
                const float fx = du * scaleToPx + 0.5f * (float)p.iconWidth - 0.5f;
                const float fy = dv * scaleToPx + 0.5f * (float)p.iconHeight - 0.5f;
                if (fx > -1.0f && fx < (float)p.iconWidth && fy > -1.0f && fy < (float)p.iconHeight)
                {
                    const int x0 = (int)floorf(fx);
                    const int y0 = (int)floorf(fy);
                    const float tx = fx - (float)x0;
                    const float ty = fy - (float)y0;

                    auto fetchIcon = [&](int ix, int iy, float w) {
                        if (ix >= 0 && ix < p.iconWidth && iy >= 0 && iy < p.iconHeight)
                        {
                            const float4 ip = icon[iy * p.iconPitch + ix];
                            s.x += w * ip.x;
                            s.y += w * ip.y;
                            s.z += w * ip.z;
                            s.w += w * ip.w;
                        }
                    };
                    fetchIcon(x0, y0, (1.0f - tx) * (1.0f - ty));
                    fetchIcon(x0 + 1, y0, tx * (1.0f - ty));
                    fetchIcon(x0, y0 + 1, (1.0f - tx) * ty);
                    fetchIcon(x0 + 1, y0 + 1, tx * ty);
                }
            }
            else
            {
                const float iconSize = fmaxf(1.0f, p.cornerSize);
                const float halfArm = 0.5f * iconSize;
                const float halfBar = 0.5f * fmaxf(1.0f, iconSize * 0.22f);
                const float adx = fabsf(du);
                const float ady = fabsf(dv);
                const float sdfInner = fminf(BoxSDF(adx - halfArm, ady - halfBar), BoxSDF(adx - halfBar, ady - halfArm));
                const float fillCov = Clamp01(0.5f - sdfInner / aa);
                const float outerCov = (outlineReach > 1e-6f)
                    ? Clamp01(0.5f - (sdfInner - outlineReach) / aa)
                    : fillCov;
                const float outCov = fmaxf(0.0f, outerCov - fillCov);

                s.x = p.cornerB * fillCov + p.outlineB * outCov;
                s.y = p.cornerG * fillCov + p.outlineG * outCov;
                s.z = p.cornerR * fillCov + p.outlineR * outCov;
                s.w = outerCov;
            }

            if (s.w > 0.0f)
            {
                const float invS = 1.0f - fminf(1.0f, s.w);
                accum.x = s.x + accum.x * invS;
                accum.y = s.y + accum.y * invS;
                accum.z = s.z + accum.z * invS;
                accum.w = s.w + accum.w * invS;
            }
        }

        if (accum.w > 0.0f)
        {
            const float invI = 1.0f - fminf(1.0f, accum.w);
            out.x = accum.x + out.x * invI;
            out.y = accum.y + out.y * invI;
            out.z = accum.z + out.z * invI;
            out.w = accum.w + out.w * invI;
        }
    }

    dst[y * p.dstPitch + x] = out;
}

} // namespace

namespace Griddy
{

bool LaunchGaussianBlurCUDA(
    const float* srcBGRA,
    float* tmpBGRA,
    float* dstBGRA,
    int width,
    int height,
    int srcPitch,
    int tmpPitch,
    int dstPitch,
    float sigmaX,
    float sigmaY,
    void* cudaStreamPV)
{
    if (!srcBGRA || !tmpBGRA || !dstBGRA || width <= 0 || height <= 0)
    {
        return false;
    }

    const cudaStream_t stream = reinterpret_cast<cudaStream_t>(cudaStreamPV);
    const dim3 block(16, 16, 1);
    const dim3 grid((width + block.x - 1) / block.x, (height + block.y - 1) / block.y, 1);

    const bool doX = (sigmaX > 1e-4f);
    const bool doY = (sigmaY > 1e-4f);

    if (!doX && !doY)
    {
        return cudaMemcpy2DAsync(
            dstBGRA,
            static_cast<size_t>(dstPitch) * sizeof(float4),
            srcBGRA,
            static_cast<size_t>(srcPitch) * sizeof(float4),
            static_cast<size_t>(width) * sizeof(float4),
            static_cast<size_t>(height),
            cudaMemcpyDeviceToDevice,
            stream) == cudaSuccess;
    }

    auto calcAxisParams = [](float sigma, int& outRadius, float& outStep, float& outInvTwoSigmaSq) {
        if (sigma <= 40.0f)
        {
            outStep = 1.0f;
            outRadius = max(1, min(120, (int)ceilf(3.0f * sigma)));
            outInvTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
        }
        else
        {
            outStep = sigma / 40.0f;
            outRadius = 120;
            outInvTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
        }
    };

    if (doX)
    {
        int rx = 1;
        float stepX = 1.0f, inv2X = 0.5f;
        calcAxisParams(sigmaX, rx, stepX, inv2X);
        float* hTarget = doY ? tmpBGRA : dstBGRA;
        int hTargetPitch = doY ? tmpPitch : dstPitch;
        GaussianBlurHorizontalKernel<<<grid, block, 0, stream>>>(
            reinterpret_cast<const float4*>(srcBGRA),
            reinterpret_cast<float4*>(hTarget),
            width,
            height,
            srcPitch,
            hTargetPitch,
            rx,
            stepX,
            inv2X);
        if (cudaPeekAtLastError() != cudaSuccess)
        {
            return false;
        }
    }

    if (doY)
    {
        int ry = 1;
        float stepY = 1.0f, inv2Y = 0.5f;
        calcAxisParams(sigmaY, ry, stepY, inv2Y);
        const float* vSrc = doX ? tmpBGRA : srcBGRA;
        int vSrcPitch = doX ? tmpPitch : srcPitch;
        GaussianBlurVerticalKernel<<<grid, block, 0, stream>>>(
            reinterpret_cast<const float4*>(vSrc),
            reinterpret_cast<float4*>(dstBGRA),
            width,
            height,
            vSrcPitch,
            dstPitch,
            ry,
            stepY,
            inv2Y);
        if (cudaPeekAtLastError() != cudaSuccess)
        {
            return false;
        }
    }

    return true;
}

bool LaunchCompositeCUDA(
    const float* srcBGRA,
    const float* blurBGRA,
    const float* iconBGRA,
    float* dstBGRA,
    const GriddyGPUParams& params,
    void* cudaStreamPV)
{
    if (!dstBGRA || params.dstWidth <= 0 || params.dstHeight <= 0)
    {
        return false;
    }

    const cudaStream_t stream = reinterpret_cast<cudaStream_t>(cudaStreamPV);
    const dim3 block(16, 16, 1);
    const dim3 grid(
        (params.dstWidth + block.x - 1) / block.x,
        (params.dstHeight + block.y - 1) / block.y,
        1);

    GriddyCompositeKernel<<<grid, block, 0, stream>>>(
        reinterpret_cast<const float4*>(srcBGRA),
        reinterpret_cast<const float4*>(blurBGRA),
        reinterpret_cast<const float4*>(iconBGRA),
        reinterpret_cast<float4*>(dstBGRA),
        params);

    if (cudaPeekAtLastError() != cudaSuccess)
    {
        return false;
    }
    return cudaStreamSynchronize(stream) == cudaSuccess;
}

bool CopyDeviceToHostCUDA(const void* devicePtr, void* hostPtr, size_t bytes, void* cudaStreamPV)
{
    const cudaStream_t stream = reinterpret_cast<cudaStream_t>(cudaStreamPV);
    if (cudaMemcpyAsync(hostPtr, devicePtr, bytes, cudaMemcpyDeviceToHost, stream) != cudaSuccess)
    {
        return false;
    }
    return cudaStreamSynchronize(stream) == cudaSuccess;
}

bool CopyHostToDeviceCUDA(const void* hostPtr, void* devicePtr, size_t bytes, void* cudaStreamPV)
{
    const cudaStream_t stream = reinterpret_cast<cudaStream_t>(cudaStreamPV);
    if (cudaMemcpyAsync(devicePtr, hostPtr, bytes, cudaMemcpyHostToDevice, stream) != cudaSuccess)
    {
        return false;
    }
    return cudaStreamSynchronize(stream) == cudaSuccess;
}

} // namespace Griddy
