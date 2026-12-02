#include "fmsynth/Synth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kSmoothingSeconds = 0.01; // time constant of parameter glides
constexpr float kHeadroom = 0.25f;         // leaves room for chords and several carriers
} // namespace

double Synth::noteToHz(int midiNote) noexcept {
    return 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
}

void Synth::prepare(double newSampleRate) {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    effects.prepare(sampleRate); // the next setPatch() sets its parameters
    sustainDown = false;
    pitchBend = 0.0f;
    configureRate(patch.oversampling);
    outputSilent = true;
    computeTargets();
    frame = target;
    snapNext = true; // the first patch after prepare() applies without a glide
}

void Synth::configureRate(int oversamplingFactor) noexcept {
    oversampler.setFactor(oversamplingFactor);
    const double internalRate = sampleRate * oversampler.getFactor();
    smoothing = static_cast<float>(1.0 - std::exp(-1.0 / (kSmoothingSeconds * internalRate)));
    for (auto& v : voices)
        v.prepare(internalRate); // also silences the voice
}

void Synth::setPatch(const Patch& newPatch) noexcept {
    patch = newPatch;
    patch.maxVoices = std::clamp(patch.maxVoices, 1, kMaxVoices);
    patch.oversampling = std::clamp(patch.oversampling, 1, Oversampler::kMaxFactor);
    if (patch.oversampling != oversampler.getFactor())
        configureRate(patch.oversampling);
    outputSilent = true;
    computeTargets();
    effects.setParams(patch.effects, tempo);
    for (auto& v : voices) {
        if (!v.isActive())
            continue;
        v.setEnvelopes(patch);
        v.updatePitch(patch, bendSemitones());
    }
}

void Synth::computeTargets() noexcept {
    target.carrierMask = 0;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        const auto& op = patch.ops[ui];
        target.levelGain[ui] = levelToGain(op.level);
        const float out = levelToGain(op.out);
        // Equal-power pan.
        const double angle = (std::clamp(op.pan, -1.0f, 1.0f) + 1.0) * std::numbers::pi * 0.25;
        target.outLeft[ui] = out * static_cast<float>(std::cos(angle) * std::numbers::sqrt2);
        target.outRight[ui] = out * static_cast<float>(std::sin(angle) * std::numbers::sqrt2);
        if (op.out > 0.0f)
            target.carrierMask = static_cast<std::uint8_t>(target.carrierMask | (1u << i));
        for (int j = 0; j < kNumOperators; ++j) {
            const auto uj = static_cast<size_t>(j);
            const float amount = std::clamp(patch.matrix[ui][uj], 0.0f, 1.0f);
            target.modulation[ui][uj] = amount * (i == j ? kMaxFeedback : kMaxModulationIndex);
        }
    }
    const auto& drive = patch.drive;
    const auto& filter = patch.filter;
    target.driveEnabled = drive.enabled;
    target.driveType = drive.type;
    target.driveGain = std::pow(10.0f, std::clamp(drive.amount, 0.0f, 1.0f) * kMaxDriveDb / 20.0f);
    target.driveMix = std::clamp(drive.mix, 0.0f, 1.0f);
    target.filterEnabled = filter.enabled;
    target.filterMode = filter.mode;
    target.filterSteep = filter.steep;
    target.cutoffOctaves = std::log2(std::clamp(filter.cutoff, 20.0f, 20000.0f));
    target.resonance = std::clamp(filter.resonance, 0.0f, 1.0f);
    target.outputGain = patch.volume * kHeadroom;

    // Switches apply at once; only the continuous values glide.
    frame.carrierMask = target.carrierMask;
    frame.driveEnabled = target.driveEnabled;
    frame.driveType = target.driveType;
    frame.filterEnabled = target.filterEnabled;
    frame.filterMode = target.filterMode;
    frame.filterSteep = target.filterSteep;
    if (snapNext) {
        frame = target;
        snapNext = false;
    }
}

void Synth::smoothStep() noexcept {
    const float a = smoothing;
    const auto glide = [a](float& value, float goal) {
        const float diff = goal - value;
        value = std::abs(diff) < 1e-6f ? goal : value + a * diff;
    };
    for (size_t i = 0; i < static_cast<size_t>(kNumOperators); ++i) {
        glide(frame.levelGain[i], target.levelGain[i]);
        glide(frame.outLeft[i], target.outLeft[i]);
        glide(frame.outRight[i], target.outRight[i]);
        for (size_t j = 0; j < static_cast<size_t>(kNumOperators); ++j)
            glide(frame.modulation[i][j], target.modulation[i][j]);
    }
    glide(frame.driveGain, target.driveGain);
    glide(frame.driveMix, target.driveMix);
    glide(frame.cutoffOctaves, target.cutoffOctaves);
    glide(frame.resonance, target.resonance);
    glide(frame.outputGain, target.outputGain);
}

