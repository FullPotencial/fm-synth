#include "fmsynth/Voice.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kDcCutoffHz = 10.0;
// Below this a voice counts as silent once its carrier envelopes are idle.
constexpr float kSilence = 1e-5f;
constexpr double kDeclickSeconds = 0.002;
constexpr int kControlInterval = 32; // samples between pitch updates

double noteHz(int midiNote, double bendSemitones) {
    return 440.0 * std::pow(2.0, (midiNote - 69 + bendSemitones) / 12.0);
}

std::uint32_t nextRandom(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
} // namespace

void Voice::prepare(double newSampleRate) noexcept {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    for (auto& op : ops)
        op.setSampleRate(sampleRate);
    for (auto& env : envelopes)
        env.setSampleRate(sampleRate);
    filterEnvelope.setSampleRate(sampleRate);
    for (auto& e : modEnvelopes)
        e.setSampleRate(sampleRate);
    for (auto& l : lfos)
        l.setSampleRate(static_cast<float>(sampleRate));
    internalRate = static_cast<float>(sampleRate);
    dcCoeff = static_cast<float>(1.0 - 2.0 * std::numbers::pi * kDcCutoffHz / sampleRate);
    declickCoeff = static_cast<float>(std::exp(-1.0 / (kDeclickSeconds * sampleRate)));
    kill();
}

void Voice::setEnvelopes(const Patch& patch) noexcept {
    for (int i = 0; i < kNumOperators; ++i)
        envelopes[static_cast<size_t>(i)].setShape(patch.ops[static_cast<size_t>(i)].envelope);
    filterEnvelope.setShape(patch.filter.envelope);
    for (size_t i = 0; i < modEnvelopes.size(); ++i)
        modEnvelopes[i].setShape(patch.modulation.envelopes[i]);
    filterEnvOctaves = std::clamp(patch.filter.envelopeAmount, -1.0f, 1.0f) * kFilterEnvelopeOctaves;
}

void Voice::updatePitch(const Patch& patch, double pitchBendSemitones) noexcept {
    if (note < 0)
        return;
    const double base = noteHz(note, pitchBendSemitones);
    for (int i = 0; i < kNumOperators; ++i) {
        const auto& p = patch.ops[static_cast<size_t>(i)];
        double hz = p.fixed ? static_cast<double>(p.fixedHz)
                            : base * p.coarse * (1.0 + static_cast<double>(p.fine)) *
                                  std::exp2(p.octave + p.semitone / 12.0);
        hz = hz * std::pow(2.0, p.detuneCents / 1200.0) + p.detuneHz;
        baseHz[static_cast<size_t>(i)] = hz;
        ops[static_cast<size_t>(i)].setFrequency(hz * std::exp2(appliedPitchSemitones / 12.0f) *
                                                 appliedRatio[static_cast<size_t>(i)] *
                                                 syncRatio[static_cast<size_t>(i)]);
        ops[static_cast<size_t>(i)].setWaveform(p.waveform);
    }
}

