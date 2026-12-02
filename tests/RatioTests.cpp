#include "fmsynth/Ratio.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace fmsynth;

TEST_CASE("Ratio round-trips through Coarse and Fine", "[ratio]") {
    for (float r : {0.5f, 0.75f, 1.0f, 1.41f, 2.0f, 3.5f, 7.13f, 16.0f}) {
        const auto cf = ratioToCoarseFine(r);
        CHECK(coarseFineToRatio(cf) == Catch::Approx(r).margin(0.01f * r));
    }
    CHECK(ratioToCoarseFine(1.5f).coarseIndex == 1);
    CHECK(ratioToCoarseFine(1.5f).finePercent == Catch::Approx(50.0f));
    CHECK(ratioToCoarseFine(0.5f).coarseIndex == 0);
    CHECK(ratioToCoarseFine(3.0f).finePercent == Catch::Approx(0.0f));
}

TEST_CASE("Snap picks the nearest musical ratio", "[ratio]") {
    CHECK(snapRatio(2.9f) == 3.0f);
    CHECK(snapRatio(1.45f) == 1.5f);
    CHECK(snapRatio(0.4f) == 0.5f);
    CHECK(snapRatio(40.0f) == 16.0f);
}

TEST_CASE("Inharmonicity is zero for whole-number relations", "[ratio]") {
    CHECK(inharmonicity(3.0f, 1.0f) == 0.0f);
    CHECK(inharmonicity(1.5f, 1.0f) == 0.0f);
    CHECK(inharmonicity(1.41f, 1.0f) > 0.5f);
}
