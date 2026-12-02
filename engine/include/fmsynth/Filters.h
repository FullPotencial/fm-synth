#pragma once

#include "fmsynth/VoiceFx.h"

#include <array>
#include <vector>

namespace fmsynth {

// Filter models. The order is saved in presets and projects: append only.
enum class FilterType : int {
    Svf = 0, // clean state-variable, 12 or 24 dB, LP/BP/HP/Notch
    Ladder,  // 4-pole transistor ladder with a saturating feedback path: fat, squelchy
    Diode,   // 3-pole (18 dB) diode-style ladder, thinner lows: the 303 acid sound
    Comb,    // feedback comb tuned to the cutoff: metallic, flanging, plucked-string tones
    Formant, // three vocal formants; the cutoff sweeps A-E-I-O-U
};

inline constexpr int kNumFilterTypes = 5;
// Lowest comb frequency; sets the delay buffer length.
inline constexpr float kCombMinHz = 30.0f;

// One channel of the per-voice filter, every model. Call setup() whenever the
// cutoff or resonance moves (every sample under modulation), or copySetup()
// from the other channel of the same voice; then process().
class VoiceFilter {
public:
    // Allocates the comb delay for rates up to maxSampleRate. Not real-time safe.
    void allocate(double maxSampleRate);
    void reset() noexcept;

    void setup(FilterType type, FilterMode mode, bool steep, float cutoffHz, float resonance,
               float sampleRate) noexcept;
    void copySetup(const VoiceFilter& other) noexcept;
    float process(float x) noexcept;

private:
    float processLadder(float x, int poles) noexcept;

    // Settings
    FilterType type = FilterType::Svf;
    FilterMode mode = FilterMode::LowPass;
    bool steep = false;
    float G = 0.0f;        // ladder one-pole gain g / (1 + g)
    float feedback = 0.0f; // ladder k, or comb feedback
    float makeup = 1.0f;
    float combDelay = 1.0f; // samples
    float combDamp = 0.0f;  // one-pole in the loop
    float hpCoeff = 0.0f;   // diode output high-pass
    std::array<float, 3> formantGain{};

    // State
    std::array<SvfFilter, 3> svf{}; // SVF stages, or the three formants
    std::array<float, 4> s{};       // ladder states
    float hpIn = 0.0f, hpOut = 0.0f;
    std::vector<float> comb;
    int combWrite = 0;
    float combLow = 0.0f;
};

} // namespace fmsynth
