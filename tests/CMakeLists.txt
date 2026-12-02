add_executable(fmsynth_tests
    OperatorTests.cpp
    EnvelopeTests.cpp
    EngineTests.cpp)
target_link_libraries(fmsynth_tests PRIVATE fmsynth_engine Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(fmsynth_tests)
