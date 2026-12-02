#pragma once

#include <array>

namespace fmsynth {

// Halves the sample rate: a polyphase halfband IIR filter (two chains of
// first-order allpasses, after Laurent de Soras' HIIR) followed by dropping
// every other sample. Cheap, very steep, and nearly flat up to 20 kHz.
class Downsampler2x {
public:
    static constexpr int kNumCoefs = 12;

    Downsampler2x() noexcept;
    void reset() noexcept;

    // Two input samples at the high rate in, one sample at the low rate out.
    float process(float first, float second) noexcept;

    // The allpass coefficients for a given transition bandwidth (fraction of
    // the high sample rate, e.g. 0.04). Exposed for tests.
    static std::array<double, kNumCoefs> designCoefficients(double transition) noexcept;

private:
    std::array<float, kNumCoefs> coefs{};
    std::array<float, kNumCoefs> xState{}; // previous input of each allpass
    std::array<float, kNumCoefs> yState{}; // previous output of each allpass
};

// Decimates a stereo stream by 1, 2, 4 or 8 with a cascade of Downsampler2x.
class Oversampler {
public:
    static constexpr int kMaxFactor = 8;
    static constexpr int kMaxStages = 3;

    // factor: 1, 2, 4 or 8 (anything else is rounded down to one of these).
    void setFactor(int factor) noexcept;
    int getFactor() const noexcept { return factor; }
    void reset() noexcept;

    // `in` holds numOut * factor samples per channel; writes numOut samples.
    // Works in place stage by stage, so `inLeft`/`inRight` are overwritten.
    void downsample(float* inLeft, float* inRight, float* outLeft, float* outRight, int numOut) noexcept;

private:
    int factor = 1;
    int numStages = 0;
    std::array<Downsampler2x, kMaxStages> left{};
    std::array<Downsampler2x, kMaxStages> right{};
};

} // namespace fmsynth
