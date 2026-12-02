#pragma once

#include "fmsynth/Envelope.h"
#include "fmsynth/Operator.h"

namespace fmsynth {

// Milestone 1 engine: one monophonic voice, two operators
// (modulator -> carrier), last-note priority. Enough to hear FM and to
// prove the plugin, tools and tests are wired up. The full 6-operator,
// polyphonic engine replaces this in milestone 2 of the spec.
class Engine {
public:
    void prepare(double sampleRate) noexcept;

    void noteOn(int midiNote, float velocity) noexcept;
    void noteOff(int midiNote) noexcept;
    void allNotesOff() noexcept;

    // Modulator frequency = carrier frequency * ratio.
    void setModulatorRatio(double ratio) noexcept;
    // Peak phase deviation of the carrier, in radians.
    void setModulationIndex(float index) noexcept;

    // Adds nothing: overwrites `numSamples` mono samples in `output`.
    void process(float* output, int numSamples) noexcept;

    static double noteToHz(int midiNote) noexcept;

private:
    void updateFrequencies() noexcept;

    Operator carrier;
    Operator modulator;
    Envelope ampEnvelope;
    double modulatorRatio = 1.0;
    float modulationIndex = 2.0f;
    float velocityGain = 1.0f;
    int currentNote = -1;
};

} // namespace fmsynth
