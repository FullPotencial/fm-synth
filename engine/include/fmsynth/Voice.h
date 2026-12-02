#pragma once

#include "fmsynth/Envelope.h"
#include "fmsynth/Operator.h"
#include "fmsynth/Patch.h"
#include "fmsynth/VoiceFx.h"

#include <array>
#include <cstdint>

namespace fmsynth {

// The per-sample values every voice shares: smoothed by the Synth so that
// knob moves do not click. Gains are linear, matrix cells are already
// scaled to radians.
struct VoiceFrame {
    std::array<float, kNumOperators> levelGain{};
    std::array<float, kNumOperators> outLeft{};
    std::array<float, kNumOperators> outRight{};
    std::array<std::array<float, kNumOperators>, kNumOperators> modulation{};
    std::uint8_t carrierMask = 0; // operators whose Out is above 0

    // Voice chain, after the operators.
    float driveGain = 1.0f;     // linear input gain of the drive
    float driveMix = 0.0f;      // 0 = dry
    float cutoffOctaves = 0.0f; // log2 of the filter cutoff in Hz
    float resonance = 0.0f;
    float outputGain = 0.0f;    // volume and headroom, applied last
    bool driveEnabled = false;
    bool filterEnabled = false;
    bool filterSteep = false;
    DriveType driveType = DriveType::SoftClip;
    FilterMode filterMode = FilterMode::LowPass;
};

// One note: six operators, each with its own envelope, wired by the matrix.
class Voice {
public:
    void prepare(double sampleRate) noexcept;

    void start(int midiNote, float velocity, const Patch& patch, double pitchBendSemitones,
               std::uint64_t order, std::uint32_t randomSeed) noexcept;
    void release(std::uint64_t order) noexcept; // key up (or pedal up)
    void kill() noexcept;                       // silence at once
    // Key went up while the sustain pedal is down: keep sounding until
    // release() is called on pedal up.
    void holdForSustain() noexcept;
    bool isSustained() const noexcept { return sustained; }

    void setEnvelopes(const Patch& patch) noexcept;
    // Frequencies and waveforms; cheap enough to call every block.
    void updatePitch(const Patch& patch, double pitchBendSemitones) noexcept;

    // Adds one stereo sample to left/right.
    void render(const VoiceFrame& frame, float& left, float& right) noexcept;

    bool isActive() const noexcept { return active; }
    bool isKeyDown() const noexcept { return keyDown; }
    int getNote() const noexcept { return note; }
    std::uint64_t getStartOrder() const noexcept { return startOrder; }
    std::uint64_t getReleaseOrder() const noexcept { return releaseOrder; }
    // Roughly how loud the voice is now, for voice stealing.
    float getLoudness() const noexcept { return loudness; }

private:
    std::array<Operator, kNumOperators> ops{};
    std::array<Envelope, kNumOperators> envelopes{};
    std::array<float, kNumOperators> current{}; // this sample's outputs
    std::array<float, kNumOperators> previous{};
    std::array<float, kNumOperators> previous2{};

    double sampleRate = 48000.0;
    int note = -1;
    float velocityGain = 1.0f;
    // Per-operator gain from key scaling and velocity, fixed at note on.
    std::array<float, kNumOperators> noteGain{};

    Envelope filterEnvelope;
    std::array<SvfFilter, 2> filterLeft{}; // two stages for 24 dB/oct
    std::array<SvfFilter, 2> filterRight{};
    float filterKeyOctaves = 0.0f;  // key tracking offset, fixed at note on
    float filterEnvOctaves = 0.0f;  // envelope depth in octaves
    float internalRate = 48000.0f;
    bool active = false;
    bool keyDown = false;
    bool sustained = false; // held by the pedal after the key went up
    float loudness = 0.0f;
    std::uint64_t startOrder = 0;
    std::uint64_t releaseOrder = 0;
    std::uint32_t random = 1;

    // DC blocker state per channel.
    float dcCoeff = 0.999f;
    float dcInL = 0.0f, dcOutL = 0.0f, dcInR = 0.0f, dcOutR = 0.0f;
};

} // namespace fmsynth
