#include "Parameters.h"

#include "fmsynth/Algorithms.h"

namespace params {

namespace {

constexpr int kVersion = 1;

juce::String opId(int op, const char* name) { return "op" + juce::String(op) + "_" + name; }
juce::String opName(int op, const char* name) { return "Op " + juce::String(op) + " " + name; }
juce::String matrixId(int target, int source) {
    return "mod_" + juce::String(source) + "_to_" + juce::String(target);
}

juce::NormalisableRange<float> secondsRange(float max) {
    juce::NormalisableRange<float> r(0.0f, max, 0.0001f);
    r.setSkewForCentre(0.5f);
    return r;
}

std::atomic<float>* get(juce::AudioProcessorValueTreeState& s, const juce::String& id) {
    auto* p = s.getRawParameterValue(id);
    jassert(p != nullptr);
    return p;
}


void addFloat(juce::AudioProcessorParameterGroup& g, const juce::String& id, const juce::String& name, float min,
              float max, float step, float def, const juce::String& label = {}, float centre = 0.0f) {
    juce::NormalisableRange<float> range(min, max, step);
    if (centre > 0.0f)
        range.setSkewForCentre(centre);
    g.addChild(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, kVersion}, name, range, def,
                                                           juce::AudioParameterFloatAttributes().withLabel(label)));
}

void addBool(juce::AudioProcessorParameterGroup& g, const juce::String& id, const juce::String& name, bool def) {
    g.addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, kVersion}, name, def));
}

void addChoice(juce::AudioProcessorParameterGroup& g, const juce::String& id, const juce::String& name,
               const juce::StringArray& choices, int def) {
    g.addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id, kVersion}, name, choices, def));
}

