#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace fmsynth {

// An operator's frequency ratio is stored as Coarse (0.5, 1, 2 ... 32) plus
// Fine (0 to 99.9 % above Coarse). These helpers convert a single ratio,
// as dragged on the FM Explore pad, to and from that pair.
struct CoarseFine {
    int coarseIndex = 1;      // 0 = 0.5, n = n
    float finePercent = 0.0f; // 0 .. 99.9
};

inline constexpr float kMinRatio = 0.5f;
inline constexpr float kMaxExploreRatio = 16.0f;

inline float coarseValue(int index) noexcept { return index == 0 ? 0.5f : static_cast<float>(index); }

inline float coarseFineToRatio(CoarseFine cf) noexcept {
    return coarseValue(cf.coarseIndex) * (1.0f + cf.finePercent / 100.0f);
}

inline CoarseFine ratioToCoarseFine(float ratio) noexcept {
    ratio = std::clamp(ratio, kMinRatio, 32.0f * 1.999f);
    CoarseFine cf;
    cf.coarseIndex = ratio < 1.0f ? 0 : std::min(32, static_cast<int>(std::floor(ratio + 1e-4f)));
    cf.finePercent = std::clamp((ratio / coarseValue(cf.coarseIndex) - 1.0f) * 100.0f, 0.0f, 99.9f);
    // The parameter steps by 0.1 %.
    cf.finePercent = std::round(cf.finePercent * 10.0f) / 10.0f;
    return cf;
}

// Ratios that sound harmonic against a carrier at ratio 1: the half, the
// whole numbers, and 1.5 (a fifth over the octave below).
inline constexpr std::array<float, 18> kMusicalRatios{0.5f, 1.0f, 1.5f, 2.0f,  3.0f,  4.0f,  5.0f,  6.0f,  7.0f,
                                                      8.0f, 9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f};

// The musical ratio nearest to `ratio`, measured in octaves.
inline float snapRatio(float ratio) noexcept {
    float best = kMusicalRatios[0];
    float bestDistance = 1e9f;
    for (const float r : kMusicalRatios) {
        const float d = std::abs(std::log2(std::max(ratio, 1e-3f) / r));
        if (d < bestDistance) {
            bestDistance = d;
            best = r;
        }
    }
    return best;
}

// How far a modulator/carrier ratio is from a simple whole-number relation,
// 0 = harmonic (the sidebands land on harmonics) .. 1 = clearly inharmonic.
inline float inharmonicity(float modulatorRatio, float carrierRatio) noexcept {
    if (carrierRatio <= 0.0f)
        return 1.0f;
    const float q = modulatorRatio / carrierRatio;
    // Compare with n/2 relations, which still sound pitched.
    const float twice = q * 2.0f;
    const float distance = std::abs(twice - std::round(twice));
    return std::clamp(distance * 4.0f, 0.0f, 1.0f);
}

} // namespace fmsynth
