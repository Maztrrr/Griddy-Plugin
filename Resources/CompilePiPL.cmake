# Invoked by CMake custom command to compile an After Effects .r PiPL into a .rc file
# cleanly even when workspace paths contain spaces.

foreach(var CL_EXE AE_HEADERS SOURCE_DIR PIPL_INPUT PIPL_TOOL PIPL_GEN_DIR PIPL_RR PIPL_RRC PIPL_RC)
    if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "Missing required argument: -D${var}=...")
    endif()
endforeach()

execute_process(
    COMMAND "${CL_EXE}" /nologo "/I${AE_HEADERS}" "/I${SOURCE_DIR}" /EP "${PIPL_INPUT}"
    OUTPUT_FILE "${PIPL_RR}"
    RESULT_VARIABLE res1
)
if(NOT res1 EQUAL 0)
    message(FATAL_ERROR "PiPL preprocess step 1 failed with exit code ${res1}")
endif()

get_filename_component(RR_NAME "${PIPL_RR}" NAME)
get_filename_component(RRC_NAME "${PIPL_RRC}" NAME)

# PiPLTool.exe does not handle paths containing spaces, so run from PIPL_GEN_DIR with bare filenames.
execute_process(
    COMMAND "${PIPL_TOOL}" "${RR_NAME}" "${RRC_NAME}"
    WORKING_DIRECTORY "${PIPL_GEN_DIR}"
    RESULT_VARIABLE res2
)
if(NOT res2 EQUAL 0)
    message(FATAL_ERROR "PiPLTool failed with exit code ${res2}")
endif()

execute_process(
    COMMAND "${CL_EXE}" /nologo /DMSWindows /EP "${PIPL_RRC}"
    OUTPUT_FILE "${PIPL_RC}"
    RESULT_VARIABLE res3
)
if(NOT res3 EQUAL 0)
    message(FATAL_ERROR "PiPL preprocess step 2 failed with exit code ${res3}")
endif()
