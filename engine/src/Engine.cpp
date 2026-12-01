#include "fmsynth/Engine.h"

#include <cmath>

namespace fmsynth {

namespace {
constexpr float kOutputGain = 0.25f; // headroom
}

void Engine::prepare(double sampleRate) noexcept {
    carrier.setSampleRate(sampleRate);
    modulator.setSampleRate(sampleRate);
    ampEnvelope.setSampleRate(sampleRate);
    ampEnvelope.reset();
    currentNote = -1;
}

double Engine::noteToHz(int midiNote) noexcept {
    return 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
}

void Engine::noteOn(int midiNote, float velocity) noexcept {
    const bool retrigger = !ampEnvelope.isActive();
    currentNote = midiNote;
    velocityGain = velocity;
    updateFrequencies();
    if (retrigger) {
        carrier.reset();
        modulator.reset();
    }
    ampEnvelope.gateOn();
}

void Engine::noteOff(int midiNote) noexcept {
    if (midiNote == currentNote)
        ampEnvelope.gateOff();
}

void Engine::allNotesOff() noexcept { ampEnvelope.gateOff(); }

void Engine::setModulatorRatio(double ratio) noexcept {
    modulatorRatio = ratio;
    updateFrequencies();
}

void Engine::setModulationIndex(float index) noexcept { modulationIndex = index; }

void Engine::updateFrequencies() noexcept {
    if (currentNote < 0)
        return;
    const double hz = noteToHz(currentNote);
    carrier.setFrequency(hz);
    modulator.setFrequency(hz * modulatorRatio);
}

void Engine::process(float* output, int numSamples) noexcept {
    for (int i = 0; i < numSamples; ++i) {
        if (!ampEnvelope.isActive()) {
            output[i] = 0.0f;
            continue;
        }
        const float env = ampEnvelope.process();
        const float mod = modulator.process(0.0f) * modulationIndex;
        output[i] = carrier.process(mod) * env * velocityGain * kOutputGain;
    }
}

} // namespace fmsynth
