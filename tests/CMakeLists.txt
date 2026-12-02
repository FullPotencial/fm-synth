add_executable(fmsynth_tests
    AlgorithmTests.cpp
    EffectsTests.cpp
    EnvelopeTests.cpp
    FilterTests.cpp
    RatioTests.cpp
    ModulationTests.cpp
    OperatorTests.cpp
    OversamplerTests.cpp
    ScalingTests.cpp
    SynthTests.cpp
    VoiceModeTests.cpp
    WarpTests.cpp
    VoiceFxTests.cpp)
target_link_libraries(fmsynth_tests PRIVATE fmsynth_engine Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(fmsynth_tests)
