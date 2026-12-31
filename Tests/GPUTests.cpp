#include "GPU/GPUBackendInterface.h"
#include "GPU/GPUCapabilities.h"
#include "GPU/GPURenderParams.h"
#include "GPU/GriddyKernel.cl.h"
#include "Rendering/PixelProcessor.h"

#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include <cuda_runtime.h>

#include <algorithm>
#include <cmath>
#include <cstring>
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

std::vector<float> MakeTestImageARGB(int w, int h)
{
    std::vector<float> buf(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0.0f);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            const float checker = (((x / 4) + (y / 4)) % 2 == 0) ? 0.8f : 0.2f;
            buf[idx + 0] = 1.0f;
            buf[idx + 1] = checker;
            buf[idx + 2] = 0.5f * checker;
            buf[idx + 3] = 1.0f - checker;
        }
    }
    return buf;
}

std::vector<float> ARGBToBGRA(const std::vector<float>& argb)
{
    std::vector<float> bgra(argb.size());
    for (size_t i = 0; i < argb.size(); i += 4)
    {
        bgra[i + 0] = argb[i + 3];
        bgra[i + 1] = argb[i + 2];
        bgra[i + 2] = argb[i + 1];
        bgra[i + 3] = argb[i + 0];
    }
    return bgra;
}

std::vector<float> BGRAToARGB(const std::vector<float>& bgra)
{
    std::vector<float> argb(bgra.size());
    for (size_t i = 0; i < bgra.size(); i += 4)
    {
        argb[i + 0] = bgra[i + 3];
        argb[i + 1] = bgra[i + 2];
        argb[i + 2] = bgra[i + 1];
        argb[i + 3] = bgra[i + 0];
    }
    return argb;
}

void VerifyParity(
    const std::string& backendName,
    const std::vector<float>& cpuARGB,
    const std::vector<float>& gpuARGB,
    int width,
    int height,
    double maxChannelTolerance)
{
    double maxDiff = 0.0;
    double sumDiff = 0.0;
    size_t worstIdx = 0;
    for (size_t i = 0; i < cpuARGB.size(); ++i)
    {
        const double d = std::abs(static_cast<double>(cpuARGB[i]) - static_cast<double>(gpuARGB[i]));
        sumDiff += d;
        if (d > maxDiff)
        {
            maxDiff = d;
            worstIdx = i;
        }
    }
    const double meanDiff = sumDiff / static_cast<double>(cpuARGB.size());
    std::cout << "[" << backendName << "] " << width << "x" << height
              << " meanDiff=" << meanDiff << " maxDiff=" << maxDiff << std::endl;

    if (maxDiff > maxChannelTolerance)
    {
        std::ostringstream oss;
        oss << backendName << " parity mismatch: maxDiff=" << maxDiff
            << " > tol=" << maxChannelTolerance << " at float idx " << worstIdx
            << " (cpu=" << cpuARGB[worstIdx] << ", gpu=" << gpuARGB[worstIdx] << ")";
        throw std::runtime_error(oss.str());
    }
}

void SetupFullFeatureScenario(
    int W,
    int H,
    Griddy::EvaluatedParams& outParams,
    Griddy::GeometryOutput& outGeom)
{
    outParams.gpuEnabled = true;
    outParams.p1X = 32.0;
    outParams.p1Y = 24.0;
    outParams.p2X = 96.0;
    outParams.p2Y = 104.0;
    outParams.sizePercent = 110.0;
    outParams.rotationDegrees = 23.0;

    outParams.linesEnabled = true;
    outParams.lineSize = 4.0;
    outParams.lineColor = {1.0, 1.0, 1.0, 1.0};
    outParams.gap = 12.0;
    outParams.outlineEnabled = true;
    outParams.outlineThickness = 2.0;
    outParams.outlineColor = {0.0, 0.0, 0.0, 1.0};
    outParams.taperEnabled = true;
    outParams.taperValuePercent = 50.0;

    outParams.cornerPointsEnabled = true;
    outParams.cornerSize = 16.0;
    outParams.cornerColor = {0.1, 0.2, 0.9, 1.0};

    outParams.blurAmount = 5.0;
    outParams.insideFeather = 8.0;
    outParams.fillEnabled = true;
    outParams.fillColor = {0.8, 0.1, 0.2, 1.0};
    outParams.fillOpacityPercent = 40.0;

    Griddy::GeometryInput gi;
    gi.p1Layer = {outParams.p1X, outParams.p1Y};
    gi.p2Layer = {outParams.p2X, outParams.p2Y};
    gi.sizePercent = outParams.sizePercent;
    gi.rotationDegrees = outParams.rotationDegrees;
    gi.clipBoundsLayer = {0.0, 0.0, static_cast<double>(W), static_cast<double>(H)};
    gi.mapping = Griddy::CoordinateMapping::Sanitized(1.0, 1.0, 1.0, 0.0, 0.0);
    outGeom = Griddy::GeometryEngine::Evaluate(gi);
}

