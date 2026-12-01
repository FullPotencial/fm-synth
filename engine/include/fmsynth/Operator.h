#pragma once

#include <cstdint>

namespace fmsynth {

// One FM operator: a sine oscillator driven by a 32-bit wrapping phase
// accumulator. Modulation is applied to the phase (PM), the way the DX7
// and nearly every digital "FM" synth works, so the pitch stays in tune
// whatever the modulator does.
class Operator {
public:
    void setSampleRate(double sampleRate) noexcept;
    void setFrequency(double hz) noexcept;
    double getFrequency() const noexcept { return frequency; }

    // Restart the cycle. phaseOffset is in cycles (0..1).
    void reset(double phaseOffset = 0.0) noexcept;

    // Returns sin(phase + phaseModulation) and advances one sample.
    // phaseModulation is in radians.
    float process(float phaseModulation) noexcept;

private:
    void updateIncrement() noexcept;

    double sampleRate = 48000.0;
    double frequency = 0.0;
    std::uint32_t phase = 0;
    std::uint32_t increment = 0;
};

} // namespace fmsynth
