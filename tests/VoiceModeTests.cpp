// Mono, legato, glide, unison and the restart de-click.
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

std::vector<float> renderLeft(Synth& synth, int n) {
    std::vector<float> left(static_cast<size_t>(n)), right(static_cast<size_t>(n));
    synth.process(left.data(), right.data(), n);
    return left;
}

double measureHz(const std::vector<float>& x) {
    long first = -1, last = -1;
    int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (first < 0)
                first = static_cast<long>(i);
            last = static_cast<long>(i);
            ++count;
        }
    return count < 2 ? 0.0 : (count - 1) * kRate / static_cast<double>(last - first);
}

Patch sinePatch(VoiceMode mode) {
    Patch p;
    applyAlgorithm(p, 32, 0.0f);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.05f);
    }
    p.ops[0].level = 100.0f;
    p.voiceMode = mode;
    p.oversampling = 1;
    return p;
}

Synth makeSynth(const Patch& patch) {
    Synth s;
    s.prepare(kRate);
    s.setPatch(patch);
    return s;
}
} // namespace

TEST_CASE("Legato moves one voice to the new note without a second voice", "[voicemode]") {
    Synth synth = makeSynth(sinePatch(VoiceMode::Legato));
    synth.noteOn(57, 1.0f); // 220 Hz
    renderLeft(synth, 4800);
    synth.noteOn(69, 1.0f); // 440 Hz, overlapping
    CHECK(synth.getActiveVoiceCount() == 1);
    CHECK(measureHz(renderLeft(synth, 24000)) == Catch::Approx(440.0).margin(1.0));
}

TEST_CASE("Mono falls back to the key still held (last-note priority)", "[voicemode]") {
    for (auto mode : {VoiceMode::Mono, VoiceMode::Legato}) {
        Synth synth = makeSynth(sinePatch(mode));
        synth.noteOn(57, 1.0f);
        synth.noteOn(69, 1.0f);
        renderLeft(synth, 4800);
        synth.noteOff(69);
        CHECK(synth.getActiveVoiceCount() == 1);
        CHECK(measureHz(renderLeft(synth, 24000)) == Catch::Approx(220.0).margin(1.0));
        synth.noteOff(57);
        renderLeft(synth, 9600);
        CHECK(synth.getActiveVoiceCount() == 0);
    }
}

TEST_CASE("Glide slides between overlapping notes", "[voicemode]") {
    Patch p = sinePatch(VoiceMode::Legato);
    p.glideTime = 0.2f;
    Synth synth = makeSynth(p);
    synth.noteOn(57, 1.0f);
    renderLeft(synth, 4800);
    synth.noteOn(69, 1.0f);
    // 20 ms in: still well below the target.
    const double early = measureHz(renderLeft(synth, 960));
    CHECK(early > 200.0);
    CHECK(early < 400.0);
    renderLeft(synth, 24000);
    CHECK(measureHz(renderLeft(synth, 24000)) == Catch::Approx(440.0).margin(1.0));

    SECTION("no glide between separate (non-overlapping) notes") {
        synth.noteOff(57);
        synth.noteOff(69);
        renderLeft(synth, 9600);
        synth.noteOn(57, 1.0f);
        CHECK(measureHz(renderLeft(synth, 960)) == Catch::Approx(220.0).margin(3.0));
    }
}

TEST_CASE("Unison stacks voices per note and releases them together", "[voicemode]") {
    Patch p = sinePatch(VoiceMode::Poly);
    p.unisonVoices = 4;
    p.unisonDetune = 20.0f;
    p.unisonSpread = 1.0f;
    Synth synth = makeSynth(p);
    synth.noteOn(60, 1.0f);
    renderLeft(synth, 480);
    CHECK(synth.getActiveVoiceCount() == 4);
    synth.noteOn(64, 1.0f);
    renderLeft(synth, 480);
    CHECK(synth.getActiveVoiceCount() == 8);
    synth.noteOff(60);
    synth.noteOff(64);
    renderLeft(synth, 9600);
    CHECK(synth.getActiveVoiceCount() == 0);

    SECTION("in mono too") {
        p.voiceMode = VoiceMode::Mono;
        Synth mono = makeSynth(p);
        mono.noteOn(60, 1.0f);
        mono.noteOn(62, 1.0f);
        renderLeft(mono, 480);
        CHECK(mono.getActiveVoiceCount() == 4);
    }
}

TEST_CASE("Retriggering a sounding voice does not click", "[voicemode]") {
    // A sine restarted at phase 0 mid-cycle would jump; the de-click should
    // keep every step small.
    Patch p = sinePatch(VoiceMode::Mono);
    p.ops[0].envelope = EnvelopeShape::adsr(0.0f, 0.0f, 1.0f, 0.01f);
    Synth synth = makeSynth(p);
    synth.noteOn(45, 1.0f);
    auto a = renderLeft(synth, 1000); // stop mid-cycle
    synth.noteOff(45);
    synth.noteOn(45, 1.0f);
    auto b = renderLeft(synth, 1000);
    float worst = std::abs(b[0] - a.back());
    for (size_t i = 1; i < b.size(); ++i)
        worst = std::max(worst, std::abs(b[i] - b[i - 1]));
    // A 110 Hz sine at this level moves at most ~0.0036 per sample.
    CHECK(worst < 0.01f);
}