void RunCUDAParityTest()
{
    if (!Griddy::GPUCapabilities::IsCUDARuntimeAvailable())
    {
        std::cout << "[CUDA] No CUDA device detected; skipping hardware CUDA test." << std::endl;
        return;
    }

    const int W = 128, H = 128;
    Griddy::EvaluatedParams params;
    Griddy::GeometryOutput geom;
    SetupFullFeatureScenario(W, H, params, geom);

    const auto srcARGB = MakeTestImageARGB(W, H);
    std::vector<float> cpuARGB(srcARGB.size(), 0.0f);
    Griddy::PixelProcessor::RenderFloat4Buffer(params, geom, srcARGB.data(), cpuARGB.data(), W, H);

    const auto srcBGRA = ARGBToBGRA(srcARGB);
    const size_t bytes = srcBGRA.size() * sizeof(float);

    float *dSrc = nullptr, *dTmp = nullptr, *dBlur = nullptr, *dDst = nullptr;
    ExpectTrue(cudaMalloc(&dSrc, bytes) == cudaSuccess, "cudaMalloc src");
    ExpectTrue(cudaMalloc(&dTmp, bytes) == cudaSuccess, "cudaMalloc tmp");
    ExpectTrue(cudaMalloc(&dBlur, bytes) == cudaSuccess, "cudaMalloc blur");
    ExpectTrue(cudaMalloc(&dDst, bytes) == cudaSuccess, "cudaMalloc dst");
    ExpectTrue(cudaMemcpy(dSrc, srcBGRA.data(), bytes, cudaMemcpyHostToDevice) == cudaSuccess, "cudaMemcpy src");

    ExpectTrue(
        Griddy::LaunchGaussianBlurCUDA(dSrc, dTmp, dBlur, W, H, W, W, W, 5.0f, 5.0f, nullptr),
        "LaunchGaussianBlurCUDA");

    const auto gpuParams = Griddy::BuildGPUParams(
        params, geom, 0, 0, W, H, W, 0, 0, W, H, W, W, true, true, 0, 0, 0, false);

    ExpectTrue(
        Griddy::LaunchCompositeCUDA(dSrc, dBlur, nullptr, dDst, gpuParams, nullptr),
        "LaunchCompositeCUDA");

    std::vector<float> gpuBGRA(srcBGRA.size(), 0.0f);
    ExpectTrue(cudaMemcpy(gpuBGRA.data(), dDst, bytes, cudaMemcpyDeviceToHost) == cudaSuccess, "cudaMemcpy dst");

    // Empty-input Adjustment Layer test on CUDA (hasInput = false, dSrc = nullptr)
    const auto emptyParams = Griddy::BuildGPUParams(
        params, geom, 0, 0, W, H, W, 0, 0, 0, 0, 0, 0, false, false, 0, 0, 0, false);
    ExpectTrue(
        Griddy::LaunchCompositeCUDA(nullptr, nullptr, nullptr, dDst, emptyParams, nullptr),
        "LaunchCompositeCUDA empty input (Adjustment Layer)");

    cudaFree(dSrc);
    cudaFree(dTmp);
    cudaFree(dBlur);
    cudaFree(dDst);

    const auto gpuARGB = BGRAToARGB(gpuBGRA);
    // 3-pass box blur (CPU) vs exact Gaussian (GPU) agree within ~0.04 on high-contrast checker edges
    VerifyParity("CUDA", cpuARGB, gpuARGB, W, H, 0.05);
}

