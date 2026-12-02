// Serum-style warp per operator: FM, hard sync and ring modulation from a
// chosen source operator, plus octave/semitone transpose.
#include "fmsynth/Algorithms.h"
#include "fmsynth/Synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace fmsynth;

namespace {
constexpr double kRate = 48000.0;

std::vector<float> renderLeft(Synth& synth, int n) {
    std::vector<float> left(static_cast<size_t>(n)), right(static_cast<size_t>(n));
    synth.process(left.data(), right.data(), n);
    return left;
}

double measureHz(const std::vector<float>& x) {
    long first = -1, last = -1;
    int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (first < 0)
                first = static_cast<long>(i);
            last = static_cast<long>(i);
            ++count;
        }
    return count < 2 ? 0.0 : (count - 1) * kRate / static_cast<double>(last - first);
}

// Operator 1 audible, operator 2 a silent source; nothing routed.
Patch twoOsc() {
    Patch p;
    applyAlgorithm(p, 32, 0.0f);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.out = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    for (auto& row : p.matrix)
        row.fill(0.0f);
    p.ops[0].level = 100.0f;
    p.ops[0].out = 100.0f;
    p.ops[1].level = 100.0f;
    p.oversampling = 1;
    return p;
}

Synth makeSynth(const Patch& patch) {
    Synth s;
    s.prepare(kRate);
    s.setPatch(patch);
    return s;
}

double difference(const std::vector<float>& a, const std::vector<float>& b) {
    double d = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        d += std::abs(a[i] - b[i]);
    return d / static_cast<double>(a.size());
}
} // namespace

TEST_CASE("Octave and semitone transpose an operator", "[warp]") {
    Patch p = twoOsc();
    p.ops[0].octave = 1;
    p.ops[0].semitone = -5; // 220 Hz * 2 * 2^(-5/12) = 329.6 Hz
    Synth synth = makeSynth(p);
    synth.noteOn(57, 1.0f);
    CHECK(measureHz(renderLeft(synth, 48000)) == Catch::Approx(329.63).margin(0.5));
}

TEST_CASE("FM warp sounds like the same matrix routing", "[warp]") {
    Patch viaMatrix = twoOsc();
    viaMatrix.matrix[0][1] = 0.3f;
    Patch viaWarp = twoOsc();
    viaWarp.ops[0].warp = WarpMode::FM;
    viaWarp.ops[0].warpSource = 1;
    viaWarp.ops[0].warpAmount = 0.3f;
    Synth a = makeSynth(viaMatrix);
    Synth b = makeSynth(viaWarp);
    a.noteOn(57, 1.0f);
    b.noteOn(57, 1.0f);
    const auto x = renderLeft(a, 4800);
    const auto y = renderLeft(b, 4800);
    CHECK(difference(x, y) < 1e-4);
    Synth plain = makeSynth(twoOsc());
    plain.noteOn(57, 1.0f);
    CHECK(difference(renderLeft(plain, 4800), y) > 0.01);
}

TEST_CASE("Hard sync locks the pitch to the source", "[warp]") {
    Patch p = twoOsc();
    p.ops[0].warp = WarpMode::Sync;
    p.ops[0].warpSource = 1;
    p.ops[0].warpAmount = 0.4f; // own pitch up 2^(1.6) = ~3x: harmonics change, pitch does not
    p.ops[0].waveform = Waveform::SawSine;
    Synth synth = makeSynth(p);
    synth.noteOn(57, 1.0f); // source at 220 Hz
    const auto out = renderLeft(synth, 48000);
    // The waveform repeats with the source: 11 cycles of 220 Hz are exactly
    // 2400 samples. Without sync the 3x-pitched saw would not line up.
    double err = 0.0;
    for (size_t i = 4800; i < 9600; ++i)
        err += std::abs(out[i] - out[i + 2400]);
    CHECK(err / 4800.0 < 0.001);
}

TEST_CASE("Ring warp at full amount multiplies by the source", "[warp]") {
    Patch p = twoOsc();
    p.ops[0].warp = WarpMode::Ring;
    p.ops[0].warpSource = 1;
    p.ops[0].warpAmount = 1.0f;
    p.ops[1].coarse = 3.0f;
    Synth synth = makeSynth(p);
    synth.noteOn(57, 1.0f);
    const auto out = renderLeft(synth, 48000);
    // sin(a) * sin(3a): partials at 2x and 4x, no fundamental. Its energy
    // at 220 Hz is far below the plain carrier's.
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < out.size(); ++i) {
        const double w = 2.0 * 3.14159265358979 * 220.0 * static_cast<double>(i) / kRate;
        re += out[i] * std::cos(w);
        im += out[i] * std::sin(w);
    }
    const double fundamental = std::sqrt(re * re + im * im) / static_cast<double>(out.size());
    CHECK(fundamental < 0.01);
}
