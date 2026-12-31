#include "GPU/GPUManager.h"
#include "GPU/GPUBackendInterface.h"
#include "GPU/GPUCapabilities.h"
#include "GPU/GPURenderParams.h"
#include "GPU/GPUResourceManager.h"
#include "GPU/GriddyKernel.cl.h"
#include "Rendering/CornerIconRenderer.h"
#include "Rendering/PixelProcessor.h"

#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_Macros.h"
#include "AEFX_SuiteHandlerTemplate.h"

#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Griddy
{

namespace
{

struct GPUDeviceData
{
    PF_GPU_Framework framework = PF_GPU_Framework_NONE;
    bool ready = false;

    // OpenCL handles (when framework == PF_GPU_Framework_OPENCL)
    cl_program clProgram = nullptr;
    cl_kernel clBlurHKernel = nullptr;
    cl_kernel clBlurVKernel = nullptr;
    cl_kernel clCompositeKernel = nullptr;
};

size_t RoundUpSize(size_t value, size_t multiple)
{
    return value ? ((value + multiple - 1) / multiple) * multiple : 0;
}

void ReleaseOpenCLResources(GPUDeviceData* data)
{
    if (!data)
    {
        return;
    }
    if (data->clBlurHKernel)
    {
        clReleaseKernel(data->clBlurHKernel);
        data->clBlurHKernel = nullptr;
    }
    if (data->clBlurVKernel)
    {
        clReleaseKernel(data->clBlurVKernel);
        data->clBlurVKernel = nullptr;
    }
    if (data->clCompositeKernel)
    {
        clReleaseKernel(data->clCompositeKernel);
        data->clCompositeKernel = nullptr;
    }
    if (data->clProgram)
    {
        clReleaseProgram(data->clProgram);
        data->clProgram = nullptr;
    }
}

void CalcOpenCLBlurAxis(float sigma, int& outRadius, float& outStep, float& outInvTwoSigmaSq)
{
    if (sigma <= 40.0f)
    {
        outStep = 1.0f;
        outRadius = std::max(1, std::min(120, static_cast<int>(std::ceil(3.0f * sigma))));
        outInvTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
    }
    else
    {
        outStep = sigma / 40.0f;
        outRadius = 120;
        outInvTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
    }
}

bool RenderOpenCL(
    const GPUDeviceData* gpuData,
    const PF_GPUDeviceInfo& deviceInfo,
    cl_mem srcMem,
    cl_mem blurTmpMem,
    cl_mem blurOutMem,
    cl_mem iconMem,
    cl_mem dstMem,
    int srcPitch,
    int tmpPitch,
    int blurOutPitch,
    float sigmaX,
    float sigmaY,
    const GriddyGPUParams& params)
{
    if (!gpuData || !gpuData->ready || !deviceInfo.contextPV || !deviceInfo.command_queuePV)
    {
        return false;
    }

    cl_command_queue queue = reinterpret_cast<cl_command_queue>(deviceInfo.command_queuePV);
    cl_context context = reinterpret_cast<cl_context>(deviceInfo.contextPV);
    const size_t localSize[2] = {16, 16};

    const bool doBlur = (params.hasBlur != 0 && params.hasInput != 0);
    if (doBlur)
    {
        const bool doX = (sigmaX > 1e-4f);
        const bool doY = (sigmaY > 1e-4f);
        const size_t blurGrid[2] = {
            RoundUpSize(static_cast<size_t>(params.srcWidth), localSize[0]),
            RoundUpSize(static_cast<size_t>(params.srcHeight), localSize[1])
        };

        if (!doX && !doY)
        {
            const size_t srcOrigin[3] = {0, 0, 0};
            const size_t dstOrigin[3] = {0, 0, 0};
            const size_t region[3] = {
                static_cast<size_t>(params.srcWidth) * 16,
                static_cast<size_t>(params.srcHeight),
                1
            };
            if (clEnqueueCopyBufferRect(
                    queue,
                    srcMem,
                    blurOutMem,
                    srcOrigin,
                    dstOrigin,
                    region,
                    static_cast<size_t>(srcPitch) * 16,
                    0,
                    static_cast<size_t>(blurOutPitch) * 16,
                    0,
                    0,
                    nullptr,
                    nullptr) != CL_SUCCESS)
            {
                return false;
            }
        }
        else
        {
            if (doX)
            {
                int rx = 1;
                float stepX = 1.0f, inv2X = 0.5f;
                CalcOpenCLBlurAxis(sigmaX, rx, stepX, inv2X);
                cl_mem hTarget = doY ? blurTmpMem : blurOutMem;
                int hPitch = doY ? tmpPitch : blurOutPitch;

                cl_int err = CL_SUCCESS;
                err |= clSetKernelArg(gpuData->clBlurHKernel, 0, sizeof(cl_mem), &srcMem);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 1, sizeof(cl_mem), &hTarget);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 2, sizeof(int), &params.srcWidth);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 3, sizeof(int), &params.srcHeight);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 4, sizeof(int), &srcPitch);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 5, sizeof(int), &hPitch);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 6, sizeof(int), &rx);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 7, sizeof(float), &stepX);
                err |= clSetKernelArg(gpuData->clBlurHKernel, 8, sizeof(float), &inv2X);
                if (err != CL_SUCCESS)
                {
                    return false;
                }
                if (clEnqueueNDRangeKernel(
                        queue, gpuData->clBlurHKernel, 2, nullptr, blurGrid, localSize, 0, nullptr, nullptr) != CL_SUCCESS)
                {
                    return false;
                }
            }

            if (doY)
            {
                int ry = 1;
                float stepY = 1.0f, inv2Y = 0.5f;
                CalcOpenCLBlurAxis(sigmaY, ry, stepY, inv2Y);
                cl_mem vSrc = doX ? blurTmpMem : srcMem;
                int vPitch = doX ? tmpPitch : srcPitch;

                cl_int err = CL_SUCCESS;
                err |= clSetKernelArg(gpuData->clBlurVKernel, 0, sizeof(cl_mem), &vSrc);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 1, sizeof(cl_mem), &blurOutMem);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 2, sizeof(int), &params.srcWidth);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 3, sizeof(int), &params.srcHeight);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 4, sizeof(int), &vPitch);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 5, sizeof(int), &blurOutPitch);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 6, sizeof(int), &ry);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 7, sizeof(float), &stepY);
                err |= clSetKernelArg(gpuData->clBlurVKernel, 8, sizeof(float), &inv2Y);
                if (err != CL_SUCCESS)
                {
                    return false;
                }
                if (clEnqueueNDRangeKernel(
                        queue, gpuData->clBlurVKernel, 2, nullptr, blurGrid, localSize, 0, nullptr, nullptr) != CL_SUCCESS)
                {
                    return false;
                }
            }
        }
    }

    // Upload GriddyGPUParams uniform buffer
    cl_int bufErr = CL_SUCCESS;
    cl_mem paramBuf = clCreateBuffer(
        context,
        CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
        sizeof(GriddyGPUParams),
        const_cast<GriddyGPUParams*>(&params),
        &bufErr);
    if (bufErr != CL_SUCCESS || !paramBuf)
    {
        return false;
    }

    // OpenCL requires non-null valid cl_mem handles even when hasInput==0 or hasCustomIcon==0
    cl_mem safeSrc = srcMem ? srcMem : dstMem;
    cl_mem safeBlur = (doBlur && blurOutMem) ? blurOutMem : safeSrc;
    cl_mem safeIcon = iconMem ? iconMem : dstMem;

    cl_int err = CL_SUCCESS;
    err |= clSetKernelArg(gpuData->clCompositeKernel, 0, sizeof(cl_mem), &safeSrc);
    err |= clSetKernelArg(gpuData->clCompositeKernel, 1, sizeof(cl_mem), &safeBlur);
    err |= clSetKernelArg(gpuData->clCompositeKernel, 2, sizeof(cl_mem), &safeIcon);
    err |= clSetKernelArg(gpuData->clCompositeKernel, 3, sizeof(cl_mem), &dstMem);
    err |= clSetKernelArg(gpuData->clCompositeKernel, 4, sizeof(cl_mem), &paramBuf);

    const size_t dstGrid[2] = {
        RoundUpSize(static_cast<size_t>(params.dstWidth), localSize[0]),
        RoundUpSize(static_cast<size_t>(params.dstHeight), localSize[1])
    };

    bool ok = (err == CL_SUCCESS);
    if (ok)
    {
        ok = (clEnqueueNDRangeKernel(
                  queue, gpuData->clCompositeKernel, 2, nullptr, dstGrid, localSize, 0, nullptr, nullptr) == CL_SUCCESS);
    }
    if (ok)
    {
        ok = (clFinish(queue) == CL_SUCCESS);
    }

    clReleaseMemObject(paramBuf);
    return ok;
}

