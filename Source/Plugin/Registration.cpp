#include "Plugin/VersionInfo.h"
#include "AEConfig.h"
#include "AE_Effect.h"
#include "AE_PluginData.h"
#include "entry.h"

static_assert(
    PF_VERSION(
        GRIDDY_MAJOR_VERSION,
        GRIDDY_MINOR_VERSION,
        GRIDDY_BUG_VERSION,
        GRIDDY_STAGE_VERSION,
        GRIDDY_BUILD_VERSION) == GRIDDY_PIPL_VERSION,
    "GRIDDY_PIPL_VERSION must match PF_VERSION(...) in VersionInfo.h");

extern "C" DllExport PF_Err PluginDataEntryFunction(
    PF_PluginDataPtr inPtr,
    PF_PluginDataCB inPluginDataCallBackPtr,
    SPBasicSuite* /*inSPBasicSuitePtr*/,
    const char* /*inHostName*/,
    const char* /*inHostVersion*/)
{
    if (!inPluginDataCallBackPtr)
    {
        return PF_Err_INVALID_CALLBACK;
    }

    const A_Err result = (*inPluginDataCallBackPtr)(
        inPtr,
        reinterpret_cast<const A_u_char*>(GRIDDY_NAME),
        reinterpret_cast<const A_u_char*>(GRIDDY_MATCH_NAME),
        reinterpret_cast<const A_u_char*>(GRIDDY_CATEGORY),
        reinterpret_cast<const A_u_char*>(AE_ENTRY_POINT),
        'eFKT',
        GRIDDY_MIN_SPEC_MAJOR,
        GRIDDY_MIN_SPEC_MINOR,
        AE_RESERVED_INFO);

    return (result == A_Err_NONE) ? PF_Err_NONE : static_cast<PF_Err>(result);
}

extern "C" DllExport PF_Err PluginDataEntryFunction2(
    PF_PluginDataPtr inPtr,
    PF_PluginDataCB2 inPluginDataCallBackPtr,
    SPBasicSuite* /*inSPBasicSuitePtr*/,
    const char* /*inHostName*/,
    const char* /*inHostVersion*/)
{
    if (!inPluginDataCallBackPtr)
    {
        return PF_Err_INVALID_CALLBACK;
    }

    const A_Err result = (*inPluginDataCallBackPtr)(
        inPtr,
        reinterpret_cast<const A_u_char*>(GRIDDY_NAME),
        reinterpret_cast<const A_u_char*>(GRIDDY_MATCH_NAME),
        reinterpret_cast<const A_u_char*>(GRIDDY_CATEGORY),
        reinterpret_cast<const A_u_char*>(AE_ENTRY_POINT),
        'eFKT',
        GRIDDY_MIN_SPEC_MAJOR,
        GRIDDY_MIN_SPEC_MINOR,
        AE_RESERVED_INFO,
        reinterpret_cast<const A_u_char*>(GRIDDY_SUPPORT_URL));

    return (result == A_Err_NONE) ? PF_Err_NONE : static_cast<PF_Err>(result);
}
