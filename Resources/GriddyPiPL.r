#include "AEConfig.h"
#include "AE_EffectVers.h"
#include "Plugin/VersionInfo.h"

#ifndef AE_OS_WIN
    #include "AE_General.r"
#endif

resource 'PiPL' (16000) {
    {
        /* [1] */
        Kind {
            AEEffect
        },
        /* [2] */
        Name {
            GRIDDY_NAME
        },
        /* [3] */
        Category {
            GRIDDY_CATEGORY
        },
#ifdef AE_OS_WIN
    #if defined(AE_PROC_INTELx64)
        CodeWin64X86 {"EffectMain"},
    #elif defined(AE_PROC_ARM64)
        CodeWinARM64 {"EffectMain"},
    #endif
#elif defined(AE_OS_MAC)
        CodeMacIntel64 {"EffectMain"},
        CodeMacARM64 {"EffectMain"},
#endif
        /* [6] */
        AE_PiPL_Version {
            2,
            0
        },
        /* [7] */
        AE_Effect_Spec_Version {
            GRIDDY_MIN_SPEC_MAJOR,
            GRIDDY_MIN_SPEC_MINOR
        },
        /* [8] */
        AE_Effect_Version {
            GRIDDY_PIPL_VERSION
        },
        /* [9] */
        AE_Effect_Info_Flags {
            0
        },
        /* [10] */
        AE_Effect_Global_OutFlags {
            GRIDDY_OUT_FLAGS
        },
        AE_Effect_Global_OutFlags_2 {
            GRIDDY_OUT_FLAGS2
        },
        /* [11] */
        AE_Effect_Match_Name {
            GRIDDY_MATCH_NAME
        },
        /* [12] */
        AE_Reserved_Info {
            0
        },
        /* [13] */
        AE_Effect_Support_URL {
            GRIDDY_SUPPORT_URL
        }
    }
};