void BGRABufferToARGB(const float* bgra, int width, int height, int pitchPx, std::vector<float>& outARGB)
{
    outARGB.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    for (int y = 0; y < height; ++y)
    {
        const float* srcRow = bgra + static_cast<size_t>(y) * static_cast<size_t>(pitchPx) * 4;
        float* dstRow = outARGB.data() + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
        for (int x = 0; x < width; ++x)
        {
            dstRow[x * 4 + 0] = srcRow[x * 4 + 3]; // A
            dstRow[x * 4 + 1] = srcRow[x * 4 + 2]; // R
            dstRow[x * 4 + 2] = srcRow[x * 4 + 1]; // G
            dstRow[x * 4 + 3] = srcRow[x * 4 + 0]; // B
        }
    }
}

void ARGBBufferToBGRA(const float* argb, int width, int height, int dstPitchPx, std::vector<float>& outBGRA)
{
    outBGRA.resize(static_cast<size_t>(dstPitchPx) * static_cast<size_t>(height) * 4, 0.0f);
    for (int y = 0; y < height; ++y)
    {
        const float* srcRow = argb + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
        float* dstRow = outBGRA.data() + static_cast<size_t>(y) * static_cast<size_t>(dstPitchPx) * 4;
        for (int x = 0; x < width; ++x)
        {
            dstRow[x * 4 + 0] = srcRow[x * 4 + 3]; // B
            dstRow[x * 4 + 1] = srcRow[x * 4 + 2]; // G
            dstRow[x * 4 + 2] = srcRow[x * 4 + 1]; // R
            dstRow[x * 4 + 3] = srcRow[x * 4 + 0]; // A
        }
    }
}