void RunOpenCLParityTest()
{
    if (!Griddy::GPUCapabilities::IsOpenCLRuntimeAvailable())
    {
        std::cout << "[OpenCL] OpenCL.dll unavailable; skipping OpenCL test." << std::endl;
        return;
    }

    cl_uint numPlatforms = 0;
    if (clGetPlatformIDs(0, nullptr, &numPlatforms) != CL_SUCCESS || numPlatforms == 0)
    {
        std::cout << "[OpenCL] No OpenCL platforms found; skipping." << std::endl;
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
        std::cout << "[OpenCL] No OpenCL GPU device found; skipping." << std::endl;
        return;
    }

    cl_int err = CL_SUCCESS;
    cl_context ctx = clCreateContext(nullptr, 1, &device, nullptr, nullptr, &err);
    ExpectTrue(err == CL_SUCCESS && ctx != nullptr, "clCreateContext");
    cl_command_queue queue = clCreateCommandQueue(ctx, device, 0, &err);
    ExpectTrue(err == CL_SUCCESS && queue != nullptr, "clCreateCommandQueue");

    const char* src = Griddy::kGriddyOpenCLKernelSource;
    const size_t srcLen = std::strlen(src);
    cl_program prog = clCreateProgramWithSource(ctx, 1, &src, &srcLen, &err);
    ExpectTrue(err == CL_SUCCESS && prog != nullptr, "clCreateProgramWithSource");

    err = clBuildProgram(prog, 1, &device, "-cl-single-precision-constant -cl-fast-relaxed-math", nullptr, nullptr);
    if (err != CL_SUCCESS)
    {
        size_t logSize = 0;
        clGetProgramBuildInfo(prog, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &logSize);
        std::string log(logSize, '\0');
        clGetProgramBuildInfo(prog, device, CL_PROGRAM_BUILD_LOG, logSize, &log[0], nullptr);
        throw std::runtime_error("OpenCL build failed: " + log);
    }

    cl_kernel kH = clCreateKernel(prog, "GaussianBlurHorizontalKernel", &err);
    ExpectTrue(err == CL_SUCCESS, "create BlurH");
    cl_kernel kV = clCreateKernel(prog, "GaussianBlurVerticalKernel", &err);
    ExpectTrue(err == CL_SUCCESS, "create BlurV");
    cl_kernel kC = clCreateKernel(prog, "GriddyCompositeKernel", &err);
    ExpectTrue(err == CL_SUCCESS, "create Composite");

    const int W = 128, H = 128;
    Griddy::EvaluatedParams params;
    Griddy::GeometryOutput geom;
    SetupFullFeatureScenario(W, H, params, geom);

    const auto srcARGB = MakeTestImageARGB(W, H);
    std::vector<float> cpuARGB(srcARGB.size(), 0.0f);
    Griddy::PixelProcessor::RenderFloat4Buffer(params, geom, srcARGB.data(), cpuARGB.data(), W, H);

    const auto srcBGRA = ARGBToBGRA(srcARGB);
    const size_t bytes = srcBGRA.size() * sizeof(float);

    cl_mem mSrc = clCreateBuffer(ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, bytes, const_cast<float*>(srcBGRA.data()), &err);
    cl_mem mTmp = clCreateBuffer(ctx, CL_MEM_READ_WRITE, bytes, nullptr, &err);
    cl_mem mBlur = clCreateBuffer(ctx, CL_MEM_READ_WRITE, bytes, nullptr, &err);
    cl_mem mDst = clCreateBuffer(ctx, CL_MEM_WRITE_ONLY, bytes, nullptr, &err);
    ExpectTrue(mSrc && mTmp && mBlur && mDst, "clCreateBuffer");

    const auto gpuParams = Griddy::BuildGPUParams(
        params, geom, 0, 0, W, H, W, 0, 0, W, H, W, W, true, true, 0, 0, 0, false);
    cl_mem mParam = clCreateBuffer(ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, sizeof(gpuParams), const_cast<Griddy::GriddyGPUParams*>(&gpuParams), &err);

    const int r = 15;
    const float step = 1.0f;
    const float inv2s = 1.0f / (2.0f * 25.0f);
    const size_t lws[2] = {16, 16};
    const size_t gws[2] = {128, 128};

    clSetKernelArg(kH, 0, sizeof(cl_mem), &mSrc);
    clSetKernelArg(kH, 1, sizeof(cl_mem), &mTmp);
    clSetKernelArg(kH, 2, sizeof(int), &W);
    clSetKernelArg(kH, 3, sizeof(int), &H);
    clSetKernelArg(kH, 4, sizeof(int), &W);
    clSetKernelArg(kH, 5, sizeof(int), &W);
    clSetKernelArg(kH, 6, sizeof(int), &r);
    clSetKernelArg(kH, 7, sizeof(float), &step);
    clSetKernelArg(kH, 8, sizeof(float), &inv2s);
    ExpectTrue(clEnqueueNDRangeKernel(queue, kH, 2, nullptr, gws, lws, 0, nullptr, nullptr) == CL_SUCCESS, "run BlurH");

    clSetKernelArg(kV, 0, sizeof(cl_mem), &mTmp);
    clSetKernelArg(kV, 1, sizeof(cl_mem), &mBlur);
    clSetKernelArg(kV, 2, sizeof(int), &W);
    clSetKernelArg(kV, 3, sizeof(int), &H);
    clSetKernelArg(kV, 4, sizeof(int), &W);
    clSetKernelArg(kV, 5, sizeof(int), &W);
    clSetKernelArg(kV, 6, sizeof(int), &r);
    clSetKernelArg(kV, 7, sizeof(float), &step);
    clSetKernelArg(kV, 8, sizeof(float), &inv2s);
    ExpectTrue(clEnqueueNDRangeKernel(queue, kV, 2, nullptr, gws, lws, 0, nullptr, nullptr) == CL_SUCCESS, "run BlurV");

    clSetKernelArg(kC, 0, sizeof(cl_mem), &mSrc);
    clSetKernelArg(kC, 1, sizeof(cl_mem), &mBlur);
    clSetKernelArg(kC, 2, sizeof(cl_mem), &mDst);
    clSetKernelArg(kC, 3, sizeof(cl_mem), &mDst);
    clSetKernelArg(kC, 4, sizeof(cl_mem), &mParam);
    ExpectTrue(clEnqueueNDRangeKernel(queue, kC, 2, nullptr, gws, lws, 0, nullptr, nullptr) == CL_SUCCESS, "run Composite");

    std::vector<float> oclBGRA(srcBGRA.size(), 0.0f);
    ExpectTrue(clEnqueueReadBuffer(queue, mDst, CL_TRUE, 0, bytes, oclBGRA.data(), 0, nullptr, nullptr) == CL_SUCCESS, "readback");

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

    const auto oclARGB = BGRAToARGB(oclBGRA);
    VerifyParity("OpenCL", cpuARGB, oclARGB, W, H, 0.05);
}

} // namespace

int main()
{
    try
    {
        ExpectTrue(
            Griddy::GPUCapabilities::MapAEFramework(PF_GPU_Framework_CUDA) == Griddy::GPUBackendKind::CUDA,
            "Map CUDA framework");
        ExpectTrue(
            Griddy::GPUCapabilities::MapAEFramework(PF_GPU_Framework_OPENCL) == Griddy::GPUBackendKind::OpenCL,
            "Map OpenCL framework");
        ExpectTrue(
            Griddy::GPUCapabilities::MapAEFramework(PF_GPU_Framework_NONE) == Griddy::GPUBackendKind::None,
            "Map NONE framework");

        RunCUDAParityTest();
        RunOpenCLParityTest();

        std::cout << "All Griddy GPU tests passed." << std::endl;
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "TEST FAILURE: " << ex.what() << std::endl;
        return 1;
    }
}
