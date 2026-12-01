#include "fmsynth/Envelope.h"

#include <catch2/catch_test_macros.hpp>

using fmsynth::Envelope;

TEST_CASE("Envelope rises, holds and releases to idle", "[envelope]") {
    Envelope env;
    env.setSampleRate(1000.0);
    env.setAttack(0.01);  // 10 samples
    env.setRelease(0.02); // 20 samples

    CHECK_FALSE(env.isActive());
    env.gateOn();
    float level = 0.0f;
    for (int i = 0; i < 10; ++i)
        level = env.process();
    CHECK(level == 1.0f);
    CHECK(env.process() == 1.0f); // sustain

    env.gateOff();
    for (int i = 0; i < 20; ++i)
        level = env.process();
    CHECK(level == 0.0f);
    CHECK_FALSE(env.isActive());
}

TEST_CASE("Gate off before any gate on stays idle", "[envelope]") {
    Envelope env;
    env.gateOff();
    CHECK_FALSE(env.isActive());
    CHECK(env.process() == 0.0f);
}
