cmake_minimum_required(VERSION 3.22)

# Universal binary on macOS (Apple Silicon + Intel). Must be set before project().
if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(FMSynth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FMSYNTH_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(FMSYNTH_BUILD_TESTS "Build the unit tests" ON)
option(FMSYNTH_BUILD_TOOLS "Build the command-line tools" ON)
# Link-time optimisation makes the plugin a little faster but multiplies
# link time (badly so for a two-architecture macOS build). Off for day-to-day
# and CI builds; turn on for release builds.
option(FMSYNTH_LTO "Build the plugin with link-time optimisation" OFF)

include(FetchContent)

if(FMSYNTH_BUILD_TESTS)
    enable_testing()
endif()

# The sound engine: plain C++, no JUCE dependency.
add_subdirectory(engine)

if(FMSYNTH_BUILD_PLUGIN)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
    add_subdirectory(plugin)
endif()

if(FMSYNTH_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(FMSYNTH_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.9.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    add_subdirectory(tests)
endif()