Voice& Synth::allocateVoice(int midiNote) noexcept {
    const int limit = patch.maxVoices;

    // The same note still ringing out: reuse its voice, like a real instrument.
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (v.isActive() && v.getNote() == midiNote && !v.isKeyDown())
            return v;
    }
    for (int i = 0; i < limit; ++i)
        if (!voices[static_cast<size_t>(i)].isActive())
            return voices[static_cast<size_t>(i)];

    // Steal: the voice released longest ago, else the quietest one.
    Voice* best = nullptr;
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (v.isKeyDown() || v.isSustained())
            continue;
        if (best == nullptr || v.getReleaseOrder() < best->getReleaseOrder())
            best = &v;
    }
    if (best != nullptr)
        return *best;
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (best == nullptr || v.getLoudness() < best->getLoudness())
            best = &v;
    }
    return *best;
}

void Synth::noteOn(int midiNote, float velocity) noexcept {
    if (velocity <= 0.0f) {
        noteOff(midiNote);
        return;
    }
    Voice& v = allocateVoice(midiNote);
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    v.start(midiNote, std::clamp(velocity, 0.0f, 1.0f), patch, bendSemitones(), ++eventCounter, randomState);
}

void Synth::noteOff(int midiNote) noexcept {
    for (auto& v : voices) {
        if (!v.isActive() || !v.isKeyDown() || v.getNote() != midiNote)
            continue;
        if (sustainDown)
            v.holdForSustain();
        else
            v.release(++eventCounter);
    }
}

void Synth::setSustainPedal(bool down) noexcept {
    if (sustainDown == down)
        return;
    sustainDown = down;
    if (!down)
        for (auto& v : voices)
            if (v.isActive() && v.isSustained())
                v.release(++eventCounter);
}

void Synth::setTempo(double bpm) noexcept {
    if (bpm > 0.0 && bpm != tempo) {
        tempo = bpm;
        effects.setParams(patch.effects, tempo);
    }
}

void Synth::setPitchBend(float amount) noexcept {
    pitchBend = std::clamp(amount, -1.0f, 1.0f);
    for (auto& v : voices)
        if (v.isActive())
            v.updatePitch(patch, bendSemitones());
}

void Synth::allNotesOff() noexcept {
    sustainDown = false;
    for (auto& v : voices)
        if (v.isActive())
            v.release(++eventCounter);
}

void Synth::allSoundOff() noexcept {
    sustainDown = false;
    effects.reset();
    for (auto& v : voices)
        v.kill();
}

void Synth::renderInternal(float* left, float* right, int numSamples) noexcept {
    for (int n = 0; n < numSamples; ++n) {
        smoothStep();
        float l = 0.0f;
        float r = 0.0f;
        for (auto& v : voices)
            v.render(frame, l, r);
        left[n] = l;
        right[n] = r;
    }
}

void Synth::process(float* left, float* right, int numSamples) noexcept {
    const int factor = oversampler.getFactor();
    for (int pos = 0; pos < numSamples; pos += kChunk) {
        const int chunk = std::min(kChunk, numSamples - pos);
        if (outputSilent && getActiveVoiceCount() == 0) {
            // Nothing playing and the filters have rung out: skip the work and
            // output true zeros instead of an endless denormal tail.
            std::fill(left + pos, left + pos + chunk, 0.0f);
            std::fill(right + pos, right + pos + chunk, 0.0f);
            continue;
        }
        renderInternal(bufferLeft.data(), bufferRight.data(), chunk * factor);
        oversampler.downsample(bufferLeft.data(), bufferRight.data(), left + pos, right + pos, chunk);

        float peak = 0.0f;
        for (int i = pos; i < pos + chunk; ++i)
            peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
        outputSilent = peak < 1e-7f;
        if (outputSilent && getActiveVoiceCount() == 0)
            oversampler.reset();
    }
    effects.process(left, right, numSamples);
}

int Synth::getActiveVoiceCount() const noexcept {
    int count = 0;
    for (const auto& v : voices)
        count += v.isActive() ? 1 : 0;
    return count;
}

bool Synth::isNoteSounding(int midiNote) const noexcept {
    for (const auto& v : voices)
        if (v.isActive() && v.getNote() == midiNote)
            return true;
    return false;
}

} // namespace fmsynth
