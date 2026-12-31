#include "GPU/GPUBackendInterface.h"
#include "GPU/GPUCapabilities.h"
#include "GPU/GPURenderParams.h"
#include "GPU/GriddyKernel.cl.h"
#include "Rendering/PixelProcessor.h"
#include "Utilities/ThreadPool.h"

#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include <cuda_runtime.h>

#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <vector>

namespace
{

std::vector<float> MakeBenchImageARGB(int w, int h)
{
    std::vector<float> buf(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0.0f);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4;
            const float fx = static_cast<float>(x) / static_cast<float>(w);
            const float fy = static_cast<float>(y) / static_cast<float>(h);
            buf[idx + 0] = 1.0f;
            buf[idx + 1] = fx;
            buf[idx + 2] = fy;
            buf[idx + 3] = 0.5f * (fx + fy);
        }
    }
    return buf;
}

void SetupBenchScenario(
    int W,
    int H,
    Griddy::EvaluatedParams& outParams,
    Griddy::GeometryOutput& outGeom)
{
    outParams.gpuEnabled = true;
    outParams.p1X = 0.25 * W;
    outParams.p1Y = 0.25 * H;
    outParams.p2X = 0.75 * W;
    outParams.p2Y = 0.75 * H;
    outParams.sizePercent = 100.0;
    outParams.rotationDegrees = 15.0;

    outParams.linesEnabled = true;
    outParams.lineSize = 5.0;
    outParams.lineColor = {1.0, 1.0, 1.0, 1.0};
    outParams.gap = 12.0;
    outParams.outlineEnabled = true;
    outParams.outlineThickness = 2.0;
    outParams.outlineColor = {0.0, 0.0, 0.0, 1.0};
    outParams.taperEnabled = true;
    outParams.taperValuePercent = 50.0;

    outParams.cornerPointsEnabled = true;
    outParams.cornerSize = 20.0;
    outParams.cornerColor = {0.0, 0.0, 0.0, 1.0};

    outParams.blurAmount = 5.0;
    outParams.insideFeather = 10.0;
    outParams.fillEnabled = true;
    outParams.fillColor = {0.1, 0.2, 0.4, 1.0};
    outParams.fillOpacityPercent = 50.0;

    Griddy::GeometryInput gi;
    gi.p1Layer = {outParams.p1X, outParams.p1Y};
    gi.p2Layer = {outParams.p2X, outParams.p2Y};
    gi.sizePercent = outParams.sizePercent;
    gi.rotationDegrees = outParams.rotationDegrees;
    gi.clipBoundsLayer = {0.0, 0.0, static_cast<double>(W), static_cast<double>(H)};
    gi.mapping = Griddy::CoordinateMapping::Sanitized(1.0, 1.0, 1.0, 0.0, 0.0);
    outGeom = Griddy::GeometryEngine::Evaluate(gi);
}

