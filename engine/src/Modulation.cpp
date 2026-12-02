#include "fmsynth/Modulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace fmsynth {

const char* modSourceName(ModSource s) noexcept {
    switch (s) {
    case ModSource::None: return "None";
    case ModSource::Lfo1: return "LFO 1";
    case ModSource::Lfo2: return "LFO 2";
    case ModSource::Lfo3: return "LFO 3";
    case ModSource::ModEnv1: return "Mod Env 1";
    case ModSource::ModEnv2: return "Mod Env 2";
    case ModSource::Macro1: return "Macro 1";
    case ModSource::Macro2: return "Macro 2";
    case ModSource::Macro3: return "Macro 3";
    case ModSource::Macro4: return "Macro 4";
    case ModSource::Velocity: return "Velocity";
    case ModSource::KeyTrack: return "Key Track";
    case ModSource::ModWheel: return "Mod Wheel";
    case ModSource::Aftertouch: return "Aftertouch";
    case ModSource::PitchBend: return "Pitch Bend";
    case ModSource::Slide: return "Slide";
    case ModSource::Random: return "Random";
    case ModSource::Count: break;
    }
    return "?";
}

void modDestName(ModDest d, char* out, int size) noexcept {
    const int v = static_cast<int>(d);
    const auto n = static_cast<size_t>(size);
    if (d == ModDest::None)
        std::snprintf(out, n, "None");
    else if (d == ModDest::Pitch)
        std::snprintf(out, n, "Pitch");
    else if (v < static_cast<int>(ModDest::OpRatioFirst))
        std::snprintf(out, n, "Op %d Level", v - 2 + 1);
    else if (v < static_cast<int>(ModDest::OpPanFirst))
        std::snprintf(out, n, "Op %d Ratio", v - 8 + 1);
    else if (v < static_cast<int>(ModDest::MatrixFirst))
        std::snprintf(out, n, "Op %d Pan", v - 14 + 1);
    else if (v < static_cast<int>(ModDest::FilterCutoff)) {
        const int cell = v - 20;
        const int target = cell / 6 + 1;
        const int source = cell % 6 + 1;
        if (target == source)
            std::snprintf(out, n, "Op %d Feedback", target);
        else
            std::snprintf(out, n, "Op %d > Op %d", source, target);
    } else if (d == ModDest::FilterCutoff)
        std::snprintf(out, n, "Filter Cutoff");
    else if (d == ModDest::FilterResonance)
        std::snprintf(out, n, "Filter Resonance");
    else if (d == ModDest::DriveAmount)
        std::snprintf(out, n, "Drive Amount");
    else if (d == ModDest::DriveMix)
        std::snprintf(out, n, "Drive Mix");
    else if (d == ModDest::Volume)
        std::snprintf(out, n, "Volume");
    else if (d == ModDest::FilterFm)
        std::snprintf(out, n, "Filter FM");
    else if (v >= static_cast<int>(ModDest::WarpAmountFirst) && v < static_cast<int>(ModDest::FilterFm))
        std::snprintf(out, n, "Op %d Warp", v - 61 + 1);
    else
        std::snprintf(out, n, "?");
}

float lfoRateHz(const LfoParams& p, double tempoBpm) noexcept {
    float beats = 0.0f;
    switch (p.sync) {
    case LfoSync::Off: return std::clamp(p.rateHz, 0.01f, 50.0f);
    case LfoSync::Sixteenth: beats = 0.25f; break;
    case LfoSync::Eighth: beats = 0.5f; break;
    case LfoSync::Quarter: beats = 1.0f; break;
    case LfoSync::Half: beats = 2.0f; break;
    case LfoSync::Bar: beats = 4.0f; break;
    case LfoSync::TwoBars: beats = 8.0f; break;
    case LfoSync::FourBars: beats = 16.0f; break;
    }
    const float secondsPerBeat = 60.0f / static_cast<float>(std::max(tempoBpm, 20.0));
    return 1.0f / (beats * secondsPerBeat);
}

void Lfo::start(bool resetPhase, float startPhase, std::uint32_t seed) noexcept {
    if (resetPhase)
        phase = startPhase - std::floor(startPhase);
    elapsed = 0.0f;
    random = seed != 0 ? seed : 1u;
    previous = nextRandom();
    held = nextRandom();
}

float Lfo::nextRandom() noexcept {
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return static_cast<float>(random) / 2147483648.0f - 1.0f;
}

float Lfo::process(const LfoParams& p, float hz) noexcept {
    const float dt = 1.0f / rate;
    elapsed += dt;
    if (elapsed < p.delay)
        return 0.0f;

    phase += hz * dt;
    if (phase >= 1.0f) {
        phase -= std::floor(phase);
        previous = held;
        held = nextRandom();
    }

    float value = 0.0f;
    switch (p.shape) {
    case LfoShape::Sine:
        value = std::sin(2.0f * std::numbers::pi_v<float> * phase);
        break;
    case LfoShape::Triangle:
        value = 1.0f - 4.0f * std::abs(phase - 0.5f);
        break;
    case LfoShape::Saw:
        value = 2.0f * phase - 1.0f;
        break;
    case LfoShape::Square:
        value = phase < 0.5f ? 1.0f : -1.0f;
        break;
    case LfoShape::SampleHold:
        value = held;
        break;
    case LfoShape::SmoothRandom: {
        const float t = 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * phase);
        value = previous + (held - previous) * t;
        break;
    }
    }

    if (p.fade > 0.0f) {
        const float faded = (elapsed - p.delay) / p.fade;
        if (faded < 1.0f)
            value *= faded;
    }
    return value;
}

} // namespace fmsynth
