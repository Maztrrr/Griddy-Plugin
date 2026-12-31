#include "GPU/GPUResourceManager.h"

namespace Griddy
{

ScopedGPUWorld::~ScopedGPUWorld()
{
    Release();
}

PF_Err ScopedGPUWorld::Allocate(
    const PF_GPUDeviceSuite1* gpuSuite,
    PF_ProgPtr effectRef,
    A_u_long deviceIndex,
    A_long width,
    A_long height,
    PF_RationalScale par,
    PF_Field fieldType,
    PF_PixelFormat pixelFormat)
{
    Release();

    if (!gpuSuite || width <= 0 || height <= 0)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    PF_EffectWorld* world = nullptr;
    const PF_Err err = gpuSuite->CreateGPUWorld(
        effectRef,
        deviceIndex,
        width,
        height,
        par,
        fieldType,
        pixelFormat,
        FALSE,
        &world);
    if (err != PF_Err_NONE || !world)
    {
        return (err != PF_Err_NONE) ? err : PF_Err_OUT_OF_MEMORY;
    }

    void* dataPtr = nullptr;
    const PF_Err dataErr = gpuSuite->GetGPUWorldData(effectRef, world, &dataPtr);
    if (dataErr != PF_Err_NONE || !dataPtr)
    {
        gpuSuite->DisposeGPUWorld(effectRef, world);
        return (dataErr != PF_Err_NONE) ? dataErr : PF_Err_OUT_OF_MEMORY;
    }

    mGpuSuite = gpuSuite;
    mEffectRef = effectRef;
    mWorld = world;
    mDeviceData = dataPtr;
    return PF_Err_NONE;
}

void ScopedGPUWorld::Release()
{
    if (mWorld && mGpuSuite)
    {
        mGpuSuite->DisposeGPUWorld(mEffectRef, mWorld);
    }
    mWorld = nullptr;
    mDeviceData = nullptr;
    mGpuSuite = nullptr;
    mEffectRef = nullptr;
}

int ScopedGPUWorld::PitchPixels() const
{
    if (!mWorld)
    {
        return 0;
    }
    return static_cast<int>(mWorld->rowbytes / 16);
}

} // namespace Griddy
