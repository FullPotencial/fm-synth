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
    channels.fill({});
    target.modWheel = target.aftertouch = target.slide = target.pitchBend = 0.0f;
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
    for (auto& l : lfos) {
        l.setSampleRate(static_cast<float>(internalRate));
        l.start(true, 0.0f, 0x9e3779b9u);
    }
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

    // Modulation. Only the macros glide (like knobs); the rest is settings.
    const auto& m = patch.modulation;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        target.pan[ui] = std::clamp(patch.ops[ui].pan, -1.0f, 1.0f);
        target.outGain[ui] = levelToGain(patch.ops[ui].out);
    }
    target.driveAmount = std::clamp(drive.amount, 0.0f, 1.0f);
    target.numSlots = 0;
    for (const auto& slot : m.slots) {
        const bool used = slot.source != ModSource::None && slot.dest != ModDest::None &&
                          slot.amount != 0.0f && static_cast<int>(slot.source) < kNumModSources &&
                          static_cast<int>(slot.dest) < kNumModDests && static_cast<int>(slot.via) < kNumModSources;
        if (used)
            target.slots[static_cast<size_t>(target.numSlots++)] = slot;
    }
    for (size_t k = 0; k < 3; ++k)
        lfoHz[k] = lfoRateHz(m.lfos[k], tempo);
    target.lfoParams = {m.lfos[0], m.lfos[1]};
    target.lfoHz = {lfoHz[0], lfoHz[1]};
    for (size_t k = 0; k < 4; ++k)
        target.macros[k] = std::clamp(m.macros[k], 0.0f, 1.0f);
    target.mpe = m.mpe;
    target.mpeBendRange = m.mpeBendRange;

    // Switches apply at once; only the continuous values glide.
    frame.carrierMask = target.carrierMask;
    frame.driveEnabled = target.driveEnabled;
    frame.driveType = target.driveType;
    frame.filterEnabled = target.filterEnabled;
    frame.filterMode = target.filterMode;
    frame.filterSteep = target.filterSteep;
    frame.pan = target.pan;
    frame.outGain = target.outGain;
    frame.driveAmount = target.driveAmount;
    frame.slots = target.slots;
    frame.numSlots = target.numSlots;
    frame.lfoParams = target.lfoParams;
    frame.lfoHz = target.lfoHz;
    frame.mpe = target.mpe;
    frame.mpeBendRange = target.mpeBendRange;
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
    for (size_t k = 0; k < 4; ++k)
        glide(frame.macros[k], target.macros[k]);
    glide(frame.modWheel, target.modWheel);
    glide(frame.aftertouch, target.aftertouch);
    glide(frame.slide, target.slide);
    glide(frame.pitchBend, target.pitchBend);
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

void Synth::noteOn(int midiNote, float velocity, int channel) noexcept {
    if (velocity <= 0.0f) {
        noteOff(midiNote, channel);
        return;
    }
    channel = std::clamp(channel, 1, 16);
    NoteContext context;
    context.channel = channel;
    context.lfoPhase = {lfos[0].getPhase(), lfos[1].getPhase()};
    if (isMemberChannel(channel)) {
        const auto& c = channels[static_cast<size_t>(channel)];
        context.mpeBend = c.bend;
        context.mpePressure = c.pressure;
        context.mpeSlide = c.slide;
    }
    Voice& v = allocateVoice(midiNote);
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    v.start(midiNote, std::clamp(velocity, 0.0f, 1.0f), patch, bendSemitones(), ++eventCounter, randomState,
            context);
}

void Synth::noteOff(int midiNote, int channel) noexcept {
    const bool matchChannel = channel != 0 && patch.modulation.mpe;
    for (auto& v : voices) {
        if (!v.isActive() || !v.isKeyDown() || v.getNote() != midiNote)
            continue;
        if (matchChannel && v.getChannel() != channel)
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
        for (size_t k = 0; k < 3; ++k)
            lfoHz[k] = lfoRateHz(patch.modulation.lfos[k], tempo);
        target.lfoHz = frame.lfoHz = {lfoHz[0], lfoHz[1]};
    }
}

void Synth::setPitchBend(float amount, int channel) noexcept {
    amount = std::clamp(amount, -1.0f, 1.0f);
    if (isMemberChannel(channel)) {
        channels[static_cast<size_t>(channel)].bend = amount;
        for (auto& v : voices)
            if (v.isActive() && v.getChannel() == channel)
                v.setMpeBend(amount);
        return;
    }
    pitchBend = amount;
    target.pitchBend = amount;
    for (auto& v : voices)
        if (v.isActive())
            v.updatePitch(patch, bendSemitones());
}

void Synth::setModWheel(float amount) noexcept {
    target.modWheel = std::clamp(amount, 0.0f, 1.0f);
}

void Synth::setChannelPressure(float amount, int channel) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (isMemberChannel(channel)) {
        channels[static_cast<size_t>(channel)].pressure = amount;
        for (auto& v : voices)
            if (v.isActive() && v.getChannel() == channel)
                v.setPressure(amount);
        return;
    }
    target.aftertouch = amount;
}

void Synth::setPolyPressure(int midiNote, float amount) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    for (auto& v : voices)
        if (v.isActive() && v.getNote() == midiNote)
            v.setPressure(amount);
}

void Synth::setSlide(float amount, int channel) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (isMemberChannel(channel)) {
        channels[static_cast<size_t>(channel)].slide = amount;
        for (auto& v : voices)
            if (v.isActive() && v.getChannel() == channel)
                v.setSlide(amount);
        return;
    }
    target.slide = amount;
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
    const auto& lp = patch.modulation.lfos;
    const bool freeRun1 = !lp[0].retrigger;
    const bool freeRun2 = !lp[1].retrigger;
    const bool runGlobal = frame.numSlots > 0;
    for (int n = 0; n < numSamples; ++n) {
        smoothStep();
        if (freeRun1)
            lfos[0].process(lp[0], lfoHz[0]);
        if (freeRun2)
            lfos[1].process(lp[1], lfoHz[1]);
        if (runGlobal)
            frame.lfo3 = lfos[2].process(lp[2], lfoHz[2]);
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
