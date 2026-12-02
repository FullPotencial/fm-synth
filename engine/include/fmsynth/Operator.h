#pragma once

#include <cstdint>

namespace fmsynth {

// Operator waveforms. All but Noise are built from a sine, so they stay far
// less bright than a real saw or square and alias much less under FM.
enum class Waveform : int {
    Sine = 0,
    HalfSine,    // positive half of the sine, silent second half
    AbsSine,     // |sin|: both halves positive, an octave up
    QuarterSine, // rising quarters only ("pulse sine")
    AltSine,     // a full sine squeezed into the first half, silent second half
    CamelSine,   // |sin| squeezed into the first half, silent second half
    SquareSine,  // sine pushed through a soft clipper: rounded square
    SawSine,     // first four harmonics of a saw
    Noise,       // white noise, ignores pitch and modulation
};

inline constexpr int kNumWaveforms = 9;

// One FM operator: an oscillator driven by a 32-bit wrapping phase
// accumulator. Modulation is applied to the phase (PM), the way the DX7
// and nearly every digital "FM" synth works, so the pitch stays in tune
// whatever the modulator does.
class Operator {
public:
    void setSampleRate(double sampleRate) noexcept;
    void setFrequency(double hz) noexcept;
    double getFrequency() const noexcept { return frequency; }

    void setWaveform(Waveform w) noexcept { waveform = w; }
    Waveform getWaveform() const noexcept { return waveform; }

    // Seed for the Noise waveform; any non-zero value.
    void setNoiseSeed(std::uint32_t seed) noexcept { noiseState = seed != 0 ? seed : 0x9E3779B9u; }

    // Restart the cycle. phaseOffset is in cycles (0..1).
    void reset(double phaseOffset = 0.0) noexcept;

    // Returns wave(phase + phaseModulation) and advances one sample.
    // phaseModulation is in radians.
    float process(float phaseModulation) noexcept;
    // True when the last process() call completed a cycle (hard sync).
    bool didWrap() const noexcept { return wrapped; }
    // Hard sync with sub-sample accuracy: sets this operator's phase to where
    // it would be had it restarted exactly when `master` did. Call when the
    // master's phase and this one's refer to the same moment.
    void syncTo(const Operator& master) noexcept {
        if (master.increment != 0)
            phase = static_cast<std::uint32_t>(static_cast<double>(master.phase) / master.increment * increment);
    }

    // Waveform shape at an angle in radians (any value; wrapped internally).
    static float shape(Waveform w, double angle) noexcept;

private:
    void updateIncrement() noexcept;
    float nextNoise() noexcept;

    double sampleRate = 48000.0;
    double frequency = 0.0;
    std::uint32_t phase = 0;
    std::uint32_t increment = 0;
    std::uint32_t noiseState = 0x9E3779B9u;
    Waveform waveform = Waveform::Sine;
    bool wrapped = false;
};

} // namespace fmsynth
