#include "fmsynth/Algorithms.h"
#include "fmsynth/Synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace fmsynth;

namespace {
constexpr double kRate = 48000.0;

struct Stereo {
    std::vector<float> left, right;
};

Stereo render(Synth& synth, int n) {
    Stereo out{std::vector<float>(static_cast<size_t>(n), 9.0f), std::vector<float>(static_cast<size_t>(n), 9.0f)};
    synth.process(out.left.data(), out.right.data(), n);
    return out;
}

float peak(const std::vector<float>& x) {
    float p = 0.0f;
    for (float s : x)
        p = std::max(p, std::abs(s));
    return p;
}

// Frequency from upward zero crossings, measured between the first and last crossing.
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
    if (count < 2)
        return 0.0;
    return (count - 1) * kRate / static_cast<double>(last - first);
}

// One sine carrier (operator 1) and nothing else.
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

Synth makeSynth(const Patch& patch) {
    Synth s;
    s.prepare(kRate);
    s.setPatch(patch);
    return s;
}
} // namespace

TEST_CASE("Note numbers map to equal-tempered frequencies", "[synth]") {
    CHECK(Synth::noteToHz(69) == Catch::Approx(440.0));
    CHECK(Synth::noteToHz(81) == Catch::Approx(880.0));
    CHECK(Synth::noteToHz(60) == Catch::Approx(261.6256).epsilon(1e-6));
}

TEST_CASE("levelToGain follows 0.75 dB per step", "[synth]") {
    CHECK(levelToGain(0.0f) == 0.0f);
    CHECK(levelToGain(100.0f) == Catch::Approx(1.0f));
    CHECK(levelToGain(92.0f) == Catch::Approx(0.501f).margin(0.002f));
}

TEST_CASE("Synth is silent without notes", "[synth]") {
    Synth synth = makeSynth(sinePatch());
    const auto out = render(synth, 512);
    CHECK(peak(out.left) == 0.0f);
    CHECK(peak(out.right) == 0.0f);
}

TEST_CASE("A carrier plays the note's pitch, ratio and bend", "[synth]") {
    Patch p = sinePatch();
    SECTION("note") {
        Synth synth = makeSynth(p);
        synth.noteOn(69, 1.0f);
        CHECK(measureHz(render(synth, 48000).left) == Catch::Approx(440.0).margin(0.5));
    }
    SECTION("coarse ratio 2 and fine 50%") {
        p.ops[0].coarse = 2.0f;
        p.ops[0].fine = 0.5f;
        Synth synth = makeSynth(p);
        synth.noteOn(57, 1.0f); // 220 Hz
        CHECK(measureHz(render(synth, 48000).left) == Catch::Approx(660.0).margin(0.5));
    }
    SECTION("fixed frequency ignores the note") {
        p.ops[0].fixed = true;
        p.ops[0].fixedHz = 1000.0f;
        Synth synth = makeSynth(p);
        synth.noteOn(30, 1.0f);
        CHECK(measureHz(render(synth, 48000).left) == Catch::Approx(1000.0).margin(0.5));
    }
    SECTION("pitch bend up two semitones") {
        Synth synth = makeSynth(p);
        synth.setPitchBend(1.0f);
        synth.noteOn(69, 1.0f);
        CHECK(measureHz(render(synth, 48000).left) == Catch::Approx(493.88).margin(0.5));
    }
}

TEST_CASE("A modulator changes the sound but not the pitch", "[synth]") {
    Patch plain = sinePatch();
    Patch fm = plain;
    applyAlgorithm(fm, 1, 0.0f); // 2 -> 1
    fm.ops[1].level = 90.0f;
    fm.ops[2].level = 0.0f;

    Synth a = makeSynth(plain);
    Synth b = makeSynth(fm);
    a.noteOn(57, 1.0f);
    b.noteOn(57, 1.0f);
    const auto x = render(a, 4800).left;
    const auto y = render(b, 4800).left;
    double diff = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
        diff += std::abs(x[i] - y[i]);
    CHECK(diff / static_cast<double>(x.size()) > 0.01);
    CHECK(peak(y) <= 1.0f);
}

