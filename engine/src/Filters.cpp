#include "fmsynth/Filters.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {
// Formant frequencies (Hz) and relative gains for A, E, I, O, U.
struct Vowel {
    float f[3];
};
constexpr Vowel kVowels[5] = {
    {{730.0f, 1090.0f, 2440.0f}}, // A
    {{530.0f, 1840.0f, 2480.0f}}, // E
    {{270.0f, 2290.0f, 3010.0f}}, // I
    {{570.0f, 840.0f, 2410.0f}},  // O
    {{300.0f, 870.0f, 2240.0f}},  // U
};
constexpr float kFormantGain[3] = {1.0f, 0.6f, 0.35f};

float softClip(float x) noexcept {
    // tanh-like, cheaper, exact at 0 and saturating at +-1.
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
} // namespace

void VoiceFilter::allocate(double maxSampleRate) {
    comb.assign(static_cast<size_t>(maxSampleRate / kCombMinHz) + 4, 0.0f);
    combWrite = 0;
}

void VoiceFilter::reset() noexcept {
    for (auto& f : svf)
        f.reset();
    s.fill(0.0f);
    hpIn = hpOut = 0.0f;
    std::fill(comb.begin(), comb.end(), 0.0f);
    combLow = 0.0f;
}

void VoiceFilter::setup(FilterType newType, FilterMode newMode, bool newSteep, float cutoffHz, float resonance,
                        float sampleRate) noexcept {
    type = newType;
    mode = newMode;
    steep = newSteep;
    resonance = std::clamp(resonance, 0.0f, 1.0f);
    const float nyquistSafe = sampleRate * 0.45f;
    const float fc = std::clamp(cutoffHz, 10.0f, nyquistSafe);
    switch (type) {
    case FilterType::Svf:
        svf[0].setCoefficients(fc, resonance, sampleRate);
        svf[1].copyCoefficients(svf[0]);
        break;
    case FilterType::Ladder:
    case FilterType::Diode: {
        const float g = std::tan(std::numbers::pi_v<float> * fc / sampleRate);
        G = g / (1.0f + g);
        // Self-oscillation starts at k = 4 (4 poles) or 8 (3 poles); go a
        // little past it at full resonance, the saturation keeps it bounded.
        const bool diode = type == FilterType::Diode;
        feedback = resonance * (diode ? 8.4f : 4.2f);
        makeup = 1.0f + feedback * (diode ? 0.12f : 0.3f); // keep the passband from collapsing
        hpCoeff = diode ? std::exp(-2.0f * std::numbers::pi_v<float> * 70.0f / sampleRate) : 0.0f;
        break;
    }
    case FilterType::Comb: {
        const float hz = std::clamp(cutoffHz, kCombMinHz, nyquistSafe);
        const float maxDelay = static_cast<float>(comb.size()) - 3.0f;
        combDelay = std::clamp(sampleRate / hz, 1.0f, std::max(1.0f, maxDelay));
        feedback = resonance * 0.97f * (mode == FilterMode::Notch || mode == FilterMode::HighPass ? -1.0f : 1.0f);
        // Brighter combs with Band Pass, darker with Low Pass.
        combDamp = mode == FilterMode::LowPass ? 0.45f : (mode == FilterMode::BandPass ? 0.15f : 0.05f);
        break;
    }
    case FilterType::Formant: {
        // Cutoff 20 Hz .. 20 kHz sweeps A -> E -> I -> O -> U.
        const float pos = std::clamp(std::log2(std::max(20.0f, cutoffHz) / 20.0f) / std::log2(1000.0f), 0.0f, 1.0f) * 4.0f;
        const int a = std::min(3, static_cast<int>(pos));
        const float t = pos - static_cast<float>(a);
        const float q = 0.86f + 0.12f * resonance; // SVF resonance: narrow to very narrow
        for (size_t i = 0; i < 3; ++i) {
            const float f = kVowels[a].f[i] + (kVowels[a + 1].f[i] - kVowels[a].f[i]) * t;
            svf[i].setCoefficients(std::min(f, nyquistSafe), q, sampleRate);
            formantGain[i] = kFormantGain[i];
        }
        break;
    }
    }
}

