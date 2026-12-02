#include "fmsynth/Algorithms.h"

#include <catch2/catch_test_macros.hpp>

using namespace fmsynth;

TEST_CASE("All 32 algorithms are well formed", "[algorithms]") {
    for (int n = 1; n <= kNumAlgorithms; ++n) {
        INFO("algorithm " << n);
        const Algorithm& alg = getAlgorithm(n);
        CHECK(alg.carrierMask != 0);
        CHECK(alg.isCarrier(1)); // operator 1 is a carrier in every DX7 algorithm

        bool modulates[7] = {};
        for (int e = 0; e < alg.numEdges; ++e) {
            const auto edge = alg.edges[e];
            REQUIRE(edge.from >= 1);
            REQUIRE(edge.from <= 6);
            REQUIRE(edge.to >= 1);
            REQUIRE(edge.to <= 6);
            CHECK(edge.from > edge.to); // DX7 signal flows from higher to lower numbers
            CHECK_FALSE(alg.isCarrier(edge.from));
            modulates[edge.from] = true;
        }
        // Every operator is either heard or modulates something.
        for (int op = 1; op <= 6; ++op)
            CHECK((alg.isCarrier(op) || modulates[op]));
    }
}

TEST_CASE("Carrier counts match the DX7", "[algorithms]") {
    const int expected[kNumAlgorithms] = {2, 2, 2, 2, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1,
                                          1, 1, 3, 3, 4, 4, 4, 5, 5, 3, 3, 3, 4, 4, 5, 6};
    for (int n = 1; n <= kNumAlgorithms; ++n) {
        int count = 0;
        for (int op = 1; op <= 6; ++op)
            count += getAlgorithm(n).isCarrier(op) ? 1 : 0;
        INFO("algorithm " << n);
        CHECK(count == expected[n - 1]);
    }
}

TEST_CASE("applyAlgorithm fills the matrix and Out", "[algorithms]") {
    Patch patch;
    patch.matrix[0][0] = 0.7f; // leftovers must be cleared
    applyAlgorithm(patch, 5, 0.5f);
    CHECK(patch.matrix[0][0] == 0.0f);
    CHECK(patch.matrix[0][1] == 1.0f); // 2 -> 1
    CHECK(patch.matrix[2][3] == 1.0f); // 4 -> 3
    CHECK(patch.matrix[4][5] == 1.0f); // 6 -> 5
    CHECK(patch.matrix[5][5] == 0.5f); // feedback on 6
    CHECK(patch.ops[0].out == 100.0f);
    CHECK(patch.ops[1].out == 0.0f);
    CHECK(patch.ops[4].out == 100.0f);

    applyAlgorithm(patch, 4, 1.0f); // loop: 4 modulates 6
    CHECK(patch.matrix[5][3] > 0.0f);
    CHECK(patch.matrix[5][5] == 0.0f);
}