void Voice::start(int midiNote, float velocity, const Patch& patch, double pitchBendSemitones,
                  std::uint64_t order, std::uint32_t randomSeed, const NoteContext& context) noexcept {
    const bool wasActive = active;
    pendingDeclick = wasActive;
    unisonSemitones = context.detuneSemitones;
    {
        const float pan = std::clamp(context.pan, -1.0f, 1.0f);
        const float angle = (pan + 1.0f) * std::numbers::pi_v<float> * 0.25f;
        panLeft = context.gain * std::cos(angle) * std::numbers::sqrt2_v<float>;
        panRight = context.gain * std::sin(angle) * std::numbers::sqrt2_v<float>;
    }
    setGlide(context.glideFromSemitones, context.glideTime);
    // Modulation state for the new note; pitch modulation restarts neutral
    // (apart from the unison offset and glide).
    appliedPitchSemitones = unisonSemitones + glideOffset;
    appliedRatio.fill(1.0f);
    mod.fill(0.0f);
    hasMod = false;
    controlCounter = 0;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto& op = patch.ops[static_cast<size_t>(i)];
        syncRatio[static_cast<size_t>(i)] =
            op.warp == WarpMode::Sync ? std::exp2(4.0f * std::clamp(op.warpAmount, 0.0f, 1.0f)) : 1.0f;
    }
    wrappedNow.fill(false);
    wrappedPrev.fill(false);
    channel = context.channel;
    mpeBend = context.mpeBend;
    pressure = context.mpePressure;
    slide = context.mpeSlide;
    mpeMode = patch.modulation.mpe;
    mpeBendRange = patch.modulation.mpeBendRange;
    velocityValue = velocity;
    note = midiNote;
    keyDown = true;
    sustained = false;
    active = true;
    startOrder = order;
    random = randomSeed != 0 ? randomSeed : 1u;

    const float sens = patch.velocitySensitivity;
    velocityGain = 1.0f - sens + sens * velocity * velocity;

    setEnvelopes(patch);
    updatePitch(patch, pitchBendSemitones);
    for (int i = 0; i < kNumOperators; ++i) {
        const auto& p = patch.ops[static_cast<size_t>(i)];
        auto& op = ops[static_cast<size_t>(i)];
        const float db = keyScalingDb(p, midiNote) + velocityLevelDb(p, velocity);
        noteGain[static_cast<size_t>(i)] = std::pow(10.0f, db / 20.0f);
        envelopes[static_cast<size_t>(i)].setTimeScale(rateScalingFactor(p, midiNote),
                                                       velocityAttackFactor(p, velocity));
        op.setNoiseSeed(nextRandom(random));
        switch (p.phaseMode) {
        case PhaseMode::KeySync:
            op.reset(p.phase);
            break;
        case PhaseMode::Random:
            op.reset(static_cast<double>(nextRandom(random)) / 4294967296.0);
            break;
        case PhaseMode::Free:
            break;
        }
        // Envelopes restart from their current level, so a stolen or
        // retriggered voice glides instead of jumping to zero.
        envelopes[static_cast<size_t>(i)].gateOn();
    }
    filterKeyOctaves = std::clamp(patch.filter.keyTrack, 0.0f, 1.0f) * static_cast<float>(midiNote - 60) / 12.0f;
    filterEnvelope.gateOn();
    for (auto& e : modEnvelopes)
        e.gateOn();
    randomValue = static_cast<float>(nextRandom(random)) / 2147483648.0f - 1.0f;
    for (size_t k = 0; k < lfos.size(); ++k) {
        const auto& lp = patch.modulation.lfos[k];
        lfos[k].start(true, lp.retrigger ? 0.0f : context.lfoPhase[k], nextRandom(random));
    }
    if (mpeMode && mpeBend != 0.0f)
        applyPitchModulation();
    if (!wasActive) {
        for (auto& f : filterLeft)
            f.reset();
        for (auto& f : filterRight)
            f.reset();
        current.fill(0.0f);
        previous.fill(0.0f);
        previous2.fill(0.0f);
        dcInL = dcOutL = dcInR = dcOutR = 0.0f;
        lastOutL = lastOutR = declickL = declickR = 0.0f;
        pendingDeclick = false;
    }
}

void Voice::setGlide(float fromSemitones, float seconds) noexcept {
    if (seconds <= 0.0f || fromSemitones == 0.0f) {
        glideOffset = 0.0f;
        glideCoeff = 0.0f;
        return;
    }
    glideOffset = fromSemitones;
    // Exponential approach, ~99% of the way in `seconds` (like a 303 slide:
    // fast at first, settling into the note).
    glideCoeff = static_cast<float>(std::exp(-4.6 * kControlInterval / (static_cast<double>(seconds) * sampleRate)));
}

void Voice::legatoTo(int midiNote, const Patch& patch, double pitchBendSemitones, float glideTime) noexcept {
    if (!active || note < 0)
        return;
    const float from = getCurrentPitch() - static_cast<float>(midiNote);
    note = midiNote;
    keyDown = true;
    sustained = false;
    setGlide(from, glideTime);
    filterKeyOctaves = std::clamp(patch.filter.keyTrack, 0.0f, 1.0f) * static_cast<float>(midiNote - 60) / 12.0f;
    updatePitch(patch, pitchBendSemitones);
    applyPitchModulation();
}

void Voice::release(std::uint64_t order) noexcept {
    if (!keyDown && !sustained)
        return;
    keyDown = false;
    sustained = false;
    releaseOrder = order;
    for (auto& env : envelopes)
        env.gateOff();
    filterEnvelope.gateOff();
    for (auto& e : modEnvelopes)
        e.gateOff();
}

void Voice::holdForSustain() noexcept {
    if (keyDown) {
        keyDown = false;
        sustained = true;
    }
}

