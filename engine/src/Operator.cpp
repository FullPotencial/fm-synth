#include "fmsynth/Operator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kTwoPow32 = 4294967296.0;
constexpr double kPhaseToRadians = 2.0 * std::numbers::pi / kTwoPow32;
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
    // Keep below Nyquist; negative frequencies are not used yet.
    const double hz = std::clamp(frequency, 0.0, sampleRate * 0.5 - 1.0);
    increment = static_cast<std::uint32_t>(hz / sampleRate * kTwoPow32);
}

float Operator::process(float phaseModulation) noexcept {
    const double angle = static_cast<double>(phase) * kPhaseToRadians + phaseModulation;
    phase += increment; // wraps naturally at 2^32
    return static_cast<float>(std::sin(angle));
}

} // namespace fmsynth
