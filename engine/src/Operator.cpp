#include "fmsynth/Operator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kTwoPow32 = 4294967296.0;
constexpr double kPhaseToRadians = kTwoPi / kTwoPow32;

// Peak of sin(x) + sin(2x)/2 + sin(3x)/3 + sin(4x)/4, so SawSine stays in [-1, 1].
constexpr double kSawNorm = 1.0 / 1.5272787;
// tanh(3 sin x) / tanh(3): rounded square.
constexpr double kSquareDrive = 3.0;
const double kSquareNorm = 1.0 / std::tanh(kSquareDrive);
} // namespace

void Operator::setSampleRate(double newSampleRate) noexcept {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    updateIncrement();
}

void Operator::setFrequency(double hz) noexcept {
    frequency = hz;
    updateIncrement();
}

void Operator::reset(double phaseOffset) noexcept {
    const double frac = phaseOffset - std::floor(phaseOffset);
    phase = static_cast<std::uint32_t>(frac * kTwoPow32);
}

void Operator::updateIncrement() noexcept {
    // Keep below Nyquist; negative frequencies are not used.
    const double hz = std::clamp(frequency, 0.0, sampleRate * 0.5 - 1.0);
    increment = static_cast<std::uint32_t>(hz / sampleRate * kTwoPow32);
}

float Operator::nextNoise() noexcept {
    // xorshift32
    noiseState ^= noiseState << 13;
    noiseState ^= noiseState >> 17;
    noiseState ^= noiseState << 5;
    return static_cast<float>(static_cast<double>(noiseState) / 2147483648.0 - 1.0);
}

float Operator::shape(Waveform w, double angle) noexcept {
    // Wrap to [0, 2pi) so the piecewise shapes can test which half/quarter we are in.
    double a = std::fmod(angle, kTwoPi);
    if (a < 0.0)
        a += kTwoPi;
    const double s = std::sin(a);
    const bool firstHalf = a < std::numbers::pi;

    switch (w) {
    case Waveform::Sine:
        return static_cast<float>(s);
    case Waveform::HalfSine:
        return firstHalf ? static_cast<float>(s) : 0.0f;
    case Waveform::AbsSine:
        return static_cast<float>(std::abs(s));
    case Waveform::QuarterSine: {
        const bool rising = std::fmod(a, std::numbers::pi) < std::numbers::pi * 0.5;
        return rising ? static_cast<float>(std::abs(s)) : 0.0f;
    }
    case Waveform::AltSine:
        return firstHalf ? static_cast<float>(std::sin(2.0 * a)) : 0.0f;
    case Waveform::CamelSine:
        return firstHalf ? static_cast<float>(std::abs(std::sin(2.0 * a))) : 0.0f;
    case Waveform::SquareSine:
        return static_cast<float>(std::tanh(kSquareDrive * s) * kSquareNorm);
    case Waveform::SawSine:
        return static_cast<float>(
            (s + std::sin(2.0 * a) / 2.0 + std::sin(3.0 * a) / 3.0 + std::sin(4.0 * a) / 4.0) * kSawNorm);
    case Waveform::Noise:
        return 0.0f; // handled in process(), needs state
    }
    return 0.0f;
}

float Operator::process(float phaseModulation) noexcept {
    const double angle = static_cast<double>(phase) * kPhaseToRadians + phaseModulation;
    const std::uint32_t before = phase;
    phase += increment; // wraps naturally at 2^32
    wrapped = phase < before;
    if (waveform == Waveform::Sine)
        return static_cast<float>(std::sin(angle));
    if (waveform == Waveform::Noise)
        return nextNoise();
    return shape(waveform, angle);
}

} // namespace fmsynth
