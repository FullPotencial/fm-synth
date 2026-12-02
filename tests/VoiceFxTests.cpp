#include "fmsynth/Algorithms.h"
#include "fmsynth/Synth.h"
#include "fmsynth/VoiceFx.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace fmsynth;

namespace {
constexpr float kRate = 48000.0f;

// Steady-state gain of a sine through the filter, in dB.
double filterGainDb(FilterMode mode, float cutoff, float hz, float resonance = 0.0f, bool steep = false) {
    SvfFilter a, b;
    a.setCoefficients(cutoff, resonance, kRate);
    b.copyCoefficients(a);
    double peak = 0.0;
    for (int n = 0; n < 48000; ++n) {
        // Phase in double: a float phase this large would add a noise floor.
        const auto x = static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * n / kRate));
        float y = a.process(x, mode);
        if (steep)
            y = b.process(y, mode);
        if (n > 24000)
            peak = std::max(peak, static_cast<double>(std::abs(y)));
    }
    return 20.0 * std::log10(std::max(peak, 1e-9));
}
} // namespace

TEST_CASE("SVF modes pass and stop the right frequencies", "[filter]") {
    CHECK(filterGainDb(FilterMode::LowPass, 1000.0f, 100.0f) == Catch::Approx(0.0).margin(0.5));
    CHECK(filterGainDb(FilterMode::LowPass, 1000.0f, 10000.0f) < -35.0);
    CHECK(filterGainDb(FilterMode::LowPass, 1000.0f, 1000.0f) == Catch::Approx(-6.0).margin(0.5)); // Q 0.5

    CHECK(filterGainDb(FilterMode::HighPass, 1000.0f, 10000.0f) == Catch::Approx(0.0).margin(0.5));
    CHECK(filterGainDb(FilterMode::HighPass, 1000.0f, 100.0f) < -35.0);

    CHECK(filterGainDb(FilterMode::BandPass, 1000.0f, 1000.0f, 0.8f) > filterGainDb(FilterMode::BandPass, 1000.0f, 4000.0f, 0.8f) + 12.0);
    CHECK(filterGainDb(FilterMode::Notch, 1000.0f, 1000.0f) < -30.0);
    CHECK(filterGainDb(FilterMode::Notch, 1000.0f, 100.0f) == Catch::Approx(0.0).margin(0.5));
}

TEST_CASE("24 dB mode is twice as steep", "[filter]") {
    const double shallow = filterGainDb(FilterMode::LowPass, 1000.0f, 8000.0f);
    const double steep = filterGainDb(FilterMode::LowPass, 1000.0f, 8000.0f, 0.0f, true);
    CHECK(steep == Catch::Approx(2.0 * shallow).margin(1.0));
}

TEST_CASE("Resonance makes a peak at the cutoff and stays stable", "[filter]") {
    CHECK(filterGainDb(FilterMode::LowPass, 1000.0f, 1000.0f, 1.0f) > 20.0);
    // Highest resonance, cutoff near Nyquist, loud noise: must not blow up.
    SvfFilter f;
    f.setCoefficients(23000.0f, 1.0f, kRate);
    std::uint32_t seed = 1;
    for (int n = 0; n < 48000; ++n) {
        seed = seed * 1664525u + 1013904223u;
        const float x = static_cast<float>(seed) / 4294967296.0f * 2.0f - 1.0f;
        REQUIRE(std::isfinite(f.process(x, FilterMode::LowPass)));
    }
}

TEST_CASE("Drive shapes stay bounded and keep sign", "[drive]") {
    for (auto type : {DriveType::SoftClip, DriveType::Wavefolder})
        for (float drive : {1.0f, 4.0f, 60.0f})
            for (int i = -100; i <= 100; ++i) {
                const float x = static_cast<float>(i) / 50.0f;
                const float y = applyDrive(type, x, drive);
                REQUIRE(std::abs(y) <= 1.0f);
            }
    CHECK(applyDrive(DriveType::SoftClip, 0.5f, 1.0f) > 0.0f);
    CHECK(applyDrive(DriveType::SoftClip, -0.5f, 1.0f) < 0.0f);
    // The folder folds: pushing harder past the peak brings the output back down.
    CHECK(applyDrive(DriveType::Wavefolder, 1.0f, 1.0f) == Catch::Approx(1.0f));
    CHECK(applyDrive(DriveType::Wavefolder, 1.0f, 1.5f) < 1.0f);
}

namespace {
Patch sawPatch() {
    // Operator 6 with strong feedback: rich in harmonics, good for hearing a filter.
    Patch p;
    applyAlgorithm(p, 32, 0.8f);
    for (auto& op : p.ops) {
        op.out = 0.0f;
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[5].out = 100.0f;
    p.ops[5].level = 100.0f;
    p.velocitySensitivity = 0.0f;
    return p;
}

// High-frequency share of the signal: energy of the first difference over energy.
double brightness(const std::vector<float>& x, size_t from, size_t to) {
    double e = 0.0, d = 0.0;
    for (size_t i = from + 1; i < to; ++i) {
        e += x[i] * x[i];
        d += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
    }
    return d / std::max(e, 1e-12);
}

std::vector<float> play(const Patch& p, int samples) {
    Synth s;
    s.prepare(48000.0);
    s.setPatch(p);
    s.noteOn(48, 1.0f);
    std::vector<float> l(static_cast<size_t>(samples)), r(static_cast<size_t>(samples));
    s.process(l.data(), r.data(), samples);
    return l;
}
} // namespace

TEST_CASE("The voice filter darkens the sound and its envelope sweeps it", "[filter]") {
    Patch p = sawPatch();
    const auto open = play(p, 9600);
    p.filter.enabled = true;
    p.filter.cutoff = 400.0f;
    const auto closed = play(p, 9600);
    CHECK(brightness(closed, 4800, 9600) < 0.3 * brightness(open, 4800, 9600));

    p.filter.envelopeAmount = 0.8f;
    p.filter.envelope = EnvelopeShape::adsr(0.0f, 0.15f, 0.0f, 0.1f);
    const auto swept = play(p, 24000);
    CHECK(brightness(swept, 0, 2400) > 2.0 * brightness(swept, 19200, 24000));
}

TEST_CASE("Drive adds harmonics to a pure sine", "[drive]") {
    Patch p;
    applyAlgorithm(p, 32, 0.0f);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[0].level = 100.0f;
    const auto clean = play(p, 9600);
    p.drive.enabled = true;
    p.drive.amount = 0.8f;
    for (auto type : {DriveType::SoftClip, DriveType::Wavefolder}) {
        p.drive.type = type;
        const auto driven = play(p, 9600);
        CHECK(brightness(driven, 4800, 9600) > 2.0 * brightness(clean, 4800, 9600));
    }
}
