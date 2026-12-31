#include "Plugin/EntryPoint.h"
#include "Plugin/VersionInfo.h"
#include "Parameters/ParameterDefinitions.h"
#include "Parameters/ParameterSetup.h"
#include "Parameters/ParameterEvaluation.h"
#include "Geometry/GeometryEngine.h"
#include "Blur/BlurInterface.h"
#include "CPU/CPURenderer.h"
#include "GPU/GPUManager.h"
#include "UI/CustomOverlayUI.h"
#include "Utilities/PixelFormatUtils.h"
#include "Utilities/ThreadPool.h"

#include <algorithm>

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

struct RenderState
{
    EvaluatedParams params;
    GeometryOutput geometry;
    bool hasInputPixels = false;
    bool hasCustomIconPixels = false;
};

void DeletePreRenderData(void* preRenderDataPV)
{
    delete reinterpret_cast<RenderState*>(preRenderDataPV);
}

double RationalToDouble(const PF_RationalScale& scale, double fallback = 1.0)
{
    if (scale.den == 0)
    {
        return fallback;
    }
    const double v = static_cast<double>(scale.num) / static_cast<double>(scale.den);
    return (v > 1e-6) ? v : fallback;
}

GeometryInput BuildGeometryInput(
    const PF_InData* inData,
    const EvaluatedParams& params,
    const Bounds2D& clipBoundsLayer,
    double originX,
    double originY)
{
    GeometryInput geomInput;
    geomInput.p1Layer = {params.p1X, params.p1Y};
    geomInput.p2Layer = {params.p2X, params.p2Y};
    geomInput.sizePercent = params.sizePercent;
    geomInput.rotationDegrees = params.rotationDegrees;
    geomInput.clipBoundsLayer = clipBoundsLayer;
    geomInput.mapping = CoordinateMapping::Sanitized(
        RationalToDouble(inData->downsample_x, 1.0),
        RationalToDouble(inData->downsample_y, 1.0),
        RationalToDouble(inData->pixel_aspect_ratio, 1.0),
        originX,
        originY);
    return geomInput;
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
    constexpr PFVersionInfo expectedVersion = PF_VERSION(
        GRIDDY_MAJOR_VERSION,
        GRIDDY_MINOR_VERSION,
        GRIDDY_BUG_VERSION,
        GRIDDY_STAGE_VERSION,
        GRIDDY_BUILD_VERSION);
    static_assert(expectedVersion == GRIDDY_PIPL_VERSION, "GRIDDY_PIPL_VERSION must match PF_VERSION(...)");

    outData->my_version = expectedVersion;

    outData->out_flags = GRIDDY_OUT_FLAGS;
    outData->out_flags2 = GRIDDY_OUT_FLAGS2;

    ThreadPool::Instance().Initialize();

    return PF_Err_NONE;
}

PF_Err HandleGlobalSetdown(PF_InData* /*inData*/, PF_OutData* /*outData*/)
{
    ThreadPool::Instance().Shutdown();
    return PF_Err_NONE;
}

