// The filter models: Ladder, Diode, Comb and Formant (SVF has VoiceFxTests).
#include "fmsynth/Filters.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace fmsynth;

namespace {
constexpr float kRate = 48000.0f;
constexpr double kPi = 3.14159265358979;

VoiceFilter make(FilterType type, FilterMode mode, float cutoff, float res) {
    VoiceFilter f;
    f.allocate(kRate);
    f.reset();
    f.setup(type, mode, false, cutoff, res, kRate);
    return f;
}

// RMS of a sine through the filter, after it settles.
double sineGain(FilterType type, FilterMode mode, float cutoff, float res, double hz) {
    VoiceFilter f = make(type, mode, cutoff, res);
    double sum = 0.0;
    const int n = 48000;
    for (int i = 0; i < n; ++i) {
        const float x = 0.1f * static_cast<float>(std::sin(2.0 * kPi * hz * i / kRate));
        const float y = f.process(x);
        if (i >= n / 2)
            sum += y * y;
    }
    return std::sqrt(sum / (n / 2)) / (0.1 / std::sqrt(2.0));
}
} // namespace

TEST_CASE("Every filter model stays finite and bounded at full resonance", "[filters]") {
    for (int t = 0; t < kNumFilterTypes; ++t)
        for (int m = 0; m < 4; ++m) {
            VoiceFilter f;
            f.allocate(kRate);
            f.reset();
            std::uint32_t noise = 1;
            float peak = 0.0f;
            bool finite = true;
            for (int i = 0; i < 96000; ++i) {
                // Cutoff sweeps 30 Hz .. 18 kHz and back, fast.
                const float cutoff = 30.0f * std::pow(600.0f, 0.5f + 0.5f * std::sin(i * 0.0005f));
                f.setup(static_cast<FilterType>(t), static_cast<FilterMode>(m), true, cutoff, 1.0f, kRate);
                noise ^= noise << 13;
                noise ^= noise >> 17;
                noise ^= noise << 5;
                const float x = static_cast<float>(noise) / 2147483648.0f - 1.0f;
                const float y = f.process(x);
                finite = finite && std::isfinite(y);
                peak = std::max(peak, std::abs(y));
            }
            INFO("type " << t << " mode " << m);
            CHECK(finite);
            // The SVF is linear (24 dB at Q 25 peaks far above 20 on noise);
            // the new models saturate inside their loops and must stay tame.
            if (static_cast<FilterType>(t) != FilterType::Svf)
                CHECK(peak < 20.0f);
        }
}

TEST_CASE("Ladder and Diode low-pass cut highs and pass lows", "[filters]") {
    for (auto type : {FilterType::Ladder, FilterType::Diode}) {
        INFO("type " << static_cast<int>(type));
        const double low = sineGain(type, FilterMode::LowPass, 1000.0f, 0.0f, 200.0);
        const double high = sineGain(type, FilterMode::LowPass, 1000.0f, 0.0f, 8000.0);
        CHECK(low > 0.5);
        CHECK(high < 0.01); // 3 octaves above: at least -40 dB for 3-4 poles
    }
}

TEST_CASE("Ladder resonance makes a peak at the cutoff", "[filters]") {
    const double flat = sineGain(FilterType::Ladder, FilterMode::LowPass, 1000.0f, 0.0f, 1000.0);
    const double peaked = sineGain(FilterType::Ladder, FilterMode::LowPass, 1000.0f, 0.85f, 1000.0);
    CHECK(peaked > flat * 2.0);
}

TEST_CASE("Comb resonates at the cutoff and its harmonics", "[filters]") {
    const double onPitch = sineGain(FilterType::Comb, FilterMode::BandPass, 500.0f, 0.9f, 1000.0);
    const double between = sineGain(FilterType::Comb, FilterMode::BandPass, 500.0f, 0.9f, 750.0);
    CHECK(onPitch > between * 4.0);
}

TEST_CASE("Formant cutoff moves between vowels", "[filters]") {
    // Lowest cutoff = A (first formant ~730 Hz); the middle = I (second ~2290 Hz).
    const double aAt730 = sineGain(FilterType::Formant, FilterMode::LowPass, 20.0f, 0.5f, 730.0);
    const double aAt2290 = sineGain(FilterType::Formant, FilterMode::LowPass, 20.0f, 0.5f, 2290.0);
    const float iCutoff = 20.0f * std::pow(1000.0f, 0.5f); // position 2 of 4
    const double iAt270 = sineGain(FilterType::Formant, FilterMode::LowPass, iCutoff, 0.5f, 270.0);
    const double iAt730 = sineGain(FilterType::Formant, FilterMode::LowPass, iCutoff, 0.5f, 730.0);
    CHECK(aAt730 > aAt2290 * 2.0);
    CHECK(iAt270 > iAt730 * 2.0);
}
