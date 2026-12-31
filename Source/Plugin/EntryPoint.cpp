#include "Plugin/EntryPoint.h"
#include "Plugin/VersionInfo.h"
#include "Parameters/ParameterDefinitions.h"
#include "Parameters/ParameterSetup.h"
#include "Parameters/ParameterEvaluation.h"
#include "Utilities/PixelFormatUtils.h"

#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_Macros.h"
#include "AEFX_SuiteHandlerTemplate.h"
#include "Smart_Utils.h"

#include <Windows.h>
#include <exception>
#include <new>

namespace Griddy
{

namespace
{

void DeletePreRenderData(void* preRenderDataPV)
{
    delete reinterpret_cast<EvaluatedParams*>(preRenderDataPV);
}

PF_Err HandleAbout(PF_InData* in_data, PF_OutData* outData)
{
    PF_SPRINTF(
        outData->return_msg,
        "%s v%d.%d.%d\r%s",
        GRIDDY_NAME,
        GRIDDY_MAJOR_VERSION,
        GRIDDY_MINOR_VERSION,
        GRIDDY_BUG_VERSION,
        GRIDDY_DESCRIPTION);
    return PF_Err_NONE;
}

PF_Err HandleGlobalSetup(PF_InData* /*inData*/, PF_OutData* outData)
{
    outData->my_version = PF_VERSION(
        GRIDDY_MAJOR_VERSION,
        GRIDDY_MINOR_VERSION,
        GRIDDY_BUG_VERSION,
        GRIDDY_STAGE_VERSION,
        GRIDDY_BUILD_VERSION);

    outData->out_flags = GRIDDY_OUT_FLAGS;
    outData->out_flags2 = GRIDDY_OUT_FLAGS2;

    return PF_Err_NONE;
}

PF_Err HandlePreRender(PF_InData* inData, PF_OutData* outData, PF_PreRenderExtra* extra)
{
    if (!extra || !extra->input || !extra->output || !extra->cb)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    PF_Err err = PF_Err_NONE;
    auto* evalParams = new (std::nothrow) EvaluatedParams();
    if (!evalParams)
    {
        return PF_Err_OUT_OF_MEMORY;
    }

    err = EvaluateParamsAtPreRender(inData, outData, *evalParams);
    if (err != PF_Err_NONE)
    {
        delete evalParams;
        return err;
    }

    extra->output->pre_render_data = evalParams;
    extra->output->delete_pre_render_data_func = DeletePreRenderData;

    PF_RenderRequest req = extra->input->output_request;
    req.preserve_rgb_of_zero_alpha = TRUE;
    req.field = PF_Field_FRAME;

    PF_CheckoutResult inResult;
    AEFX_CLR_STRUCT(inResult);

    ERR(extra->cb->checkout_layer(
        inData->effect_ref,
        PARAM_INPUT,
        PARAM_INPUT,
        &req,
        inData->current_time,
        inData->time_step,
        inData->time_scale,
        &inResult));

    if (!err)
    {
        UnionLRect(&inResult.result_rect, &extra->output->result_rect);
        UnionLRect(&inResult.max_result_rect, &extra->output->max_result_rect);
    }

    return err;
}

PF_Err HandleSmartRender(PF_InData* inData, PF_OutData* outData, PF_SmartRenderExtra* extra)
{
    if (!extra || !extra->input || !extra->cb)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const auto* evalParams = reinterpret_cast<const EvaluatedParams*>(extra->input->pre_render_data);
    if (!evalParams)
    {
        return PF_Err_INTERNAL_STRUCT_DAMAGED;
    }

    PF_Err err = PF_Err_NONE;
    PF_Err err2 = PF_Err_NONE;

    PF_EffectWorld* inputWorld = nullptr;
    PF_EffectWorld* outputWorld = nullptr;

    ERR(extra->cb->checkout_layer_pixels(inData->effect_ref, PARAM_INPUT, &inputWorld));
    ERR(extra->cb->checkout_output(inData->effect_ref, &outputWorld));

    if (!err && outputWorld)
    {
        AEFX_SuiteScoper<PF_WorldSuite2> worldSuite(
            inData, kPFWorldSuite, kPFWorldSuiteVersion2, outData);

        PF_PixelFormat pixelFormat = PF_PixelFormat_INVALID;
        ERR(worldSuite->PF_GetPixelFormat(outputWorld, &pixelFormat));

        if (!err)
        {
            // Phase 2 skeleton: pass-through copy verifying 8/16/32bpc SmartFX pipeline
            ERR(CopyWorldWithOrigin(inputWorld, outputWorld, pixelFormat));
        }
    }

    ERR2(extra->cb->checkin_layer_pixels(inData->effect_ref, PARAM_INPUT));
    return err;
}

PF_Err HandleRender(PF_InData* inData, PF_OutData* outData, PF_ParamDef* params[], PF_LayerDef* output)
{
    if (!params || !output)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    EvaluatedParams evalParams;
    PF_Err err = EvaluateParamsFromArray(inData, outData, params, evalParams);
    if (err != PF_Err_NONE)
    {
        return err;
    }

    const PF_PixelFormat format = PF_WORLD_IS_DEEP(output)
        ? PF_PixelFormat_ARGB64
        : PF_PixelFormat_ARGB32;

    return CopyWorldWithOrigin(&params[PARAM_INPUT]->u.ld, output, format);
}

} // namespace

} // namespace Griddy

DllExport PF_Err EffectMain(
    PF_Cmd cmd,
    PF_InData* in_data,
    PF_OutData* out_data,
    PF_ParamDef* params[],
    PF_LayerDef* output,
    void* extra)
{
    PF_Err err = PF_Err_NONE;

    try
    {
        switch (cmd)
        {
        case PF_Cmd_ABOUT:
            err = Griddy::HandleAbout(in_data, out_data);
            break;

        case PF_Cmd_GLOBAL_SETUP:
            err = Griddy::HandleGlobalSetup(in_data, out_data);
            break;

        case PF_Cmd_PARAMS_SETUP:
            err = Griddy::SetupParameters(in_data, out_data);
            break;

        case PF_Cmd_SMART_PRE_RENDER:
            err = Griddy::HandlePreRender(
                in_data,
                out_data,
                reinterpret_cast<PF_PreRenderExtra*>(extra));
            break;

        case PF_Cmd_SMART_RENDER:
            err = Griddy::HandleSmartRender(
                in_data,
                out_data,
                reinterpret_cast<PF_SmartRenderExtra*>(extra));
            break;

        case PF_Cmd_RENDER:
            err = Griddy::HandleRender(in_data, out_data, params, output);
            break;

        default:
            break;
        }
    }
    catch (const PF_Err& thrownErr)
    {
        err = thrownErr;
    }
    catch (const std::exception&)
    {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    catch (...)
    {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }

    return err;
}