void Voice::kill() noexcept {
    for (auto& env : envelopes)
        env.reset();
    filterEnvelope.reset();
    for (auto& e : modEnvelopes)
        e.reset();
    active = false;
    keyDown = false;
    sustained = false;
    note = -1;
    loudness = 0.0f;
    glideOffset = 0.0f;
    pendingDeclick = false;
    declickL = declickR = lastOutL = lastOutR = 0.0f;
}

void Voice::computeModulation(const VoiceFrame& frame) noexcept {
    std::array<float, kNumModSources> src{};
    src[static_cast<size_t>(ModSource::Lfo1)] = lfos[0].process(frame.lfoParams[0], frame.lfoHz[0]);
    src[static_cast<size_t>(ModSource::Lfo2)] = lfos[1].process(frame.lfoParams[1], frame.lfoHz[1]);
    src[static_cast<size_t>(ModSource::Lfo3)] = frame.lfo3;
    src[static_cast<size_t>(ModSource::ModEnv1)] = modEnvelopes[0].process();
    src[static_cast<size_t>(ModSource::ModEnv2)] = modEnvelopes[1].process();
    for (size_t m = 0; m < 4; ++m)
        src[static_cast<size_t>(ModSource::Macro1) + m] = frame.macros[m];
    src[static_cast<size_t>(ModSource::Velocity)] = velocityValue;
    src[static_cast<size_t>(ModSource::KeyTrack)] = std::clamp(static_cast<float>(note - 60) / 60.0f, -1.0f, 1.0f);
    src[static_cast<size_t>(ModSource::ModWheel)] = frame.modWheel;
    src[static_cast<size_t>(ModSource::Aftertouch)] = std::max(frame.aftertouch, pressure);
    src[static_cast<size_t>(ModSource::PitchBend)] = mpeMode ? mpeBend : frame.pitchBend;
    src[static_cast<size_t>(ModSource::Slide)] = mpeMode ? slide : frame.slide;
    src[static_cast<size_t>(ModSource::Random)] = randomValue;

    mod.fill(0.0f);
    for (int k = 0; k < frame.numSlots; ++k) {
        const ModSlot& slot = frame.slots[static_cast<size_t>(k)];
        float v = src[static_cast<size_t>(slot.source)] * slot.amount;
        if (slot.via != ModSource::None)
            v *= src[static_cast<size_t>(slot.via)];
        mod[static_cast<size_t>(slot.dest)] += v;
    }
    hasMod = true;
}

void Voice::applyPitchModulation() noexcept {
    float semis = mod[static_cast<size_t>(ModDest::Pitch)] * kModPitchSemitones + unisonSemitones + glideOffset;
    if (mpeMode)
        semis += mpeBend * mpeBendRange;
    bool changed = semis != appliedPitchSemitones;
    appliedPitchSemitones = semis;
    for (int i = 0; i < kNumOperators; ++i) {
        const float ratio = std::max(0.0f, 1.0f + mod[static_cast<size_t>(opRatioDest(i))]);
        changed = changed || ratio != appliedRatio[static_cast<size_t>(i)];
        appliedRatio[static_cast<size_t>(i)] = ratio;
    }
    if (!changed)
        return;
    const double pitchMult = std::exp2(static_cast<double>(semis) / 12.0);
    for (size_t i = 0; i < ops.size(); ++i)
        ops[i].setFrequency(baseHz[i] * pitchMult * appliedRatio[i] * syncRatio[i]);
}

void Voice::updateSyncRatios(const VoiceFrame& frame) noexcept {
    bool changed = false;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        float ratio = 1.0f;
        if (frame.warpMode[ui] == WarpMode::Sync) {
            const float m = hasMod ? mod[static_cast<size_t>(warpAmountDest(i))] : 0.0f;
            ratio = std::exp2(4.0f * std::clamp(frame.warpAmount[ui] + m, 0.0f, 1.0f));
        }
        changed = changed || ratio != syncRatio[ui];
        syncRatio[ui] = ratio;
    }
    if (changed) {
        const double pitchMult = std::exp2(static_cast<double>(appliedPitchSemitones) / 12.0);
        for (size_t i = 0; i < ops.size(); ++i)
            ops[i].setFrequency(baseHz[i] * pitchMult * appliedRatio[i] * syncRatio[i]);
    }
}

