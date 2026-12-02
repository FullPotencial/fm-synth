#pragma once

#include "fmsynth/Envelope.h"

#include <array>
#include <cstdint>

namespace fmsynth {

// Modulation sources. The order is saved in presets and Ableton projects:
// only ever append.
enum class ModSource : int {
    None = 0,
    Lfo1,       // per voice, -1..1
    Lfo2,       // per voice, -1..1
    Lfo3,       // global, -1..1
    ModEnv1,    // per voice, 0..1
    ModEnv2,    // per voice, 0..1
    Macro1,     // 0..1
    Macro2,
    Macro3,
    Macro4,
    Velocity,   // 0..1
    KeyTrack,   // -1..1, 0 at C3, +-1 five octaves away
    ModWheel,   // 0..1
    Aftertouch, // 0..1: channel or poly pressure, or MPE pressure per note
    PitchBend,  // -1..1: the wheel, or MPE per-note bend
    Slide,      // 0..1: MPE CC74 per note (CC74 on any channel without MPE)
    Random,     // -1..1, a new value for every note
    Count
};

inline constexpr int kNumModSources = static_cast<int>(ModSource::Count);
const char* modSourceName(ModSource s) noexcept;

// Modulation destinations, same rule: append only. Per-operator and matrix
// destinations are laid out in blocks; use the helpers below.
enum class ModDest : int {
    None = 0,
    Pitch = 1,         // +-24 semitones at amount 1
    OpLevelFirst = 2,  // 6: +-100 Level units
    OpRatioFirst = 8,  // 6: frequency x (1 +- 1)
    OpPanFirst = 14,   // 6: +-2 (full left to full right)
    MatrixFirst = 20,  // 36, row-major [target][source]: +-1 cell amount
    FilterCutoff = 56, // +-8 octaves
    FilterResonance,   // +-1
    DriveAmount,       // +-1
    DriveMix,          // +-1
    Volume,            // +-24 dB
    WarpAmountFirst = 61, // 6: +-1 warp amount
    FilterFm = 67,        // +-1 filter FM amount
    Count = 68
};

inline constexpr int kNumModDests = static_cast<int>(ModDest::Count);
inline constexpr ModDest opLevelDest(int op) noexcept { return static_cast<ModDest>(2 + op); }
inline constexpr ModDest opRatioDest(int op) noexcept { return static_cast<ModDest>(8 + op); }
inline constexpr ModDest opPanDest(int op) noexcept { return static_cast<ModDest>(14 + op); }
inline constexpr ModDest warpAmountDest(int op) noexcept { return static_cast<ModDest>(61 + op); }
inline constexpr ModDest matrixDest(int target, int source) noexcept {
    return static_cast<ModDest>(20 + target * 6 + source);
}
// Writes a readable name ("Op 2 Level", "Op 3 > Op 1") into `out`.
void modDestName(ModDest d, char* out, int size) noexcept;

inline constexpr float kModPitchSemitones = 24.0f;
inline constexpr float kModCutoffOctaves = 8.0f;
inline constexpr float kModVolumeDb = 24.0f;

struct ModSlot {
    ModSource source = ModSource::None;
    ModDest dest = ModDest::None;
    float amount = 0.0f;           // -1..1
    ModSource via = ModSource::None; // scales the slot; None = always 1
};

enum class LfoShape : int { Sine = 0, Triangle, Saw, Square, SampleHold, SmoothRandom };

// Tempo-synced LFO rates, as note lengths. Off = use the rate in Hz.
enum class LfoSync : int { Off = 0, Sixteenth, Eighth, Quarter, Half, Bar, TwoBars, FourBars };

struct LfoParams {
    LfoShape shape = LfoShape::Sine;
    float rateHz = 2.0f; // 0.01..50
    LfoSync sync = LfoSync::Off;
    float delay = 0.0f;  // seconds before the LFO starts
    float fade = 0.0f;   // seconds to fade in after the delay
    bool retrigger = true; // restart on each note (per-voice LFOs only)
};

inline constexpr int kMaxModSlots = 32;

struct ModulationParams {
    std::array<LfoParams, 3> lfos{};
    std::array<EnvelopeShape, 2> envelopes{EnvelopeShape::adsr(0.01f, 0.5f, 0.0f, 0.3f),
                                           EnvelopeShape::adsr(0.01f, 0.5f, 0.0f, 0.3f)};
    std::array<float, 4> macros{}; // 0..1
    std::array<ModSlot, kMaxModSlots> slots{};
    bool mpe = false;
    float mpeBendRange = 48.0f; // semitones, per-note bend in MPE mode
};

// Low-frequency oscillator with delay and fade-in.
class Lfo {
public:
    void setSampleRate(float sampleRate) noexcept { rate = sampleRate; }
    // Starts the delay/fade; resets the phase only when `resetPhase`.
    void start(bool resetPhase, float startPhase, std::uint32_t seed) noexcept;
    // One sample. `hz` is the current rate (sync already resolved).
    float process(const LfoParams& p, float hz) noexcept;
    float getPhase() const noexcept { return phase; }

private:
    float nextRandom() noexcept;

    float rate = 48000.0f;
    float phase = 0.0f;
    float elapsed = 0.0f; // seconds since start
    float held = 0.0f;    // S&H value / smooth random target
    float previous = 0.0f; // smooth random start
    std::uint32_t random = 1;
};

// Hz for an LFO, resolving tempo sync.
float lfoRateHz(const LfoParams& p, double tempoBpm) noexcept;

} // namespace fmsynth
