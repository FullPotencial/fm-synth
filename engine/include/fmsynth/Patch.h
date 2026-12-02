#pragma once

#include "fmsynth/Effects.h"
#include "fmsynth/Envelope.h"
#include "fmsynth/Filters.h"
#include "fmsynth/Modulation.h"
#include "fmsynth/Operator.h"
#include "fmsynth/VoiceFx.h"

#include <array>

namespace fmsynth {

inline constexpr int kNumOperators = 6;

enum class PhaseMode : int {
    KeySync = 0, // restart at `phase` on every note
    Free,        // keep running from wherever the voice left it
    Random,      // restart at a random point on every note
};

enum class KeyCurve : int {
    Linear = 0,  // the same dB change for every octave
    Exponential, // gentle near the breakpoint, steep far from it
};

// How an operator is warped by another one (its "source"), Serum style.
enum class WarpMode : int {
    Off = 0,
    FM,   // phase modulation by the source (the source on itself = feedback)
    Sync, // hard sync: restart when the source restarts; amount raises the
          // operator's own pitch by up to 4 octaves for the classic sweep
    Ring, // ring modulation: multiplied by the source, amount = dry/ring mix
};

struct OperatorParams {
    // Frequency = note * coarse * (1 + fine) * 2^(detuneCents / 1200) + detuneHz,
    // or fixedHz (+ the same detune) when `fixed` is on.
    float coarse = 1.0f; // 0.5, or 1..32
    float fine = 0.0f;   // 0..0.999
    bool fixed = false;
    float fixedHz = 440.0f;
    float detuneCents = 0.0f; // -100..100
    float detuneHz = 0.0f;    // -10..10
    // Transpose in octaves and semitones, on top of coarse/fine (not for fixed).
    int octave = 0;   // -4..4
    int semitone = 0; // -12..12

    WarpMode warp = WarpMode::Off;
    int warpSource = 0;      // operator index 0..5
    float warpAmount = 0.0f; // 0..1; FM: 1 = index 4 pi at the source's full level

    // 0..100 on a logarithmic curve (see levelToGain). On a carrier this is
    // loudness; on a modulator it sets the modulation index.
    float level = 100.0f;
    // 0..100, same curve: how much of this operator goes to the output.
    // Above 0 makes the operator a carrier.
    float out = 0.0f;
    float pan = 0.0f; // -1 (left) .. 1 (right)

    Waveform waveform = Waveform::Sine;
    PhaseMode phaseMode = PhaseMode::KeySync;
    float phase = 0.0f; // start point in cycles (0..1) for KeySync

    EnvelopeShape envelope = EnvelopeShape::adsr(0.005f, 1.0f, 0.7f, 0.3f);

    // Key scaling: Level changes with distance from the breakpoint, separately
    // below (left) and above (right) it. Depth is dB per octave; positive
    // makes the operator louder (or brighter, on a modulator) further away.
    int keyBreakpoint = 60; // MIDI note, C3 in Ableton's naming
    float keyLeftDepth = 0.0f;  // -48..48 dB/octave
    float keyRightDepth = 0.0f; // -48..48 dB/octave
    KeyCurve keyLeftCurve = KeyCurve::Linear;
    KeyCurve keyRightCurve = KeyCurve::Linear;
    // 0..1. At 1, every octave above C3 halves the envelope times (and every
    // octave below doubles them), like real strings and tines.
    float rateScaling = 0.0f;

