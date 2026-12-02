#include "fmsynth/Effects.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace fmsynth;

namespace {
constexpr double kRate = 48000.0;

struct Buffers {
    std::vector<float> l, r;
    explicit Buffers(size_t n) : l(n, 0.0f), r(n, 0.0f) {}
};

Effects make(const EffectsParams& p, double bpm = 120.0) {
    Effects fx;
    fx.prepare(kRate);
    fx.setParams(p, bpm);
    return fx;
}

size_t firstAbove(const std::vector<float>& x, size_t from, float threshold) {
    for (size_t i = from; i < x.size(); ++i)
        if (std::abs(x[i]) > threshold)
            return i;
    return x.size();
}

float peakIn(const std::vector<float>& x, size_t from, size_t to) {
    float p = 0.0f;
    for (size_t i = from; i < std::min(to, x.size()); ++i)
        p = std::max(p, std::abs(x[i]));
    return p;
}

double rms(const std::vector<float>& x, size_t from, size_t to) {
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += static_cast<double>(x[i]) * x[i];
    return std::sqrt(e / static_cast<double>(to - from));
}
} // namespace

TEST_CASE("Disabled effects pass audio through untouched", "[effects]") {
    Effects fx = make({});
    Buffers b(256);
    for (size_t i = 0; i < 256; ++i)
        b.l[i] = b.r[i] = std::sin(static_cast<float>(i) * 0.1f);
    const auto copy = b.l;
    fx.process(b.l.data(), b.r.data(), 256);
    CHECK(b.l == copy);
}

TEST_CASE("Delay repeats at the set time and the repeats fade", "[effects]") {
    EffectsParams p;
    p.delay.enabled = true;
    p.delay.timeMs = 100.0f;
    p.delay.feedback = 0.5f;
    p.delay.damping = 20000.0f;
    p.delay.mix = 1.0f;
    Effects fx = make(p);
    Buffers b(24000);
    b.l[0] = b.r[0] = 1.0f;
    fx.process(b.l.data(), b.r.data(), 24000);
    const size_t first = firstAbove(b.l, 1, 0.1f);
    CHECK(first == 4800);
    const float echo1 = peakIn(b.l, 4790, 4810);
    const float echo2 = peakIn(b.l, 9590, 9610);
    CHECK(echo2 == Catch::Approx(echo1 * 0.5f).epsilon(0.1));
}

TEST_CASE("Tempo-synced delay follows the host tempo", "[effects]") {
    EffectsParams p;
    p.delay.enabled = true;
    p.delay.sync = DelaySync::Eighth;
    p.delay.feedback = 0.0f;
    p.delay.mix = 1.0f;
    p.delay.damping = 20000.0f;
    Effects fx = make(p, 100.0); // an eighth at 100 bpm = 0.3 s
    Buffers b(24000);
    b.l[0] = b.r[0] = 1.0f;
    fx.process(b.l.data(), b.r.data(), 24000);
    CHECK(firstAbove(b.l, 1, 0.1f) == 14400);
}

TEST_CASE("Ping-pong alternates sides", "[effects]") {
    EffectsParams p;
    p.delay.enabled = true;
    p.delay.timeMs = 50.0f;
    p.delay.feedback = 0.7f;
    p.delay.pingPong = true;
    p.delay.damping = 20000.0f;
    p.delay.mix = 1.0f;
    Effects fx = make(p);
    Buffers b(12000);
    b.l[0] = b.r[0] = 1.0f;
    fx.process(b.l.data(), b.r.data(), 12000);
    CHECK(peakIn(b.l, 2390, 2410) > 0.3f); // first echo left
    CHECK(peakIn(b.r, 2390, 2410) < 1e-4f);
    CHECK(peakIn(b.r, 4790, 4810) > 0.2f); // second echo right
    CHECK(peakIn(b.l, 4790, 4810) < 1e-4f);
}

TEST_CASE("Reverb decays by about 60 dB over its decay time", "[effects]") {
    EffectsParams p;
    p.reverb.enabled = true;
    p.reverb.decay = 1.0f;
    p.reverb.damping = 0.0f;
    p.reverb.preDelayMs = 0.0f;
    p.reverb.mix = 1.0f;
    Effects fx = make(p);
    const size_t n = 96000;
    Buffers b(n);
    std::uint32_t seed = 7;
    for (size_t i = 0; i < 4800; ++i) { // 100 ms of noise
        seed = seed * 1664525u + 1013904223u;
        b.l[i] = b.r[i] = static_cast<float>(seed) / 4294967296.0f - 0.5f;
    }
    fx.process(b.l.data(), b.r.data(), static_cast<int>(n));
    const double early = rms(b.l, 4800, 9600);
    const double late = rms(b.l, 4800 + 48000, 9600 + 48000); // one second later
    const double dropDb = 20.0 * std::log10(early / late);
    INFO("drop " << dropDb << " dB");
    CHECK(dropDb > 45.0);
    CHECK(dropDb < 75.0);
    CHECK(rms(b.r, 4800, 9600) > 0.01); // stereo output
}

TEST_CASE("Reverb stays stable at the longest decay", "[effects]") {
    EffectsParams p;
    p.reverb.enabled = true;
    p.reverb.decay = 20.0f;
    p.reverb.size = 1.0f;
    p.reverb.damping = 0.0f;
    p.reverb.mix = 1.0f;
    Effects fx = make(p);
    Buffers b(96000);
    for (size_t i = 0; i < b.l.size(); i += 100)
        b.l[i] = 1.0f;
    fx.process(b.l.data(), b.r.data(), static_cast<int>(b.l.size()));
    for (float s : b.l)
        REQUIRE(std::isfinite(s));
    CHECK(peakIn(b.l, 0, b.l.size()) < 20.0f);
}

TEST_CASE("Chorus changes the sound without changing its level much", "[effects]") {
    EffectsParams p;
    p.chorus.enabled = true;
    p.chorus.depth = 1.0f;
    p.chorus.mix = 0.5f;
    Effects fx = make(p);
    Buffers b(48000);
    for (size_t i = 0; i < b.l.size(); ++i)
        b.l[i] = b.r[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * i / kRate));
    const auto dry = b.l;
    fx.process(b.l.data(), b.r.data(), 48000);
    CHECK(b.l != dry);
    CHECK(b.l != b.r); // stereo
    CHECK(peakIn(b.l, 0, b.l.size()) <= 1.01f);
}

TEST_CASE("EQ bands boost and cut where they should", "[effects]") {
    const auto gainAt = [](const EffectsParams& p, double hz) {
        Effects fx = make(p);
        Buffers b(48000);
        for (size_t i = 0; i < b.l.size(); ++i)
            b.l[i] = b.r[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * i / kRate));
        fx.process(b.l.data(), b.r.data(), 48000);
        return 20.0 * std::log10(peakIn(b.l, 24000, 48000));
    };
    EffectsParams p;
    p.eq.enabled = true;
    p.eq.lowGainDb = 6.0f;
    p.eq.midGainDb = -9.0f;
    p.eq.highGainDb = 3.0f;
    CHECK(gainAt(p, 30.0) == Catch::Approx(6.0).margin(0.5));
    CHECK(gainAt(p, 1000.0) == Catch::Approx(-9.0).margin(0.7));
    CHECK(gainAt(p, 18000.0) == Catch::Approx(3.0).margin(0.5));
}