bool DownloadGPUWorldToARGB(
    PF_GPU_Framework framework,
    const PF_GPUDeviceInfo& deviceInfo,
    const PF_EffectWorld* world,
    void* devicePtr,
    std::vector<float>& outARGB)
{
    if (!world || !devicePtr || world->width <= 0 || world->height <= 0)
    {
        return false;
    }

    const int pitchPx = static_cast<int>(world->rowbytes / 16);
    const size_t totalBytes = static_cast<size_t>(world->rowbytes) * static_cast<size_t>(world->height);
    std::vector<float> hostBGRA(totalBytes / sizeof(float));

    bool ok = false;
    if (framework == PF_GPU_Framework_CUDA)
    {
        ok = CopyDeviceToHostCUDA(devicePtr, hostBGRA.data(), totalBytes, deviceInfo.command_queuePV);
    }
    else if (framework == PF_GPU_Framework_OPENCL && deviceInfo.command_queuePV)
    {
        cl_command_queue queue = reinterpret_cast<cl_command_queue>(deviceInfo.command_queuePV);
        ok = (clEnqueueReadBuffer(
                  queue, reinterpret_cast<cl_mem>(devicePtr), CL_TRUE, 0, totalBytes, hostBGRA.data(), 0, nullptr, nullptr) == CL_SUCCESS);
    }

    if (!ok)
    {
        return false;
    }

    BGRABufferToARGB(hostBGRA.data(), world->width, world->height, pitchPx, outARGB);
    return true;
}

