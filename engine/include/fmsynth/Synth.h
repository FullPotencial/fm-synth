#pragma once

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

    void prepare(double sampleRate) noexcept;

    // Copies the patch. Levels, Out, pan and matrix cells glide to their new
    // values over a few milliseconds; pitch, waveforms and envelope shapes
    // apply straight away.
    void setPatch(const Patch& patch) noexcept;
    const Patch& getPatch() const noexcept { return patch; }

    void noteOn(int midiNote, float velocity) noexcept;
    void noteOff(int midiNote) noexcept;
    void setSustainPedal(bool down) noexcept;
    // -1..1, scaled by the patch's pitch bend range.
    void setPitchBend(float amount) noexcept;
    void allNotesOff() noexcept; // release everything
    void allSoundOff() noexcept; // silence everything now

    // Overwrites numSamples samples of left and right.
    void process(float* left, float* right, int numSamples) noexcept;

    int getActiveVoiceCount() const noexcept;
    bool isNoteSounding(int midiNote) const noexcept;

    static double noteToHz(int midiNote) noexcept;

private:
    Voice& allocateVoice(int midiNote) noexcept;
    void computeTargets() noexcept;
    void smoothStep() noexcept;
    double bendSemitones() const noexcept { return pitchBend * patch.pitchBendRange; }

    std::array<Voice, kMaxVoices> voices{};
    Patch patch{};
    VoiceFrame target{};
    VoiceFrame frame{}; // smoothed, what the voices see
    double sampleRate = 48000.0;
    float smoothing = 0.01f;
    bool snapNext = true;
    bool sustainDown = false;
    float pitchBend = 0.0f;
    std::uint64_t eventCounter = 0;
    std::uint32_t randomState = 0x12345678u;
};

} // namespace fmsynth
