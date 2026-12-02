#include "fmsynth/Algorithms.h"
#include "fmsynth/Synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace fmsynth;

TEST_CASE("Key scaling follows depth and curve on each side", "[scaling]") {
    OperatorParams op;
    op.keyBreakpoint = 60;
    op.keyLeftDepth = 6.0f;
    op.keyRightDepth = -12.0f;
    CHECK(keyScalingDb(op, 60) == 0.0f);
    CHECK(keyScalingDb(op, 72) == Catch::Approx(-12.0f));
    CHECK(keyScalingDb(op, 84) == Catch::Approx(-24.0f));
    CHECK(keyScalingDb(op, 48) == Catch::Approx(6.0f));

    op.keyRightCurve = KeyCurve::Exponential;
    CHECK(keyScalingDb(op, 72) == Catch::Approx(-12.0f)); // same one octave out
    CHECK(keyScalingDb(op, 66) > -6.0f);                  // gentler closer in
    CHECK(keyScalingDb(op, 84) < -24.0f);                 // steeper further out
}

TEST_CASE("Velocity to level", "[scaling]") {
    OperatorParams op;
    CHECK(velocityLevelDb(op, 0.2f) == 0.0f); // off by default
    op.velocityToLevel = 1.0f;
    CHECK(velocityLevelDb(op, 1.0f) == Catch::Approx(0.0f));
    CHECK(velocityLevelDb(op, 0.0f) == Catch::Approx(-40.0f));
    op.velocityToLevel = -0.5f;
    CHECK(velocityLevelDb(op, 0.0f) == Catch::Approx(0.0f));
    CHECK(velocityLevelDb(op, 1.0f) == Catch::Approx(-20.0f));
}

TEST_CASE("Rate scaling and velocity to attack scale envelope times", "[scaling]") {
    OperatorParams op;
    CHECK(rateScalingFactor(op, 96) == 1.0f);
    op.rateScaling = 1.0f;
    CHECK(rateScalingFactor(op, 72) == Catch::Approx(0.5f));
    CHECK(rateScalingFactor(op, 48) == Catch::Approx(2.0f));

    CHECK(velocityAttackFactor(op, 1.0f) == 1.0f);
    op.velocityToAttack = 1.0f;
    CHECK(velocityAttackFactor(op, 1.0f) == Catch::Approx(0.25f));
    CHECK(velocityAttackFactor(op, 0.5f) == Catch::Approx(1.0f));
    CHECK(velocityAttackFactor(op, 0.0f) == Catch::Approx(4.0f));
}

TEST_CASE("Envelope time scale stretches segments", "[scaling]") {
    Envelope env;
    env.setSampleRate(1000.0);
    auto shape = EnvelopeShape::adsr(0.1f, 0.1f, 1.0f, 0.1f);
    shape.points[0].curve = 0.0f;
    env.setShape(shape);
    env.setTimeScale(1.0f, 0.5f); // attack twice as fast
    env.gateOn();
    float level = 0.0f;
    for (int i = 0; i < 50; ++i)
        level = env.process();
    CHECK(level == Catch::Approx(1.0f));
}

namespace {
float renderPeak(const Patch& p, int note, float velocity) {
    Synth s;
    s.prepare(48000.0);
    s.setPatch(p);
    s.noteOn(note, velocity);
    std::vector<float> l(4800), r(4800);
    s.process(l.data(), r.data(), 4800);
    float peak = 0.0f;
    for (size_t i = 2400; i < l.size(); ++i)
        peak = std::max(peak, std::abs(l[i]));
    return peak;
}

Patch sineCarrier() {
    Patch p;
    applyAlgorithm(p, 32, 0.0f);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[0].level = 100.0f;
    p.velocitySensitivity = 0.0f;
    return p;
}
} // namespace

TEST_CASE("Key scaling and velocity change what the synth plays", "[scaling]") {
    Patch p = sineCarrier();
    const float reference = renderPeak(p, 60, 1.0f);

    p.ops[0].keyRightDepth = -12.0f;
    CHECK(renderPeak(p, 72, 1.0f) == Catch::Approx(reference * 0.2512f).epsilon(0.03)); // -12 dB
    CHECK(renderPeak(p, 48, 1.0f) == Catch::Approx(reference).epsilon(0.03));          // left side untouched

    p = sineCarrier();
    p.ops[0].velocityToLevel = 1.0f;
    CHECK(renderPeak(p, 60, 0.5f) == Catch::Approx(reference * 0.1f).epsilon(0.03)); // -20 dB

    p = sineCarrier();
    p.ops[0].level = 92.0f;
    p.ops[0].keyLeftDepth = 48.0f; // would go far above Level 100
    CHECK(renderPeak(p, 36, 1.0f) == Catch::Approx(reference).epsilon(0.03)); // capped at Level 100
}

namespace {
// Energy between the harmonics of f0 (where only aliasing can land),
// relative to the total, in dB.
double inharmonicDb(const std::vector<float>& x, double f0, double rate) {
    const auto power = [&](double hz) {
        double re = 0.0, im = 0.0;
        for (size_t n = 0; n < x.size(); ++n) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(n) / x.size());
            const double ph = 2.0 * std::numbers::pi * hz * static_cast<double>(n) / rate;
            re += x[n] * w * std::cos(ph);
            im += x[n] * w * std::sin(ph);
        }
        return re * re + im * im;
    };
    double harmonic = 0.0, between = 0.0;
    for (int k = 1; k * f0 < rate / 2; ++k) {
        harmonic += power(k * f0);
        for (double frac : {0.25, 0.5, 0.75})
            if ((k - 1 + frac) * f0 > 20.0)
                between += power((k - 1 + frac) * f0);
    }
    return 10.0 * std::log10(between / harmonic);
}

std::vector<float> renderBright(int oversampling) {
    Patch p;
    applyAlgorithm(p, 1, 0.0f); // 2 -> 1
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[0].level = 100.0f;
    p.ops[1].level = 100.0f; // index 4 pi: very bright
    p.oversampling = oversampling;
    Synth s;
    s.prepare(48000.0);
    s.setPatch(p);
    s.noteOn(93, 1.0f); // A6, 1760 Hz: its sidebands reach far past Nyquist
    std::vector<float> l(8192), r(8192);
    s.process(l.data(), r.data(), 2048); // let it settle
    s.process(l.data(), r.data(), 8192);
    return l;
}
} // namespace

TEST_CASE("Oversampling reduces FM aliasing on a bright high note", "[scaling][aliasing]") {
    const double f0 = Synth::noteToHz(93);
    const double at1x = inharmonicDb(renderBright(1), f0, 48000.0);
    const double at4x = inharmonicDb(renderBright(4), f0, 48000.0);
    INFO("1x: " << at1x << " dB, 4x: " << at4x << " dB");
    CHECK(at4x < at1x - 20.0);
}
