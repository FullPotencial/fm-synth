#include "fmsynth/Synth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kSmoothingSeconds = 0.01; // time constant of parameter glides
constexpr float kHeadroom = 0.5f;          // -6 dB: leaves room for chords and several carriers
} // namespace

double Synth::noteToHz(int midiNote) noexcept {
    return 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
}

void Synth::prepare(double newSampleRate) {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    effects.prepare(sampleRate); // the next setPatch() sets its parameters
    for (auto& v : voices)
        v.allocate(sampleRate * Oversampler::kMaxFactor);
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
    const VoiceMode oldMode = patch.voiceMode;
    patch = newPatch;
    patch.maxVoices = std::clamp(patch.maxVoices, 1, kMaxVoices);
    patch.oversampling = std::clamp(patch.oversampling, 1, Oversampler::kMaxFactor);
    patch.unisonVoices = std::clamp(patch.unisonVoices, 1, kMaxUnison);
    if (patch.voiceMode != oldMode) {
        // Switching between poly and mono: let what sounds ring out, start clean.
        for (auto& v : voices)
            if (v.isActive() && v.isKeyDown())
                v.release(++eventCounter);
        numHeld = 0;
        monoNote = -1;
    }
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
    target.anySync = false;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        const auto& op = patch.ops[ui];
        target.warpMode[ui] = op.warp;
        target.warpSource[ui] = static_cast<std::uint8_t>(std::clamp(op.warpSource, 0, kNumOperators - 1));
        target.warpAmount[ui] = std::clamp(op.warpAmount, 0.0f, 1.0f);
        target.anySync = target.anySync || op.warp == WarpMode::Sync;
    }
    const auto& drive = patch.drive;
    const auto& filter = patch.filter;
    target.driveEnabled = drive.enabled;
    target.drivePostFilter = drive.postFilter;
    target.driveType = drive.type;
    target.driveGain = std::pow(10.0f, std::clamp(drive.amount, 0.0f, 1.0f) * kMaxDriveDb / 20.0f);
    target.driveMix = std::clamp(drive.mix, 0.0f, 1.0f);
    target.filterEnabled = filter.enabled;
    target.filterMode = filter.mode;
    target.filterSteep = filter.steep;
    target.filterType = filter.type;
    target.filterFm = std::clamp(filter.fmAmount, 0.0f, 1.0f);
    target.filterFmSource = static_cast<std::uint8_t>(std::clamp(filter.fmSource, 0, kNumOperators - 1));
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
    frame.warpMode = target.warpMode;
    frame.warpSource = target.warpSource;
    frame.anySync = target.anySync;
    frame.driveEnabled = target.driveEnabled;
    frame.drivePostFilter = target.drivePostFilter;
    frame.driveType = target.driveType;
    frame.filterEnabled = target.filterEnabled;
    frame.filterMode = target.filterMode;
    frame.filterSteep = target.filterSteep;
    frame.filterType = target.filterType;
    frame.filterFmSource = target.filterFmSource;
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
        glide(frame.warpAmount[i], target.warpAmount[i]);
    }
    glide(frame.driveGain, target.driveGain);
    glide(frame.driveMix, target.driveMix);
    glide(frame.cutoffOctaves, target.cutoffOctaves);
    glide(frame.resonance, target.resonance);
    glide(frame.filterFm, target.filterFm);
    glide(frame.outputGain, target.outputGain);
    for (size_t k = 0; k < 4; ++k)
        glide(frame.macros[k], target.macros[k]);
    glide(frame.modWheel, target.modWheel);
    glide(frame.aftertouch, target.aftertouch);
    glide(frame.slide, target.slide);
    glide(frame.pitchBend, target.pitchBend);
}

Voice& Synth::allocateVoice(int midiNote, std::uint64_t order) noexcept {
    const int limit = patch.maxVoices;
    // Voices already started for this note-on (unison) are never taken back.
    const auto taken = [order](const Voice& v) { return v.isActive() && v.getStartOrder() == order; };

    // The same note still ringing out: reuse its voice, like a real instrument.
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (v.isActive() && v.getNote() == midiNote && !v.isKeyDown() && !taken(v))
            return v;
    }
    for (int i = 0; i < limit; ++i)
        if (!voices[static_cast<size_t>(i)].isActive())
            return voices[static_cast<size_t>(i)];

    // Steal: the voice released longest ago, else the quietest one.
    Voice* best = nullptr;
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (v.isKeyDown() || v.isSustained() || taken(v))
            continue;
        if (best == nullptr || v.getReleaseOrder() < best->getReleaseOrder())
            best = &v;
    }
    if (best != nullptr)
        return *best;
    for (int i = 0; i < limit; ++i) {
        auto& v = voices[static_cast<size_t>(i)];
        if (taken(v))
            continue;
        if (best == nullptr || v.getLoudness() < best->getLoudness())
            best = &v;
    }
    return best != nullptr ? *best : voices[0];
}

std::uint32_t Synth::nextSeed() noexcept {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState;
}

NoteContext Synth::makeContext(int channel) const noexcept {
    NoteContext context;
    context.channel = channel;
    context.lfoPhase = {lfos[0].getPhase(), lfos[1].getPhase()};
    if (isMemberChannel(channel)) {
        const auto& c = channels[static_cast<size_t>(channel)];
        context.mpeBend = c.bend;
        context.mpePressure = c.pressure;
        context.mpeSlide = c.slide;
    }
    return context;
}

