#pragma once

#include "AE_Effect.h"
#include "GPU/GPURenderParams.h"

namespace Griddy
{

/**
 * Pure CUDA entry points implemented in GriddyKernel.cu.
 * Buffers are BGRA float4 (PF_PixelFormat_GPU_BGRA128).
 */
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
    void* cudaStreamPV);

bool LaunchCompositeCUDA(
    const float* srcBGRA,
    const float* blurBGRA,
    const float* iconBGRA,
    float* dstBGRA,
    const GriddyGPUParams& params,
    void* cudaStreamPV);

bool CopyDeviceToHostCUDA(const void* devicePtr, void* hostPtr, size_t bytes, void* cudaStreamPV);
bool CopyHostToDeviceCUDA(const void* hostPtr, void* devicePtr, size_t bytes, void* cudaStreamPV);

} // namespace Griddy
