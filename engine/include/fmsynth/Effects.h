#pragma once

#include <array>
#include <vector>

namespace fmsynth {

struct ChorusParams {
    bool enabled = false;
    float rate = 0.6f;  // Hz, 0.05..5
    float depth = 0.5f; // 0..1
    float mix = 0.5f;   // 0..1
};

enum class DelaySync : int { Off = 0, Sixteenth, Eighth, DottedEighth, Quarter, DottedQuarter, Half, Bar };

struct DelayParams {
    bool enabled = false;
    float timeMs = 375.0f; // 1..2000, used when sync is Off
    DelaySync sync = DelaySync::Off;
    float feedback = 0.35f; // 0..0.95
    bool pingPong = false;
    float damping = 6000.0f; // Hz, low-pass on the repeats
    float mix = 0.25f;
};

struct ReverbParams {
    bool enabled = false;
    float size = 0.5f;       // 0..1, room dimensions
    float decay = 2.0f;      // seconds (RT60), 0.1..20
    float damping = 0.5f;    // 0..1, how fast highs die
    float preDelayMs = 10.0f; // 0..200
    float mix = 0.25f;
};

struct EqParams {
    bool enabled = false;
    float lowFreq = 120.0f;
    float lowGainDb = 0.0f;
    float midFreq = 1000.0f;
    float midGainDb = 0.0f;
    float midQ = 0.7f;
    float highFreq = 8000.0f;
    float highGainDb = 0.0f;
};

struct EffectsParams {
    ChorusParams chorus{};
    DelayParams delay{};
    ReverbParams reverb{};
    EqParams eq{};
};

// Delay line with fractional (linear-interpolated) reads.
class DelayLine {
public:
    void allocate(int maxSamples);
    void clear() noexcept;
    void push(float x) noexcept;
    // delay in samples, >= 1 and < max.
    float read(float delay) const noexcept;

private:
    std::vector<float> buffer;
    int mask = 0;
    int writePos = 0;
};

class Biquad {
public:
    enum class Type { LowShelf, Peak, HighShelf };
    void set(Type type, float freq, float gainDb, float q, float sampleRate) noexcept;
    void reset() noexcept { z1 = z2 = 0.0f; }
    float process(float x) noexcept;

private:
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
};

// Global effects after the voices, in a fixed order:
// Chorus -> Delay -> Reverb -> EQ. Runs at the host rate.
class Effects {
public:
    // Allocates the delay lines; call off the audio thread. The first
    // setParams() after prepare() or reset() applies delay times at once;
    // later changes glide over ~50 ms so moving the knob does not click.
    void prepare(double sampleRate);
    void reset() noexcept;
    void setParams(const EffectsParams& params, double tempoBpm) noexcept;
    void process(float* left, float* right, int numSamples) noexcept;

private:
    void processChorus(float& l, float& r) noexcept;
    void processDelay(float& l, float& r) noexcept;
    void processReverb(float& l, float& r) noexcept;

    static constexpr int kReverbLines = 8;

    EffectsParams params{};
    float sampleRate = 48000.0f;
    float smoothing = 0.001f;

    // Chorus
    DelayLine chorusLeft, chorusRight;
    float chorusPhase = 0.0f;

    // Delay
    DelayLine delayLeft, delayRight;
    float delaySamples = 0.0f;       // smoothed
    float delayTargetSamples = 0.0f;
    float delayLpLeft = 0.0f, delayLpRight = 0.0f;
    float delayLpCoeff = 0.5f;

    // Reverb: 8-line feedback delay network with a Householder matrix.
    std::array<DelayLine, kReverbLines> reverbLines;
    std::array<float, kReverbLines> reverbLength{};       // samples, smoothed
    std::array<float, kReverbLines> reverbTargetLength{};
    std::array<float, kReverbLines> reverbGain{};
    std::array<float, kReverbLines> reverbLp{};
    float reverbLpCoeff = 0.5f;
    DelayLine preDelayLine;
    float preDelaySamples = 0.0f;

    // EQ
    std::array<Biquad, 3> eqLeft, eqRight;
    bool snapTimes = true; // next setParams jumps straight to its delay times
};

} // namespace fmsynth
