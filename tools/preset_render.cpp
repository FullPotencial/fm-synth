// Renders the factory presets through the plugin's own parameter code, so
// what you hear is what the plugin plays. Each category gets a phrase that
// suits it at 145 BPM (a rolling 16th bassline with a kick, an acid line
// with slides and accents, ...).
//
// Usage: fmsynth_presets --list
//        fmsynth_presets --check                 render all, fail on silence/clipping/NaN
//        fmsynth_presets <out-dir> [name-filter]  write one WAV per preset
#include "Parameters.h"
#include "Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include "fmsynth/Synth.h"

#include <cmath>
#include <cstdio>
#include <fstream>

namespace {

constexpr int kRate = 48000;
constexpr double kBpm = 145.0;
constexpr double kSixteenth = 60.0 / kBpm / 4.0;

// A plugin shell that only holds the parameters.
class ParameterHost final : public juce::AudioProcessor {
public:
    ParameterHost() : state(*this, nullptr, "FMSynthState", params::createLayout()) {}
    const juce::String getName() const override { return "host"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    juce::AudioProcessorValueTreeState state;
};

struct Note {
    double start; // in 16ths
    double length; // in 16ths
    int note;
    float velocity;
};

struct Phrase {
    std::vector<Note> notes;
    double sixteenths; // total length
    bool kick = false;
};

Phrase phraseFor(const juce::String& category, const juce::String& name) {
    Phrase p;
    if (category == "Bass") {
        // Two bars of the classic gallop in F#: kick on the beat, bass on
        // the other three 16ths, with a small turn at the end.
        const int beats[8] = {30, 30, 30, 30, 30, 30, 33, 31};
        for (int b = 0; b < 8; ++b)
            for (int s = 1; s < 4; ++s)
                p.notes.push_back({b * 4.0 + s, 0.8, beats[b], 0.8f});
        p.sixteenths = 36;
        p.kick = true;
    } else if (category == "Acid") {
        // 16th line in E with slides (overlapping notes) and accents.
        struct Step {
            int note;
            bool slide;
            bool accent;
            bool rest;
        };
        const Step steps[16] = {{40, false, true, false}, {40, false, false, false}, {52, true, false, false},
                                {47, false, false, false}, {40, false, true, false}, {0, false, false, true},
                                {43, true, false, false},  {45, false, false, false}, {40, false, true, false},
                                {52, false, false, false}, {50, true, true, false},  {47, false, false, false},
                                {40, false, false, false}, {43, false, true, false}, {0, false, false, true},
                                {38, true, false, false}};
        for (int rep = 0; rep < 2; ++rep)
            for (int i = 0; i < 16; ++i) {
                const auto& s = steps[i];
                if (s.rest)
                    continue;
                p.notes.push_back({rep * 16.0 + i, s.slide ? 1.1 : 0.55, s.note, s.accent ? 1.0f : 0.6f});
            }
        p.sixteenths = 36;
        p.kick = true;
    } else if (category == "Lead") {
        const int melody[] = {64, 67, 71, 69, 67, 64, 62, 64};
        for (int i = 0; i < 8; ++i)
            p.notes.push_back({i * 3.0, i == 7 ? 6.0 : 2.5, melody[i], 0.85f});
        p.sixteenths = 40;
    } else if (category == "Pluck") {
        const int arp[] = {64, 71, 76, 71, 67, 74, 79, 74};
        for (int i = 0; i < 24; ++i)
            p.notes.push_back({i * 1.0, 0.5, arp[i % 8], i % 4 == 0 ? 0.95f : 0.7f});
        p.sixteenths = 40;
    } else if (category == "FX") {
        if (name.contains("Riser")) {
            p.notes.push_back({0.0, 128.0, 52, 0.9f});
            p.sixteenths = 140;
        } else if (name.contains("Downlifter")) {
            p.notes.push_back({0.0, 2.0, 64, 0.9f});
            p.sixteenths = 48;
        } else {
            const int n[] = {64, 60, 67, 57};
            for (int i = 0; i < 4; ++i)
                p.notes.push_back({i * 6.0, i == 3 ? 8.0 : 3.0, n[i], 0.9f});
            p.sixteenths = 40;
        }
    } else if (category == "Pad") {
        for (int n : {52, 59, 64, 67})
            p.notes.push_back({0.0, 24.0, n, 0.8f});
        p.sixteenths = 48;
    } else { // Init
        p.notes.push_back({0.0, 4.0, 60, 0.8f});
        p.sixteenths = 12;
    }
    return p;
}

// A plain sine kick, only so the bass is heard against something.
void addKick(std::vector<float>& left, std::vector<float>& right, double sixteenths) {
    for (double beat = 0.0; beat < sixteenths; beat += 4.0) {
        const auto start = static_cast<size_t>(beat * kSixteenth * kRate);
        double phase = 0.0;
        for (size_t i = 0; i < static_cast<size_t>(0.25 * kRate) && start + i < left.size(); ++i) {
            const double t = static_cast<double>(i) / kRate;
            const double hz = 45.0 + 200.0 * std::exp(-t * 35.0);
            phase += 2.0 * 3.14159265358979 * hz / kRate;
            const float s = static_cast<float>(0.5 * std::sin(phase) * std::exp(-t * 9.0));
            left[start + i] += s;
            right[start + i] += s;
        }
    }
}

struct Stats {
    float peak = 0.0f;
    double rmsDb = -200.0;
    bool finite = true;
};

Stats renderPreset(ParameterHost& host, const presets::Preset& preset, std::vector<float>& left,
                   std::vector<float>& right, bool withKick) {
    presets::apply(host.state, preset);
    params::Bindings bindings(host.state);
    fmsynth::Patch patch;
    bindings.readInto(patch, true);
    fmsynth::Synth synth;
    synth.prepare(kRate);
    synth.setTempo(kBpm);
    synth.setPatch(patch);

    const Phrase phrase = phraseFor(preset.category, preset.name);
    struct Event {
        long sample;
        bool on;
        int note;
        float velocity;
    };
    std::vector<Event> events;
    for (const auto& n : phrase.notes) {
        events.push_back({std::lround(n.start * kSixteenth * kRate), true, n.note, n.velocity});
        events.push_back({std::lround((n.start + n.length) * kSixteenth * kRate), false, n.note, 0.0f});
    }
    // Note-offs first on the same sample, so a note that starts exactly
    // where another ends does not count as a slide.
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        return a.sample < b.sample || (a.sample == b.sample && !a.on && b.on);
    });
    const long total = std::lround(phrase.sixteenths * kSixteenth * kRate);
    left.assign(static_cast<size_t>(total), 0.0f);
    right.assign(static_cast<size_t>(total), 0.0f);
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

