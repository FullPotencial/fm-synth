#include "fmsynth/Effects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kMaxDelaySeconds = 4.0f;
constexpr float kChorusBaseMs = 7.0f;
constexpr float kChorusDepthMs = 5.0f;
// Mutually prime-ish lengths (ms at size 1) so the echoes do not line up.
constexpr std::array<float, 8> kReverbBaseMs{29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 79.3f};

int nextPowerOfTwo(int n) {
    int p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

float onePoleCoeff(float cutoffHz, float sampleRate) {
    return 1.0f - std::exp(-kTwoPi * std::clamp(cutoffHz, 20.0f, sampleRate * 0.45f) / sampleRate);
}

float beatsFor(DelaySync s) {
    switch (s) {
    case DelaySync::Sixteenth: return 0.25f;
    case DelaySync::Eighth: return 0.5f;
    case DelaySync::DottedEighth: return 0.75f;
    case DelaySync::Quarter: return 1.0f;
    case DelaySync::DottedQuarter: return 1.5f;
    case DelaySync::Half: return 2.0f;
    case DelaySync::Bar: return 4.0f;
    case DelaySync::Off: break;
    }
    return 0.0f;
}
} // namespace

// ---------------------------------------------------------------- DelayLine

void DelayLine::allocate(int maxSamples) {
    buffer.assign(static_cast<size_t>(nextPowerOfTwo(std::max(maxSamples, 4))), 0.0f);
    mask = static_cast<int>(buffer.size()) - 1;
    writePos = 0;
}

void DelayLine::clear() noexcept {
    std::fill(buffer.begin(), buffer.end(), 0.0f);
    writePos = 0;
}

void DelayLine::push(float x) noexcept {
    buffer[static_cast<size_t>(writePos)] = x;
    writePos = (writePos + 1) & mask;
}

float DelayLine::read(float delay) const noexcept {
    // The newest sample sits at writePos - 1, i.e. delay 1.
    const float d = std::clamp(delay, 1.0f, static_cast<float>(mask - 1));
    const int whole = static_cast<int>(d);
    const float frac = d - static_cast<float>(whole);
    const float a = buffer[static_cast<size_t>((writePos - whole) & mask)];
    const float b = buffer[static_cast<size_t>((writePos - whole - 1) & mask)];
    return a + frac * (b - a);
}

// ---------------------------------------------------------------- Biquad

void Biquad::set(Type type, float freq, float gainDb, float q, float sampleRate) noexcept {
    // RBJ Audio EQ Cookbook.
    const float A = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = kTwoPi * std::clamp(freq, 10.0f, sampleRate * 0.45f) / sampleRate;
    const float cw = std::cos(w0);
    const float sw = std::sin(w0);
    float nb0, nb1, nb2, na0, na1, na2;
    if (type == Type::Peak) {
        const float alpha = sw / (2.0f * std::max(q, 0.1f));
        nb0 = 1.0f + alpha * A;
        nb1 = -2.0f * cw;
        nb2 = 1.0f - alpha * A;
        na0 = 1.0f + alpha / A;
        na1 = -2.0f * cw;
        na2 = 1.0f - alpha / A;
    } else {
        const float alpha = sw / 2.0f * std::sqrt(2.0f); // shelf slope 1
        const float sa = 2.0f * std::sqrt(A) * alpha;
        if (type == Type::LowShelf) {
            nb0 = A * ((A + 1) - (A - 1) * cw + sa);
            nb1 = 2 * A * ((A - 1) - (A + 1) * cw);
            nb2 = A * ((A + 1) - (A - 1) * cw - sa);
            na0 = (A + 1) + (A - 1) * cw + sa;
            na1 = -2 * ((A - 1) + (A + 1) * cw);
            na2 = (A + 1) + (A - 1) * cw - sa;
        } else {
            nb0 = A * ((A + 1) + (A - 1) * cw + sa);
            nb1 = -2 * A * ((A - 1) + (A + 1) * cw);
            nb2 = A * ((A + 1) + (A - 1) * cw - sa);
            na0 = (A + 1) - (A - 1) * cw + sa;
            na1 = 2 * ((A - 1) - (A + 1) * cw);
            na2 = (A + 1) - (A - 1) * cw - sa;
        }
    }
    b0 = nb0 / na0;
    b1 = nb1 / na0;
    b2 = nb2 / na0;
    a1 = na1 / na0;
    a2 = na2 / na0;
}

