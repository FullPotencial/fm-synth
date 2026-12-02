#pragma once

#include "fmsynth/Patch.h"

#include <cstdint>

namespace fmsynth {

inline constexpr int kNumAlgorithms = 32;

// One routing from the DX7: who modulates whom, which operators are heard,
// and where the single feedback path sits. Operators are numbered 1..6.
struct Algorithm {
    struct Edge {
        std::uint8_t from; // modulator
        std::uint8_t to;   // modulated operator
    };
    Edge edges[8];
    int numEdges;
    std::uint8_t carrierMask; // bit (n - 1) set = operator n is a carrier
    Edge feedback;            // from == to is self-feedback, otherwise a loop

    bool isCarrier(int op) const noexcept { return (carrierMask >> (op - 1)) & 1u; }
};

// `number` is 1..32, as printed on the DX7.
const Algorithm& getAlgorithm(int number) noexcept;

// Fills the patch's matrix and every operator's Out from an algorithm:
// each edge gets 1.0, the feedback path gets `feedback` (0..1), carriers get
// Out 100 and modulators Out 0. Levels, envelopes and pitch are untouched.
void applyAlgorithm(Patch& patch, int number, float feedback) noexcept;

} // namespace fmsynth