void VoiceFilter::copySetup(const VoiceFilter& o) noexcept {
    type = o.type;
    mode = o.mode;
    steep = o.steep;
    G = o.G;
    feedback = o.feedback;
    makeup = o.makeup;
    combDelay = o.combDelay;
    combDamp = o.combDamp;
    hpCoeff = o.hpCoeff;
    formantGain = o.formantGain;
    for (size_t i = 0; i < svf.size(); ++i)
        svf[i].copyCoefficients(o.svf[i]);
}

float VoiceFilter::processLadder(float x, int poles) noexcept {
    // Zero-delay-feedback ladder of TPT one-poles (Zavalishin). Each stage is
    // y = G x + (1 - G) s; solve the loop linearly, then saturate the input.
    const float b = 1.0f - G;
    float sum = 0.0f;
    float gpow = 1.0f;
    for (int i = poles - 1; i >= 0; --i) {
        sum += gpow * b * s[static_cast<size_t>(i)];
        gpow *= G;
    }
    // gpow is now G^poles.
    const float yEstimate = (gpow * x + sum) / (1.0f + feedback * gpow);
    const float u = softClip(x - feedback * yEstimate);
    std::array<float, 4> y{};
    float in = u;
    for (int i = 0; i < poles; ++i) {
        auto& state = s[static_cast<size_t>(i)];
        const float v = (in - state) * G;
        y[static_cast<size_t>(i)] = v + state;
        state = y[static_cast<size_t>(i)] + v;
        in = y[static_cast<size_t>(i)];
    }
    const float lp = y[static_cast<size_t>(poles - 1)];
    float out = lp;
    switch (mode) {
    case FilterMode::LowPass:
        out = lp;
        break;
    case FilterMode::BandPass:
        out = 2.0f * (y[1] - lp);
        break;
    case FilterMode::HighPass:
        out = poles == 4 ? u - 4.0f * y[0] + 6.0f * y[1] - 4.0f * y[2] + y[3]
                         : u - 3.0f * y[0] + 3.0f * y[1] - y[2];
        break;
    case FilterMode::Notch:
        out = u - 2.0f * (y[1] - lp);
        break;
    }
    return out * makeup;
}

float VoiceFilter::process(float x) noexcept {
    switch (type) {
    case FilterType::Svf: {
        float y = svf[0].process(x, mode);
        if (steep)
            y = svf[1].process(y, mode);
        return y;
    }
    case FilterType::Ladder:
        return processLadder(x, 4);
    case FilterType::Diode: {
        const float y = processLadder(x, 3);
        // Thin the lows as the 303 does.
        hpOut = hpCoeff * (hpOut + y - hpIn);
        hpIn = y;
        return hpOut;
    }
    case FilterType::Comb: {
        if (comb.empty())
            return x;
        const int size = static_cast<int>(comb.size());
        float read = static_cast<float>(combWrite) - combDelay;
        if (read < 0.0f)
            read += static_cast<float>(size);
        const int i0 = static_cast<int>(read);
        const float frac = read - static_cast<float>(i0);
        const int i1 = i0 + 1 >= size ? 0 : i0 + 1;
        const float delayed = comb[static_cast<size_t>(i0)] + frac * (comb[static_cast<size_t>(i1)] - comb[static_cast<size_t>(i0)]);
        combLow += (1.0f - combDamp) * (delayed - combLow);
        const float y = x + feedback * softClip(combLow);
        comb[static_cast<size_t>(combWrite)] = y;
        combWrite = combWrite + 1 >= size ? 0 : combWrite + 1;
        return y * (1.0f - 0.6f * std::abs(feedback));
    }
    case FilterType::Formant: {
        float y = 0.0f;
        for (size_t i = 0; i < 3; ++i) // each band normalised to unity peak
            y += svf[i].process(x, FilterMode::BandPass) * svf[i].getDamping() * formantGain[i];
        return y * 1.6f;
    }
    }
    return x;
}

} // namespace fmsynth