PF_Err HandlePreRender(PF_InData* inData, PF_OutData* outData, PF_PreRenderExtra* extra)
{
    if (!extra || !extra->input || !extra->output || !extra->cb)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    PF_Err err = PF_Err_NONE;
    auto* state = new (std::nothrow) RenderState();
    if (!state)
    {
        return PF_Err_OUT_OF_MEMORY;
    }

    err = EvaluateParamsAtPreRender(inData, outData, state->params);
    if (err != PF_Err_NONE)
    {
        delete state;
        return err;
    }

    PF_RenderRequest req = extra->input->output_request;
    req.preserve_rgb_of_zero_alpha = FALSE;
    req.field = PF_Field_FRAME;

    const double dsX = RationalToDouble(inData->downsample_x, 1.0);
    const double dsY = RationalToDouble(inData->downsample_y, 1.0);
    const double par = RationalToDouble(inData->pixel_aspect_ratio, 1.0);
    const int marginX = ComputeBlurCheckoutMargin(state->params.blurAmount * (dsX / par));
    const int marginY = ComputeBlurCheckoutMargin(state->params.blurAmount * dsY);

    if (marginX > 0 || marginY > 0)
    {
        req.rect.left -= marginX;
        req.rect.top -= marginY;
        req.rect.right += marginX;
        req.rect.bottom += marginY;
    }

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
        if (state->params.gpuEnabled &&
            GPUManager::IsDeviceReady(extra->input->what_gpu, extra->input->gpu_data))
        {
            extra->output->flags |= PF_RenderOutputFlag_GPU_RENDER_POSSIBLE;
        }

        state->hasInputPixels = !IsEmptyRect(&inResult.result_rect);

        if (state->params.cornerPointsEnabled)
        {
            PF_RenderRequest iconReq = extra->input->output_request;
            iconReq.preserve_rgb_of_zero_alpha = FALSE;
            iconReq.field = PF_Field_FRAME;
            iconReq.rect = {0, 0, PF_MAX_WORLD_WIDTH, PF_MAX_WORLD_HEIGHT};

            PF_CheckoutResult iconResult;
            AEFX_CLR_STRUCT(iconResult);
            // Secondary layer checkout; if <None>, result_rect remains empty
            if (extra->cb->checkout_layer(
                    inData->effect_ref,
                    PARAM_CORNER_ICON,
                    PARAM_CORNER_ICON,
                    &iconReq,
                    inData->current_time,
                    inData->time_step,
                    inData->time_scale,
                    &iconResult) == PF_Err_NONE)
            {
                state->hasCustomIconPixels = !IsEmptyRect(&iconResult.result_rect);
            }
        }

        const PF_LRect& boundsRect = !IsEmptyRect(&inResult.max_result_rect)
            ? inResult.max_result_rect
            : extra->input->output_request.rect;
        const Bounds2D clipBounds = {
            static_cast<double>(boundsRect.left),
            static_cast<double>(boundsRect.top),
            static_cast<double>(boundsRect.right),
            static_cast<double>(boundsRect.bottom)
        };
        state->geometry = GeometryEngine::Evaluate(
            BuildGeometryInput(inData, state->params, clipBounds, 0.0, 0.0));

        extra->output->pre_render_data = state;
        extra->output->delete_pre_render_data_func = DeletePreRenderData;

        // Output result_rect is the requested rect clipped to the layer's max bounds
        PF_LRect outRect = extra->input->output_request.rect;
        if (!IsEmptyRect(&inResult.max_result_rect))
        {
            outRect.left = std::max(outRect.left, inResult.max_result_rect.left);
            outRect.top = std::max(outRect.top, inResult.max_result_rect.top);
            outRect.right = std::min(outRect.right, inResult.max_result_rect.right);
            outRect.bottom = std::min(outRect.bottom, inResult.max_result_rect.bottom);
        }
        if (!IsEmptyRect(&outRect))
        {
            UnionLRect(&outRect, &extra->output->result_rect);
        }
        UnionLRect(&inResult.max_result_rect, &extra->output->max_result_rect);
    }
    else
    {
        delete state;
    }

    return err;
}