void Voice::render(const VoiceFrame& frame, float& left, float& right) noexcept {
    if (!active)
        return;

    // Modulation: sources every sample; pitch and ratio every 32 samples,
    // which is far below what the ear can hear as steps.
    if (frame.numSlots > 0)
        computeModulation(frame);
    else if (hasMod) {
        mod.fill(0.0f);
        hasMod = false;
    }
    if (++controlCounter >= kControlInterval) {
        controlCounter = 0;
        if (glideOffset != 0.0f) {
            glideOffset *= glideCoeff;
            if (std::abs(glideOffset) < 1e-3f)
                glideOffset = 0.0f;
        }
        if (hasMod || mpeMode || appliedPitchSemitones != 0.0f || glideOffset != 0.0f)
            applyPitchModulation();
        if (frame.anySync)
            updateSyncRatios(frame);
    }

    // Operators run from 6 down to 1. An operator that is modulated by one
    // that already ran this sample hears its current output; otherwise
    // (feedback loops, or "upward" routings) it hears the previous sample.
    for (int i = kNumOperators - 1; i >= 0; --i) {
        const auto ui = static_cast<size_t>(i);
        const auto& row = frame.modulation[ui];
        float pm = 0.0f;
        for (int j = 0; j < kNumOperators; ++j) {
            const auto uj = static_cast<size_t>(j);
            float amount = row[uj];
            if (hasMod) {
                const float m = mod[static_cast<size_t>(matrixDest(i, j))];
                if (m != 0.0f) {
                    const float scale = i == j ? kMaxFeedback : kMaxModulationIndex;
                    amount = std::clamp(amount + m * scale, 0.0f, scale);
                }
            }
            if (amount == 0.0f)
                continue;
            if (j == i)
                pm += amount * 0.5f * (previous[ui] + previous2[ui]); // DX7-style averaged feedback
            else
                pm += amount * (j > i ? current[uj] : previous[uj]);
        }
        // Warp from the source operator (Serum-style FM / Sync / Ring).
        const WarpMode warp = frame.warpMode[ui];
        float warpAmount = 0.0f;
        int src = 0;
        float srcOut = 0.0f;
        if (warp != WarpMode::Off) {
            src = frame.warpSource[ui];
            const auto us = static_cast<size_t>(src);
            warpAmount = frame.warpAmount[ui];
            if (hasMod)
                warpAmount = std::clamp(warpAmount + mod[static_cast<size_t>(warpAmountDest(i))], 0.0f, 1.0f);
            srcOut = src > i ? current[us] : previous[us];
            if (warp == WarpMode::FM && warpAmount > 0.0f) {
                if (src == i)
                    pm += warpAmount * kMaxFeedback * 0.5f * (previous[ui] + previous2[ui]);
                else
                    pm += warpAmount * kMaxModulationIndex * srcOut;
            } else if (warp == WarpMode::Sync && src < i && wrappedPrev[us]) {
                // The source restarted between the last sample and this one
                // and has not advanced yet: both phases are "now".
                ops[ui].syncTo(ops[us]);
            }
        }
        const float env = envelopes[ui].process();
        // Key scaling and velocity can push an operator up, but never past Level 100.
        float gain = frame.levelGain[ui] * noteGain[ui];
        if (hasMod) {
            const float m = mod[static_cast<size_t>(opLevelDest(i))];
            if (m != 0.0f) // +-100 Level steps of 0.75 dB
                gain *= std::pow(10.0f, m * 3.75f);
        }
        gain = std::min(gain, 1.0f);
        float out = ops[ui].process(pm);
        wrappedNow[ui] = ops[ui].didWrap();
        // A source that ran first this sample has already advanced to the
        // next sample, as this operator now has.
        if (warp == WarpMode::Sync && src > i && wrappedNow[static_cast<size_t>(src)])
            ops[ui].syncTo(ops[static_cast<size_t>(src)]);
        if (warp == WarpMode::Ring && src != i)
            out *= 1.0f - warpAmount + warpAmount * srcOut;
        current[ui] = out * env * gain;
    }
    wrappedPrev = wrappedNow;

    float l = 0.0f;
    float r = 0.0f;
    float level = 0.0f;
    bool carrierRunning = false;
    bool anyRunning = false;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        const float panMod = hasMod ? mod[static_cast<size_t>(opPanDest(i))] : 0.0f;
        if (panMod != 0.0f) {
            const float pan = std::clamp(frame.pan[ui] + panMod * 2.0f, -1.0f, 1.0f);
            const float angle = (pan + 1.0f) * std::numbers::pi_v<float> * 0.25f;
            l += current[ui] * frame.outGain[ui] * std::cos(angle) * std::numbers::sqrt2_v<float>;
            r += current[ui] * frame.outGain[ui] * std::sin(angle) * std::numbers::sqrt2_v<float>;
        } else {
            l += current[ui] * frame.outLeft[ui];
            r += current[ui] * frame.outRight[ui];
        }
        previous2[ui] = previous[ui];
        previous[ui] = current[ui];
        const bool running = envelopes[ui].isActive();
        anyRunning = anyRunning || running;
        if ((frame.carrierMask >> i) & 1u) {
            carrierRunning = carrierRunning || running;
            level += envelopes[ui].getLevel() * frame.levelGain[ui] * noteGain[ui];
        }
    }
    loudness = level;

    // Voice chain: Drive -> Filter (or Filter -> Drive) -> Amp.
    const auto modAt = [this](ModDest d) { return hasMod ? mod[static_cast<size_t>(d)] : 0.0f; };
    const auto drive = [&] {
        if (!frame.driveEnabled)
            return;
        float driveGain = frame.driveGain;
        if (const float m = modAt(ModDest::DriveAmount); m != 0.0f)
            driveGain = std::pow(10.0f, std::clamp(frame.driveAmount + m, 0.0f, 1.0f) * kMaxDriveDb / 20.0f);
        const float wet = std::clamp(frame.driveMix + modAt(ModDest::DriveMix), 0.0f, 1.0f);
        l += wet * (applyDrive(frame.driveType, l, driveGain) - l);
        r += wet * (applyDrive(frame.driveType, r, driveGain) - r);
    };
    if (!frame.drivePostFilter)
        drive();
    const float filterEnv = filterEnvelope.process();
    if (frame.filterEnabled) {
        const float octaves = frame.cutoffOctaves + filterKeyOctaves + filterEnvOctaves * filterEnv +
                              modAt(ModDest::FilterCutoff) * kModCutoffOctaves;
        const float cutoff = std::exp2(std::clamp(octaves, 4.0f, 15.0f)); // 16 Hz .. 32 kHz
        const float resonance = std::clamp(frame.resonance + modAt(ModDest::FilterResonance), 0.0f, 1.0f);
        filterLeft[0].setCoefficients(cutoff, resonance, internalRate);
        filterRight[0].copyCoefficients(filterLeft[0]);
        l = filterLeft[0].process(l, frame.filterMode);
        r = filterRight[0].process(r, frame.filterMode);
        if (frame.filterSteep) {
            filterLeft[1].copyCoefficients(filterLeft[0]);
            filterRight[1].copyCoefficients(filterLeft[0]);
            l = filterLeft[1].process(l, frame.filterMode);
            r = filterRight[1].process(r, frame.filterMode);
        }
    }
    if (frame.drivePostFilter)
        drive();

    float amp = velocityGain * frame.outputGain;
    if (const float m = modAt(ModDest::Volume); m != 0.0f)
        amp *= std::pow(10.0f, m * kModVolumeDb / 20.0f);
    l *= amp;
    r *= amp;
    // DC blocker: some waveforms and strong feedback push the signal off zero.
    dcOutL = l - dcInL + dcCoeff * dcOutL;
    dcInL = l;
    dcOutR = r - dcInR + dcCoeff * dcOutR;
    dcInR = r;
    float outL = dcOutL * panLeft;
    float outR = dcOutR * panRight;
    if (pendingDeclick) {
        declickL = lastOutL - outL;
        declickR = lastOutR - outR;
        pendingDeclick = false;
    }
    if (declickL != 0.0f || declickR != 0.0f) {
        outL += declickL;
        outR += declickR;
        declickL *= declickCoeff;
        declickR *= declickCoeff;
        if (std::abs(declickL) < 1e-6f && std::abs(declickR) < 1e-6f)
            declickL = declickR = 0.0f;
    }
    lastOutL = outL;
    lastOutR = outR;
    left += outL;
    right += outR;

    const bool done = frame.carrierMask != 0 ? !carrierRunning : !anyRunning;
    if (done && std::abs(outL) < kSilence && std::abs(outR) < kSilence)
        kill();
}

} // namespace fmsynth