void addVoiceChainAndEffects(juce::AudioProcessorValueTreeState::ParameterLayout& layout) {
    using juce::String;
    using juce::StringArray;

    auto drive = std::make_unique<juce::AudioProcessorParameterGroup>("drive", "Drive", " | ");
    addBool(*drive, "drive_on", "Drive On", false);
    addChoice(*drive, "drive_type", "Drive Type", StringArray{"Soft Clip", "Wavefolder"}, 0);
    addFloat(*drive, "drive_amount", "Drive Amount", 0.0f, 100.0f, 0.1f, 30.0f);
    addFloat(*drive, "drive_mix", "Drive Mix", 0.0f, 100.0f, 0.1f, 100.0f, "%");
    addChoice(*drive, "drive_position", "Drive Position", StringArray{"Pre Filter", "Post Filter"}, 0);
    layout.add(std::move(drive));

    auto filter = std::make_unique<juce::AudioProcessorParameterGroup>("filter", "Filter", " | ");
    addBool(*filter, "filter_on", "Filter On", false);
    addChoice(*filter, "filter_mode", "Filter Mode", StringArray{"Low Pass", "Band Pass", "High Pass", "Notch"}, 0);
    addChoice(*filter, "filter_slope", "Filter Slope", StringArray{"12 dB", "24 dB"}, 0);
    addFloat(*filter, "filter_cutoff", "Filter Cutoff", 20.0f, 20000.0f, 0.1f, 2000.0f, "Hz", 1000.0f);
    addFloat(*filter, "filter_res", "Filter Resonance", 0.0f, 100.0f, 0.1f, 0.0f);
    addFloat(*filter, "filter_keytrack", "Filter Key Track", 0.0f, 100.0f, 0.1f, 0.0f, "%");
    addFloat(*filter, "filter_env", "Filter Env Amount", -100.0f, 100.0f, 0.1f, 0.0f);
    addFloat(*filter, "filter_attack", "Filter Attack", 0.0f, 30.0f, 0.0001f, 0.005f, "s", 0.5f);
    addFloat(*filter, "filter_decay", "Filter Decay", 0.0f, 30.0f, 0.0001f, 0.5f, "s", 0.5f);
    addFloat(*filter, "filter_sustain", "Filter Sustain", 0.0f, 100.0f, 0.1f, 0.0f, "%");
    addFloat(*filter, "filter_release", "Filter Release", 0.0f, 30.0f, 0.0001f, 0.3f, "s", 0.5f);
    addChoice(*filter, "filter_type", "Filter Type", StringArray{"SVF", "Ladder", "Diode", "Comb", "Formant"}, 0);
    addFloat(*filter, "filter_fm", "Filter FM", 0.0f, 100.0f, 0.1f, 0.0f, "%");
    addChoice(*filter, "filter_fm_src", "Filter FM Source", StringArray{"A", "B", "C", "D", "E", "F"}, 0);
    layout.add(std::move(filter));

    auto chorus = std::make_unique<juce::AudioProcessorParameterGroup>("chorus", "Chorus", " | ");
    addBool(*chorus, "chorus_on", "Chorus On", false);
    addFloat(*chorus, "chorus_rate", "Chorus Rate", 0.05f, 5.0f, 0.01f, 0.6f, "Hz", 0.8f);
    addFloat(*chorus, "chorus_depth", "Chorus Depth", 0.0f, 100.0f, 0.1f, 50.0f, "%");
    addFloat(*chorus, "chorus_mix", "Chorus Mix", 0.0f, 100.0f, 0.1f, 50.0f, "%");
    layout.add(std::move(chorus));

    auto delay = std::make_unique<juce::AudioProcessorParameterGroup>("delay", "Delay", " | ");
    addBool(*delay, "delay_on", "Delay On", false);
    addFloat(*delay, "delay_time", "Delay Time", 1.0f, 2000.0f, 0.1f, 375.0f, "ms", 300.0f);
    addChoice(*delay, "delay_sync", "Delay Sync",
              StringArray{"Off", "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2", "1 bar"}, 0);
    addFloat(*delay, "delay_feedback", "Delay Feedback", 0.0f, 95.0f, 0.1f, 35.0f, "%");
    addBool(*delay, "delay_pingpong", "Delay Ping-Pong", false);
    addFloat(*delay, "delay_damping", "Delay Damping", 500.0f, 20000.0f, 1.0f, 6000.0f, "Hz", 4000.0f);
    addFloat(*delay, "delay_mix", "Delay Mix", 0.0f, 100.0f, 0.1f, 25.0f, "%");
    layout.add(std::move(delay));

    auto reverb = std::make_unique<juce::AudioProcessorParameterGroup>("reverb", "Reverb", " | ");
    addBool(*reverb, "reverb_on", "Reverb On", false);
    addFloat(*reverb, "reverb_size", "Reverb Size", 0.0f, 100.0f, 0.1f, 50.0f, "%");
    addFloat(*reverb, "reverb_decay", "Reverb Decay", 0.1f, 20.0f, 0.01f, 2.0f, "s", 2.0f);
    addFloat(*reverb, "reverb_damping", "Reverb Damping", 0.0f, 100.0f, 0.1f, 50.0f, "%");
    addFloat(*reverb, "reverb_predelay", "Reverb Pre-delay", 0.0f, 200.0f, 0.1f, 10.0f, "ms");
    addFloat(*reverb, "reverb_mix", "Reverb Mix", 0.0f, 100.0f, 0.1f, 25.0f, "%");
    layout.add(std::move(reverb));

    auto eq = std::make_unique<juce::AudioProcessorParameterGroup>("eq", "EQ", " | ");
    addBool(*eq, "eq_on", "EQ On", false);
    addFloat(*eq, "eq_low_freq", "EQ Low Freq", 20.0f, 1000.0f, 0.1f, 120.0f, "Hz", 150.0f);
    addFloat(*eq, "eq_low_gain", "EQ Low Gain", -18.0f, 18.0f, 0.1f, 0.0f, "dB");
    addFloat(*eq, "eq_mid_freq", "EQ Mid Freq", 100.0f, 10000.0f, 0.1f, 1000.0f, "Hz", 1000.0f);
    addFloat(*eq, "eq_mid_gain", "EQ Mid Gain", -18.0f, 18.0f, 0.1f, 0.0f, "dB");
    addFloat(*eq, "eq_mid_q", "EQ Mid Q", 0.1f, 10.0f, 0.01f, 0.7f, {}, 1.0f);
    addFloat(*eq, "eq_high_freq", "EQ High Freq", 1000.0f, 20000.0f, 1.0f, 8000.0f, "Hz", 6000.0f);
    addFloat(*eq, "eq_high_gain", "EQ High Gain", -18.0f, 18.0f, 0.1f, 0.0f, "dB");
    layout.add(std::move(eq));
}
juce::String lfoId(int n, const char* name) { return "lfo" + juce::String(n) + "_" + name; }
juce::String menvId(int n, const char* name) { return "menv" + juce::String(n) + "_" + name; }
juce::String slotId(int n, const char* name) { return "mod" + juce::String(n) + "_" + name; }