PF_Err HandleSmartRender(PF_InData* inData, PF_OutData* outData, PF_SmartRenderExtra* extra, bool isGPU)
{
    if (!extra || !extra->input || !extra->cb)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const auto* state = reinterpret_cast<const RenderState*>(extra->input->pre_render_data);
    if (!state)
    {
        return PF_Err_INTERNAL_STRUCT_DAMAGED;
    }

    PF_Err err = PF_Err_NONE;
    PF_Err err2 = PF_Err_NONE;

    PF_EffectWorld* inputWorld = nullptr;
    PF_EffectWorld* iconWorld = nullptr;
    PF_EffectWorld* outputWorld = nullptr;
    bool checkedOutInput = false;
    bool checkedOutIcon = false;

    if (state->hasInputPixels)
    {
        if (extra->cb->checkout_layer_pixels(inData->effect_ref, PARAM_INPUT, &inputWorld) == PF_Err_NONE)
        {
            checkedOutInput = true;
        }
        else
        {
            inputWorld = nullptr;
        }
    }

    if (state->hasCustomIconPixels)
    {
        if (extra->cb->checkout_layer_pixels(inData->effect_ref, PARAM_CORNER_ICON, &iconWorld) == PF_Err_NONE)
        {
            checkedOutIcon = true;
        }
        else
        {
            iconWorld = nullptr;
        }
    }

    ERR(extra->cb->checkout_output(inData->effect_ref, &outputWorld));

    if (!err && outputWorld)
    {
        AEFX_SuiteScoper<PF_WorldSuite2> worldSuite(
            inData, kPFWorldSuite, kPFWorldSuiteVersion2, outData);

        PF_PixelFormat pixelFormat = PF_PixelFormat_INVALID;
        ERR(worldSuite->PF_GetPixelFormat(outputWorld, &pixelFormat));

        if (!err)
        {
            GeometryOutput renderGeom = state->geometry;
            renderGeom.mapping.bufferOriginX = static_cast<double>(outputWorld->origin_x);
            renderGeom.mapping.bufferOriginY = static_cast<double>(outputWorld->origin_y);

            if (isGPU)
            {
                ERR(GPUManager::RenderGPU(
                    inData,
                    outData,
                    state->params,
                    renderGeom,
                    inputWorld,
                    iconWorld,
                    outputWorld,
                    pixelFormat,
                    extra));
            }
            else
            {
                ERR(CPURenderer::Render(
                    inData,
                    outData,
                    state->params,
                    renderGeom,
                    inputWorld,
                    iconWorld,
                    outputWorld,
                    pixelFormat));
            }
        }
    }

    if (checkedOutIcon)
    {
        ERR2(extra->cb->checkin_layer_pixels(inData->effect_ref, PARAM_CORNER_ICON));
    }
    if (checkedOutInput)
    {
        ERR2(extra->cb->checkin_layer_pixels(inData->effect_ref, PARAM_INPUT));
    }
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

    const Bounds2D clipBounds = {
        static_cast<double>(output->origin_x),
        static_cast<double>(output->origin_y),
        static_cast<double>(output->origin_x + output->width),
        static_cast<double>(output->origin_y + output->height)
    };
    const GeometryOutput renderGeom = GeometryEngine::Evaluate(
        BuildGeometryInput(
            inData,
            evalParams,
            clipBounds,
            static_cast<double>(output->origin_x),
            static_cast<double>(output->origin_y)));

    const PF_PixelFormat format = PF_WORLD_IS_DEEP(output)
        ? PF_PixelFormat_ARGB64
        : PF_PixelFormat_ARGB32;

    PF_ParamDef iconParam{};
    const PF_EffectWorld* iconWorld = nullptr;
    bool checkedOutIcon = false;
    if (evalParams.cornerPointsEnabled)
    {
        if (PF_CHECKOUT_PARAM(
                inData,
                PARAM_CORNER_ICON,
                inData->current_time,
                inData->time_step,
                inData->time_scale,
                &iconParam) == PF_Err_NONE)
        {
            checkedOutIcon = true;
            if (iconParam.u.ld.data)
            {
                iconWorld = &iconParam.u.ld;
            }
        }
    }

    err = CPURenderer::Render(
        inData,
        outData,
        evalParams,
        renderGeom,
        &params[PARAM_INPUT]->u.ld,
        iconWorld,
        output,
        format);

    if (checkedOutIcon)
    {
        const PF_Err err2 = PF_CHECKIN_PARAM(inData, &iconParam);
        if (!err)
        {
            err = err2;
        }
    }

    return err;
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

        case PF_Cmd_GLOBAL_SETDOWN:
            err = Griddy::HandleGlobalSetdown(in_data, out_data);
            break;

        case PF_Cmd_PARAMS_SETUP:
            err = Griddy::SetupParameters(in_data, out_data);
            if (err == PF_Err_NONE)
            {
                err = Griddy::CustomOverlayUI::Register(in_data);
            }
            break;

        case PF_Cmd_EVENT:
            err = Griddy::CustomOverlayUI::HandleEvent(
                in_data,
                out_data,
                params,
                output,
                reinterpret_cast<PF_EventExtra*>(extra));
            break;

        case PF_Cmd_GPU_DEVICE_SETUP:
            err = Griddy::GPUManager::DeviceSetup(
                in_data,
                out_data,
                reinterpret_cast<PF_GPUDeviceSetupExtra*>(extra));
            break;

        case PF_Cmd_GPU_DEVICE_SETDOWN:
            err = Griddy::GPUManager::DeviceSetdown(
                in_data,
                out_data,
                reinterpret_cast<PF_GPUDeviceSetdownExtra*>(extra));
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
                reinterpret_cast<PF_SmartRenderExtra*>(extra),
                false);
            break;

        case PF_Cmd_SMART_RENDER_GPU:
            err = Griddy::HandleSmartRender(
                in_data,
                out_data,
                reinterpret_cast<PF_SmartRenderExtra*>(extra),
                true);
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
