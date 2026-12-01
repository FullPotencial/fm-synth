#include "fmsynth/Engine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using fmsynth::Engine;

namespace {
float peak(const std::vector<float>& x) {
    float p = 0.0f;
    for (float s : x)
        p = std::max(p, std::abs(s));
    return p;
}
} // namespace

TEST_CASE("Note numbers map to equal-tempered frequencies", "[engine]") {
    CHECK(Engine::noteToHz(69) == Catch::Approx(440.0));
    CHECK(Engine::noteToHz(81) == Catch::Approx(880.0));
    CHECK(Engine::noteToHz(60) == Catch::Approx(261.6256).epsilon(1e-6));
}

TEST_CASE("Engine is silent without notes", "[engine]") {
    Engine engine;
    engine.prepare(48000.0);
    std::vector<float> out(512, 1.0f);
    engine.process(out.data(), static_cast<int>(out.size()));
    CHECK(peak(out) == 0.0f);
}

TEST_CASE("A note produces bounded sound and fades out after note off", "[engine]") {
    Engine engine;
    engine.prepare(48000.0);
    engine.setModulatorRatio(1.0);
    engine.setModulationIndex(5.0f);

    std::vector<float> out(4800);
    engine.noteOn(60, 1.0f);
    engine.process(out.data(), static_cast<int>(out.size()));
    CHECK(peak(out) > 0.1f);
    CHECK(peak(out) <= 1.0f);

    engine.noteOff(60);
    std::vector<float> tail(48000); // well past the release
    engine.process(tail.data(), static_cast<int>(tail.size()));
    CHECK(std::abs(tail.back()) == 0.0f);
}