bool UploadARGBToGPUWorld(
    PF_GPU_Framework framework,
    const PF_GPUDeviceInfo& deviceInfo,
    const std::vector<float>& argb,
    PF_EffectWorld* world,
    void* devicePtr)
{
    if (!world || !devicePtr || world->width <= 0 || world->height <= 0)
    {
        return false;
    }

    const int pitchPx = static_cast<int>(world->rowbytes / 16);
    const size_t totalBytes = static_cast<size_t>(world->rowbytes) * static_cast<size_t>(world->height);
    std::vector<float> hostBGRA;
    ARGBBufferToBGRA(argb.data(), world->width, world->height, pitchPx, hostBGRA);

    if (framework == PF_GPU_Framework_CUDA)
    {
        return CopyHostToDeviceCUDA(hostBGRA.data(), devicePtr, totalBytes, deviceInfo.command_queuePV);
    }
    if (framework == PF_GPU_Framework_OPENCL && deviceInfo.command_queuePV)
    {
        cl_command_queue queue = reinterpret_cast<cl_command_queue>(deviceInfo.command_queuePV);
        return (clEnqueueWriteBuffer(
                    queue, reinterpret_cast<cl_mem>(devicePtr), CL_TRUE, 0, totalBytes, hostBGRA.data(), 0, nullptr, nullptr) == CL_SUCCESS);
    }
    return false;
}

PF_Err FallbackCPUFromGPU(
    PF_GPU_Framework framework,
    const PF_GPUDeviceInfo& deviceInfo,
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    const PF_EffectWorld* inputWorld,
    void* srcData,
    const PF_EffectWorld* iconWorld,
    void* iconData,
    PF_EffectWorld* outputWorld,
    void* dstData)
{
    const int dstW = outputWorld->width;
    const int dstH = outputWorld->height;
    if (dstW <= 0 || dstH <= 0)
    {
        return PF_Err_NONE;
    }

    // Read input world into host ARGB aligned to outputWorld
    std::vector<float> srcARGB;
    std::vector<float> alignedSrcARGB(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4, 0.0f);
    if (inputWorld && srcData && DownloadGPUWorldToARGB(framework, deviceInfo, inputWorld, srcData, srcARGB))
    {
        const int srcW = inputWorld->width;
        const int srcH = inputWorld->height;
        const int srcOx = inputWorld->origin_x;
        const int srcOy = inputWorld->origin_y;
        const int dstOx = outputWorld->origin_x;
        const int dstOy = outputWorld->origin_y;

        for (int y = 0; y < dstH; ++y)
        {
            const int sy = (y + dstOy) - srcOy;
            if (sy < 0 || sy >= srcH) continue;
            for (int x = 0; x < dstW; ++x)
            {
                const int sx = (x + dstOx) - srcOx;
                if (sx < 0 || sx >= srcW) continue;
                const size_t sIdx = (static_cast<size_t>(sy) * srcW + sx) * 4;
                const size_t dIdx = (static_cast<size_t>(y) * dstW + x) * 4;
                std::memcpy(&alignedSrcARGB[dIdx], &srcARGB[sIdx], 4 * sizeof(float));
            }
        }
    }

    CustomIconBuffer customIcon;
    const CustomIconBuffer* iconPtr = nullptr;
    if (params.cornerPointsEnabled && iconWorld && iconData)
    {
        std::vector<float> iconARGB;
        if (DownloadGPUWorldToARGB(framework, deviceInfo, iconWorld, iconData, iconARGB))
        {
            customIcon.width = iconWorld->width;
            customIcon.height = iconWorld->height;
            customIcon.argbFloat4 = std::move(iconARGB);
            iconPtr = &customIcon;
        }
    }

    std::vector<float> dstARGB(alignedSrcARGB.size(), 0.0f);
    PixelProcessor::RenderFloat4Buffer(params, geom, alignedSrcARGB.data(), dstARGB.data(), dstW, dstH, iconPtr);

    return UploadARGBToGPUWorld(framework, deviceInfo, dstARGB, outputWorld, dstData)
        ? PF_Err_NONE
        : PF_Err_INTERNAL_STRUCT_DAMAGED;
}

} // namespace

