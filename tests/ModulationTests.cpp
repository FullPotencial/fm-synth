#include "fmsynth/Algorithms.h"
#include "fmsynth/Modulation.h"
#include "fmsynth/Synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace fmsynth;

namespace {
constexpr double kRate = 48000.0;

struct Stereo {
    std::vector<float> left, right;
};

Stereo render(Synth& synth, int n) {
    Stereo out{std::vector<float>(static_cast<size_t>(n)), std::vector<float>(static_cast<size_t>(n))};
    synth.process(out.left.data(), out.right.data(), n);
    return out;
}

float peak(const std::vector<float>& x) {
    float p = 0.0f;
    for (float s : x)
        p = std::max(p, std::abs(s));
    return p;
}

double measureHz(const std::vector<float>& x) {
    long first = -1, last = -1;
    int count = 0;
    for (size_t i = 1; i < x.size(); ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (first < 0)
                first = static_cast<long>(i);
            last = static_cast<long>(i);
            ++count;
        }
    }
    return count < 2 ? 0.0 : (count - 1) * kRate / static_cast<double>(last - first);
}

Patch sinePatch() {
    Patch p;
    applyAlgorithm(p, 32, 0.0f);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[0].level = 100.0f;
    return p;
}

Synth makeSynth(const Patch& p) {
    Synth s;
    s.prepare(kRate);
    s.setPatch(p);
    return s;
}

std::string destName(ModDest d) {
    char buf[32];
    modDestName(d, buf, sizeof(buf));
    return buf;
}
} // namespace

TEST_CASE("LFO shapes, delay and fade", "[modulation]") {
    Lfo lfo;
    lfo.setSampleRate(1000.0f);
    LfoParams p;
    p.shape = LfoShape::Sine;
    lfo.start(true, 0.0f, 1);
    float v = 0.0f;
    for (int i = 0; i < 250; ++i) // a quarter cycle at 1 Hz
        v = lfo.process(p, 1.0f);
    CHECK(v == Catch::Approx(1.0f).margin(0.01f));

    p.shape = LfoShape::Square;
    lfo.start(true, 0.0f, 1);
    CHECK(lfo.process(p, 1.0f) == 1.0f);
    for (int i = 0; i < 600; ++i)
        v = lfo.process(p, 1.0f);
    CHECK(v == -1.0f);

    p.shape = LfoShape::Saw;
    for (float startPhase : {0.0f, 0.3f, 0.9f}) {
        lfo.start(true, startPhase, 1);
        for (int i = 0; i < 3000; ++i) {
            v = lfo.process(p, 1.0f);
            REQUIRE(v >= -1.0f);
            REQUIRE(v <= 1.0f);
        }
    }

    // Delay holds the LFO at zero, then the fade ramps it in.
    p.shape = LfoShape::Square;
    p.delay = 0.1f;
    p.fade = 0.1f;
    lfo.start(true, 0.0f, 1);
    for (int i = 0; i < 99; ++i)
        REQUIRE(lfo.process(p, 1.0f) == 0.0f);
    for (int i = 0; i < 50; ++i)
        v = lfo.process(p, 1.0f);
    CHECK(v == Catch::Approx(0.5f).margin(0.02f));
    for (int i = 0; i < 60; ++i)
        v = lfo.process(p, 1.0f);
    CHECK(v == 1.0f);

    // Sample & hold stays within range and changes once per cycle.
    p = {};
    p.shape = LfoShape::SampleHold;
    lfo.start(true, 0.0f, 12345);
    const float first = lfo.process(p, 10.0f);
    for (int i = 0; i < 50; ++i)
        REQUIRE(lfo.process(p, 10.0f) == first);
    for (int i = 0; i < 60; ++i)
        v = lfo.process(p, 10.0f);
    CHECK(v != first);
}

TEST_CASE("LFO tempo sync", "[modulation]") {
    LfoParams p;
    p.rateHz = 3.0f;
    CHECK(lfoRateHz(p, 120.0) == Catch::Approx(3.0f));
    p.sync = LfoSync::Quarter;
    CHECK(lfoRateHz(p, 120.0) == Catch::Approx(2.0f));
    p.sync = LfoSync::Bar;
    CHECK(lfoRateHz(p, 120.0) == Catch::Approx(0.5f));
    p.sync = LfoSync::Sixteenth;
    CHECK(lfoRateHz(p, 90.0) == Catch::Approx(6.0f));
}

TEST_CASE("Destination names", "[modulation]") {
    CHECK(destName(ModDest::Pitch) == "Pitch");
    CHECK(destName(opLevelDest(1)) == "Op 2 Level");
    CHECK(destName(opRatioDest(5)) == "Op 6 Ratio");
    CHECK(destName(opPanDest(0)) == "Op 1 Pan");
    CHECK(destName(matrixDest(0, 1)) == "Op 2 > Op 1");
    CHECK(destName(matrixDest(5, 5)) == "Op 6 Feedback");
    CHECK(destName(ModDest::Volume) == "Volume");
    CHECK(static_cast<int>(ModDest::FilterCutoff) == 56);
}

