#include "GPU/GPUCapabilities.h"

#include <Windows.h>
#include <cuda_runtime.h>

namespace Griddy
{

bool GPUCapabilities::IsCUDARuntimeAvailable()
{
    // cudart_static dynamically resolves nvcuda.dll; guard missing driver gracefully
    HMODULE nvcuda = ::GetModuleHandleA("nvcuda.dll");
    if (!nvcuda)
    {
        nvcuda = ::LoadLibraryA("nvcuda.dll");
        if (!nvcuda)
        {
            return false;
        }
    }

    int deviceCount = 0;
    const cudaError_t err = cudaGetDeviceCount(&deviceCount);
    return (err == cudaSuccess && deviceCount > 0);
}

bool GPUCapabilities::IsOpenCLRuntimeAvailable()
{
    HMODULE ocl = ::GetModuleHandleA("OpenCL.dll");
    if (!ocl)
    {
        ocl = ::LoadLibraryA("OpenCL.dll");
    }
    return (ocl != nullptr);
}

GPUBackendKind GPUCapabilities::MapAEFramework(PF_GPU_Framework framework)
{
    switch (framework)
    {
    case PF_GPU_Framework_CUDA:
        return GPUBackendKind::CUDA;
    case PF_GPU_Framework_OPENCL:
        return GPUBackendKind::OpenCL;
    default:
        return GPUBackendKind::None;
    }
}

} // namespace Griddy