void Synth::unisonPosition(int index, int count, NoteContext& context) const noexcept {
    if (count <= 1)
        return;
    // Spread evenly from -1 to 1; alternate sides so that the pan and the
    // detune are not locked together (sharp voices are not all on the right).
    const float t = -1.0f + 2.0f * static_cast<float>(index) / static_cast<float>(count - 1);
    context.detuneSemitones = t * std::clamp(patch.unisonDetune, 0.0f, 100.0f) / 100.0f;
    const float side = (index % 2 == 0) ? 1.0f : -1.0f;
    context.pan = side * std::abs(t) * std::clamp(patch.unisonSpread, 0.0f, 1.0f);
    context.gain = 1.0f / std::sqrt(static_cast<float>(count));
}

void Synth::noteOn(int midiNote, float velocity, int channel) noexcept {
    if (velocity <= 0.0f) {
        noteOff(midiNote, channel);
        return;
    }
    channel = std::clamp(channel, 1, 16);
    velocity = std::clamp(velocity, 0.0f, 1.0f);
    if (isMono()) {
        monoNoteOn(midiNote, velocity, channel);
        return;
    }
    const int count = std::min(patch.unisonVoices, patch.maxVoices);
    const std::uint64_t order = ++eventCounter;
    for (int k = 0; k < count; ++k) {
        NoteContext context = makeContext(channel);
        unisonPosition(k, count, context);
        Voice& v = allocateVoice(midiNote, order);
        v.start(midiNote, velocity, patch, bendSemitones(), order, nextSeed(), context);
    }
}

void Synth::startMono(int midiNote, float velocity, int channel, bool glide) noexcept {
    const int count = patch.unisonVoices;
    const std::uint64_t order = ++eventCounter;
    // Where the stack sounds now, for the glide.
    float fromPitch = -1.0f;
    if (glide && voices[0].isActive())
        fromPitch = voices[0].getCurrentPitch();
    for (int k = 0; k < count; ++k) {
        NoteContext context = makeContext(channel);
        unisonPosition(k, count, context);
        if (fromPitch >= 0.0f) {
            context.glideFromSemitones = fromPitch - static_cast<float>(midiNote);
            context.glideTime = patch.glideTime;
        }
        voices[static_cast<size_t>(k)].start(midiNote, velocity, patch, bendSemitones(), order, nextSeed(), context);
    }
    // Unison got smaller since the last note: let the extra voices go.
    for (int k = count; k < monoUnison; ++k)
        voices[static_cast<size_t>(k)].release(++eventCounter);
    monoUnison = count;
    monoNote = midiNote;
}

void Synth::monoNoteOn(int midiNote, float velocity, int channel) noexcept {
    const bool overlap = numHeld > 0 && monoNote >= 0;
    // Remember the key (once), dropping the oldest when the list is full.
    for (int i = 0; i < numHeld; ++i)
        if (held[static_cast<size_t>(i)].note == midiNote) {
            std::move(held.begin() + i + 1, held.begin() + numHeld, held.begin() + i);
            --numHeld;
            break;
        }
    if (numHeld == kMaxHeld) {
        std::move(held.begin() + 1, held.end(), held.begin());
        --numHeld;
    }
    held[static_cast<size_t>(numHeld++)] = {midiNote, velocity, channel};

    if (overlap && patch.voiceMode == VoiceMode::Legato && voices[0].isActive() &&
        patch.unisonVoices == monoUnison) {
        for (int k = 0; k < monoUnison; ++k)
            voices[static_cast<size_t>(k)].legatoTo(midiNote, patch, bendSemitones(), patch.glideTime);
        monoNote = midiNote;
        return;
    }
    startMono(midiNote, velocity, channel, overlap);
}

void Synth::monoNoteOff(int midiNote, int channel) noexcept {
    (void)channel;
    bool found = false;
    for (int i = 0; i < numHeld; ++i)
        if (held[static_cast<size_t>(i)].note == midiNote) {
            std::move(held.begin() + i + 1, held.begin() + numHeld, held.begin() + i);
            --numHeld;
            found = true;
            break;
        }
    if (!found || midiNote != monoNote)
        return; // a key that is not sounding
    if (numHeld > 0) {
        // Fall back to the newest key still held, gliding there.
        const HeldNote back = held[static_cast<size_t>(numHeld - 1)];
        if (patch.voiceMode == VoiceMode::Legato && voices[0].isActive()) {
            for (int k = 0; k < monoUnison; ++k)
                voices[static_cast<size_t>(k)].legatoTo(back.note, patch, bendSemitones(), patch.glideTime);
            monoNote = back.note;
        } else {
            startMono(back.note, back.velocity, back.channel, true);
        }
        return;
    }
    for (int k = 0; k < monoUnison; ++k) {
        auto& v = voices[static_cast<size_t>(k)];
        if (!v.isActive() || !v.isKeyDown())
            continue;
        if (sustainDown)
            v.holdForSustain();
        else
            v.release(++eventCounter);
    }
}

void Synth::noteOff(int midiNote, int channel) noexcept {
    if (isMono()) {
        monoNoteOff(midiNote, channel);
        return;
    }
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
    numHeld = 0;
    for (auto& v : voices)
        if (v.isActive())
            v.release(++eventCounter);
}

void Synth::allSoundOff() noexcept {
    sustainDown = false;
    numHeld = 0;
    monoNote = -1;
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
