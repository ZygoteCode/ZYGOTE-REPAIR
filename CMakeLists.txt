# ==============================================================================
#  ZYGOTE REPAIR - coordinated audio restoration: twelve repair modules, one engine
#  Root build script.
#
#  Targets
#    zygote_repair_dsp      JUCE-independent C++20 DSP library (Z-CORE: all signal processing)
#    ZygoteRepair           JUCE plugin (VST3 only) built on top of zygote_repair_dsp
#    zyrepair_render        offline command-line renderer used by the Python validation harness
#    zyrepair_perf          CPU measurement of the engine
#    zyrepair_ui_snapshot   renders the editor off-screen to a PNG (layout review without a host)
#    zyrepair_tests         Catch2 DSP tests;  zyrepair_plugin_tests  plugin integration tests
# ==============================================================================
cmake_minimum_required(VERSION 3.25)

project(ZygoteRepair
    VERSION 0.1.0
    DESCRIPTION "ZYGOTE REPAIR - coordinated audio restoration"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if (MSVC)
    # Static runtime: the VST3 does not depend on the VC++ redistributable being installed.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option (ZYGOTE_TUNING "Internal constants can be overridden by environment variables (development only)" OFF)
option(ZYGOTE_BUILD_PLUGIN "Build the JUCE VST3 plugin" ON)
option(ZYGOTE_BUILD_TESTS  "Build the automated tests" ON)
option(ZYGOTE_BUILD_TOOLS  "Build the offline command-line tools" ON)
option(ZYGOTE_COPY_PLUGIN  "Copy the VST3 into the system VST3 folder after building (needs admin rights)" OFF)

set(ZYGOTE_JUCE_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/External/JUCE"   CACHE PATH "JUCE source directory")
set(ZYGOTE_CATCH2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/External/Catch2" CACHE PATH "Catch2 source directory")
set(ZYGOTE_MODELS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Models"          CACHE PATH "Networks that become part of the plugin (*.zrn)")

include(cmake/ZygoteCompilerOptions.cmake)

add_subdirectory(Source/DSP)

if (ZYGOTE_BUILD_PLUGIN)
    if (NOT EXISTS "${ZYGOTE_JUCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "JUCE not found in ${ZYGOTE_JUCE_DIR}. Run scripts/fetch_dependencies.ps1 first.")
    endif()
    add_subdirectory("${ZYGOTE_JUCE_DIR}" "${CMAKE_BINARY_DIR}/External/JUCE")
    add_subdirectory(Source)
endif()

if (ZYGOTE_BUILD_TOOLS)
    add_subdirectory(Tools)
endif()

if (ZYGOTE_BUILD_TESTS)
    if (NOT EXISTS "${ZYGOTE_CATCH2_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Catch2 not found in ${ZYGOTE_CATCH2_DIR}. Run scripts/fetch_dependencies.ps1 first.")
    endif()
    enable_testing()
    add_subdirectory("${ZYGOTE_CATCH2_DIR}" "${CMAKE_BINARY_DIR}/External/Catch2" EXCLUDE_FROM_ALL)
    list(APPEND CMAKE_MODULE_PATH "${ZYGOTE_CATCH2_DIR}/extras")
    add_subdirectory(Tests)
endif()