TEST_CASE("A macro bends pitch through a slot", "[modulation]") {
    Patch p = sinePatch();
    p.modulation.slots[0] = {ModSource::Macro1, ModDest::Pitch, 0.5f, ModSource::None}; // +12 semitones
    p.modulation.macros[0] = 1.0f;
    Synth s = makeSynth(p);
    s.noteOn(69, 1.0f);
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(880.0).epsilon(0.002));

    // "Via" scales the slot: macro 2 at zero switches it off.
    p.modulation.slots[0].via = ModSource::Macro2;
    s.setPatch(p);
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(440.0).epsilon(0.002));
}

TEST_CASE("Operator ratio modulation", "[modulation]") {
    Patch p = sinePatch();
    p.modulation.slots[3] = {ModSource::ModWheel, opRatioDest(0), 1.0f, ModSource::None};
    Synth s = makeSynth(p);
    s.noteOn(57, 1.0f); // 220 Hz
    s.setModWheel(1.0f); // ratio x2
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(440.0).epsilon(0.002));
}

TEST_CASE("Volume, level and pan destinations", "[modulation]") {
    Patch p = sinePatch();
    Synth plain = makeSynth(p);
    plain.noteOn(60, 1.0f);
    render(plain, 4800);
    const float reference = peak(render(plain, 4800).left);
    REQUIRE(reference > 0.01f);

    SECTION("volume -24 dB") {
        p.modulation.slots[0] = {ModSource::Macro1, ModDest::Volume, -1.0f, ModSource::None};
        p.modulation.macros[0] = 1.0f;
        Synth s = makeSynth(p);
        s.noteOn(60, 1.0f);
        render(s, 4800);
        CHECK(peak(render(s, 4800).left) / reference == Catch::Approx(std::pow(10.0, -24.0 / 20.0)).epsilon(0.02));
    }
    SECTION("level -40 steps = -30 dB") {
        p.modulation.slots[0] = {ModSource::Velocity, opLevelDest(0), -0.4f, ModSource::None};
        Synth s = makeSynth(p);
        s.noteOn(60, 1.0f);
        render(s, 4800);
        CHECK(peak(render(s, 4800).left) / reference == Catch::Approx(std::pow(10.0, -30.0 / 20.0)).epsilon(0.02));
    }
    SECTION("pan hard left") {
        p.modulation.slots[0] = {ModSource::Macro1, opPanDest(0), -0.5f, ModSource::None};
        p.modulation.macros[0] = 1.0f;
        Synth s = makeSynth(p);
        s.noteOn(60, 1.0f);
        render(s, 4800);
        const auto out = render(s, 4800);
        CHECK(peak(out.left) > reference * 1.3f);
        CHECK(peak(out.right) < reference * 0.01f);
    }
}

TEST_CASE("Matrix cells can be modulated", "[modulation]") {
    // Operator 2 modulates operator 1 only through a slot.
    Patch p = sinePatch();
    p.ops[1].level = 100.0f;
    p.ops[1].out = 0.0f;
    Synth plain = makeSynth(p);
    plain.noteOn(60, 1.0f);
    render(plain, 4800);
    const auto clean = render(plain, 4800).left;

    p.modulation.slots[0] = {ModSource::Macro1, matrixDest(0, 1), 0.5f, ModSource::None};
    p.modulation.macros[0] = 1.0f;
    Synth s = makeSynth(p);
    s.noteOn(60, 1.0f);
    render(s, 4800);
    const auto modulated = render(s, 4800).left;
    double diff = 0.0;
    for (size_t i = 0; i < clean.size(); ++i)
        diff += std::abs(clean[i] - modulated[i]);
    CHECK(diff / static_cast<double>(clean.size()) > 0.01);
}

TEST_CASE("An LFO makes vibrato", "[modulation]") {
    Patch p = sinePatch();
    p.modulation.lfos[0].rateHz = 2.0f;
    p.modulation.lfos[0].shape = LfoShape::Square;
    p.modulation.slots[0] = {ModSource::Lfo1, ModDest::Pitch, 0.5f, ModSource::None};
    Synth s = makeSynth(p);
    s.noteOn(69, 1.0f);
    render(s, 1200);
    // First half cycle up an octave, second half down an octave.
    const double up = measureHz(render(s, 9600).left);
    render(s, 3600);
    const double down = measureHz(render(s, 9600).left);
    CHECK(up == Catch::Approx(880.0).epsilon(0.005));
    CHECK(down == Catch::Approx(220.0).epsilon(0.005));
}

TEST_CASE("MPE bends only the notes on that channel", "[modulation]") {
    Patch p = sinePatch();
    p.modulation.mpe = true;
    Synth s = makeSynth(p);
    s.noteOn(69, 1.0f, 2);
    s.setPitchBend(12.0f / 48.0f, 3); // another channel: no effect
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(440.0).epsilon(0.002));
    s.setPitchBend(12.0f / 48.0f, 2);
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(880.0).epsilon(0.002));

    // A note-off on another channel leaves the note alone.
    s.noteOff(69, 3);
    CHECK(s.isNoteSounding(69));
    s.noteOff(69, 2);
    render(s, 48000);
    CHECK_FALSE(s.isNoteSounding(69));
}

TEST_CASE("Without MPE, member-channel bends are global", "[modulation]") {
    Patch p = sinePatch();
    p.pitchBendRange = 12.0f;
    Synth s = makeSynth(p);
    s.noteOn(69, 1.0f, 2);
    s.setPitchBend(1.0f, 5);
    render(s, 4800);
    CHECK(measureHz(render(s, 9600).left) == Catch::Approx(880.0).epsilon(0.002));
}
