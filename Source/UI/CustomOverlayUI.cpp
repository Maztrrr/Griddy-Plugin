#include "UI/CustomOverlayUI.h"
#include "Geometry/GeometryEngine.h"
#include "Parameters/ParameterDefinitions.h"

#include "AE_EffectCB.h"
#include "AE_EffectSuites.h"
#include "AE_Macros.h"
#include "AEFX_SuiteHandlerTemplate.h"
#include "adobesdk/DrawbotSuite.h"

#include <algorithm>
#include <cmath>

namespace Griddy
{

namespace
{

constexpr int kDragNone = 0;
constexpr int kDragCornerBase = 1; // 1..4 => corner 0..3
constexpr int kDragCenter = 5;
constexpr double kHitRadiusPx = 11.0;

struct UITransformParams
{
    double p1X = 0.0;
    double p1Y = 0.0;
    double p2X = 0.0;
    double p2Y = 0.0;
    double sizePercent = 100.0;
    double rotationDegrees = 0.0;
};

double RationalToDoubleSafe(const PF_RationalScale& s, double fallback = 1.0)
{
    if (s.den == 0)
    {
        return fallback;
    }
    const double v = static_cast<double>(s.num) / static_cast<double>(s.den);
    return (v > 1e-6) ? v : fallback;
}

bool EvaluateGeomForUI(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    UITransformParams& outEval,
    GeometryOutput& outGeom)
{
    if (!inData || !params ||
        !params[PARAM_P1] || !params[PARAM_P2] ||
        !params[PARAM_SIZE] || !params[PARAM_ROTATION])
    {
        return false;
    }

    AEFX_SuiteScoper<PF_PointParamSuite1, true> pointSuite(
        inData, kPFPointParamSuite, kPFPointParamSuiteVersion1, outData);
    AEFX_SuiteScoper<PF_AngleParamSuite1, true> angleSuite(
        inData, kPFAngleParamSuite, kPFAngleParamSuiteVersion1, outData);

    auto readPt = [&](const PF_ParamDef& def, double& x, double& y) {
        if (pointSuite.get())
        {
            A_FloatPoint fp = {0.0, 0.0};
            if (pointSuite->PF_GetFloatingPointValueFromPointDef(inData->effect_ref, &def, &fp) == PF_Err_NONE)
            {
                x = fp.x;
                y = fp.y;
                return;
            }
        }
        x = static_cast<double>(def.u.td.x_value) / 65536.0;
        y = static_cast<double>(def.u.td.y_value) / 65536.0;
    };

    readPt(*params[PARAM_P1], outEval.p1X, outEval.p1Y);
    readPt(*params[PARAM_P2], outEval.p2X, outEval.p2Y);
    outEval.sizePercent = params[PARAM_SIZE]->u.fs_d.value;

    if (angleSuite.get())
    {
        A_FpLong fpAngle = 0.0;
        if (angleSuite->PF_GetFloatingPointValueFromAngleDef(inData->effect_ref, params[PARAM_ROTATION], &fpAngle) == PF_Err_NONE)
        {
            outEval.rotationDegrees = fpAngle;
        }
        else
        {
            outEval.rotationDegrees = static_cast<double>(params[PARAM_ROTATION]->u.ad.value) / 65536.0;
        }
    }
    else
    {
        outEval.rotationDegrees = static_cast<double>(params[PARAM_ROTATION]->u.ad.value) / 65536.0;
    }

    GeometryInput gi;
    gi.p1Layer = {outEval.p1X, outEval.p1Y};
    gi.p2Layer = {outEval.p2X, outEval.p2Y};
    gi.sizePercent = outEval.sizePercent;
    gi.rotationDegrees = outEval.rotationDegrees;
    gi.clipBoundsLayer = {0.0, 0.0, static_cast<double>(inData->width), static_cast<double>(inData->height)};
    gi.mapping = CoordinateMapping::Sanitized(
        RationalToDoubleSafe(inData->downsample_x, 1.0),
        RationalToDoubleSafe(inData->downsample_y, 1.0),
        RationalToDoubleSafe(inData->pixel_aspect_ratio, 1.0),
        0.0,
        0.0);
    outGeom = GeometryEngine::Evaluate(gi);
    return true;
}

void LayerToFramePoint(
    PF_InData* inData,
    PF_EventExtra* extra,
    const Vec2& layerPt,
    DRAWBOT_PointF32& outFramePt)
{
    PF_FixedPoint fp;
    fp.x = FLOAT2FIX(layerPt.x);
    fp.y = FLOAT2FIX(layerPt.y);

    if ((*extra->contextH)->w_type == PF_Window_COMP && extra->cbs.layer_to_comp)
    {
        extra->cbs.layer_to_comp(
            extra->cbs.refcon,
            extra->contextH,
            inData->current_time,
            inData->time_scale,
            &fp);
    }

    if (extra->cbs.source_to_frame)
    {
        extra->cbs.source_to_frame(extra->cbs.refcon, extra->contextH, &fp);
    }

    outFramePt.x = static_cast<float>(FIX_2_FLOAT(fp.x));
    outFramePt.y = static_cast<float>(FIX_2_FLOAT(fp.y));
}

Vec2 FrameToLayerPoint(
    PF_InData* inData,
    PF_EventExtra* extra,
    const PF_Point& screenPt)
{
    PF_FixedPoint fp;
    fp.x = INT2FIX(screenPt.h);
    fp.y = INT2FIX(screenPt.v);

    if (extra->cbs.frame_to_source)
    {
        extra->cbs.frame_to_source(extra->cbs.refcon, extra->contextH, &fp);
    }

    if ((*extra->contextH)->w_type == PF_Window_COMP && extra->cbs.comp_to_layer)
    {
        extra->cbs.comp_to_layer(
            extra->cbs.refcon,
            extra->contextH,
            inData->current_time,
            inData->time_scale,
            &fp);
    }

    return {FIX_2_FLOAT(fp.x), FIX_2_FLOAT(fp.y)};
}

int HitTestHandles(
    PF_InData* inData,
    PF_EventExtra* extra,
    const GeometryOutput& geom,
    const PF_Point& mousePt)
{
    const double mx = static_cast<double>(mousePt.h);
    const double my = static_cast<double>(mousePt.v);

    // Priority: corners 0..3 first, then center
    for (int i = 0; i < 4; ++i)
    {
        DRAWBOT_PointF32 fpt = {};
        LayerToFramePoint(inData, extra, geom.cornersLayer[i], fpt);
        const double dist = std::hypot(mx - fpt.x, my - fpt.y);
        if (dist <= kHitRadiusPx)
        {
            return kDragCornerBase + i;
        }
    }

    const Vec2 centerLayer = geom.mapping.PhysicalToLayer(geom.centerPhysical);
    DRAWBOT_PointF32 cpt = {};
    LayerToFramePoint(inData, extra, centerLayer, cpt);
    if (std::hypot(mx - cpt.x, my - cpt.y) <= kHitRadiusPx)
    {
        return kDragCenter;
    }

    return kDragNone;
}

PF_Err HandleDraw(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    PF_EventExtra* extra)
{
    const PF_WindowType wType = (*extra->contextH)->w_type;
    if (wType != PF_Window_COMP && wType != PF_Window_LAYER)
    {
        return PF_Err_NONE;
    }
    if (extra->evt_in_flags & PF_EI_DONT_DRAW)
    {
        return PF_Err_NONE;
    }

    UITransformParams evalParams;
    GeometryOutput geom;
    if (!EvaluateGeomForUI(inData, outData, params, evalParams, geom))
    {
        return PF_Err_NONE;
    }

    DRAWBOT_PointF32 frameCorners[4] = {};
    for (int i = 0; i < 4; ++i)
    {
        LayerToFramePoint(inData, extra, geom.cornersLayer[i], frameCorners[i]);
    }
    DRAWBOT_PointF32 frameCenter = {};
    LayerToFramePoint(inData, extra, geom.mapping.PhysicalToLayer(geom.centerPhysical), frameCenter);

    AEFX_SuiteScoper<PF_EffectCustomUISuite2, true> customUISuite(
        inData, kPFEffectCustomUISuite, kPFEffectCustomUISuiteVersion2, outData);
    if (!customUISuite.get())
    {
        return PF_Err_NONE;
    }

    DRAWBOT_DrawRef drawRef = nullptr;
    if (customUISuite->PF_GetDrawingReference(extra->contextH, &drawRef) != PF_Err_NONE || !drawRef)
    {
        return PF_Err_NONE;
    }

    AEFX_SuiteScoper<DRAWBOT_DrawbotSuite1, true> drawbotSuite(
        inData, kDRAWBOT_DrawSuite, kDRAWBOT_DrawSuite_Version1, outData);
    AEFX_SuiteScoper<DRAWBOT_SupplierSuite1, true> supplierSuite(
        inData, kDRAWBOT_SupplierSuite, kDRAWBOT_SupplierSuite_Version1, outData);
    AEFX_SuiteScoper<DRAWBOT_SurfaceSuite1, true> surfaceSuite(
        inData, kDRAWBOT_SurfaceSuite, kDRAWBOT_SurfaceSuite_Version1, outData);
    AEFX_SuiteScoper<DRAWBOT_PathSuite1, true> pathSuite(
        inData, kDRAWBOT_PathSuite, kDRAWBOT_PathSuite_Version1, outData);
    AEFX_SuiteScoper<PF_EffectCustomUIOverlayThemeSuite1, true> themeSuite(
        inData, kPFEffectCustomUIOverlayThemeSuite, kPFEffectCustomUIOverlayThemeSuiteVersion1, outData);

    if (!drawbotSuite.get() || !supplierSuite.get() || !surfaceSuite.get() || !pathSuite.get())
    {
        return PF_Err_NONE;
    }

    DRAWBOT_SupplierRef supplierRef = nullptr;
    DRAWBOT_SurfaceRef surfaceRef = nullptr;
    drawbotSuite->GetSupplier(drawRef, &supplierRef);
    drawbotSuite->GetSurface(drawRef, &surfaceRef);
    if (!supplierRef || !surfaceRef)
    {
        return PF_Err_NONE;
    }

    surfaceSuite->PushStateStack(surfaceRef);

    // Bounding box wireframe connecting the 4 transformed corners
    DRAWBOT_PathRef boxPath = nullptr;
    if (supplierSuite->NewPath(supplierRef, &boxPath) == kSPNoError && boxPath)
    {
        pathSuite->MoveTo(boxPath, frameCorners[0].x, frameCorners[0].y);
        pathSuite->LineTo(boxPath, frameCorners[1].x, frameCorners[1].y);
        pathSuite->LineTo(boxPath, frameCorners[2].x, frameCorners[2].y);
        pathSuite->LineTo(boxPath, frameCorners[3].x, frameCorners[3].y);
        pathSuite->Close(boxPath);

        if (themeSuite.get())
        {
            themeSuite->PF_StrokePath(drawRef, boxPath, TRUE);
        }
        else
        {
            DRAWBOT_ColorRGBA fallbackCol = {1.0f, 1.0f, 1.0f, 0.85f};
            DRAWBOT_PenRef pen = nullptr;
            if (supplierSuite->NewPen(supplierRef, &fallbackCol, 1.25f, &pen) == kSPNoError && pen)
            {
                surfaceSuite->StrokePath(surfaceRef, pen, boxPath);
                supplierSuite->ReleaseObject(reinterpret_cast<DRAWBOT_ObjectRef>(pen));
            }
        }
        supplierSuite->ReleaseObject(reinterpret_cast<DRAWBOT_ObjectRef>(boxPath));
    }

    // Center crosshair handle
    DRAWBOT_PathRef centerPath = nullptr;
    if (supplierSuite->NewPath(supplierRef, &centerPath) == kSPNoError && centerPath)
    {
        constexpr float kCrossR = 6.0f;
        pathSuite->MoveTo(centerPath, frameCenter.x - kCrossR, frameCenter.y);
        pathSuite->LineTo(centerPath, frameCenter.x + kCrossR, frameCenter.y);
        pathSuite->MoveTo(centerPath, frameCenter.x, frameCenter.y - kCrossR);
        pathSuite->LineTo(centerPath, frameCenter.x, frameCenter.y + kCrossR);
        pathSuite->AddArc(centerPath, &frameCenter, 4.0f, 0.0f, 360.0f);

        if (themeSuite.get())
        {
            themeSuite->PF_StrokePath(drawRef, centerPath, TRUE);
        }
        supplierSuite->ReleaseObject(reinterpret_cast<DRAWBOT_ObjectRef>(centerPath));
    }

    // 4 Corner handles (theme vertices + distinct outer ring on primary P1'/P2' diagonal)
    for (int i = 0; i < 4; ++i)
    {
        if (themeSuite.get())
        {
            A_FloatPoint pt = {frameCorners[i].x, frameCorners[i].y};
            themeSuite->PF_FillVertex(drawRef, &pt, TRUE);
        }

        DRAWBOT_PathRef ringPath = nullptr;
        if (supplierSuite->NewPath(supplierRef, &ringPath) == kSPNoError && ringPath)
        {
            const float radius = (i == 0 || i == 2) ? 6.5f : 4.5f;
            pathSuite->AddArc(ringPath, &frameCorners[i], radius, 0.0f, 360.0f);
            if (themeSuite.get())
            {
                themeSuite->PF_StrokePath(drawRef, ringPath, TRUE);
            }
            supplierSuite->ReleaseObject(reinterpret_cast<DRAWBOT_ObjectRef>(ringPath));
        }
    }

    surfaceSuite->PopStateStack(surfaceRef);
    extra->evt_out_flags = PF_EO_HANDLED_EVENT;
    return PF_Err_NONE;
}

PF_Err HandleAdjustCursor(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    PF_EventExtra* extra)
{
    const PF_WindowType wType = (*extra->contextH)->w_type;
    if (wType != PF_Window_COMP && wType != PF_Window_LAYER)
    {
        return PF_Err_NONE;
    }

    UITransformParams evalParams;
    GeometryOutput geom;
    if (!EvaluateGeomForUI(inData, outData, params, evalParams, geom))
    {
        return PF_Err_NONE;
    }
    const int hit = HitTestHandles(inData, extra, geom, extra->u.adjust_cursor.screen_point);
    if (hit == kDragCenter)
    {
        extra->u.adjust_cursor.set_cursor = PF_Cursor_DRAG_CENTER;
        extra->evt_out_flags = PF_EO_HANDLED_EVENT;
    }
    else if (hit >= kDragCornerBase && hit < kDragCornerBase + 4)
    {
        extra->u.adjust_cursor.set_cursor = PF_Cursor_DIRECT_SELECT;
        extra->evt_out_flags = PF_EO_HANDLED_EVENT;
    }
    return PF_Err_NONE;
}

PF_Err HandleDoClick(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    PF_EventExtra* extra)
{
    const PF_WindowType wType = (*extra->contextH)->w_type;
    if (wType != PF_Window_COMP && wType != PF_Window_LAYER)
    {
        return PF_Err_NONE;
    }

    UITransformParams evalParams;
    GeometryOutput geom;
    if (!EvaluateGeomForUI(inData, outData, params, evalParams, geom))
    {
        return PF_Err_NONE;
    }
    const int hit = HitTestHandles(inData, extra, geom, extra->u.do_click.screen_point);
    if (hit == kDragNone)
    {
        return PF_Err_NONE;
    }

    if (hit == kDragCenter)
    {
        const Vec2 startLayer = FrameToLayerPoint(inData, extra, extra->u.do_click.screen_point);
        extra->u.do_click.send_drag = TRUE;
        extra->u.do_click.continue_refcon[0] = kDragCenter;
        extra->u.do_click.continue_refcon[1] = static_cast<A_intptr_t>(FLOAT2FIX(startLayer.x));
        extra->u.do_click.continue_refcon[2] = static_cast<A_intptr_t>(FLOAT2FIX(startLayer.y));
        extra->u.do_click.continue_refcon[3] = 0;
        extra->evt_out_flags = PF_EO_HANDLED_EVENT;
    }
    else if (hit >= kDragCornerBase && hit < kDragCornerBase + 4)
    {
        const int cornerIdx = hit - kDragCornerBase;
        const int oppIdx = (cornerIdx + 2) % 4;
        const Vec2 oppLayer = geom.cornersLayer[oppIdx];

        const Vec2 p1Phys = geom.mapping.LayerToPhysical({evalParams.p1X, evalParams.p1Y});
        const Vec2 p2Phys = geom.mapping.LayerToPhysical({evalParams.p2X, evalParams.p2Y});
        const A_intptr_t flags =
            (p1Phys.x <= p2Phys.x ? 1 : 0) |
            ((p1Phys.y <= p2Phys.y ? 1 : 0) << 1);

        extra->u.do_click.send_drag = TRUE;
        extra->u.do_click.continue_refcon[0] = hit;
        extra->u.do_click.continue_refcon[1] = static_cast<A_intptr_t>(FLOAT2FIX(oppLayer.x));
        extra->u.do_click.continue_refcon[2] = static_cast<A_intptr_t>(FLOAT2FIX(oppLayer.y));
        extra->u.do_click.continue_refcon[3] = flags;
        extra->evt_out_flags = PF_EO_HANDLED_EVENT;
    }

    return PF_Err_NONE;
}

PF_Err HandleDrag(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    PF_EventExtra* extra)
{
    const PF_WindowType wType = (*extra->contextH)->w_type;
    if (wType != PF_Window_COMP && wType != PF_Window_LAYER)
    {
        return PF_Err_NONE;
    }

    const int dragMode = static_cast<int>(extra->u.do_click.continue_refcon[0]);
    if (dragMode == kDragNone)
    {
        return PF_Err_NONE;
    }

    UITransformParams evalParams;
    GeometryOutput geom;
    if (!EvaluateGeomForUI(inData, outData, params, evalParams, geom))
    {
        return PF_Err_NONE;
    }
    const Vec2 mouseLayer = FrameToLayerPoint(inData, extra, extra->u.do_click.screen_point);

    if (dragMode == kDragCenter)
    {
        const Vec2 prevLayer = {
            FIX_2_FLOAT(static_cast<PF_Fixed>(extra->u.do_click.continue_refcon[1])),
            FIX_2_FLOAT(static_cast<PF_Fixed>(extra->u.do_click.continue_refcon[2]))
        };
        const Vec2 deltaLayer = mouseLayer - prevLayer;

        const double newP1X = evalParams.p1X + deltaLayer.x;
        const double newP1Y = evalParams.p1Y + deltaLayer.y;
        const double newP2X = evalParams.p2X + deltaLayer.x;
        const double newP2Y = evalParams.p2Y + deltaLayer.y;

        params[PARAM_P1]->u.td.x_value = FLOAT2FIX(newP1X);
        params[PARAM_P1]->u.td.y_value = FLOAT2FIX(newP1Y);
        params[PARAM_P1]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

        params[PARAM_P2]->u.td.x_value = FLOAT2FIX(newP2X);
        params[PARAM_P2]->u.td.y_value = FLOAT2FIX(newP2Y);
        params[PARAM_P2]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

        extra->u.do_click.continue_refcon[1] = static_cast<A_intptr_t>(FLOAT2FIX(mouseLayer.x));
        extra->u.do_click.continue_refcon[2] = static_cast<A_intptr_t>(FLOAT2FIX(mouseLayer.y));
        extra->evt_out_flags = PF_EO_HANDLED_EVENT | PF_EO_ALWAYS_UPDATE;
    }
    else if (dragMode >= kDragCornerBase && dragMode < kDragCornerBase + 4)
    {
        const int cornerIdx = dragMode - kDragCornerBase;
        const Vec2 anchorLayer = {
            FIX_2_FLOAT(static_cast<PF_Fixed>(extra->u.do_click.continue_refcon[1])),
            FIX_2_FLOAT(static_cast<PF_Fixed>(extra->u.do_click.continue_refcon[2]))
        };
        const A_intptr_t flags = extra->u.do_click.continue_refcon[3];
        const bool p1WasLeft = ((flags & 1) != 0);
        const bool p1WasTop = ((flags & 2) != 0);

        const Vec2 mousePhys = geom.mapping.LayerToPhysical(mouseLayer);
        const Vec2 anchorPhys = geom.mapping.LayerToPhysical(anchorLayer);

        Vec2 newP1Phys;
        Vec2 newP2Phys;
        if (GeometryEngine::SolveP1P2FromCornerDrag(
                cornerIdx,
                mousePhys,
                anchorPhys,
                evalParams.sizePercent,
                evalParams.rotationDegrees,
                p1WasLeft,
                p1WasTop,
                newP1Phys,
                newP2Phys))
        {
            const Vec2 newP1Layer = geom.mapping.PhysicalToLayer(newP1Phys);
            const Vec2 newP2Layer = geom.mapping.PhysicalToLayer(newP2Phys);

            params[PARAM_P1]->u.td.x_value = FLOAT2FIX(newP1Layer.x);
            params[PARAM_P1]->u.td.y_value = FLOAT2FIX(newP1Layer.y);
            params[PARAM_P1]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

            params[PARAM_P2]->u.td.x_value = FLOAT2FIX(newP2Layer.x);
            params[PARAM_P2]->u.td.y_value = FLOAT2FIX(newP2Layer.y);
            params[PARAM_P2]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;

            extra->evt_out_flags = PF_EO_HANDLED_EVENT | PF_EO_ALWAYS_UPDATE;
        }
    }

    if (extra->u.do_click.last_time)
    {
        extra->u.do_click.continue_refcon[0] = kDragNone;
        extra->u.do_click.send_drag = FALSE;
    }
    else
    {
        extra->u.do_click.send_drag = TRUE;
    }

    return PF_Err_NONE;
}

} // namespace

PF_Err CustomOverlayUI::Register(PF_InData* inData)
{
    PF_CustomUIInfo ci;
    AEFX_CLR_STRUCT(ci);
    ci.events = PF_CustomEFlag_LAYER | PF_CustomEFlag_COMP;
    ci.comp_ui_width = 0;
    ci.comp_ui_height = 0;
    ci.comp_ui_alignment = PF_UIAlignment_NONE;
    ci.layer_ui_width = 0;
    ci.layer_ui_height = 0;
    ci.layer_ui_alignment = PF_UIAlignment_NONE;
    ci.preview_ui_width = 0;
    ci.preview_ui_height = 0;
    ci.preview_ui_alignment = PF_UIAlignment_NONE;

    return PF_REGISTER_UI(inData, &ci);
}

PF_Err CustomOverlayUI::HandleEvent(
    PF_InData* inData,
    PF_OutData* outData,
    PF_ParamDef* params[],
    PF_LayerDef* /*output*/,
    PF_EventExtra* extra)
{
    if (!extra || !extra->contextH)
    {
        return PF_Err_NONE;
    }

    PF_EventType eventType = extra->e_type;
    if (eventType == PF_Event_DO_CLICK && extra->u.do_click.send_drag)
    {
        eventType = PF_Event_DRAG;
    }

    switch (eventType)
    {
    case PF_Event_DRAW:
        return HandleDraw(inData, outData, params, extra);

    case PF_Event_ADJUST_CURSOR:
        return HandleAdjustCursor(inData, outData, params, extra);

    case PF_Event_DO_CLICK:
        return HandleDoClick(inData, outData, params, extra);

    case PF_Event_DRAG:
        return HandleDrag(inData, outData, params, extra);

    default:
        return PF_Err_NONE;
    }
}

} // namespace Griddy