    // -1..1. Positive: softer notes are quieter (a modulator gets darker),
    // up to -40 dB at velocity 0. Negative turns it around.
    float velocityToLevel = 0.0f;
    // -1..1. Positive: harder notes get a faster first envelope segment, up
    // to 4x faster at full velocity (and 4x slower at the softest).
    float velocityToAttack = 0.0f;
};

// Per-voice waveshaper after the operators.
struct DriveParams {
    bool enabled = false;
    DriveType type = DriveType::SoftClip;
    float amount = 0.3f; // 0..1, input gain 0..+36 dB
    float mix = 1.0f;    // 0..1
    // false: Drive -> Filter (the FM grit gets filtered). true: Filter ->
    // Drive, the classic acid order: the resonant peak is what distorts.
    bool postFilter = false;
};

// Per-voice filter after the drive. Off by default: FM makes its own tone.
struct FilterParams {
    bool enabled = false;
    FilterType type = FilterType::Svf;
    FilterMode mode = FilterMode::LowPass;
    bool steep = false;        // false 12 dB/oct, true 24 dB/oct
    float cutoff = 2000.0f;    // Hz, 20..20000
    float resonance = 0.0f;    // 0..1
    float keyTrack = 0.0f;     // 0..1; 1 = cutoff follows the keyboard exactly (from C3)
    float envelopeAmount = 0.0f; // -1..1 = -6..+6 octaves at the envelope's peak
    EnvelopeShape envelope = EnvelopeShape::adsr(0.005f, 0.5f, 0.0f, 0.3f);
    // Filter FM: an operator's output moves the cutoff at audio rate,
    // +-4 octaves at amount 1 and the operator's full level.
    float fmAmount = 0.0f; // 0..1
    int fmSource = 0;      // operator index 0..5
};

inline constexpr float kFilterFmOctaves = 4.0f;

inline constexpr float kFilterEnvelopeOctaves = 6.0f;
inline constexpr float kMaxDriveDb = 36.0f;

// How notes share voices.
enum class VoiceMode : int {
    Poly = 0, // every note its own voice(s)
    Mono,     // one note at a time; every new note restarts the envelopes
    Legato,   // one note at a time; overlapping notes only change pitch
};

inline constexpr int kMaxUnison = 8;

struct Patch {
    std::array<OperatorParams, kNumOperators> ops{};

    // matrix[i][j] (0..1): how much operator j modulates operator i.
    // The diagonal is self-feedback. Operators are indexed from 0 here and
    // numbered from 1 in the UI.
    std::array<std::array<float, kNumOperators>, kNumOperators> matrix{};

    DriveParams drive{};
    FilterParams filter{};
    EffectsParams effects{};
    ModulationParams modulation{};

    float volume = 1.0f;              // linear output gain
    float velocitySensitivity = 1.0f; // 0..1
    float pitchBendRange = 2.0f;      // semitones
    int maxVoices = 16;               // 1..32

    VoiceMode voiceMode = VoiceMode::Poly;
    // Seconds to slide to a new note when it overlaps the previous one
    // (Mono and Legato, like a 303 slide). 0 = jump.
    float glideTime = 0.0f;
    // Voices stacked per note (1..8), spread over +-unisonDetune cents and
    // panned over +-unisonSpread. Each costs a full voice.
    int unisonVoices = 1;
    float unisonDetune = 0.0f; // cents, 0..100
    float unisonSpread = 0.0f; // 0..1
    // Internal oversampling factor: 1, 2, 4 or 8. Operators, envelopes and
    // smoothing run at sampleRate * oversampling; the output is filtered and
    // decimated back down, which removes most of the aliasing heavy FM makes.
    int oversampling = 2;
};

// Level/Out 0..100 to a linear gain. Logarithmic like the DX7 output level:
// each step is 0.75 dB, so 100 = 1.0, 92 = 0.5, 0 = silence.
float levelToGain(float level) noexcept;

// Per-note Level offsets in dB, from key scaling and velocity.
float keyScalingDb(const OperatorParams& op, int midiNote) noexcept;
float velocityLevelDb(const OperatorParams& op, float velocity) noexcept;
// Per-note envelope time multipliers.
float rateScalingFactor(const OperatorParams& op, int midiNote) noexcept;
float velocityAttackFactor(const OperatorParams& op, float velocity) noexcept;

// Peak phase deviation, in radians, that a matrix cell of 1.0 gives when the
// modulator plays at full level (Level 100). 4 pi, about the DX7's maximum.
inline constexpr float kMaxModulationIndex = 4.0f * 3.14159265358979f;
// Same for the diagonal (self-feedback), which goes unstable much sooner.
inline constexpr float kMaxFeedback = 3.14159265358979f;

} // namespace fmsynth
