#include "fmsynth/Algorithms.h"

#include <algorithm>
#include <array>

namespace fmsynth {

namespace {

constexpr std::uint8_t carriers(std::initializer_list<int> ops) {
    std::uint8_t mask = 0;
    for (int op : ops)
        mask = static_cast<std::uint8_t>(mask | (1u << (op - 1)));
    return mask;
}

using E = Algorithm::Edge;

// The 32 DX7 algorithms. Edges read "from > to": {6, 5} is "6 modulates 5".
// clang-format off
constexpr std::array<Algorithm, kNumAlgorithms> kAlgorithms{{
    /*  1 */ {{{6,5},{5,4},{4,3},{2,1}}, 4, carriers({1,3}), {6,6}},
    /*  2 */ {{{6,5},{5,4},{4,3},{2,1}}, 4, carriers({1,3}), {2,2}},
    /*  3 */ {{{6,5},{5,4},{3,2},{2,1}}, 4, carriers({1,4}), {6,6}},
    /*  4 */ {{{6,5},{5,4},{3,2},{2,1}}, 4, carriers({1,4}), {4,6}},
    /*  5 */ {{{6,5},{4,3},{2,1}}, 3, carriers({1,3,5}), {6,6}},
    /*  6 */ {{{6,5},{4,3},{2,1}}, 3, carriers({1,3,5}), {5,6}},
    /*  7 */ {{{6,5},{5,3},{4,3},{2,1}}, 4, carriers({1,3}), {6,6}},
    /*  8 */ {{{6,5},{5,3},{4,3},{2,1}}, 4, carriers({1,3}), {4,4}},
    /*  9 */ {{{6,5},{5,3},{4,3},{2,1}}, 4, carriers({1,3}), {2,2}},
    /* 10 */ {{{3,2},{2,1},{6,4},{5,4}}, 4, carriers({1,4}), {3,3}},
    /* 11 */ {{{3,2},{2,1},{6,4},{5,4}}, 4, carriers({1,4}), {6,6}},
    /* 12 */ {{{2,1},{6,3},{5,3},{4,3}}, 4, carriers({1,3}), {2,2}},
    /* 13 */ {{{2,1},{6,3},{5,3},{4,3}}, 4, carriers({1,3}), {6,6}},
    /* 14 */ {{{2,1},{6,4},{5,4},{4,3}}, 4, carriers({1,3}), {6,6}},
    /* 15 */ {{{2,1},{6,4},{5,4},{4,3}}, 4, carriers({1,3}), {2,2}},
    /* 16 */ {{{2,1},{4,3},{3,1},{6,5},{5,1}}, 5, carriers({1}), {6,6}},
    /* 17 */ {{{2,1},{4,3},{3,1},{6,5},{5,1}}, 5, carriers({1}), {2,2}},
    /* 18 */ {{{2,1},{3,1},{6,5},{5,4},{4,1}}, 5, carriers({1}), {3,3}},
    /* 19 */ {{{3,2},{2,1},{6,4},{6,5}}, 4, carriers({1,4,5}), {6,6}},
    /* 20 */ {{{3,1},{3,2},{5,4},{6,4}}, 4, carriers({1,2,4}), {3,3}},
    /* 21 */ {{{3,1},{3,2},{6,4},{6,5}}, 4, carriers({1,2,4,5}), {3,3}},
    /* 22 */ {{{2,1},{6,3},{6,4},{6,5}}, 4, carriers({1,3,4,5}), {6,6}},
    /* 23 */ {{{3,2},{6,4},{6,5}}, 3, carriers({1,2,4,5}), {6,6}},
    /* 24 */ {{{6,3},{6,4},{6,5}}, 3, carriers({1,2,3,4,5}), {6,6}},
    /* 25 */ {{{6,4},{6,5}}, 2, carriers({1,2,3,4,5}), {6,6}},
    /* 26 */ {{{3,2},{5,4},{6,4}}, 3, carriers({1,2,4}), {6,6}},
    /* 27 */ {{{3,2},{5,4},{6,4}}, 3, carriers({1,2,4}), {3,3}},
    /* 28 */ {{{2,1},{5,4},{4,3}}, 3, carriers({1,3,6}), {5,5}},
    /* 29 */ {{{4,3},{6,5}}, 2, carriers({1,2,3,5}), {6,6}},
    /* 30 */ {{{5,4},{4,3}}, 2, carriers({1,2,3,6}), {5,5}},
    /* 31 */ {{{6,5}}, 1, carriers({1,2,3,4,5}), {6,6}},
    /* 32 */ {{}, 0, carriers({1,2,3,4,5,6}), {6,6}},
}};
// clang-format on

} // namespace

const Algorithm& getAlgorithm(int number) noexcept {
    const int index = std::clamp(number, 1, kNumAlgorithms) - 1;
    return kAlgorithms[static_cast<size_t>(index)];
}

void applyAlgorithm(Patch& patch, int number, float feedback) noexcept {
    const Algorithm& alg = getAlgorithm(number);
    for (auto& row : patch.matrix)
        row.fill(0.0f);
    for (int e = 0; e < alg.numEdges; ++e) {
        const auto& edge = alg.edges[e];
        patch.matrix[static_cast<size_t>(edge.to - 1)][static_cast<size_t>(edge.from - 1)] = 1.0f;
    }
    // A feedback loop through another operator (algorithms 4 and 6) is scaled
    // so that it is as strong as self-feedback at the same setting.
    const bool selfFeedback = alg.feedback.from == alg.feedback.to;
    const float scale = selfFeedback ? 1.0f : kMaxFeedback / kMaxModulationIndex;
    patch.matrix[static_cast<size_t>(alg.feedback.to - 1)][static_cast<size_t>(alg.feedback.from - 1)] =
        std::clamp(feedback, 0.0f, 1.0f) * scale;
    for (int op = 1; op <= kNumOperators; ++op)
        patch.ops[static_cast<size_t>(op - 1)].out = alg.isCarrier(op) ? 100.0f : 0.0f;
}

} // namespace fmsynth
