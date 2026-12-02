#include "fmsynth/Voice.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr double kDcCutoffHz = 10.0;
// Below this a voice counts as silent once its carrier envelopes are idle.
constexpr float kSilence = 1e-5f;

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
    internalRate = static_cast<float>(sampleRate);
    dcCoeff = static_cast<float>(1.0 - 2.0 * std::numbers::pi * kDcCutoffHz / sampleRate);
    kill();
}

void Voice::setEnvelopes(const Patch& patch) noexcept {
    for (int i = 0; i < kNumOperators; ++i)
        envelopes[static_cast<size_t>(i)].setShape(patch.ops[static_cast<size_t>(i)].envelope);
    filterEnvelope.setShape(patch.filter.envelope);
    filterEnvOctaves = std::clamp(patch.filter.envelopeAmount, -1.0f, 1.0f) * kFilterEnvelopeOctaves;
}

void Voice::updatePitch(const Patch& patch, double pitchBendSemitones) noexcept {
    if (note < 0)
        return;
    const double base = noteHz(note, pitchBendSemitones);
    for (int i = 0; i < kNumOperators; ++i) {
        const auto& p = patch.ops[static_cast<size_t>(i)];
        double hz = p.fixed ? static_cast<double>(p.fixedHz)
                            : base * p.coarse * (1.0 + static_cast<double>(p.fine));
        hz = hz * std::pow(2.0, p.detuneCents / 1200.0) + p.detuneHz;
        ops[static_cast<size_t>(i)].setFrequency(hz);
        ops[static_cast<size_t>(i)].setWaveform(p.waveform);
    }
}

void Voice::start(int midiNote, float velocity, const Patch& patch, double pitchBendSemitones,
                  std::uint64_t order, std::uint32_t randomSeed) noexcept {
    const bool wasActive = active;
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
    if (!wasActive) {
        for (auto& f : filterLeft)
            f.reset();
        for (auto& f : filterRight)
            f.reset();
        current.fill(0.0f);
        previous.fill(0.0f);
        previous2.fill(0.0f);
        dcInL = dcOutL = dcInR = dcOutR = 0.0f;
    }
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
    active = false;
    keyDown = false;
    sustained = false;
    note = -1;
    loudness = 0.0f;
}

void Voice::render(const VoiceFrame& frame, float& left, float& right) noexcept {
    if (!active)
        return;

    // Operators run from 6 down to 1. An operator that is modulated by one
    // that already ran this sample hears its current output; otherwise
    // (feedback loops, or "upward" routings) it hears the previous sample.
    for (int i = kNumOperators - 1; i >= 0; --i) {
        const auto ui = static_cast<size_t>(i);
        const auto& row = frame.modulation[ui];
        float pm = 0.0f;
        for (int j = 0; j < kNumOperators; ++j) {
            const auto uj = static_cast<size_t>(j);
            const float amount = row[uj];
            if (amount == 0.0f)
                continue;
            if (j == i)
                pm += amount * 0.5f * (previous[ui] + previous2[ui]); // DX7-style averaged feedback
            else
                pm += amount * (j > i ? current[uj] : previous[uj]);
        }
        const float env = envelopes[ui].process();
        // Key scaling and velocity can push an operator up, but never past Level 100.
        const float gain = std::min(frame.levelGain[ui] * noteGain[ui], 1.0f);
        current[ui] = ops[ui].process(pm) * env * gain;
    }

    float l = 0.0f;
    float r = 0.0f;
    float level = 0.0f;
    bool carrierRunning = false;
    bool anyRunning = false;
    for (int i = 0; i < kNumOperators; ++i) {
        const auto ui = static_cast<size_t>(i);
        l += current[ui] * frame.outLeft[ui];
        r += current[ui] * frame.outRight[ui];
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

    // Voice chain: Drive -> Filter -> Amp.
    if (frame.driveEnabled) {
        const float wet = frame.driveMix;
        l += wet * (applyDrive(frame.driveType, l, frame.driveGain) - l);
        r += wet * (applyDrive(frame.driveType, r, frame.driveGain) - r);
    }
    const float filterEnv = filterEnvelope.process();
    if (frame.filterEnabled) {
        const float octaves = frame.cutoffOctaves + filterKeyOctaves + filterEnvOctaves * filterEnv;
        const float cutoff = std::exp2(std::clamp(octaves, 4.0f, 15.0f)); // 16 Hz .. 32 kHz
        filterLeft[0].setCoefficients(cutoff, frame.resonance, internalRate);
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

    l *= velocityGain * frame.outputGain;
    r *= velocityGain * frame.outputGain;
    // DC blocker: some waveforms and strong feedback push the signal off zero.
    dcOutL = l - dcInL + dcCoeff * dcOutL;
    dcInL = l;
    dcOutR = r - dcInR + dcCoeff * dcOutR;
    dcInR = r;
    left += dcOutL;
    right += dcOutR;

    const bool done = frame.carrierMask != 0 ? !carrierRunning : !anyRunning;
    if (done && std::abs(dcOutL) < kSilence && std::abs(dcOutR) < kSilence)
        kill();
}

} // namespace fmsynth
