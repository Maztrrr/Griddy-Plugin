#pragma once

#include "AE_Effect.h"

namespace Griddy
{

enum class GPUBackendKind
{
    None = 0,
    CUDA,
    OpenCL
};

struct GPUCapabilities
{
    static bool IsCUDARuntimeAvailable();
    static bool IsOpenCLRuntimeAvailable();
    static GPUBackendKind MapAEFramework(PF_GPU_Framework framework);
};

} // namespace Griddy
