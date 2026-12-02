#include "fmsynth/VoiceFx.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

float applyDrive(DriveType type, float x, float drive) noexcept {
    switch (type) {
    case DriveType::SoftClip:
        return std::tanh(drive * x);
    case DriveType::Wavefolder:
        // A sine of the input: gentle at drive 1, folding back more and more
        // as the drive grows. Always within -1..1.
        return std::sin(drive * x * std::numbers::pi_v<float> * 0.5f);
    }
    return x;
}

void SvfFilter::setCoefficients(float cutoffHz, float resonance, float sampleRate) noexcept {
    const float fc = std::clamp(cutoffHz, 5.0f, sampleRate * 0.49f);
    const float g = std::tan(std::numbers::pi_v<float> * fc / sampleRate);
    // k = 1/Q: 2 (Q 0.5, no peak) down to 0.04 (Q 25, close to ringing).
    k = 2.0f - 1.96f * std::clamp(resonance, 0.0f, 1.0f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

float SvfFilter::process(float x, FilterMode mode) noexcept {
    const float v3 = x - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    switch (mode) {
    case FilterMode::LowPass:
        return v2;
    case FilterMode::BandPass:
        return v1;
    case FilterMode::HighPass:
        return x - k * v1 - v2;
    case FilterMode::Notch:
        return x - k * v1;
    }
    return v2;
}

} // namespace fmsynth
