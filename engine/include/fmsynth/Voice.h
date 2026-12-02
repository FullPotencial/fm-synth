#pragma once

#include "fmsynth/Envelope.h"
#include "fmsynth/Modulation.h"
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
    bool drivePostFilter = false;
    bool filterEnabled = false;
    bool filterSteep = false;
    FilterType filterType = FilterType::Svf;
    float filterFm = 0.0f;          // 0..1, smoothed
    std::uint8_t filterFmSource = 0;
    DriveType driveType = DriveType::SoftClip;
    FilterMode filterMode = FilterMode::LowPass;

    // Warp (per operator): mode, source operator, amount 0..1 (smoothed).
    std::array<WarpMode, kNumOperators> warpMode{};
    std::array<std::uint8_t, kNumOperators> warpSource{};
    std::array<float, kNumOperators> warpAmount{};
    bool anySync = false;

    // Unsmoothed bases that modulation needs to recompute from.
    std::array<float, kNumOperators> pan{};     // -1..1
    std::array<float, kNumOperators> outGain{}; // linear
    float driveAmount = 0.0f;                   // 0..1

    // Modulation: the active slots, compacted, and the global sources.
    std::array<ModSlot, kMaxModSlots> slots{};
    int numSlots = 0;
    std::array<LfoParams, 2> lfoParams{}; // per-voice LFO 1 and 2
    std::array<float, 2> lfoHz{};
    float lfo3 = 0.0f;
    std::array<float, 4> macros{};
    float modWheel = 0.0f;
    float aftertouch = 0.0f; // channel pressure (non-MPE)
    float slide = 0.0f;      // CC74 (non-MPE)
    float pitchBend = 0.0f;  // -1..1, the global wheel
    bool mpe = false;
    float mpeBendRange = 48.0f;
};

// What a voice needs to know about the note beyond pitch and velocity.
struct NoteContext {
    int channel = 1;                   // MIDI channel 1..16
    std::array<float, 2> lfoPhase{};   // free-running phases for non-retriggered LFOs
    float mpeBend = 0.0f;              // per-channel state at note on (MPE)
    float mpePressure = 0.0f;
    float mpeSlide = 0.0f;
    // Unison: this voice's offset within the stack.
    float detuneSemitones = 0.0f;
    float pan = 0.0f;   // -1..1, equal power
    float gain = 1.0f;  // linear, to keep stacks at a similar loudness
    // Glide (Mono/Legato): start this many semitones away from the note and
    // slide to it over glideTime seconds.
    float glideFromSemitones = 0.0f;
    float glideTime = 0.0f;
};

// One note: six operators, each with its own envelope, wired by the matrix.
class Voice {
public:
    void prepare(double sampleRate) noexcept;
    // Allocates the comb filter's delay for internal rates up to maxSampleRate.
    void allocate(double maxSampleRate);

    void start(int midiNote, float velocity, const Patch& patch, double pitchBendSemitones,
               std::uint64_t order, std::uint32_t randomSeed, const NoteContext& context = {}) noexcept;

    // Per-note expression (MPE, or poly aftertouch for pressure).
    int getChannel() const noexcept { return channel; }
    void setMpeBend(float amount) noexcept { mpeBend = amount; }
    void setPressure(float amount) noexcept { pressure = amount; }
    void setSlide(float amount) noexcept { slide = amount; }
    // Legato: move a sounding voice to a new note without restarting its
    // envelopes, gliding from where its pitch is now.
    void legatoTo(int midiNote, const Patch& patch, double pitchBendSemitones, float glideTime) noexcept;
    // The pitch the voice is sounding now (note plus any glide), in semitones.
    float getCurrentPitch() const noexcept { return static_cast<float>(note) + glideOffset; }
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
    std::array<bool, kNumOperators> wrappedNow{};  // hard sync: cycle restarted this sample
    std::array<bool, kNumOperators> wrappedPrev{};
    std::array<float, kNumOperators> syncRatio{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    void updateSyncRatios(const VoiceFrame& frame) noexcept;

    double sampleRate = 48000.0;
    int note = -1;
    float velocityGain = 1.0f;
    // Per-operator gain from key scaling and velocity, fixed at note on.
    std::array<float, kNumOperators> noteGain{};

    Envelope filterEnvelope;
    VoiceFilter filterLeft, filterRight;
    float filterKeyOctaves = 0.0f;  // key tracking offset, fixed at note on
    float filterEnvOctaves = 0.0f;  // envelope depth in octaves
    float internalRate = 48000.0f;

    // Modulation
    void computeModulation(const VoiceFrame& frame) noexcept;
    void applyPitchModulation() noexcept;

    std::array<Lfo, 2> lfos{};
    std::array<Envelope, 2> modEnvelopes{};
    std::array<float, kNumModDests> mod{}; // this sample's destination offsets
    bool hasMod = false;
    std::array<double, kNumOperators> baseHz{};
    float appliedPitchSemitones = 0.0f;
    std::array<float, kNumOperators> appliedRatio{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    int controlCounter = 0;
    void setGlide(float fromSemitones, float seconds) noexcept;

    // Unison and glide
    float unisonSemitones = 0.0f;
    float panLeft = 1.0f, panRight = 1.0f; // unison pan and gain
    float glideOffset = 0.0f; // semitones from the note, shrinking to 0
    float glideCoeff = 0.0f;  // per control tick (32 samples)

    // De-click: when a sounding voice restarts, the jump between its last
    // output and the new note's first sample fades out over ~2 ms.
    bool pendingDeclick = false;
    float declickL = 0.0f, declickR = 0.0f;
    float lastOutL = 0.0f, lastOutR = 0.0f;
    float declickCoeff = 0.99f;
    float velocityValue = 0.0f;
    float randomValue = 0.0f;
    int channel = 1;
    float mpeBend = 0.0f;
    float pressure = 0.0f;
    float slide = 0.0f;
    bool mpeMode = false;
    float mpeBendRange = 48.0f;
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
