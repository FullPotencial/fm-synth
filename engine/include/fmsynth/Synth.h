#pragma once

#include "fmsynth/Oversampler.h"
#include "fmsynth/Patch.h"
#include "fmsynth/Voice.h"

#include <array>
#include <cstdint>

namespace fmsynth {

// The whole instrument: a pool of voices, MIDI-style note handling, voice
// stealing and parameter smoothing. Knows nothing about JUCE.
//
// Threading: everything here runs on the audio thread. The host wrapper
// builds a Patch from its parameters and calls setPatch() once per block.
class Synth {
public:
    static constexpr int kMaxVoices = 32;

    // Allocates the effect delay lines: call off the audio thread.
    void prepare(double sampleRate);

    // Copies the patch. Levels, Out, pan and matrix cells glide to their new
    // values over a few milliseconds; pitch, waveforms and envelope shapes
    // apply straight away. A change of oversampling factor silences all
    // voices (the internal sample rate changes).
    void setPatch(const Patch& patch) noexcept;
    const Patch& getPatch() const noexcept { return patch; }

    // `channel` is the MIDI channel 1..16. It only matters in MPE mode, where
    // each note has its own channel for bend, pressure and slide.
    void noteOn(int midiNote, float velocity, int channel = 1) noexcept;
    void noteOff(int midiNote, int channel = 0) noexcept; // 0 = any channel
    void setSustainPedal(bool down) noexcept;
    // Host tempo, for tempo-synced delay times.
    void setTempo(double bpm) noexcept;
    // -1..1, scaled by the patch's pitch bend range. In MPE mode a bend on a
    // member channel (2..16) bends only the notes on that channel.
    void setPitchBend(float amount, int channel = 1) noexcept;
    void setModWheel(float amount) noexcept;                  // 0..1
    void setChannelPressure(float amount, int channel = 1) noexcept; // 0..1
    void setPolyPressure(int midiNote, float amount) noexcept; // 0..1
    void setSlide(float amount, int channel = 1) noexcept;     // CC74, 0..1
    void allNotesOff() noexcept; // release everything
    void allSoundOff() noexcept; // silence everything now

    // Overwrites numSamples samples of left and right.
    void process(float* left, float* right, int numSamples) noexcept;

    int getActiveVoiceCount() const noexcept;
    int getOversampling() const noexcept { return oversampler.getFactor(); }
    bool isNoteSounding(int midiNote) const noexcept;

    static double noteToHz(int midiNote) noexcept;

private:
    Voice& allocateVoice(int midiNote, std::uint64_t order) noexcept;
    NoteContext makeContext(int channel) const noexcept;
    // Unison offsets for voice `index` of a stack of `count`.
    void unisonPosition(int index, int count, NoteContext& context) const noexcept;
    void monoNoteOn(int midiNote, float velocity, int channel) noexcept;
    void monoNoteOff(int midiNote, int channel) noexcept;
    void startMono(int midiNote, float velocity, int channel, bool glide) noexcept;
    std::uint32_t nextSeed() noexcept;
    bool isMono() const noexcept { return patch.voiceMode != VoiceMode::Poly; }
    void computeTargets() noexcept;
    void smoothStep() noexcept;
    void configureRate(int oversamplingFactor) noexcept;
    void renderInternal(float* left, float* right, int numSamples) noexcept;
    double bendSemitones() const noexcept { return pitchBend * patch.pitchBendRange; }

    static constexpr int kChunk = 64; // host samples rendered per oversampled chunk

    std::array<Voice, kMaxVoices> voices{};
    Oversampler oversampler;
    Effects effects;
    double tempo = 120.0;
    std::array<float, kChunk * Oversampler::kMaxFactor> bufferLeft{};
    std::array<float, kChunk * Oversampler::kMaxFactor> bufferRight{};
    Patch patch{};
    VoiceFrame target{};
    VoiceFrame frame{}; // smoothed, what the voices see
    double sampleRate = 48000.0; // host rate
    float smoothing = 0.01f;
    bool snapNext = true;
    bool outputSilent = true;
    bool sustainDown = false;
    float pitchBend = 0.0f;
    std::uint64_t eventCounter = 0;
    std::uint32_t randomState = 0x12345678u;

    // Mono/Legato: the keys held down, oldest first. The newest one sounds;
    // releasing it falls back to the one before (last-note priority).
    struct HeldNote {
        int note;
        float velocity;
        int channel;
    };
    static constexpr int kMaxHeld = 16;
    std::array<HeldNote, kMaxHeld> held{};
    int numHeld = 0;
    int monoNote = -1;     // note the mono voices are playing, -1 = none
    int monoUnison = 1;    // voices in the mono stack when it started

    // Modulation
    std::array<Lfo, 3> lfos{}; // 1 and 2 free-run for non-retriggered voices; 3 is global
    std::array<float, 3> lfoHz{};
    struct ChannelState {
        float bend = 0.0f;
        float pressure = 0.0f;
        float slide = 0.0f;
    };
    std::array<ChannelState, 17> channels{}; // MPE member channels, by number
    bool isMemberChannel(int channel) const noexcept {
        return patch.modulation.mpe && channel >= 2 && channel <= 16;
    }
};

} // namespace fmsynth
