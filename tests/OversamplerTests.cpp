#include "fmsynth/Oversampler.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using fmsynth::Downsampler2x;
using fmsynth::Oversampler;

namespace {
// Gain of a sine at `hz` (high rate `rate`) through the 2x downsampler, in dB.
double gainDb(double hz, double rate) {
    Downsampler2x d;
    const int n = 16384;
    double peak = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t0 = 2.0 * i;
        const double t1 = 2.0 * i + 1.0;
        const auto x0 = static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * t0 / rate));
        const auto x1 = static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * t1 / rate));
        const float y = d.process(x0, x1);
        if (i > n / 2) // after the filter settles
            peak = std::max(peak, static_cast<double>(std::abs(y)));
    }
    return 20.0 * std::log10(std::max(peak, 1e-12));
}
} // namespace

TEST_CASE("Halfband coefficients are valid allpass coefficients", "[oversampler]") {
    const auto c = Downsampler2x::designCoefficients(0.04);
    for (double v : c) {
        CHECK(v > 0.0);
        CHECK(v < 1.0);
    }
    for (size_t i = 1; i < c.size(); ++i)
        CHECK(c[i] > c[i - 1]);
}

TEST_CASE("2x downsampler keeps the audio band and removes what would alias", "[oversampler]") {
    const double rate = 96000.0; // 2x of 48 kHz
    for (double hz : {100.0, 1000.0, 10000.0, 18000.0, 20000.0}) {
        INFO(hz << " Hz");
        CHECK(std::abs(gainDb(hz, rate)) < 0.1);
    }
    for (double hz : {28000.0, 35000.0, 45000.0}) {
        INFO(hz << " Hz");
        CHECK(gainDb(hz, rate) < -90.0);
    }
}

TEST_CASE("Oversampler factors round to powers of two", "[oversampler]") {
    Oversampler o;
    o.setFactor(1);
    CHECK(o.getFactor() == 1);
    o.setFactor(3);
    CHECK(o.getFactor() == 2);
    o.setFactor(4);
    CHECK(o.getFactor() == 4);
    o.setFactor(16);
    CHECK(o.getFactor() == 8);
}

TEST_CASE("8x cascade passes DC with unity gain", "[oversampler]") {
    Oversampler o;
    o.setFactor(8);
    std::vector<float> l(64 * 8, 1.0f), r(64 * 8, 1.0f), outL(64), outR(64);
    for (int block = 0; block < 20; ++block) {
        std::fill(l.begin(), l.end(), 1.0f);
        std::fill(r.begin(), r.end(), 1.0f);
        o.downsample(l.data(), r.data(), outL.data(), outR.data(), 64);
    }
    CHECK(outL.back() == Catch::Approx(1.0f).margin(1e-4));
    CHECK(outR.back() == Catch::Approx(1.0f).margin(1e-4));
}