void BenchCPU(
    int W,
    int H,
    int iterations,
    const Griddy::EvaluatedParams& params,
    const Griddy::GeometryOutput& geom,
    const std::vector<float>& srcARGB)
{
    std::vector<float> dstARGB(srcARGB.size(), 0.0f);

    // Warmup
    Griddy::PixelProcessor::RenderFloat4Buffer(params, geom, srcARGB.data(), dstARGB.data(), W, H);

    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
    {
        Griddy::PixelProcessor::RenderFloat4Buffer(params, geom, srcARGB.data(), dstARGB.data(), W, H);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / static_cast<double>(iterations);
    std::cout << "[BENCH CPU 32bpc " << W << "x" << H << "] " << std::fixed << std::setprecision(3) << ms << " ms/frame" << std::endl;
}

void BenchCUDA(
    int W,
    int H,
    int iterations,
    const Griddy::EvaluatedParams& params,
    const Griddy::GeometryOutput& geom,
    const std::vector<float>& srcBGRA)
{
    if (!Griddy::GPUCapabilities::IsCUDARuntimeAvailable())
    {
        std::cout << "[BENCH CUDA] unavailable" << std::endl;
        return;
    }

    const size_t bytes = srcBGRA.size() * sizeof(float);
    float *dSrc = nullptr, *dTmp = nullptr, *dBlur = nullptr, *dDst = nullptr;
    if (cudaMalloc(&dSrc, bytes) != cudaSuccess ||
        cudaMalloc(&dTmp, bytes) != cudaSuccess ||
        cudaMalloc(&dBlur, bytes) != cudaSuccess ||
        cudaMalloc(&dDst, bytes) != cudaSuccess)
    {
        std::cout << "[BENCH CUDA] cudaMalloc failed" << std::endl;
        cudaFree(dSrc);
        cudaFree(dTmp);
        cudaFree(dBlur);
        cudaFree(dDst);
        return;
    }

    cudaMemcpy(dSrc, srcBGRA.data(), bytes, cudaMemcpyHostToDevice);
    const auto gpuParams = Griddy::BuildGPUParams(
        params, geom, 0, 0, W, H, W, 0, 0, W, H, W, W, true, true, 0, 0, 0, false);

    // Warmup
    Griddy::LaunchGaussianBlurCUDA(dSrc, dTmp, dBlur, W, H, W, W, W, 5.0f, 5.0f, nullptr);
    Griddy::LaunchCompositeCUDA(dSrc, dBlur, nullptr, dDst, gpuParams, nullptr);
    cudaDeviceSynchronize();

    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
    {
        Griddy::LaunchGaussianBlurCUDA(dSrc, dTmp, dBlur, W, H, W, W, W, 5.0f, 5.0f, nullptr);
        Griddy::LaunchCompositeCUDA(dSrc, dBlur, nullptr, dDst, gpuParams, nullptr);
    }
    cudaDeviceSynchronize();
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / static_cast<double>(iterations);
    std::cout << "[BENCH CUDA " << W << "x" << H << "] " << std::fixed << std::setprecision(3) << ms << " ms/frame" << std::endl;

    cudaFree(dSrc);
    cudaFree(dTmp);
    cudaFree(dBlur);
    cudaFree(dDst);
}

void BenchOpenCL(
    int W,
    int H,
    int iterations,
    const Griddy::EvaluatedParams& params,
    const Griddy::GeometryOutput& geom,
    const std::vector<float>& srcBGRA)
{
    if (!Griddy::GPUCapabilities::IsOpenCLRuntimeAvailable())
    {
        std::cout << "[BENCH OpenCL] unavailable" << std::endl;
        return;
    }

    cl_uint numPlatforms = 0;
    if (clGetPlatformIDs(0, nullptr, &numPlatforms) != CL_SUCCESS || numPlatforms == 0)
    {
        std::cout << "[BENCH OpenCL] no platforms" << std::endl;
        return;
    }
    std::vector<cl_platform_id> platforms(numPlatforms);
    clGetPlatformIDs(numPlatforms, platforms.data(), nullptr);

    cl_device_id device = nullptr;
    for (cl_platform_id plat : platforms)
    {
        if (clGetDeviceIDs(plat, CL_DEVICE_TYPE_GPU, 1, &device, nullptr) == CL_SUCCESS && device)
        {
            break;
        }
    }
    if (!device)
    {
        std::cout << "[BENCH OpenCL] no GPU device" << std::endl;
        return;
    }

    cl_int err = CL_SUCCESS;
    cl_context ctx = clCreateContext(nullptr, 1, &device, nullptr, nullptr, &err);
    cl_command_queue queue = clCreateCommandQueue(ctx, device, 0, &err);
    const char* src = Griddy::kGriddyOpenCLKernelSource;
    const size_t srcLen = std::strlen(src);
    cl_program prog = clCreateProgramWithSource(ctx, 1, &src, &srcLen, &err);
    err = clBuildProgram(prog, 1, &device, "-cl-single-precision-constant -cl-fast-relaxed-math", nullptr, nullptr);
    if (err != CL_SUCCESS)
    {
        std::cout << "[BENCH OpenCL] build failed" << std::endl;
        clReleaseProgram(prog);
        clReleaseCommandQueue(queue);
        clReleaseContext(ctx);
        return;
    }

    cl_kernel kH = clCreateKernel(prog, "GaussianBlurHorizontalKernel", &err);
    cl_kernel kV = clCreateKernel(prog, "GaussianBlurVerticalKernel", &err);
    cl_kernel kC = clCreateKernel(prog, "GriddyCompositeKernel", &err);

    const size_t bytes = srcBGRA.size() * sizeof(float);
    cl_mem mSrc = clCreateBuffer(ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, bytes, const_cast<float*>(srcBGRA.data()), &err);
    cl_mem mTmp = clCreateBuffer(ctx, CL_MEM_READ_WRITE, bytes, nullptr, &err);
    cl_mem mBlur = clCreateBuffer(ctx, CL_MEM_READ_WRITE, bytes, nullptr, &err);
    cl_mem mDst = clCreateBuffer(ctx, CL_MEM_WRITE_ONLY, bytes, nullptr, &err);

    const auto gpuParams = Griddy::BuildGPUParams(
        params, geom, 0, 0, W, H, W, 0, 0, W, H, W, W, true, true, 0, 0, 0, false);
    cl_mem mParam = clCreateBuffer(ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, sizeof(gpuParams), const_cast<Griddy::GriddyGPUParams*>(&gpuParams), &err);

    const int r = 15;
    const float step = 1.0f;
    const float inv2s = 1.0f / (2.0f * 25.0f);
    const size_t lws[2] = {16, 16};
    const size_t gws[2] = {
        static_cast<size_t>((W + 15) / 16 * 16),
        static_cast<size_t>((H + 15) / 16 * 16)};

    auto enqueuePass = [&]()
    {
        clSetKernelArg(kH, 0, sizeof(cl_mem), &mSrc);
        clSetKernelArg(kH, 1, sizeof(cl_mem), &mTmp);
        clSetKernelArg(kH, 2, sizeof(int), &W);
        clSetKernelArg(kH, 3, sizeof(int), &H);
        clSetKernelArg(kH, 4, sizeof(int), &W);
        clSetKernelArg(kH, 5, sizeof(int), &W);
        clSetKernelArg(kH, 6, sizeof(int), &r);
        clSetKernelArg(kH, 7, sizeof(float), &step);
        clSetKernelArg(kH, 8, sizeof(float), &inv2s);
        clEnqueueNDRangeKernel(queue, kH, 2, nullptr, gws, lws, 0, nullptr, nullptr);

        clSetKernelArg(kV, 0, sizeof(cl_mem), &mTmp);
        clSetKernelArg(kV, 1, sizeof(cl_mem), &mBlur);
        clSetKernelArg(kV, 2, sizeof(int), &W);
        clSetKernelArg(kV, 3, sizeof(int), &H);
        clSetKernelArg(kV, 4, sizeof(int), &W);
        clSetKernelArg(kV, 5, sizeof(int), &W);
        clSetKernelArg(kV, 6, sizeof(int), &r);
        clSetKernelArg(kV, 7, sizeof(float), &step);
        clSetKernelArg(kV, 8, sizeof(float), &inv2s);
        clEnqueueNDRangeKernel(queue, kV, 2, nullptr, gws, lws, 0, nullptr, nullptr);

        clSetKernelArg(kC, 0, sizeof(cl_mem), &mSrc);
        clSetKernelArg(kC, 1, sizeof(cl_mem), &mBlur);
        clSetKernelArg(kC, 2, sizeof(cl_mem), &mDst);
        clSetKernelArg(kC, 3, sizeof(cl_mem), &mDst);
        clSetKernelArg(kC, 4, sizeof(cl_mem), &mParam);
        clEnqueueNDRangeKernel(queue, kC, 2, nullptr, gws, lws, 0, nullptr, nullptr);
    };

    // Warmup
    enqueuePass();
    clFinish(queue);

    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
    {
        enqueuePass();
    }
    clFinish(queue);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / static_cast<double>(iterations);
    std::cout << "[BENCH OpenCL " << W << "x" << H << "] " << std::fixed << std::setprecision(3) << ms << " ms/frame" << std::endl;

    clReleaseMemObject(mParam);
    clReleaseMemObject(mDst);
    clReleaseMemObject(mBlur);
    clReleaseMemObject(mTmp);
    clReleaseMemObject(mSrc);
    clReleaseKernel(kC);
    clReleaseKernel(kV);
    clReleaseKernel(kH);
    clReleaseProgram(prog);
    clReleaseCommandQueue(queue);
    clReleaseContext(ctx);
}

} // namespace

int main()
{
    const int W = 1920;
    const int H = 1080;

    Griddy::EvaluatedParams params;
    Griddy::GeometryOutput geom;
    SetupBenchScenario(W, H, params, geom);

    const auto srcARGB = MakeBenchImageARGB(W, H);
    std::vector<float> srcBGRA(srcARGB.size());
    for (size_t i = 0; i < srcARGB.size(); i += 4)
    {
        srcBGRA[i + 0] = srcARGB[i + 3];
        srcBGRA[i + 1] = srcARGB[i + 2];
        srcBGRA[i + 2] = srcARGB[i + 1];
        srcBGRA[i + 3] = srcARGB[i + 0];
    }

    Griddy::ThreadPool::Instance().Initialize();
    BenchCPU(W, H, 10, params, geom, srcARGB);
    Griddy::ThreadPool::Instance().Shutdown();

    BenchCUDA(W, H, 50, params, geom, srcBGRA);
    BenchOpenCL(W, H, 50, params, geom, srcBGRA);

    return 0;
}
