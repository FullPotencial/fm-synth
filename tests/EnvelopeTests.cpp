#include "fmsynth/Envelope.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using fmsynth::Envelope;
using fmsynth::EnvelopeShape;

namespace {
// 1 kHz makes "seconds * 1000" the number of samples.
Envelope makeEnvelope(const EnvelopeShape& shape) {
    Envelope env;
    env.setSampleRate(1000.0);
    env.setShape(shape);
    return env;
}

float run(Envelope& env, int samples) {
    float level = env.getLevel();
    for (int i = 0; i < samples; ++i)
        level = env.process();
    return level;
}

EnvelopeShape linearAdsr(float a, float d, float s, float r) {
    auto shape = EnvelopeShape::adsr(a, d, s, r);
    for (auto& p : shape.points)
        p.curve = 0.0f;
    return shape;
}
} // namespace

TEST_CASE("ADSR rises, decays, holds and releases to idle", "[envelope]") {
    auto env = makeEnvelope(linearAdsr(0.01f, 0.02f, 0.5f, 0.04f));
    CHECK_FALSE(env.isActive());
    env.gateOn();
    CHECK(run(env, 5) == Catch::Approx(0.5f).margin(1e-4));
    CHECK(run(env, 5) == Catch::Approx(1.0f));
    CHECK(run(env, 10) == Catch::Approx(0.75f).margin(1e-4));
    CHECK(run(env, 10) == Catch::Approx(0.5f));
    CHECK(run(env, 500) == Catch::Approx(0.5f)); // sustain holds
    CHECK(env.isActive());

    env.gateOff();
    CHECK(run(env, 20) == Catch::Approx(0.25f).margin(1e-4));
    CHECK(run(env, 20) == 0.0f);
    CHECK_FALSE(env.isActive());
}

TEST_CASE("Releasing during the attack starts the release from the current level", "[envelope]") {
    auto env = makeEnvelope(linearAdsr(0.1f, 0.1f, 1.0f, 0.1f));
    env.gateOn();
    const float mid = run(env, 50);
    CHECK(mid == Catch::Approx(0.5f).margin(1e-3));
    env.gateOff();
    CHECK(env.process() < mid); // already falling, no jump up to the sustain level
    run(env, 100);
    CHECK_FALSE(env.isActive());
}

TEST_CASE("Retriggering a sounding envelope does not jump to zero", "[envelope]") {
    auto env = makeEnvelope(linearAdsr(0.1f, 0.1f, 0.8f, 0.1f));
    env.gateOn();
    run(env, 300);
    env.gateOff();
    const float before = run(env, 20);
    env.gateOn();
    CHECK(env.process() >= before);
}

TEST_CASE("Curves keep their end points and bend in the asked direction", "[envelope]") {
    for (float curve : {-1.0f, -0.5f, 0.5f, 1.0f}) {
        EnvelopeShape shape;
        shape.points[0] = {0.1f, 1.0f, curve};
        shape.numPoints = 1;
        shape.sustainPoint = 0;
        auto env = makeEnvelope(shape);
        env.gateOn();
        const float half = run(env, 50);
        INFO("curve " << curve);
        if (curve < 0.0f)
            CHECK(half > 0.5f); // fast start
        else
            CHECK(half < 0.5f); // slow start
        CHECK(run(env, 50) == Catch::Approx(1.0f));
    }
}

TEST_CASE("Zero-time segments jump at once", "[envelope]") {
    auto env = makeEnvelope(linearAdsr(0.0f, 0.0f, 0.3f, 0.0f));
    env.gateOn();
    CHECK(env.process() == Catch::Approx(0.3f));
    env.gateOff();
    CHECK_FALSE(env.isActive());
}

TEST_CASE("Without a sustain point the envelope ignores note off", "[envelope]") {
    EnvelopeShape shape;
    shape.points[0] = {0.01f, 1.0f, 0.0f};
    shape.points[1] = {0.1f, 0.0f, 0.0f};
    shape.numPoints = 2;
    auto env = makeEnvelope(shape);
    env.gateOn();
    run(env, 10);
    env.gateOff();
    CHECK(run(env, 50) == Catch::Approx(0.5f).margin(1e-3));
    run(env, 50);
    CHECK_FALSE(env.isActive());
}

TEST_CASE("A loop repeats while the key is down and exits on release", "[envelope]") {
    EnvelopeShape shape;
    shape.points[0] = {0.01f, 1.0f, 0.0f};
    shape.points[1] = {0.01f, 0.2f, 0.0f};
    shape.points[2] = {0.01f, 1.0f, 0.0f};
    shape.points[3] = {0.05f, 0.0f, 0.0f};
    shape.numPoints = 4;
    shape.sustainPoint = 2;
    shape.loopStart = 0;
    shape.loopEnd = 2;
    auto env = makeEnvelope(shape);
    env.gateOn();
    run(env, 10); // at 1.0
    CHECK(run(env, 10) == Catch::Approx(0.2f));
    CHECK(run(env, 10) == Catch::Approx(1.0f));
    CHECK(run(env, 10) == Catch::Approx(0.2f)); // looped back instead of holding
    env.gateOff();
    run(env, 60);
    CHECK_FALSE(env.isActive());
}

TEST_CASE("Gate off before any gate on stays idle", "[envelope]") {
    Envelope env;
    env.gateOff();
    CHECK_FALSE(env.isActive());
    CHECK(env.process() == 0.0f);
}
