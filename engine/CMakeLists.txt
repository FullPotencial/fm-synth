add_library(fmsynth_engine STATIC
    src/Algorithms.cpp
    src/Effects.cpp
    src/Filters.cpp
    src/Envelope.cpp
    src/Modulation.cpp
    src/Operator.cpp
    src/Oversampler.cpp
    src/Patch.cpp
    src/Synth.cpp
    src/Voice.cpp
    src/VoiceFx.cpp)

target_include_directories(fmsynth_engine PUBLIC include)
target_compile_features(fmsynth_engine PUBLIC cxx_std_20)
set_target_properties(fmsynth_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(fmsynth_engine PRIVATE /W4)
else()
    target_compile_options(fmsynth_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
