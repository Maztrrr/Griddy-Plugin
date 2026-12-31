#pragma once

#include "AEConfig.h"
#include "AE_Effect.h"
#include "AE_EffectUI.h"

namespace Griddy
{

class CustomOverlayUI
{
public:
    static PF_Err Register(PF_InData* inData);

    static PF_Err HandleEvent(
        PF_InData* inData,
        PF_OutData* outData,
        PF_ParamDef* params[],
        PF_LayerDef* output,
        PF_EventExtra* extra);
};

} // namespace Griddy
