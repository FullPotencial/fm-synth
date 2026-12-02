#pragma once

namespace fmsynth {

enum class DriveType : int {
    SoftClip = 0,   // tanh saturation: warmer, then squarer
    Wavefolder,     // sine folder: folds peaks back down, very FM-friendly
};

enum class FilterMode : int { LowPass = 0, BandPass, HighPass, Notch };

// Stateless waveshaper. `drive` is a linear input gain (>= 1).
float applyDrive(DriveType type, float x, float drive) noexcept;

// State-variable filter, topology-preserving transform (zero-delay
// feedback, after Zavalishin). Stays stable and in tune right up to
// Nyquist and under fast cutoff modulation, which a per-voice envelope needs.
class SvfFilter {
public:
    void reset() noexcept { ic1 = ic2 = 0.0f; }

    // cutoffHz must be below sampleRate / 2. resonance 0..1.
    void setCoefficients(float cutoffHz, float resonance, float sampleRate) noexcept;
    float process(float x, FilterMode mode) noexcept;

    float getDamping() const noexcept { return k; } // 1/Q; band-pass peak gain is 1/k

    // Exposed for the 24 dB mode, where two filters share one coefficient set.
    void copyCoefficients(const SvfFilter& other) noexcept {
        a1 = other.a1;
        a2 = other.a2;
        a3 = other.a3;
        k = other.k;
    }

private:
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 2.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

} // namespace fmsynth