    Stats st;
    double sum = 0.0;
    for (size_t i = 0; i < left.size(); ++i) {
        if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
            st.finite = false;
        st.peak = std::max({st.peak, std::abs(left[i]), std::abs(right[i])});
        sum += 0.5 * (left[i] * left[i] + right[i] * right[i]);
    }
    if (sum > 0.0)
        st.rmsDb = 10.0 * std::log10(sum / static_cast<double>(left.size()));
    if (withKick && phrase.kick)
        addKick(left, right, phrase.sixteenths);
    return st;
}

bool writeWav(const juce::File& file, const std::vector<float>& left, const std::vector<float>& right) {
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    if (stream == nullptr)
        return false;
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> out(std::move(stream));
    auto writer = format.createWriterFor(out, juce::AudioFormatWriterOptions{}
                                                  .withSampleRate(kRate)
                                                  .withNumChannels(2)
                                                  .withBitsPerSample(24));
    if (writer == nullptr)
        return false;
    const float* channels[] = {left.data(), right.data()};
    return writer->writeFromFloatArrays(channels, 2, static_cast<int>(left.size()));
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI juce;
    ParameterHost host;
    const auto& bank = presets::factory();

    if (argc == 2 && juce::String(argv[1]) == "--list") {
        for (const auto& p : bank)
            std::printf("%s\n", p.fullName().toRawUTF8());
        return 0;
    }
    if (argc == 2 && juce::String(argv[1]) == "--check") {
        int failures = 0;
        std::vector<float> l, r;
        for (const auto& p : bank) {
            const Stats st = renderPreset(host, p, l, r, false);
            const bool ok = st.finite && st.peak > 0.01f && st.peak < 1.0f;
            std::printf("%-32s peak %5.2f  rms %6.1f dB  %s\n", p.fullName().toRawUTF8(), st.peak, st.rmsDb,
                        ok ? "ok" : "FAIL");
            failures += ok ? 0 : 1;
        }
        return failures == 0 ? 0 : 1;
    }
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s --list | --check | <out-dir> [filter]\n", argv[0]);
        return 1;
    }
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    dir.createDirectory();
    const juce::String filter = argc > 2 ? juce::String(argv[2]) : juce::String();
    std::vector<float> l, r;
    for (const auto& p : bank) {
        if (filter.isNotEmpty() && !p.fullName().containsIgnoreCase(filter))
            continue;
        // FMSYNTH_NO_KICK=1 leaves the reference kick out (for analysis).
        const bool kick = juce::SystemStats::getEnvironmentVariable("FMSYNTH_NO_KICK", {}).isEmpty();
        const Stats st = renderPreset(host, p, l, r, kick);
        const auto file = dir.getChildFile(p.fullName().replace(" - ", "_").replace(" ", "-") + ".wav");
        writeWav(file, l, r);
        std::printf("%-32s peak %5.2f  rms %6.1f dB\n", p.fullName().toRawUTF8(), st.peak, st.rmsDb);
    }
    return 0;
}
