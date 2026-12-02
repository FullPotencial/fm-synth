#include "fmsynth/Patch.h"

#include <algorithm>
#include <cmath>

namespace fmsynth {

namespace {
constexpr float kVelocityRangeDb = 40.0f;
constexpr float kVelocityAttackOctaves = 2.0f; // 2^2 = 4x faster or slower
constexpr float kMaxRateOctaves = 6.0f;        // limits the time change to 64x
} // namespace

float levelToGain(float level) noexcept {
    if (level <= 0.0f)
        return 0.0f;
    const float clamped = std::min(level, 100.0f);
    return std::pow(10.0f, -(100.0f - clamped) * 0.75f / 20.0f);
}

float keyScalingDb(const OperatorParams& op, int midiNote) noexcept {
    const float octaves = static_cast<float>(midiNote - op.keyBreakpoint) / 12.0f;
    if (octaves == 0.0f)
        return 0.0f;
    const bool right = octaves > 0.0f;
    const float distance = std::abs(octaves);
    const float depth = right ? op.keyRightDepth : op.keyLeftDepth;
    const KeyCurve curve = right ? op.keyRightCurve : op.keyLeftCurve;
    // Both curves agree one octave away; the exponential one is gentler
    // closer in and steeper further out.
    const float amount = curve == KeyCurve::Linear ? distance : std::exp2(distance) - 1.0f;
    return depth * amount;
}

float velocityLevelDb(const OperatorParams& op, float velocity) noexcept {
    const float s = std::clamp(op.velocityToLevel, -1.0f, 1.0f);
    const float v = std::clamp(velocity, 0.0f, 1.0f);
    // Positive: full level at velocity 1, down to -40 dB at 0.
    // Negative: full level at velocity 0, down to -40 dB at 1.
    return s >= 0.0f ? s * kVelocityRangeDb * (v - 1.0f) : s * kVelocityRangeDb * v;
}

float rateScalingFactor(const OperatorParams& op, int midiNote) noexcept {
    const float octaves = std::clamp(static_cast<float>(midiNote - 60) / 12.0f, -kMaxRateOctaves, kMaxRateOctaves);
    return std::exp2(-std::clamp(op.rateScaling, 0.0f, 1.0f) * octaves);
}

float velocityAttackFactor(const OperatorParams& op, float velocity) noexcept {
    const float s = std::clamp(op.velocityToAttack, -1.0f, 1.0f);
    const float v = std::clamp(velocity, 0.0f, 1.0f);
    // Velocity 0.5 leaves the attack alone.
    return std::exp2(-s * kVelocityAttackOctaves * (v - 0.5f) * 2.0f);
}

} // namespace fmsynth