juce::StringArray sourceNames() {
    juce::StringArray names;
    for (int i = 0; i < fmsynth::kNumModSources; ++i)
        names.add(fmsynth::modSourceName(static_cast<fmsynth::ModSource>(i)));
    return names;
}

juce::StringArray destNames() {
    juce::StringArray names;
    char buffer[32];
    for (int i = 0; i < fmsynth::kNumModDests; ++i) {
        fmsynth::modDestName(static_cast<fmsynth::ModDest>(i), buffer, static_cast<int>(sizeof(buffer)));
        names.add(buffer);
    }
    return names;
}

void addModulation(juce::AudioProcessorValueTreeState::ParameterLayout& layout) {
    using namespace juce;
    // Choice lists are saved by index: only ever append to them.
    const StringArray shapes{"Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Smooth Random"};
    const StringArray syncs{"Off", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars"};
    for (int n = 1; n <= 3; ++n) {
        const String name = "LFO " + String(n) + (n == 3 ? " (Global)" : "");
        auto g = std::make_unique<AudioProcessorParameterGroup>("lfo" + String(n), name, " | ");
        addChoice(*g, lfoId(n, "shape"), name + " Shape", shapes, 0);
        addFloat(*g, lfoId(n, "rate"), name + " Rate", 0.01f, 50.0f, 0.001f, 2.0f, "Hz", 2.0f);
        addChoice(*g, lfoId(n, "sync"), name + " Sync", syncs, 0);
        addFloat(*g, lfoId(n, "delay"), name + " Delay", 0.0f, 10.0f, 0.001f, 0.0f, "s", 1.0f);
        addFloat(*g, lfoId(n, "fade"), name + " Fade In", 0.0f, 10.0f, 0.001f, 0.0f, "s", 1.0f);
        if (n < 3)
            addBool(*g, lfoId(n, "retrig"), name + " Retrigger", true);
        layout.add(std::move(g));
    }
    for (int n = 1; n <= 2; ++n) {
        const String name = "Mod Env " + String(n);
        auto g = std::make_unique<AudioProcessorParameterGroup>("menv" + String(n), name, " | ");
        addFloat(*g, menvId(n, "attack"), name + " Attack", 0.0f, 30.0f, 0.0001f, 0.01f, "s", 0.5f);
        addFloat(*g, menvId(n, "decay"), name + " Decay", 0.0f, 30.0f, 0.0001f, 0.5f, "s", 0.5f);
        addFloat(*g, menvId(n, "sustain"), name + " Sustain", 0.0f, 100.0f, 0.1f, 0.0f, "%");
        addFloat(*g, menvId(n, "release"), name + " Release", 0.0f, 30.0f, 0.0001f, 0.3f, "s", 0.5f);
        layout.add(std::move(g));
    }
    auto macros = std::make_unique<AudioProcessorParameterGroup>("macros", "Macros", " | ");
    for (int n = 1; n <= 4; ++n)
        addFloat(*macros, "macro" + String(n), "Macro " + String(n), 0.0f, 100.0f, 0.1f, 0.0f, "%");
    addBool(*macros, "mpe_on", "MPE", false);
    addFloat(*macros, "mpe_bend_range", "MPE Bend Range", 1.0f, 96.0f, 1.0f, 48.0f, "st");
    layout.add(std::move(macros));

    const auto sources = sourceNames();
    const auto dests = destNames();
    auto slots = std::make_unique<AudioProcessorParameterGroup>("matrix_mod", "Mod Matrix", " | ");
    for (int n = 1; n <= fmsynth::kMaxModSlots; ++n) {
        const String name = "Mod " + String(n);
        addChoice(*slots, slotId(n, "source"), name + " Source", sources, 0);
        addChoice(*slots, slotId(n, "dest"), name + " Destination", dests, 0);
        addFloat(*slots, slotId(n, "amount"), name + " Amount", -100.0f, 100.0f, 0.1f, 0.0f, "%");
        addChoice(*slots, slotId(n, "via"), name + " Via", sources, 0);
    }
    layout.add(std::move(slots));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    // Global
    StringArray algorithms;
    for (int i = 1; i <= fmsynth::kNumAlgorithms; ++i)
        algorithms.add(String(i));
    algorithms.add("Custom");
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"algorithm", kVersion}, "Algorithm",
                                                      algorithms, kCustomAlgorithm)); // Custom: the OSC page's model
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"feedback", kVersion}, "Feedback",
                                                     NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"volume", kVersion}, "Volume",
                                                     NormalisableRange<float>(-60.0f, 6.0f, 0.1f), 0.0f,
                                                     AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"velocity_sens", kVersion},
                                                     "Velocity Sensitivity",
                                                     NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
                                                     AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{"voices", kVersion}, "Voices", 1, 32, 16));
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{"bend_range", kVersion}, "Pitch Bend Range", 0,
                                                   24, 2, AudioParameterIntAttributes().withLabel("st")));

    // Voice mode, glide and unison (added for the psytrance bank).
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"voice_mode", kVersion}, "Voice Mode",
                                                      StringArray{"Poly", "Mono", "Legato"}, 0));
    {
        NormalisableRange<float> glide(0.0f, 2.0f, 0.0001f);
        glide.setSkewForCentre(0.15f);
        layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"glide_time", kVersion}, "Glide Time", glide,
                                                         0.0f, AudioParameterFloatAttributes().withLabel("s")));
    }
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{"unison_voices", kVersion}, "Unison Voices", 1,
                                                   fmsynth::kMaxUnison, 1));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"unison_detune", kVersion}, "Unison Detune",
                                                     NormalisableRange<float>(0.0f, 100.0f, 0.1f), 20.0f,
                                                     AudioParameterFloatAttributes().withLabel("ct")));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"unison_spread", kVersion}, "Unison Spread",
                                                     NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f,
                                                     AudioParameterFloatAttributes().withLabel("%")));

    const StringArray factors{"1x", "2x", "4x", "8x"};
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"oversampling", kVersion}, "Oversampling",
                                                      factors, 1));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"oversampling_render", kVersion},
                                                      "Oversampling (Render)", factors, 2));

    StringArray waveforms{"Sine",        "Half Sine",   "Abs Sine",  "Quarter Sine", "Alt Sine",
                          "Camel Sine",  "Square Sine", "Saw Sine",  "Noise"};
    StringArray phaseModes{"Key Sync", "Free", "Random"};
    StringArray coarseValues{"0.5"};
    for (int i = 1; i <= 32; ++i)
        coarseValues.add(String(i));

    // Operators. Defaults make a simple two-operator tone in algorithm 1:
    // operator 2 modulates operator 1, the rest are silent.
    for (int op = 1; op <= fmsynth::kNumOperators; ++op) {
        auto group = std::make_unique<AudioProcessorParameterGroup>("op" + String(op), "Operator " + String(op),
                                                                    " | ");
        // A audible, B a full-level source ready to modulate it.
        const float defaultLevel = op == 1 ? 99.0f : (op == 2 ? 100.0f : 0.0f);
        const bool carrier = op == 1;

        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "coarse"), kVersion},
                                                               opName(op, "Coarse"), coarseValues, 1));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "fine"), kVersion}, opName(op, "Fine"),
            NormalisableRange<float>(0.0f, 99.9f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("%")));
        group->addChild(std::make_unique<AudioParameterBool>(ParameterID{opId(op, "fixed"), kVersion},
                                                             opName(op, "Fixed"), false));
        NormalisableRange<float> hzRange(0.1f, 10000.0f, 0.01f);
        hzRange.setSkewForCentre(440.0f);
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "fixed_hz"), kVersion},
                                                              opName(op, "Fixed Freq"), hzRange, 440.0f,
                                                              AudioParameterFloatAttributes().withLabel("Hz")));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "detune_cents"), kVersion}, opName(op, "Detune"),
            NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("ct")));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "detune_hz"), kVersion}, opName(op, "Detune Hz"),
            NormalisableRange<float>(-10.0f, 10.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withLabel("Hz")));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "level"), kVersion},
                                                              opName(op, "Level"),
                                                              NormalisableRange<float>(0.0f, 100.0f, 0.1f),
                                                              defaultLevel));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "out"), kVersion},
                                                              opName(op, "Out (Custom)"),
                                                              NormalisableRange<float>(0.0f, 100.0f, 0.1f),
                                                              carrier ? 100.0f : 0.0f));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "pan"), kVersion},
                                                              opName(op, "Pan"),
                                                              NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "waveform"), kVersion},
                                                               opName(op, "Waveform"), waveforms, 0));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "phase_mode"), kVersion},
                                                               opName(op, "Phase Mode"), phaseModes, 0));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "phase"), kVersion}, opName(op, "Phase"),
            NormalisableRange<float>(0.0f, 360.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel("deg")));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "attack"), kVersion},
                                                              opName(op, "Attack"), secondsRange(30.0f), 0.005f,
                                                              AudioParameterFloatAttributes().withLabel("s")));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "decay"), kVersion},
                                                              opName(op, "Decay"), secondsRange(30.0f), 1.0f,
                                                              AudioParameterFloatAttributes().withLabel("s")));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "sustain"), kVersion},
                                                              opName(op, "Sustain"),
                                                              NormalisableRange<float>(0.0f, 100.0f, 0.1f), 70.0f,
                                                              AudioParameterFloatAttributes().withLabel("%")));
        group->addChild(std::make_unique<AudioParameterFloat>(ParameterID{opId(op, "release"), kVersion},
                                                              opName(op, "Release"), secondsRange(30.0f), 0.3f,
                                                              AudioParameterFloatAttributes().withLabel("s")));
        const StringArray curves{"Linear", "Exponential"};
        group->addChild(std::make_unique<AudioParameterInt>(
            ParameterID{opId(op, "key_break"), kVersion}, opName(op, "Key Breakpoint"), 0, 127, 60,
            AudioParameterIntAttributes().withStringFromValueFunction(
                [](int v, int) { return MidiMessage::getMidiNoteName(v, true, true, 3); })));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "key_left_depth"), kVersion}, opName(op, "Key Left Depth"),
            NormalisableRange<float>(-48.0f, 48.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("dB/oct")));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "key_right_depth"), kVersion}, opName(op, "Key Right Depth"),
            NormalisableRange<float>(-48.0f, 48.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("dB/oct")));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "key_left_curve"), kVersion},
                                                               opName(op, "Key Left Curve"), curves, 0));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "key_right_curve"), kVersion},
                                                               opName(op, "Key Right Curve"), curves, 0));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "rate_scaling"), kVersion}, opName(op, "Rate Scaling"),
            NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("%")));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "vel_level"), kVersion}, opName(op, "Velocity > Level"),
            NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("%")));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "vel_attack"), kVersion}, opName(op, "Velocity > Attack"),
            NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("%")));
        // Serum-style pitch and warp (the OSC page).
        group->addChild(std::make_unique<AudioParameterInt>(ParameterID{opId(op, "octave"), kVersion},
                                                            opName(op, "Octave"), -4, 4, 0));
        group->addChild(std::make_unique<AudioParameterInt>(ParameterID{opId(op, "semi"), kVersion},
                                                            opName(op, "Semitone"), -12, 12, 0,
                                                            AudioParameterIntAttributes().withLabel("st")));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "warp"), kVersion},
                                                               opName(op, "Warp"),
                                                               StringArray{"Off", "FM", "Sync", "Ring"},
                                                               op == 1 ? 1 : 0));
        group->addChild(std::make_unique<AudioParameterChoice>(ParameterID{opId(op, "warp_src"), kVersion},
                                                               opName(op, "Warp Source"),
                                                               StringArray{"A", "B", "C", "D", "E", "F"},
                                                               op == 1 ? 1 : 0));
        group->addChild(std::make_unique<AudioParameterFloat>(
            ParameterID{opId(op, "warp_amount"), kVersion}, opName(op, "Warp Amount"),
            NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("%")));
        layout.add(std::move(group));
    }

    // The matrix, used only when Algorithm is "Custom".
    auto matrixGroup = std::make_unique<AudioProcessorParameterGroup>("matrix", "Matrix (Custom)", " | ");
    for (int target = 1; target <= fmsynth::kNumOperators; ++target)
        for (int source = 1; source <= fmsynth::kNumOperators; ++source) {
            const String name = source == target ? "Op " + String(target) + " Feedback"
                                                 : "Op " + String(source) + " > Op " + String(target);
            matrixGroup->addChild(std::make_unique<AudioParameterFloat>(
                ParameterID{matrixId(target, source), kVersion}, name, NormalisableRange<float>(0.0f, 100.0f, 0.1f),
                0.0f));
        }
    layout.add(std::move(matrixGroup));
    addVoiceChainAndEffects(layout);
    addModulation(layout);
    return layout;
}