float Biquad::process(float x) noexcept {
    // Transposed direct form II.
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

// ---------------------------------------------------------------- Effects

void Effects::prepare(double newSampleRate) {
    sampleRate = static_cast<float>(newSampleRate > 0.0 ? newSampleRate : 48000.0);
    smoothing = 1.0f - std::exp(-1.0f / (0.05f * sampleRate)); // 50 ms glides for delay times
    const int chorusMax = static_cast<int>((kChorusBaseMs + kChorusDepthMs + 2.0f) * 0.001f * sampleRate);
    chorusLeft.allocate(chorusMax);
    chorusRight.allocate(chorusMax);
    const int delayMax = static_cast<int>(kMaxDelaySeconds * sampleRate) + 4;
    delayLeft.allocate(delayMax);
    delayRight.allocate(delayMax);
    for (size_t i = 0; i < reverbLines.size(); ++i)
        reverbLines[i].allocate(static_cast<int>(kReverbBaseMs[i] * 2.0f * 0.001f * sampleRate) + 4);
    preDelayLine.allocate(static_cast<int>(0.21f * sampleRate));
    reset();
}

void Effects::reset() noexcept {
    chorusLeft.clear();
    chorusRight.clear();
    delayLeft.clear();
    delayRight.clear();
    for (auto& line : reverbLines)
        line.clear();
    preDelayLine.clear();
    reverbLp.fill(0.0f);
    delayLpLeft = delayLpRight = 0.0f;
    for (auto& b : eqLeft)
        b.reset();
    for (auto& b : eqRight)
        b.reset();
    chorusPhase = 0.0f;
    snapTimes = true;
}

void Effects::setParams(const EffectsParams& p, double tempoBpm) noexcept {
    params = p;

    // Delay
    const float beats = beatsFor(p.delay.sync);
    const float seconds = beats > 0.0f ? beats * 60.0f / static_cast<float>(std::max(tempoBpm, 20.0))
                                       : p.delay.timeMs * 0.001f;
    delayTargetSamples = std::clamp(seconds * sampleRate, 1.0f, kMaxDelaySeconds * sampleRate);
    delayLpCoeff = onePoleCoeff(p.delay.damping, sampleRate);

    // Reverb: line lengths from size, per-line gains for the decay time.
    const float sizeScale = 0.4f + 1.6f * std::clamp(p.reverb.size, 0.0f, 1.0f) * 0.99f;
    const float rt60 = std::clamp(p.reverb.decay, 0.1f, 20.0f);
    for (size_t i = 0; i < reverbLines.size(); ++i) {
        reverbTargetLength[i] = kReverbBaseMs[i] * sizeScale * 0.001f * sampleRate;
        reverbGain[i] = std::pow(10.0f, -3.0f * reverbTargetLength[i] / (rt60 * sampleRate));
    }
    reverbLpCoeff = onePoleCoeff(18000.0f * std::pow(0.03f, std::clamp(p.reverb.damping, 0.0f, 1.0f)), sampleRate);
    preDelaySamples = std::clamp(p.reverb.preDelayMs, 0.0f, 200.0f) * 0.001f * sampleRate;

    if (snapTimes) {
        delaySamples = delayTargetSamples;
        reverbLength = reverbTargetLength;
        snapTimes = false;
    }

    // EQ
    const auto& e = p.eq;
    for (auto* bank : {&eqLeft, &eqRight}) {
        (*bank)[0].set(Biquad::Type::LowShelf, e.lowFreq, e.lowGainDb, 0.7f, sampleRate);
        (*bank)[1].set(Biquad::Type::Peak, e.midFreq, e.midGainDb, e.midQ, sampleRate);
        (*bank)[2].set(Biquad::Type::HighShelf, e.highFreq, e.highGainDb, 0.7f, sampleRate);
    }
}

void Effects::processChorus(float& l, float& r) noexcept {
    const auto& c = params.chorus;
    chorusPhase += std::clamp(c.rate, 0.05f, 5.0f) / sampleRate;
    if (chorusPhase >= 1.0f)
        chorusPhase -= 1.0f;
    const float depth = std::clamp(c.depth, 0.0f, 1.0f) * kChorusDepthMs * 0.5f;
    // Left and right sweep a quarter cycle apart: wide, like the classic DX chorus.
    const float modL = std::sin(kTwoPi * chorusPhase);
    const float modR = std::cos(kTwoPi * chorusPhase);
    const float msToSamples = 0.001f * sampleRate;
    chorusLeft.push(l);
    chorusRight.push(r);
    const float wetL = chorusLeft.read((kChorusBaseMs + depth * (1.0f + modL)) * msToSamples);
    const float wetR = chorusRight.read((kChorusBaseMs + depth * (1.0f + modR)) * msToSamples);
    const float mix = std::clamp(c.mix, 0.0f, 1.0f);
    l += mix * (wetL - l);
    r += mix * (wetR - r);
}

void Effects::processDelay(float& l, float& r) noexcept {
    const auto& d = params.delay;
    delaySamples += smoothing * (delayTargetSamples - delaySamples);
    const float echoL = delayLeft.read(delaySamples);
    const float echoR = delayRight.read(delaySamples);
    delayLpLeft += delayLpCoeff * (echoL - delayLpLeft);
    delayLpRight += delayLpCoeff * (echoR - delayLpRight);
    const float fb = std::clamp(d.feedback, 0.0f, 0.95f);
    if (d.pingPong) {
        // Mono input enters on the left; each repeat crosses to the other side.
        delayLeft.push(0.5f * (l + r) + fb * delayLpRight);
        delayRight.push(fb * delayLpLeft);
    } else {
        delayLeft.push(l + fb * delayLpLeft);
        delayRight.push(r + fb * delayLpRight);
    }
    const float mix = std::clamp(d.mix, 0.0f, 1.0f);
    l = l * (1.0f - mix) + echoL * mix;
    r = r * (1.0f - mix) + echoR * mix;
}

void Effects::processReverb(float& l, float& r) noexcept {
    preDelayLine.push(0.5f * (l + r));
    const float in = preDelaySamples >= 1.0f ? preDelayLine.read(preDelaySamples) : 0.5f * (l + r);

    std::array<float, kReverbLines> out{};
    float sum = 0.0f;
    for (size_t i = 0; i < reverbLines.size(); ++i) {
        reverbLength[i] += smoothing * (reverbTargetLength[i] - reverbLength[i]);
        const float x = reverbLines[i].read(reverbLength[i]);
        reverbLp[i] += reverbLpCoeff * (x - reverbLp[i]);
        out[i] = reverbLp[i] * reverbGain[i];
        sum += out[i];
    }
    // Householder feedback matrix: x - (2/N) * sum. Lossless and dense.
    const float h = 2.0f / static_cast<float>(kReverbLines);
    for (size_t i = 0; i < reverbLines.size(); ++i) {
        const float sign = (i & 1u) != 0 ? -1.0f : 1.0f;
        reverbLines[i].push(out[i] - h * sum + sign * in * 0.35f);
    }
    float wetL = 0.0f, wetR = 0.0f;
    for (size_t i = 0; i < reverbLines.size(); i += 2) {
        wetL += out[i];
        wetR += out[i + 1];
    }
    wetL *= 0.5f;
    wetR *= 0.5f;
    const float mix = std::clamp(params.reverb.mix, 0.0f, 1.0f);
    l = l * (1.0f - mix) + wetL * mix;
    r = r * (1.0f - mix) + wetR * mix;
}

void Effects::process(float* left, float* right, int numSamples) noexcept {
    const bool chorus = params.chorus.enabled;
    const bool delay = params.delay.enabled;
    const bool reverb = params.reverb.enabled;
    const bool eq = params.eq.enabled;
    if (!chorus && !delay && !reverb && !eq)
        return;
    for (int n = 0; n < numSamples; ++n) {
        float l = left[n];
        float r = right[n];
        if (chorus)
            processChorus(l, r);
        if (delay)
            processDelay(l, r);
        if (reverb)
            processReverb(l, r);
        if (eq)
            for (size_t b = 0; b < eqLeft.size(); ++b) {
                l = eqLeft[b].process(l);
                r = eqRight[b].process(r);
            }
        left[n] = l;
        right[n] = r;
    }
}

} // namespace fmsynth
