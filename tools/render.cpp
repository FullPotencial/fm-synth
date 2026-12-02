// Renders a short phrase with one of the demo patches to a 16-bit stereo WAV.
// Usage: fmsynth_render <patch> out.wav [oversampling=4]
//        fmsynth_render --list
// The demo patches follow the recipes in chapter 11 of the research doc.
#include "fmsynth/Algorithms.h"
#include "fmsynth/Synth.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace fmsynth;

namespace {

constexpr int kSampleRate = 48000;

struct NoteEvent {
    double start;    // seconds
    double duration; // seconds
    int note;
    float velocity;
};

struct Demo {
    const char* name;
    const char* description;
    Patch (*make)();
    std::vector<NoteEvent> phrase;
    double length; // seconds
};

// All operators silent, sine, ratio 1, a plain envelope; algorithm applied.
Patch base(int algorithm, float feedback) {
    Patch p;
    applyAlgorithm(p, algorithm, feedback);
    for (auto& op : p.ops) {
        op.level = 0.0f;
        op.envelope = EnvelopeShape::adsr(0.002f, 1.0f, 0.8f, 0.3f);
    }
    return p;
}

OperatorParams& op(Patch& p, int number) { return p.ops[static_cast<size_t>(number - 1)]; }

// Bell: a non-integer ratio (1 : 3.5) gives inharmonic partials; the
// modulator dies away faster than the carrier, so the strike is bright and
// the tail turns pure. A second, slightly detuned pair adds slow beating.
Patch bell() {
    Patch p = base(5, 0.0f); // three pairs: 2->1, 4->3, 6->5
    op(p, 1).envelope = EnvelopeShape::adsr(0.001f, 6.0f, 0.0f, 4.0f);
    op(p, 2) = op(p, 1);
    op(p, 1).level = 99.0f;
    op(p, 2).coarse = 3.0f;
    op(p, 2).fine = 0.5f / 3.0f; // 3.5
    op(p, 2).level = 84.0f;
    op(p, 2).out = 0.0f;
    op(p, 2).envelope = EnvelopeShape::adsr(0.001f, 2.5f, 0.0f, 2.0f);

    op(p, 3) = op(p, 1);
    op(p, 3).level = 90.0f;
    op(p, 3).detuneCents = 6.0f;
    op(p, 3).out = 100.0f;
    op(p, 4) = op(p, 2);
    op(p, 4).detuneCents = 6.0f;
    op(p, 4).out = 0.0f;
    op(p, 1).pan = -0.4f;
    op(p, 3).pan = 0.4f;
    p.effects.reverb.enabled = true;
    p.effects.reverb.size = 0.8f;
    p.effects.reverb.decay = 4.0f;
    p.effects.reverb.mix = 0.3f;
    return p;
}

// Electric piano: one pair gives the body (1 : 1, gentle), the other the
// metallic "tine" (1 : 14) that only lasts a moment. Velocity matters.
Patch epiano() {
    Patch p = base(5, 0.0f);
    op(p, 1).level = 99.0f;
    op(p, 1).envelope = EnvelopeShape::adsr(0.001f, 3.5f, 0.0f, 0.4f);
    op(p, 2).level = 78.0f;
    op(p, 2).envelope = EnvelopeShape::adsr(0.001f, 1.2f, 0.15f, 0.4f);
    op(p, 3).level = 88.0f;
    op(p, 3).envelope = EnvelopeShape::adsr(0.001f, 1.5f, 0.0f, 0.3f);
    op(p, 4).coarse = 14.0f;
    op(p, 4).level = 72.0f;
    op(p, 4).envelope = EnvelopeShape::adsr(0.0005f, 0.12f, 0.0f, 0.1f);
    // Soft notes are mellow: velocity mostly drives the modulators.
    op(p, 2).velocityToLevel = 0.5f;
    op(p, 4).velocityToLevel = 0.8f;
    // The tine fades out up the keyboard, like on the real instrument.
    op(p, 4).keyRightDepth = -6.0f;
    // Higher notes decay faster.
    for (auto& o : p.ops)
        o.rateScaling = 0.4f;
    p.velocitySensitivity = 0.5f;
    // The chorus that went with every DX piano.
    p.effects.chorus.enabled = true;
    p.effects.chorus.rate = 0.7f;
    p.effects.chorus.depth = 0.6f;
    p.effects.chorus.mix = 0.45f;
    p.effects.reverb.enabled = true;
    p.effects.reverb.mix = 0.15f;
    return p;
}

// FM bass: a 1 : 1 pair whose index drops fast (the "pluck"), plus a sub
// carrier an octave down.
Patch bass() {
    Patch p = base(5, 0.0f);
    op(p, 1).level = 99.0f;
    op(p, 1).envelope = EnvelopeShape::adsr(0.001f, 0.9f, 0.5f, 0.08f);
    op(p, 2).level = 89.0f;
    op(p, 2).envelope = EnvelopeShape::adsr(0.001f, 0.25f, 0.25f, 0.08f);
    op(p, 2).velocityToLevel = 0.6f; // harder = more bite
    op(p, 3).coarse = 0.5f;
    op(p, 3).level = 92.0f;
    op(p, 3).envelope = EnvelopeShape::adsr(0.001f, 1.5f, 0.8f, 0.08f);
    return p;
}

// Growl bass: the bass above pushed through the wavefolder, then a resonant
// low-pass whose envelope gives every note a "wow".
Patch growl() {
    Patch p = bass();
    p.drive.enabled = true;
    p.drive.type = DriveType::Wavefolder;
    p.drive.amount = 0.35f;
    p.filter.enabled = true;
    p.filter.steep = true;
    p.filter.cutoff = 180.0f;
    p.filter.resonance = 0.55f;
    p.filter.envelopeAmount = 0.6f;
    p.filter.keyTrack = 0.5f;
    p.filter.envelope = EnvelopeShape::adsr(0.04f, 0.35f, 0.2f, 0.1f);
    p.effects.delay.enabled = true;
    p.effects.delay.sync = DelaySync::DottedEighth;
    p.effects.delay.pingPong = true;
    p.effects.delay.mix = 0.2f;
    return p;
}

// Feedback: one operator modulating itself turns a sine into something close
// to a saw. Here operator 6 alone (algorithm 32) with a fixed amount of
// feedback: a warm lead.
Patch feedbackLead() {
    Patch p = base(32, 0.75f);
    for (auto& o : p.ops)
        o.out = 0.0f;
    op(p, 6).out = 100.0f;
    op(p, 6).level = 99.0f;
    op(p, 6).envelope = EnvelopeShape::adsr(0.01f, 0.5f, 0.85f, 0.25f);
    return p;
}

// A deliberately aliasing-prone patch: a 1:1 pair at full index, played
// high. Compare a render at 1x with one at 4x or 8x.
Patch bright() {
    Patch p = base(1, 0.0f);
    op(p, 1).level = 99.0f;
    op(p, 1).envelope = EnvelopeShape::adsr(0.005f, 2.0f, 0.6f, 0.3f);
    op(p, 2).level = 99.0f;
    op(p, 2).coarse = 2.0f;
    op(p, 2).envelope = EnvelopeShape::adsr(0.005f, 4.0f, 0.8f, 0.3f);
    return p;
}

// Wobble: the growl bass with the global LFO 3, synced to 1/8 notes, sweeping
// the filter cutoff. Long notes so the wobble is easy to hear.
Patch wobble() {
    Patch p = growl();
    p.effects.delay.enabled = false;
    op(p, 1).envelope = EnvelopeShape::adsr(0.001f, 0.9f, 0.8f, 0.08f);
    op(p, 2).envelope = EnvelopeShape::adsr(0.001f, 0.25f, 0.6f, 0.08f);
    p.filter.envelopeAmount = 0.0f;
    p.filter.cutoff = 400.0f;
    auto& m = p.modulation;
    m.lfos[2].shape = LfoShape::Sine;
    m.lfos[2].sync = LfoSync::Eighth;
    m.slots[0] = {ModSource::Lfo3, ModDest::FilterCutoff, 0.3f, ModSource::None};  // +-2.4 octaves
    m.slots[1] = {ModSource::Lfo3, matrixDest(0, 1), 0.15f, ModSource::None};      // and the FM index
    return p;
}

// Vibrato lead: the feedback lead with delayed vibrato (LFO 1 starts after
// 0.35 s and fades in), while mod envelope 1 swells the feedback.
Patch vibratoLead() {
    Patch p = feedbackLead();
    op(p, 6).envelope = EnvelopeShape::adsr(0.03f, 0.5f, 0.9f, 0.4f);
    auto& m = p.modulation;
    m.lfos[0].rateHz = 5.5f;
    m.lfos[0].delay = 0.35f;
    m.lfos[0].fade = 0.6f;
    m.envelopes[0] = EnvelopeShape::adsr(1.2f, 1.0f, 1.0f, 0.4f);
    m.slots[0] = {ModSource::Lfo1, ModDest::Pitch, 0.4f / kModPitchSemitones, ModSource::None}; // +-0.4 st
    m.slots[1] = {ModSource::ModEnv1, matrixDest(5, 5), 0.25f, ModSource::None};
    m.slots[2] = {ModSource::Velocity, ModDest::Volume, 0.25f, ModSource::None};
    p.effects.reverb.enabled = true;
    p.effects.reverb.mix = 0.2f;
    return p;
}

// Moving pad: two detuned 1:1 pairs; slow LFOs pan the carriers apart and
// drift the modulator ratios, so the chord keeps shifting.
Patch movingPad() {
    Patch p = base(5, 0.0f);
    for (int c : {1, 3}) {
        op(p, c).level = 90.0f;
        op(p, c).envelope = EnvelopeShape::adsr(0.8f, 2.0f, 0.9f, 1.5f);
        op(p, c + 1).level = 70.0f;
        op(p, c + 1).envelope = EnvelopeShape::adsr(1.5f, 3.0f, 0.7f, 1.5f);
    }
    op(p, 3).detuneCents = 7.0f;
    op(p, 4).coarse = 2.0f;
    auto& m = p.modulation;
    m.lfos[0] = {LfoShape::Triangle, 0.15f, LfoSync::Off, 0.0f, 0.0f, false};
    m.lfos[1] = {LfoShape::SmoothRandom, 0.4f, LfoSync::Off, 0.0f, 0.0f, true};
    m.slots[0] = {ModSource::Lfo1, opPanDest(0), 0.4f, ModSource::None};
    m.slots[1] = {ModSource::Lfo1, opPanDest(2), -0.4f, ModSource::None};
    m.slots[2] = {ModSource::Lfo2, opRatioDest(1), 0.004f, ModSource::None};
    m.slots[3] = {ModSource::Lfo2, opLevelDest(3), 0.12f, ModSource::None};
    m.slots[4] = {ModSource::KeyTrack, opLevelDest(1), -0.15f, ModSource::None};
    p.effects.chorus.enabled = true;
    p.effects.reverb.enabled = true;
    p.effects.reverb.size = 0.8f;
    p.effects.reverb.mix = 0.35f;
    return p;
}

std::vector<NoteEvent> chord(double start, double dur, std::initializer_list<int> notes, float vel) {
    std::vector<NoteEvent> out;
    for (int n : notes)
        out.push_back({start, dur, n, vel});
    return out;
}

std::vector<NoteEvent> concat(std::initializer_list<std::vector<NoteEvent>> parts) {
    std::vector<NoteEvent> out;
    for (const auto& part : parts)
        out.insert(out.end(), part.begin(), part.end());
    return out;
}

std::vector<Demo> demos() {
    return {
        {"bell", "Bell: ratio 1:3.5, modulator decays first", bell,
         {{0.0, 0.3, 72, 0.9f}, {1.2, 0.3, 79, 0.8f}, {2.4, 0.3, 76, 0.85f}, {3.6, 0.3, 84, 1.0f}}, 9.0},
        {"epiano", "Electric piano: body pair 1:1 + tine pair 1:14", epiano,
         concat({chord(0.0, 1.1, {57, 64, 67, 72}, 0.55f), chord(1.2, 1.1, {55, 62, 65, 71}, 0.7f),
                 chord(2.4, 1.1, {53, 60, 64, 69}, 0.85f), chord(3.6, 1.8, {52, 59, 62, 68}, 1.0f)}),
         7.0},
        {"bass", "FM bass: plucked 1:1 pair + sub at ratio 0.5", bass,
         {{0.0, 0.2, 36, 1.0f}, {0.25, 0.2, 36, 0.6f}, {0.5, 0.2, 48, 0.9f}, {0.75, 0.2, 36, 0.7f},
          {1.0, 0.2, 39, 1.0f}, {1.25, 0.2, 39, 0.6f}, {1.5, 0.2, 41, 0.9f}, {1.75, 0.4, 43, 1.0f},
          {2.25, 0.2, 34, 1.0f}, {2.5, 0.2, 46, 0.8f}, {2.75, 0.2, 34, 0.7f}, {3.0, 0.8, 36, 1.0f}},
         4.5},
        {"growl", "Bass through wavefolder + resonant filter sweep + ping-pong delay", growl,
         {{0.0, 0.2, 36, 1.0f}, {0.25, 0.2, 36, 0.6f}, {0.5, 0.2, 48, 0.9f}, {0.75, 0.2, 36, 0.7f},
          {1.0, 0.2, 39, 1.0f}, {1.25, 0.2, 39, 0.6f}, {1.5, 0.2, 41, 0.9f}, {1.75, 0.4, 43, 1.0f},
          {2.25, 0.2, 34, 1.0f}, {2.5, 0.2, 46, 0.8f}, {2.75, 0.2, 34, 0.7f}, {3.0, 0.8, 36, 1.0f}},
         5.0},
        {"feedback", "Self-feedback on one operator: sine becomes saw-like", feedbackLead,
         {{0.0, 0.4, 60, 1.0f}, {0.5, 0.4, 63, 1.0f}, {1.0, 0.4, 67, 1.0f}, {1.5, 0.9, 70, 1.0f},
          {2.5, 1.2, 72, 1.0f}},
         4.5},
        {"wobble", "Bass with a tempo-synced LFO on filter cutoff and FM index", wobble,
         {{0.0, 1.9, 36, 1.0f}, {2.0, 1.9, 39, 1.0f}, {4.0, 0.9, 34, 1.0f}, {5.0, 0.9, 31, 1.0f}}, 6.5},
        {"vibrato", "Feedback lead with delayed vibrato and a feedback swell", vibratoLead,
         {{0.0, 1.8, 67, 0.8f}, {2.0, 0.4, 70, 1.0f}, {2.5, 2.5, 72, 1.0f}}, 6.0},
        {"pad", "Pad with slow LFOs on pan, ratio and level", movingPad,
         concat({chord(0.0, 3.8, {48, 55, 64, 71}, 0.7f), chord(4.0, 4.0, {45, 52, 60, 67}, 0.7f)}), 11.0},
        {"bright", "Full-index 1:2 pair played high: listen for aliasing at 1x vs 4x", bright,
         {{0.0, 0.5, 84, 1.0f}, {0.6, 0.5, 88, 1.0f}, {1.2, 0.5, 91, 1.0f}, {1.8, 0.5, 96, 1.0f},
          {2.4, 1.2, 100, 1.0f}},
         4.0},
    };
}

template <typename T>
void writeLE(std::ofstream& out, T value) {
    for (size_t i = 0; i < sizeof(T); ++i)
        out.put(static_cast<char>((static_cast<std::uint64_t>(value) >> (8 * i)) & 0xFF));
}

bool writeWav(const std::string& path, const std::vector<float>& left, const std::vector<float>& right) {
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return false;
    const auto frames = static_cast<std::uint32_t>(left.size());
    const std::uint32_t dataBytes = frames * 4;
    out.write("RIFF", 4);
    writeLE<std::uint32_t>(out, 36 + dataBytes);
    out.write("WAVEfmt ", 8);
    writeLE<std::uint32_t>(out, 16);
    writeLE<std::uint16_t>(out, 1); // PCM
    writeLE<std::uint16_t>(out, 2); // stereo
    writeLE<std::uint32_t>(out, kSampleRate);
    writeLE<std::uint32_t>(out, kSampleRate * 4);
    writeLE<std::uint16_t>(out, 4);
    writeLE<std::uint16_t>(out, 16);
    out.write("data", 4);
    writeLE<std::uint32_t>(out, dataBytes);
    const auto toPcm = [](float s) {
        return static_cast<std::int16_t>(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f));
    };
    for (std::uint32_t i = 0; i < frames; ++i) {
        writeLE<std::uint16_t>(out, static_cast<std::uint16_t>(toPcm(left[i])));
        writeLE<std::uint16_t>(out, static_cast<std::uint16_t>(toPcm(right[i])));
    }
    return static_cast<bool>(out);
}

} // namespace

