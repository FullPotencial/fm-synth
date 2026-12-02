#include "fmsynth/Operator.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using fmsynth::Operator;

namespace {
std::vector<float> render(Operator& op, int n, float pm = 0.0f) {
    std::vector<float> out(static_cast<size_t>(n));
    for (auto& s : out)
        s = op.process(pm);
    return out;
}

int countUpwardZeroCrossings(const std::vector<float>& x) {
    int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++count;
    return count;
}
} // namespace

TEST_CASE("Operator produces the requested frequency", "[operator]") {
    Operator op;
    op.setSampleRate(48000.0);
    op.setFrequency(440.0);
    op.reset();
    const auto x = render(op, 48000); // one second
    CHECK(std::abs(countUpwardZeroCrossings(x) - 440) <= 1); // edge cycles may fall outside the window
}

TEST_CASE("Operator output is a unit sine starting at phase 0", "[operator]") {
    Operator op;
    op.setSampleRate(48000.0);
    op.setFrequency(1000.0);
    op.reset();
    for (int n = 0; n < 200; ++n) {
        const double expected = std::sin(2.0 * std::numbers::pi * 1000.0 * n / 48000.0);
        REQUIRE(op.process(0.0f) == Catch::Approx(expected).margin(1e-4));
    }
}

TEST_CASE("A constant phase offset does not change the pitch (PM, not FM)", "[operator]") {
    Operator op;
    op.setSampleRate(48000.0);
    op.setFrequency(440.0);
    op.reset();
    const auto x = render(op, 48000, 1.0f);
    CHECK(std::abs(countUpwardZeroCrossings(x) - 440) <= 1); // edge cycles may fall outside the window
}

TEST_CASE("Frequencies above Nyquist are clamped", "[operator]") {
    Operator op;
    op.setSampleRate(48000.0);
    op.setFrequency(1.0e6);
    op.reset();
    for (float s : render(op, 1000))
        REQUIRE(std::isfinite(s));
}

TEST_CASE("Every waveform stays within -1..1", "[operator]") {
    for (int w = 0; w < fmsynth::kNumWaveforms; ++w) {
        Operator op;
        op.setSampleRate(48000.0);
        op.setFrequency(97.0);
        op.setWaveform(static_cast<fmsynth::Waveform>(w));
        op.reset();
        float peak = 0.0f;
        for (int n = 0; n < 48000; ++n) {
            const float s = op.process(0.0f);
            REQUIRE(std::isfinite(s));
            peak = std::max(peak, std::abs(s));
        }
        INFO("waveform " << w);
        CHECK(peak <= 1.0001f);
        CHECK(peak > 0.5f);
    }
}

TEST_CASE("Half-wave shapes never go negative", "[operator]") {
    using fmsynth::Waveform;
    for (auto w : {Waveform::HalfSine, Waveform::AbsSine, Waveform::QuarterSine, Waveform::CamelSine})
        for (int n = 0; n < 1000; ++n)
            REQUIRE(Operator::shape(w, n * 0.0137) >= 0.0f);
}