Bindings::Bindings(juce::AudioProcessorValueTreeState& s) {
    algorithm = get(s, "algorithm");
    feedback = get(s, "feedback");
    volume = get(s, "volume");
    velocity = get(s, "velocity_sens");
    voices = get(s, "voices");
    bendRange = get(s, "bend_range");
    oversampling = get(s, "oversampling");
    oversamplingRender = get(s, "oversampling_render");
    voiceMode = get(s, "voice_mode");
    glideTime = get(s, "glide_time");
    unisonVoices = get(s, "unison_voices");
    unisonDetune = get(s, "unison_detune");
    unisonSpread = get(s, "unison_spread");
    drivePosition = get(s, "drive_position");
    filterType = get(s, "filter_type");
    filterFm = get(s, "filter_fm");
    filterFmSource = get(s, "filter_fm_src");
    for (size_t i = 0; i < chain.size(); ++i)
        chain[i] = get(s, kChainIds[i]);
    for (int n = 1; n <= 3; ++n) {
        auto& l = lfos[static_cast<size_t>(n - 1)];
        l.shape = get(s, lfoId(n, "shape"));
        l.rate = get(s, lfoId(n, "rate"));
        l.sync = get(s, lfoId(n, "sync"));
        l.delay = get(s, lfoId(n, "delay"));
        l.fade = get(s, lfoId(n, "fade"));
        l.retrig = n < 3 ? get(s, lfoId(n, "retrig")) : nullptr;
    }
    for (int n = 1; n <= 2; ++n) {
        auto& e = modEnvs[static_cast<size_t>(n - 1)];
        e.attack = get(s, menvId(n, "attack"));
        e.decay = get(s, menvId(n, "decay"));
        e.sustain = get(s, menvId(n, "sustain"));
        e.release = get(s, menvId(n, "release"));
    }
    for (int n = 1; n <= 4; ++n)
        macros[static_cast<size_t>(n - 1)] = get(s, "macro" + juce::String(n));
    mpeOn = get(s, "mpe_on");
    mpeBendRange = get(s, "mpe_bend_range");
    for (int n = 1; n <= fmsynth::kMaxModSlots; ++n) {
        auto& slot = slots[static_cast<size_t>(n - 1)];
        slot.source = get(s, slotId(n, "source"));
        slot.dest = get(s, slotId(n, "dest"));
        slot.amount = get(s, slotId(n, "amount"));
        slot.via = get(s, slotId(n, "via"));
    }
    for (int op = 1; op <= fmsynth::kNumOperators; ++op) {
        auto& o = ops[static_cast<size_t>(op - 1)];
        o.coarse = get(s, opId(op, "coarse"));
        o.fine = get(s, opId(op, "fine"));
        o.fixed = get(s, opId(op, "fixed"));
        o.fixedHz = get(s, opId(op, "fixed_hz"));
        o.detuneCents = get(s, opId(op, "detune_cents"));
        o.detuneHz = get(s, opId(op, "detune_hz"));
        o.level = get(s, opId(op, "level"));
        o.out = get(s, opId(op, "out"));
        o.pan = get(s, opId(op, "pan"));
        o.waveform = get(s, opId(op, "waveform"));
        o.phaseMode = get(s, opId(op, "phase_mode"));
        o.phase = get(s, opId(op, "phase"));
        o.attack = get(s, opId(op, "attack"));
        o.decay = get(s, opId(op, "decay"));
        o.sustain = get(s, opId(op, "sustain"));
        o.release = get(s, opId(op, "release"));
        o.keyBreak = get(s, opId(op, "key_break"));
        o.keyLeftDepth = get(s, opId(op, "key_left_depth"));
        o.keyRightDepth = get(s, opId(op, "key_right_depth"));
        o.keyLeftCurve = get(s, opId(op, "key_left_curve"));
        o.keyRightCurve = get(s, opId(op, "key_right_curve"));
        o.rateScaling = get(s, opId(op, "rate_scaling"));
        o.velLevel = get(s, opId(op, "vel_level"));
        o.velAttack = get(s, opId(op, "vel_attack"));
        o.octave = get(s, opId(op, "octave"));
        o.semi = get(s, opId(op, "semi"));
        o.warp = get(s, opId(op, "warp"));
        o.warpSource = get(s, opId(op, "warp_src"));
        o.warpAmount = get(s, opId(op, "warp_amount"));
        for (int source = 1; source <= fmsynth::kNumOperators; ++source)
            matrix[static_cast<size_t>(op - 1)][static_cast<size_t>(source - 1)] = get(s, matrixId(op, source));
    }
}