int main(int argc, char** argv) {
    const auto all = demos();
    if (argc == 2 && std::strcmp(argv[1], "--list") == 0) {
        for (const auto& d : all)
            std::printf("%-10s %s\n", d.name, d.description);
        return 0;
    }
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <patch> out.wav [oversampling 1|2|4|8]   (patches: --list)\n", argv[0]);
        return 1;
    }
    const Demo* demo = nullptr;
    for (const auto& d : all)
        if (std::strcmp(d.name, argv[1]) == 0)
            demo = &d;
    if (demo == nullptr) {
        std::fprintf(stderr, "unknown patch '%s' (try --list)\n", argv[1]);
        return 1;
    }

    Synth synth;
    Patch patch = demo->make();
    patch.oversampling = argc > 3 ? std::atoi(argv[3]) : 4;
    synth.prepare(kSampleRate);
    synth.setPatch(patch);

    struct Event {
        long sample;
        bool on;
        int note;
        float velocity;
    };
    std::vector<Event> events;
    for (const auto& n : demo->phrase) {
        events.push_back({std::lround(n.start * kSampleRate), true, n.note, n.velocity});
        events.push_back({std::lround((n.start + n.duration) * kSampleRate), false, n.note, 0.0f});
    }
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.sample < b.sample; });

    const long total = std::lround(demo->length * kSampleRate);
    std::vector<float> left(static_cast<size_t>(total)), right(static_cast<size_t>(total));
    long pos = 0;
    for (const auto& e : events) {
        const long until = std::min(e.sample, total);
        if (until > pos) {
            synth.process(left.data() + pos, right.data() + pos, static_cast<int>(until - pos));
            pos = until;
        }
        if (e.on)
            synth.noteOn(e.note, e.velocity);
        else
            synth.noteOff(e.note);
    }
    if (pos < total)
        synth.process(left.data() + pos, right.data() + pos, static_cast<int>(total - pos));

    float peak = 0.0f;
    for (size_t i = 0; i < left.size(); ++i)
        peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});

    if (!writeWav(argv[2], left, right)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("wrote %s (%.1f s, %dx oversampling, peak %.2f)\n", argv[2], demo->length, synth.getOversampling(),
                peak);
    return 0;
}
