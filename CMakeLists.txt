cmake_minimum_required(VERSION 3.20)

set(CMAKE_CUDA_ARCHITECTURES "75;86;89" CACHE STRING "CUDA SM architectures")

project(Griddy VERSION 1.0.0 LANGUAGES C CXX CUDA)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CUDA_STANDARD 17)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "Griddy currently targets Windows x64 only.")
endif()

# Paths to local SDKs
set(AE_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/AfterEffectsSDK" CACHE PATH "Path to Adobe After Effects SDK")
set(AE_SDK_EXAMPLES "${AE_SDK_ROOT}/Examples")
set(AE_SDK_HEADERS "${AE_SDK_EXAMPLES}/Headers")
set(AE_SDK_UTIL "${AE_SDK_EXAMPLES}/Util")
set(AE_SDK_RESOURCES "${AE_SDK_EXAMPLES}/Resources")
set(PIPL_TOOL "${AE_SDK_RESOURCES}/PiPLTool.exe")

if(NOT EXISTS "${AE_SDK_HEADERS}/AE_Effect.h")
    message(FATAL_ERROR "AE_Effect.h not found under ${AE_SDK_HEADERS}. Set AE_SDK_ROOT to your After Effects SDK folder.")
endif()

if(NOT EXISTS "${PIPL_TOOL}")
    message(FATAL_ERROR "PiPLTool.exe not found at ${PIPL_TOOL}.")
endif()

# CUDA & OpenCL SDKs
find_package(CUDAToolkit REQUIRED)

set(OPENCL_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/OpenCL-SDK-v2026.12.21-Win-x64" CACHE PATH "Path to OpenCL SDK")
if(EXISTS "${OPENCL_SDK_ROOT}/include/CL/cl.h" AND EXISTS "${OPENCL_SDK_ROOT}/lib/OpenCL.lib")
    set(GRIDDY_OPENCL_INCLUDE_DIR "${OPENCL_SDK_ROOT}/include")
    set(GRIDDY_OPENCL_LIBRARY "${OPENCL_SDK_ROOT}/lib/OpenCL.lib")
else()
    set(GRIDDY_OPENCL_INCLUDE_DIR "${CUDAToolkit_INCLUDE_DIRS}")
    find_library(GRIDDY_OPENCL_LIBRARY NAMES OpenCL PATHS "${CUDAToolkit_LIBRARY_DIR}" REQUIRED)
endif()

# Optional install directory (e.g. AE Plug-ins folder)
set(AE_PLUGIN_OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin" CACHE PATH "Output directory for compiled .aex plugin")

# ---------------------------------------------------------------------------
# PiPL Resource Compilation (.r -> .rr -> .rrc -> .rc)
# ---------------------------------------------------------------------------
set(PIPL_INPUT "${CMAKE_CURRENT_SOURCE_DIR}/Resources/GriddyPiPL.r")
set(PIPL_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${PIPL_GEN_DIR}")

set(PIPL_RR "${PIPL_GEN_DIR}/GriddyPiPL.rr")
set(PIPL_RRC "${PIPL_GEN_DIR}/GriddyPiPL.rrc")
set(PIPL_RC "${PIPL_GEN_DIR}/GriddyPiPL.rc")

add_custom_command(
    OUTPUT "${PIPL_RC}"
    COMMAND "${CMAKE_COMMAND}"
        "-DCL_EXE=${CMAKE_CXX_COMPILER}"
        "-DAE_HEADERS=${AE_SDK_HEADERS}"
        "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/Source"
        "-DPIPL_INPUT=${PIPL_INPUT}"
        "-DPIPL_TOOL=${PIPL_TOOL}"
        "-DPIPL_GEN_DIR=${PIPL_GEN_DIR}"
        "-DPIPL_RR=${PIPL_RR}"
        "-DPIPL_RRC=${PIPL_RRC}"
        "-DPIPL_RC=${PIPL_RC}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/Resources/CompilePiPL.cmake"
    DEPENDS
        "${PIPL_INPUT}"
        "${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin/VersionInfo.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/Resources/CompilePiPL.cmake"
    COMMENT "Compiling Griddy PiPL resource"
    VERBATIM
)

# ---------------------------------------------------------------------------
# Griddy Native After Effects Effect Plugin (.aex)
# ---------------------------------------------------------------------------
set(GRIDDY_PLUGIN_SOURCES
    Source/Plugin/EntryPoint.h
    Source/Plugin/EntryPoint.cpp
    Source/Plugin/Registration.cpp
    Source/Plugin/VersionInfo.h
    Source/Parameters/ParameterDefinitions.h
    Source/Parameters/ParameterSetup.h
    Source/Parameters/ParameterSetup.cpp
    Source/Parameters/ParameterEvaluation.h
    Source/Parameters/ParameterEvaluation.cpp
    Source/Geometry/Vec2.h
    Source/Geometry/Rectangle.h
    Source/Geometry/Transformations.h
    Source/Geometry/CoordinateMapping.h
    Source/Geometry/GeometryEngine.h
    Source/Geometry/GeometryEngine.cpp
    Source/Rendering/CornerIconRenderer.h
    Source/Rendering/CornerIconRenderer.cpp
    Source/Rendering/GridRenderer.h
    Source/Rendering/GridRenderer.cpp
    Source/Rendering/MaskGenerator.h
    Source/Rendering/PixelProcessor.h
    Source/Rendering/PixelProcessor.cpp
    Source/Blur/BlurInterface.h
    Source/Blur/CPUBlur.h
    Source/Blur/CPUBlur.cpp
    Source/CPU/CPURenderer.h
    Source/CPU/CPURenderer.cpp
    Source/GPU/GPUBackendInterface.h
    Source/GPU/GPUCapabilities.h
    Source/GPU/GPUCapabilities.cpp
    Source/GPU/GPUManager.h
    Source/GPU/GPUManager.cpp
    Source/GPU/GPURenderParams.h
    Source/GPU/GPUResourceManager.h
    Source/GPU/GPUResourceManager.cpp
    Source/GPU/GriddyKernel.cl.h
    Source/GPU/GriddyKernel.cu
    Source/UI/CustomOverlayUI.h
    Source/UI/CustomOverlayUI.cpp
    Source/Utilities/PixelFormatUtils.h
    Source/Utilities/ThreadPool.h
    "${AE_SDK_UTIL}/Smart_Utils.cpp"
    "${PIPL_RC}"
)

add_library(Griddy SHARED ${GRIDDY_PLUGIN_SOURCES})

set_target_properties(Griddy PROPERTIES
    OUTPUT_NAME "Griddy"
    SUFFIX ".aex"
    PREFIX ""
    CUDA_SEPARABLE_COMPILATION OFF
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AE_PLUGIN_OUTPUT_DIR}/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AE_PLUGIN_OUTPUT_DIR}/Release"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${AE_PLUGIN_OUTPUT_DIR}/RelWithDebInfo"
)

target_include_directories(Griddy PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${AE_SDK_HEADERS}"
    "${AE_SDK_HEADERS}/SP"
    "${AE_SDK_HEADERS}/Win"
    "${AE_SDK_RESOURCES}"
    "${AE_SDK_UTIL}"
    "${GRIDDY_OPENCL_INCLUDE_DIR}"
)

target_compile_definitions(Griddy PRIVATE
    MSWindows
    WIN32
    _WINDOWS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    $<$<CONFIG:Debug>:_DEBUG>
)

target_compile_options(Griddy PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /WX /MP /permissive- /Zc:__cplusplus>
    $<$<COMPILE_LANGUAGE:CUDA>:-use_fast_math>
)

target_link_libraries(Griddy PRIVATE
    CUDA::cudart_static
    "${GRIDDY_OPENCL_LIBRARY}"
    delayimp.lib
)

target_link_options(Griddy PRIVATE
    "/DELAYLOAD:OpenCL.dll"
)

# Suppress warnings from third-party Adobe SDK headers when compiling with /W4 /WX
set_source_files_properties("${AE_SDK_UTIL}/Smart_Utils.cpp" PROPERTIES
    COMPILE_OPTIONS "/W3"
)

# ---------------------------------------------------------------------------
# Unit Tests
# ---------------------------------------------------------------------------
enable_testing()

add_executable(GriddyGeometryTests
    Tests/GeometryTests.cpp
    Source/Geometry/GeometryEngine.cpp
)
target_include_directories(GriddyGeometryTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)
target_compile_options(GriddyGeometryTests PRIVATE
    /W4
    /WX
    /permissive-
    /Zc:__cplusplus
)
add_test(NAME GeometryTests COMMAND GriddyGeometryTests)

add_executable(GriddyGridTests
    Tests/GridTests.cpp
    Source/Geometry/GeometryEngine.cpp
    Source/Rendering/GridRenderer.cpp
)
target_include_directories(GriddyGridTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${AE_SDK_HEADERS}"
)
target_compile_options(GriddyGridTests PRIVATE
    /W4
    /WX
    /permissive-
    /Zc:__cplusplus
)
add_test(NAME GridTests COMMAND GriddyGridTests)

add_executable(GriddyPixelProcessorTests
    Tests/PixelProcessorTests.cpp
    Source/Geometry/GeometryEngine.cpp
    Source/Rendering/CornerIconRenderer.cpp
    Source/Rendering/GridRenderer.cpp
    Source/Rendering/PixelProcessor.cpp
    Source/Blur/CPUBlur.cpp
)
target_include_directories(GriddyPixelProcessorTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${AE_SDK_HEADERS}"
)
target_compile_options(GriddyPixelProcessorTests PRIVATE
    /W4
    /WX
    /permissive-
    /Zc:__cplusplus
)
add_test(NAME PixelProcessorTests COMMAND GriddyPixelProcessorTests)

add_executable(GriddyGPUTests
    Tests/GPUTests.cpp
    Source/Geometry/GeometryEngine.cpp
    Source/Rendering/CornerIconRenderer.cpp
    Source/Rendering/GridRenderer.cpp
    Source/Rendering/PixelProcessor.cpp
    Source/Blur/CPUBlur.cpp
    Source/GPU/GPUCapabilities.cpp
    Source/GPU/GriddyKernel.cu
)
target_include_directories(GriddyGPUTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${AE_SDK_HEADERS}"
    "${AE_SDK_HEADERS}/SP"
    "${AE_SDK_HEADERS}/Win"
    "${GRIDDY_OPENCL_INCLUDE_DIR}"
)
target_compile_definitions(GriddyGPUTests PRIVATE
    MSWindows
    WIN32
    _WINDOWS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(GriddyGPUTests PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /WX /permissive- /Zc:__cplusplus>
    $<$<COMPILE_LANGUAGE:CUDA>:-use_fast_math>
)
target_link_libraries(GriddyGPUTests PRIVATE
    CUDA::cudart_static
    "${GRIDDY_OPENCL_LIBRARY}"
    delayimp.lib
)
target_link_options(GriddyGPUTests PRIVATE
    "/DELAYLOAD:OpenCL.dll"
)
add_test(NAME GPUTests COMMAND GriddyGPUTests)

add_executable(GriddyBenchmarks
    Tests/BenchmarkTests.cpp
    Source/Geometry/GeometryEngine.cpp
    Source/Rendering/CornerIconRenderer.cpp
    Source/Rendering/GridRenderer.cpp
    Source/Rendering/PixelProcessor.cpp
    Source/Blur/CPUBlur.cpp
    Source/GPU/GPUCapabilities.cpp
    Source/GPU/GriddyKernel.cu
)
target_include_directories(GriddyBenchmarks PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${AE_SDK_HEADERS}"
    "${AE_SDK_HEADERS}/SP"
    "${AE_SDK_HEADERS}/Win"
    "${GRIDDY_OPENCL_INCLUDE_DIR}"
)
target_compile_definitions(GriddyBenchmarks PRIVATE
    MSWindows
    WIN32
    _WINDOWS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(GriddyBenchmarks PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /WX /permissive- /Zc:__cplusplus>
    $<$<COMPILE_LANGUAGE:CUDA>:-use_fast_math>
)
target_link_libraries(GriddyBenchmarks PRIVATE
    CUDA::cudart_static
    "${GRIDDY_OPENCL_LIBRARY}"
    delayimp.lib
)
target_link_options(GriddyBenchmarks PRIVATE
    "/DELAYLOAD:OpenCL.dll"
)