PF_Err GPUManager::DeviceSetup(
    PF_InData* inData,
    PF_OutData* outData,
    PF_GPUDeviceSetupExtra* extra)
{
    if (!inData || !outData || !extra || !extra->input || !extra->output)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const PF_GPU_Framework framework = extra->input->what_gpu;
    if (framework != PF_GPU_Framework_CUDA && framework != PF_GPU_Framework_OPENCL)
    {
        extra->output->gpu_data = nullptr;
        return PF_Err_NONE;
    }

    AEFX_SuiteScoper<PF_HandleSuite1> handleSuite(
        inData, kPFHandleSuite, kPFHandleSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_GPUDeviceSuite1> gpuSuite(
        inData, kPFGPUDeviceSuite, kPFGPUDeviceSuiteVersion1, outData);

    PF_GPUDeviceInfo deviceInfo;
    AEFX_CLR_STRUCT(deviceInfo);
    const PF_Err infoErr = gpuSuite->GetDeviceInfo(inData->effect_ref, extra->input->device_index, &deviceInfo);

    PF_Handle handle = handleSuite->host_new_handle(sizeof(GPUDeviceData));
    if (!handle)
    {
        return PF_Err_OUT_OF_MEMORY;
    }

    auto* gpuData = reinterpret_cast<GPUDeviceData*>(*handle);
    AEFX_CLR_STRUCT(*gpuData);
    gpuData->framework = framework;
    gpuData->ready = false;

    if (infoErr == PF_Err_NONE && deviceInfo.compatibleB)
    {
        if (framework == PF_GPU_Framework_CUDA)
        {
            if (GPUCapabilities::IsCUDARuntimeAvailable())
            {
                gpuData->ready = true;
            }
        }
        else if (framework == PF_GPU_Framework_OPENCL)
        {
            if (GPUCapabilities::IsOpenCLRuntimeAvailable() && deviceInfo.contextPV && deviceInfo.devicePV)
            {
                cl_int clErr = CL_SUCCESS;
                const char* src = kGriddyOpenCLKernelSource;
                const size_t srcLen = std::strlen(src);
                cl_context context = reinterpret_cast<cl_context>(deviceInfo.contextPV);
                cl_device_id device = reinterpret_cast<cl_device_id>(deviceInfo.devicePV);

                gpuData->clProgram = clCreateProgramWithSource(context, 1, &src, &srcLen, &clErr);
                if (clErr == CL_SUCCESS && gpuData->clProgram)
                {
                    clErr = clBuildProgram(
                        gpuData->clProgram,
                        1,
                        &device,
                        "-cl-single-precision-constant -cl-fast-relaxed-math",
                        nullptr,
                        nullptr);
                    if (clErr == CL_SUCCESS)
                    {
                        gpuData->clBlurHKernel = clCreateKernel(gpuData->clProgram, "GaussianBlurHorizontalKernel", &clErr);
                        if (clErr == CL_SUCCESS)
                        {
                            gpuData->clBlurVKernel = clCreateKernel(gpuData->clProgram, "GaussianBlurVerticalKernel", &clErr);
                        }
                        if (clErr == CL_SUCCESS)
                        {
                            gpuData->clCompositeKernel = clCreateKernel(gpuData->clProgram, "GriddyCompositeKernel", &clErr);
                        }
                        if (clErr == CL_SUCCESS &&
                            gpuData->clBlurHKernel &&
                            gpuData->clBlurVKernel &&
                            gpuData->clCompositeKernel)
                        {
                            gpuData->ready = true;
                        }
                    }
                }

                if (!gpuData->ready)
                {
                    ReleaseOpenCLResources(gpuData);
                }
            }
        }
    }

    extra->output->gpu_data = handle;
    if (gpuData->ready)
    {
        outData->out_flags2 = PF_OutFlag2_SUPPORTS_GPU_RENDER_F32;
    }

    return PF_Err_NONE;
}

PF_Err GPUManager::DeviceSetdown(
    PF_InData* inData,
    PF_OutData* outData,
    PF_GPUDeviceSetdownExtra* extra)
{
    if (!inData || !extra || !extra->input || !extra->input->gpu_data)
    {
        return PF_Err_NONE;
    }

    PF_Handle handle = reinterpret_cast<PF_Handle>(extra->input->gpu_data);
    auto* gpuData = reinterpret_cast<GPUDeviceData*>(*handle);
    if (gpuData && gpuData->framework == PF_GPU_Framework_OPENCL)
    {
        ReleaseOpenCLResources(gpuData);
    }

    AEFX_SuiteScoper<PF_HandleSuite1> handleSuite(
        inData, kPFHandleSuite, kPFHandleSuiteVersion1, outData);
    handleSuite->host_dispose_handle(handle);
    return PF_Err_NONE;
}

bool GPUManager::IsDeviceReady(PF_GPU_Framework framework, const void* gpuData)
{
    if (!gpuData || (framework != PF_GPU_Framework_CUDA && framework != PF_GPU_Framework_OPENCL))
    {
        return false;
    }
    PF_Handle handle = reinterpret_cast<PF_Handle>(const_cast<void*>(gpuData));
    const auto* data = reinterpret_cast<const GPUDeviceData*>(*handle);
    return (data != nullptr && data->ready && data->framework == framework);
}

PF_Err GPUManager::RenderGPU(
    PF_InData* inData,
    PF_OutData* outData,
    const EvaluatedParams& params,
    const GeometryOutput& geom,
    PF_EffectWorld* inputWorld,
    PF_EffectWorld* iconWorld,
    PF_EffectWorld* outputWorld,
    PF_PixelFormat pixelFormat,
    PF_SmartRenderExtra* extra)
{
    if (!outputWorld || !extra || !extra->input)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    if (pixelFormat != PF_PixelFormat_GPU_BGRA128)
    {
        return PF_Err_UNRECOGNIZED_PARAM_TYPE;
    }

    AEFX_SuiteScoper<PF_GPUDeviceSuite1> gpuSuite(
        inData, kPFGPUDeviceSuite, kPFGPUDeviceSuiteVersion1, outData);

    PF_GPUDeviceInfo deviceInfo;
    AEFX_CLR_STRUCT(deviceInfo);
    PF_Err err = gpuSuite->GetDeviceInfo(inData->effect_ref, extra->input->device_index, &deviceInfo);
    if (err != PF_Err_NONE)
    {
        return err;
    }

    void* dstData = nullptr;
    ERR(gpuSuite->GetGPUWorldData(inData->effect_ref, outputWorld, &dstData));
    if (err != PF_Err_NONE || !dstData)
    {
        return err ? err : PF_Err_INTERNAL_STRUCT_DAMAGED;
    }

    void* srcData = nullptr;
    const bool hasInput = (inputWorld != nullptr && inputWorld->width > 0 && inputWorld->height > 0);
    if (hasInput)
    {
        if (gpuSuite->GetGPUWorldData(inData->effect_ref, inputWorld, &srcData) != PF_Err_NONE)
        {
            srcData = nullptr;
        }
    }

    void* iconData = nullptr;
    const bool hasCustomIcon = (params.cornerPointsEnabled && iconWorld != nullptr && iconWorld->width > 0 && iconWorld->height > 0);
    if (hasCustomIcon)
    {
        if (gpuSuite->GetGPUWorldData(inData->effect_ref, iconWorld, &iconData) != PF_Err_NONE)
        {
            iconData = nullptr;
        }
    }

    const bool hasValidInput = (hasInput && srcData != nullptr);
    const bool hasValidIcon = (hasCustomIcon && iconData != nullptr);
    const bool hasBlur = (params.blurAmount > 1e-4 && hasValidInput);

    const float sigmaX = static_cast<float>(params.blurAmount * (geom.mapping.downsampleX / geom.mapping.pixelAspectRatio));
    const float sigmaY = static_cast<float>(params.blurAmount * geom.mapping.downsampleY);

    ScopedGPUWorld blurTempWorld;
    ScopedGPUWorld blurOutWorld;
    bool gpuSucceeded = false;

    if (IsDeviceReady(extra->input->what_gpu, extra->input->gpu_data))
    {
        bool blurAllocOk = true;
        if (hasBlur)
        {
            if (blurTempWorld.Allocate(
                    gpuSuite.get(),
                    inData->effect_ref,
                    extra->input->device_index,
                    inputWorld->width,
                    inputWorld->height,
                    inputWorld->pix_aspect_ratio,
                    inData->field,
                    pixelFormat) != PF_Err_NONE ||
                blurOutWorld.Allocate(
                    gpuSuite.get(),
                    inData->effect_ref,
                    extra->input->device_index,
                    inputWorld->width,
                    inputWorld->height,
                    inputWorld->pix_aspect_ratio,
                    inData->field,
                    pixelFormat) != PF_Err_NONE)
            {
                blurAllocOk = false;
            }
        }

        if (blurAllocOk)
        {
            const int dstPitch = static_cast<int>(outputWorld->rowbytes / 16);
            const int srcPitch = hasValidInput ? static_cast<int>(inputWorld->rowbytes / 16) : 0;
            const int blurPitch = hasBlur ? blurOutWorld.PitchPixels() : srcPitch;
            const int iconPitch = hasValidIcon ? static_cast<int>(iconWorld->rowbytes / 16) : 0;

            const GriddyGPUParams gpuParams = BuildGPUParams(
                params,
                geom,
                outputWorld->origin_x,
                outputWorld->origin_y,
                outputWorld->width,
                outputWorld->height,
                dstPitch,
                hasValidInput ? inputWorld->origin_x : 0,
                hasValidInput ? inputWorld->origin_y : 0,
                hasValidInput ? inputWorld->width : 0,
                hasValidInput ? inputWorld->height : 0,
                srcPitch,
                blurPitch,
                hasValidInput,
                hasBlur,
                hasValidIcon ? iconWorld->width : 0,
                hasValidIcon ? iconWorld->height : 0,
                iconPitch,
                hasValidIcon);

            if (extra->input->what_gpu == PF_GPU_Framework_CUDA)
            {
                bool blurOk = true;
                if (hasBlur)
                {
                    blurOk = LaunchGaussianBlurCUDA(
                        reinterpret_cast<const float*>(srcData),
                        reinterpret_cast<float*>(blurTempWorld.DeviceData()),
                        reinterpret_cast<float*>(blurOutWorld.DeviceData()),
                        inputWorld->width,
                        inputWorld->height,
                        srcPitch,
                        blurTempWorld.PitchPixels(),
                        blurOutWorld.PitchPixels(),
                        sigmaX,
                        sigmaY,
                        deviceInfo.command_queuePV);
                }

                if (blurOk)
                {
                    gpuSucceeded = LaunchCompositeCUDA(
                        reinterpret_cast<const float*>(srcData),
                        hasBlur ? reinterpret_cast<const float*>(blurOutWorld.DeviceData()) : nullptr,
                        reinterpret_cast<const float*>(iconData),
                        reinterpret_cast<float*>(dstData),
                        gpuParams,
                        deviceInfo.command_queuePV);
                }
            }
            else if (extra->input->what_gpu == PF_GPU_Framework_OPENCL)
            {
                PF_Handle handle = reinterpret_cast<PF_Handle>(const_cast<void*>(extra->input->gpu_data));
                const auto* gpuData = reinterpret_cast<const GPUDeviceData*>(*handle);

                gpuSucceeded = RenderOpenCL(
                    gpuData,
                    deviceInfo,
                    reinterpret_cast<cl_mem>(srcData),
                    reinterpret_cast<cl_mem>(blurTempWorld.DeviceData()),
                    reinterpret_cast<cl_mem>(blurOutWorld.DeviceData()),
                    reinterpret_cast<cl_mem>(iconData),
                    reinterpret_cast<cl_mem>(dstData),
                    srcPitch,
                    blurTempWorld.PitchPixels(),
                    blurOutWorld.PitchPixels(),
                    sigmaX,
                    sigmaY,
                    gpuParams);
            }
        }
    }

    blurTempWorld.Release();
    blurOutWorld.Release();

    if (gpuSucceeded)
    {
        return PF_Err_NONE;
    }

    // Safe CPU fallback if GPU allocation or kernel execution failed at runtime
    return FallbackCPUFromGPU(
        extra->input->what_gpu,
        deviceInfo,
        params,
        geom,
        inputWorld,
        srcData,
        iconWorld,
        iconData,
        outputWorld,
        dstData);
}

} // namespace Griddy
