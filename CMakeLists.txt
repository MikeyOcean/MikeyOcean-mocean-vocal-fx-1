cmake_minimum_required(VERSION 3.22)

project(MoceanVocalFX1 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(MVFX_BUILD_PLUGIN "Build the JUCE plugin targets"          ON)
option(MVFX_BUILD_TESTS  "Build the DSP unit tests"                ON)
option(MVFX_AAX          "Build the AAX format (needs signing to ship)" OFF)
option(MVFX_CLAP         "Build the CLAP format via clap-juce-extensions" OFF)
set(MVFX_JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of fetching it")

# Pure C++ DSP library: no JUCE, no UI. Reusable in other plugins (e.g. Mocean).
add_subdirectory(dsp)

if(MVFX_BUILD_PLUGIN)
    include(cmake/JUCE.cmake)
    add_subdirectory(plugin)
endif()

if(MVFX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