TEST_CASE("Full feedback on every algorithm stays finite and bounded", "[synth]") {
    for (int alg = 1; alg <= kNumAlgorithms; ++alg) {
        Patch p;
        applyAlgorithm(p, alg, 1.0f);
        for (auto& op : p.ops)
            op.level = 100.0f;
        Synth synth = makeSynth(p);
        for (int note : {24, 60, 96, 120})
            synth.noteOn(note, 1.0f);
        const auto out = render(synth, 9600);
        INFO("algorithm " << alg);
        for (float s : out.left)
            REQUIRE(std::isfinite(s));
        CHECK(peak(out.left) < 16.0f); // 6 carriers x 4 notes at the -6 dB headroom: at most 12
    }
}

TEST_CASE("Notes end after release and free their voices", "[synth]") {
    Synth synth = makeSynth(sinePatch());
    synth.noteOn(60, 1.0f);
    synth.noteOn(64, 1.0f);
    render(synth, 480);
    CHECK(synth.getActiveVoiceCount() == 2);
    synth.noteOff(60);
    synth.noteOff(64);
    render(synth, 48000);
    CHECK(synth.getActiveVoiceCount() == 0);
    CHECK(peak(render(synth, 256).left) == 0.0f);
}

TEST_CASE("Voice count never exceeds the patch limit", "[synth]") {
    Patch p = sinePatch();
    p.maxVoices = 4;
    Synth synth = makeSynth(p);
    for (int note = 40; note < 60; ++note) {
        synth.noteOn(note, 1.0f);
        render(synth, 64);
        REQUIRE(synth.getActiveVoiceCount() <= 4);
    }
    CHECK(synth.getActiveVoiceCount() == 4);
}

TEST_CASE("Stealing prefers released voices over held ones", "[synth]") {
    Patch p = sinePatch();
    p.maxVoices = 2;
    for (auto& op : p.ops)
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 5.0f); // long release
    Synth synth = makeSynth(p);
    synth.noteOn(60, 1.0f); // held
    synth.noteOn(62, 1.0f);
    synth.noteOff(62); // ringing out
    render(synth, 64);
    synth.noteOn(64, 1.0f); // must take 62's voice, not 60's
    render(synth, 64);
    CHECK(synth.isNoteSounding(60));
    CHECK(synth.isNoteSounding(64));
    CHECK_FALSE(synth.isNoteSounding(62));

    synth.noteOn(65, 1.0f); // both held now: the quieter one goes
    CHECK(synth.getActiveVoiceCount() == 2);
    synth.allSoundOff();
    CHECK(synth.getActiveVoiceCount() == 0);
}

TEST_CASE("Sustain pedal holds notes until it is lifted", "[synth]") {
    Synth synth = makeSynth(sinePatch());
    synth.setSustainPedal(true);
    synth.noteOn(60, 1.0f);
    render(synth, 480);
    synth.noteOff(60);
    render(synth, 24000);
    CHECK(synth.getActiveVoiceCount() == 1);
    synth.setSustainPedal(false);
    render(synth, 24000);
    CHECK(synth.getActiveVoiceCount() == 0);
}

TEST_CASE("Pan moves a carrier between the channels", "[synth]") {
    Patch p = sinePatch();
    p.ops[0].pan = -1.0f;
    Synth synth = makeSynth(p);
    synth.noteOn(69, 1.0f);
    const auto out = render(synth, 4800);
    CHECK(peak(out.left) > 0.1f);
    CHECK(peak(out.right) < 1e-4f);
}

TEST_CASE("Level changes glide instead of jumping", "[synth]") {
    Patch p = sinePatch();
    Synth synth = makeSynth(p);
    synth.noteOn(69, 1.0f);
    render(synth, 4800);
    p.ops[0].level = 0.0f;
    synth.setPatch(p);
    const auto out = render(synth, 48);
    CHECK(peak(out.left) > 0.05f); // still sounding right after the change
    render(synth, 4800);
    CHECK(peak(render(synth, 480).left) < 1e-3f);
}