void Bindings::readInto(fmsynth::Patch& patch, bool offline) const {
    for (size_t i = 0; i < ops.size(); ++i) {
        const auto& o = ops[i];
        auto& p = patch.ops[i];
        const int coarseIndex = juce::roundToInt(o.coarse->load());
        p.coarse = coarseIndex == 0 ? 0.5f : static_cast<float>(coarseIndex);
        p.fine = o.fine->load() / 100.0f;
        p.fixed = o.fixed->load() >= 0.5f;
        p.fixedHz = o.fixedHz->load();
        p.detuneCents = o.detuneCents->load();
        p.detuneHz = o.detuneHz->load();
        p.level = o.level->load();
        p.out = o.out->load();
        p.pan = o.pan->load() / 100.0f;
        p.waveform = static_cast<fmsynth::Waveform>(
            juce::jlimit(0, fmsynth::kNumWaveforms - 1, juce::roundToInt(o.waveform->load())));
        p.phaseMode = static_cast<fmsynth::PhaseMode>(juce::jlimit(0, 2, juce::roundToInt(o.phaseMode->load())));
        p.phase = o.phase->load() / 360.0f;
        p.envelope = fmsynth::EnvelopeShape::adsr(o.attack->load(), o.decay->load(), o.sustain->load() / 100.0f,
                                                  o.release->load());
        p.keyBreakpoint = juce::roundToInt(o.keyBreak->load());
        p.keyLeftDepth = o.keyLeftDepth->load();
        p.keyRightDepth = o.keyRightDepth->load();
        p.keyLeftCurve = o.keyLeftCurve->load() >= 0.5f ? fmsynth::KeyCurve::Exponential : fmsynth::KeyCurve::Linear;
        p.keyRightCurve = o.keyRightCurve->load() >= 0.5f ? fmsynth::KeyCurve::Exponential : fmsynth::KeyCurve::Linear;
        p.rateScaling = o.rateScaling->load() / 100.0f;
        p.velocityToLevel = o.velLevel->load() / 100.0f;
        p.velocityToAttack = o.velAttack->load() / 100.0f;
        p.octave = juce::roundToInt(o.octave->load());
        p.semitone = juce::roundToInt(o.semi->load());
        p.warp = static_cast<fmsynth::WarpMode>(juce::jlimit(0, 3, juce::roundToInt(o.warp->load())));
        p.warpSource = juce::jlimit(0, fmsynth::kNumOperators - 1, juce::roundToInt(o.warpSource->load()));
        p.warpAmount = o.warpAmount->load() / 100.0f;
    }

    const int alg = juce::roundToInt(algorithm->load());
    if (alg == kCustomAlgorithm) {
        for (size_t i = 0; i < matrix.size(); ++i)
            for (size_t j = 0; j < matrix[i].size(); ++j)
                patch.matrix[i][j] = matrix[i][j]->load() / 100.0f;
    } else {
        // Fills the matrix and every Out; the per-operator Out knobs only
        // matter in Custom.
        fmsynth::applyAlgorithm(patch, alg + 1, feedback->load() / 100.0f);
    }

    patch.volume = juce::Decibels::decibelsToGain(volume->load(), -60.0f);
    patch.velocitySensitivity = velocity->load() / 100.0f;
    patch.maxVoices = juce::roundToInt(voices->load());
    patch.pitchBendRange = bendRange->load();
    const int factorIndex = juce::jlimit(0, 3, juce::roundToInt((offline ? oversamplingRender : oversampling)->load()));
    patch.oversampling = 1 << factorIndex;
    patch.voiceMode = static_cast<fmsynth::VoiceMode>(juce::jlimit(0, 2, juce::roundToInt(voiceMode->load())));
    patch.glideTime = glideTime->load();
    patch.unisonVoices = juce::roundToInt(unisonVoices->load());
    patch.unisonDetune = unisonDetune->load();
    patch.unisonSpread = unisonSpread->load() / 100.0f;

    const auto v = [this](Chain c) { return chain[static_cast<size_t>(c)]->load(); };
    const auto on = [&v](Chain c) { return v(c) >= 0.5f; };
    const auto index = [&v](Chain c) { return juce::roundToInt(v(c)); };

    auto& d = patch.drive;
    d.enabled = on(DriveOn);
    d.type = static_cast<fmsynth::DriveType>(juce::jlimit(0, 1, index(DriveType)));
    d.amount = v(DriveAmount) / 100.0f;
    d.mix = v(DriveMix) / 100.0f;
    d.postFilter = juce::roundToInt(drivePosition->load()) == 1;

    auto& f = patch.filter;
    f.enabled = on(FilterOn);
    f.mode = static_cast<fmsynth::FilterMode>(juce::jlimit(0, 3, index(FilterMode)));
    f.steep = index(FilterSlope) == 1;
    f.cutoff = v(FilterCutoff);
    f.resonance = v(FilterRes) / 100.0f;
    f.keyTrack = v(FilterKeytrack) / 100.0f;
    f.envelopeAmount = v(FilterEnv) / 100.0f;
    f.type = static_cast<fmsynth::FilterType>(
        juce::jlimit(0, fmsynth::kNumFilterTypes - 1, juce::roundToInt(filterType->load())));
    f.fmAmount = filterFm->load() / 100.0f;
    f.fmSource = juce::jlimit(0, fmsynth::kNumOperators - 1, juce::roundToInt(filterFmSource->load()));
    f.envelope = fmsynth::EnvelopeShape::adsr(v(FilterAttack), v(FilterDecay), v(FilterSustain) / 100.0f,
                                              v(FilterRelease));

    auto& fx = patch.effects;
    fx.chorus.enabled = on(ChorusOn);
    fx.chorus.rate = v(ChorusRate);
    fx.chorus.depth = v(ChorusDepth) / 100.0f;
    fx.chorus.mix = v(ChorusMix) / 100.0f;

    fx.delay.enabled = on(DelayOn);
    fx.delay.timeMs = v(DelayTime);
    fx.delay.sync = static_cast<fmsynth::DelaySync>(juce::jlimit(0, 7, index(DelaySync)));
    fx.delay.feedback = v(DelayFeedback) / 100.0f;
    fx.delay.pingPong = on(DelayPingpong);
    fx.delay.damping = v(DelayDamping);
    fx.delay.mix = v(DelayMix) / 100.0f;

    fx.reverb.enabled = on(ReverbOn);
    fx.reverb.size = v(ReverbSize) / 100.0f;
    fx.reverb.decay = v(ReverbDecay);
    fx.reverb.damping = v(ReverbDamping) / 100.0f;
    fx.reverb.preDelayMs = v(ReverbPredelay);
    fx.reverb.mix = v(ReverbMix) / 100.0f;

    fx.eq.enabled = on(EqOn);
    fx.eq.lowFreq = v(EqLowFreq);
    fx.eq.lowGainDb = v(EqLowGain);
    fx.eq.midFreq = v(EqMidFreq);
    fx.eq.midGainDb = v(EqMidGain);
    fx.eq.midQ = v(EqMidQ);
    fx.eq.highFreq = v(EqHighFreq);
    fx.eq.highGainDb = v(EqHighGain);

    auto& m = patch.modulation;
    const auto choice = [](const std::atomic<float>* p, int count) {
        return juce::jlimit(0, count - 1, juce::roundToInt(p->load()));
    };
    for (size_t k = 0; k < lfos.size(); ++k) {
        const auto& l = lfos[k];
        auto& out = m.lfos[k];
        out.shape = static_cast<fmsynth::LfoShape>(choice(l.shape, 6));
        out.rateHz = l.rate->load();
        out.sync = static_cast<fmsynth::LfoSync>(choice(l.sync, 8));
        out.delay = l.delay->load();
        out.fade = l.fade->load();
        out.retrigger = l.retrig == nullptr || l.retrig->load() >= 0.5f;
    }
    for (size_t k = 0; k < modEnvs.size(); ++k) {
        const auto& e = modEnvs[k];
        m.envelopes[k] = fmsynth::EnvelopeShape::adsr(e.attack->load(), e.decay->load(), e.sustain->load() / 100.0f,
                                                      e.release->load());
    }
    for (size_t k = 0; k < macros.size(); ++k)
        m.macros[k] = macros[k]->load() / 100.0f;
    m.mpe = mpeOn->load() >= 0.5f;
    m.mpeBendRange = mpeBendRange->load();
    for (size_t k = 0; k < slots.size(); ++k) {
        const auto& in = slots[k];
        auto& out = m.slots[k];
        out.source = static_cast<fmsynth::ModSource>(choice(in.source, fmsynth::kNumModSources));
        out.dest = static_cast<fmsynth::ModDest>(choice(in.dest, fmsynth::kNumModDests));
        out.amount = in.amount->load() / 100.0f;
        out.via = static_cast<fmsynth::ModSource>(choice(in.via, fmsynth::kNumModSources));
    }
}

} // namespace params
