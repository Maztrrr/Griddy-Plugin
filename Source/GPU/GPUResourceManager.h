#pragma once

#include "AE_Effect.h"
#include "AE_EffectPixelFormat.h"
#include "AE_EffectGPUSuites.h"

namespace Griddy
{

/**
 * RAII wrapper for intermediate GPU PF_EffectWorld allocations via PF_GPUDeviceSuite1.
 * Ensures zero GPU memory leaks across error/fallback paths.
 */
class ScopedGPUWorld
{
public:
    ScopedGPUWorld() = default;
    ~ScopedGPUWorld();

    ScopedGPUWorld(const ScopedGPUWorld&) = delete;
    ScopedGPUWorld& operator=(const ScopedGPUWorld&) = delete;

    PF_Err Allocate(
        const PF_GPUDeviceSuite1* gpuSuite,
        PF_ProgPtr effectRef,
        A_u_long deviceIndex,
        A_long width,
        A_long height,
        PF_RationalScale par,
        PF_Field fieldType,
        PF_PixelFormat pixelFormat);

    void Release();

    PF_EffectWorld* World() const { return mWorld; }
    void* DeviceData() const { return mDeviceData; }
    int PitchPixels() const;

private:
    const PF_GPUDeviceSuite1* mGpuSuite = nullptr;
    PF_ProgPtr mEffectRef = nullptr;
    PF_EffectWorld* mWorld = nullptr;
    void* mDeviceData = nullptr;
};

} // namespace Griddy
