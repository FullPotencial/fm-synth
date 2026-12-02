#include "Presets.h"

#include "fmsynth/Modulation.h"

namespace presets {

namespace {

using fmsynth::ModDest;
using fmsynth::ModSource;

// Choice indices, as the parameter lists store them.
namespace wave {
constexpr int Sine = 0, HalfSine = 1, AbsSine = 2, SquareSine = 6, SawSine = 7, Noise = 8;
}
namespace lfo {
constexpr int Sine = 0, Triangle = 1, Saw = 2, Square = 3, SampleHold = 4, SmoothRandom = 5;
constexpr int Free = 0, S16 = 1, S8 = 2, S4 = 3, S2 = 4, Bar = 5, Bars2 = 6, Bars4 = 7;
} // namespace lfo
namespace delay {
constexpr int S16 = 1, S8 = 2, S8Dotted = 3, S4 = 4, S4Dotted = 5;
}
constexpr int kCustom = 32; // "Custom" in the algorithm list
constexpr int kLowPass = 0, kBandPass = 1, kHighPass = 2;
constexpr int kSoftClip = 0, kFolder = 1;
constexpr int kPoly = 0, kMono = 1, kLegato = 2;

juce::String opId(int op, const char* name) { return "op" + juce::String(op) + "_" + name; }

// Writes a preset as a short chain of calls. Starts from a blank Custom
// patch: every operator silent, nothing routed.
class Builder {
public:
    Builder(const char* category, const char* name) {
        preset.category = category;
        preset.name = name;
        set("algorithm", kCustom);
        set("op1_level", 0.0f);
        set("op2_level", 0.0f);
        set("op1_out", 0.0f);
    }

    Builder& set(const juce::String& id, float value) {
        for (auto& v : preset.values)
            if (v.first == id) {
                v.second = value;
                return *this;
            }
        preset.values.emplace_back(id, value);
        return *this;
    }

    // An operator: frequency ratio, Level and Out (Out > 0 makes it a carrier).
    Builder& op(int n, float ratio, float level, float out = 0.0f) {
        const float coarse = ratio < 1.0f ? 0.0f : std::floor(ratio);
        const float fine = ratio < 1.0f ? 0.0f : (ratio / coarse - 1.0f) * 100.0f;
        set(opId(n, "coarse"), coarse);
        set(opId(n, "fine"), fine);
        set(opId(n, "level"), level);
        return set(opId(n, "out"), out);
    }
    Builder& env(int n, float a, float d, float s, float r) {
        set(opId(n, "attack"), a);
        set(opId(n, "decay"), d);
        set(opId(n, "sustain"), s);
        return set(opId(n, "release"), r);
    }
    Builder& wave(int n, int w) { return set(opId(n, "waveform"), static_cast<float>(w)); }
    Builder& detune(int n, float cents) { return set(opId(n, "detune_cents"), cents); }
    Builder& pan(int n, float p) { return set(opId(n, "pan"), p); }
    Builder& fixed(int n, float hz) {
        set(opId(n, "fixed"), 1.0f);
        return set(opId(n, "fixed_hz"), hz);
    }
    Builder& velToLevel(int n, float amount) { return set(opId(n, "vel_level"), amount); }
    // Matrix cell: how much `source` modulates `target` (0..100, 100 = index 4 pi).
    Builder& fm(int source, int target, float amount) {
        return set("mod_" + juce::String(source) + "_to_" + juce::String(target), amount);
    }
    Builder& feedback(int n, float amount) { return fm(n, n, amount); }

    Builder& filter(int mode, bool steep, float cutoff, float res, float envAmount, float a, float d, float s,
                    float r, float keyTrack = 50.0f) {
        set("filter_on", 1.0f);
        set("filter_mode", static_cast<float>(mode));
        set("filter_slope", steep ? 1.0f : 0.0f);
        set("filter_cutoff", cutoff);
        set("filter_res", res);
        set("filter_env", envAmount);
        set("filter_attack", a);
        set("filter_decay", d);
        set("filter_sustain", s);
        set("filter_release", r);
        return set("filter_keytrack", keyTrack);
    }
    Builder& drive(int type, float amount, float mix = 100.0f, bool postFilter = false) {
        set("drive_on", 1.0f);
        set("drive_type", static_cast<float>(type));
        set("drive_amount", amount);
        set("drive_mix", mix);
        return set("drive_position", postFilter ? 1.0f : 0.0f);
    }
    Builder& modEnv(int n, float a, float d, float s, float r) {
        const juce::String p = "menv" + juce::String(n) + "_";
        set(p + "attack", a);
        set(p + "decay", d);
        set(p + "sustain", s);
        return set(p + "release", r);
    }
    Builder& lfoSet(int n, int shape, float rateHz, int sync = lfo::Free, float delay = 0.0f, float fade = 0.0f,
                    bool retrig = true) {
        const juce::String p = "lfo" + juce::String(n) + "_";
        set(p + "shape", static_cast<float>(shape));
        set(p + "rate", rateHz);
        set(p + "sync", static_cast<float>(sync));
        set(p + "delay", delay);
        set(p + "fade", fade);
        if (n < 3)
            set(p + "retrig", retrig ? 1.0f : 0.0f);
        return *this;
    }
    // Next free mod slot. Amount -100..100.
    Builder& slot(ModSource source, ModDest dest, float amount, ModSource via = ModSource::None) {
        const juce::String p = "mod" + juce::String(++slots) + "_";
        set(p + "source", static_cast<float>(source));
        set(p + "dest", static_cast<float>(dest));
        set(p + "amount", amount);
        return set(p + "via", static_cast<float>(via));
    }
    Builder& macro(int n, float value) { return set("macro" + juce::String(n), value); }

    Builder& mode(int voiceMode, float glide = 0.0f) {
        set("voice_mode", static_cast<float>(voiceMode));
        return set("glide_time", glide);
    }
    Builder& unison(int voices, float detuneCents, float spread) {
        set("unison_voices", static_cast<float>(voices));
        set("unison_detune", detuneCents);
        return set("unison_spread", spread);
    }
    Builder& volume(float db) { return set("volume", db); }
    Builder& velocity(float sens) { return set("velocity_sens", sens); }

    Builder& chorus(float rate, float depth, float mix) {
        set("chorus_on", 1.0f);
        set("chorus_rate", rate);
        set("chorus_depth", depth);
        return set("chorus_mix", mix);
    }
    Builder& delayFx(int sync, float feedback, float mix, bool pingPong = true, float damping = 5000.0f) {
        set("delay_on", 1.0f);
        set("delay_sync", static_cast<float>(sync));
        set("delay_feedback", feedback);
        set("delay_mix", mix);
        set("delay_pingpong", pingPong ? 1.0f : 0.0f);
        return set("delay_damping", damping);
    }
    Builder& reverb(float size, float decay, float mix, float damping = 50.0f, float predelay = 20.0f) {
        set("reverb_on", 1.0f);
        set("reverb_size", size);
        set("reverb_decay", decay);
        set("reverb_mix", mix);
        set("reverb_damping", damping);
        return set("reverb_predelay", predelay);
    }
    Builder& eq(float lowFreq, float lowGain, float midFreq, float midGain, float midQ, float highFreq,
                float highGain) {
        set("eq_on", 1.0f);
        set("eq_low_freq", lowFreq);
        set("eq_low_gain", lowGain);
        set("eq_mid_freq", midFreq);
        set("eq_mid_gain", midGain);
        set("eq_mid_q", midQ);
        set("eq_high_freq", highFreq);
        return set("eq_high_gain", highGain);
    }

    Preset build() const { return preset; }

private:
    Preset preset;
    int slots = 0;
};

// Macro convention for the whole bank, so the four header knobs always mean
// roughly the same thing:
//   Macro 1  Tone     - filter cutoff / brightness
//   Macro 2  FM       - modulation index: more knock, more harmonics
//   Macro 3  Dirt     - drive
//   Macro 4  Special  - the one extra move the patch is built around
//                       (resonance, pitch drop, wobble, vibrato ...)
Builder& standardMacros(Builder& b, int fmSource, int fmTarget, float fmAmount) {
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, 35.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(fmTarget - 1, fmSource - 1), fmAmount);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    return b;
}

// ------------------------------------------------------------------- Bass
// Rolling basslines: short, tight, mono, every 16th retriggered. The
// envelope decays to silence (Sustain 0) so the length comes from the
// Decay, not from the note length; the knock is a fast FM envelope.

Preset rollingClassic() {
    Builder b("Bass", "Rolling Classic");
    b.mode(kMono).velocity(25.0f).volume(2.5f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.16f, 0.0f, 0.03f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.06f, 0.0f, 0.03f);
    b.fm(2, 1, 30.0f);
    b.filter(kLowPass, true, 380.0f, 12.0f, 50.0f, 0.0f, 0.06f, 0.0f, 0.05f, 0.0f);
    b.drive(kSoftClip, 22.0f);
    b.modEnv(1, 0.0f, 0.018f, 0.0f, 0.02f).slot(ModSource::ModEnv1, ModDest::Pitch, 5.0f);
    standardMacros(b, 2, 1, 20.0f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 55.0f);
    return b.build();
}

Preset fullOnGrit() {
    Builder b("Bass", "Full-On Grit");
    b.mode(kMono).velocity(25.0f).volume(0.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.14f, 0.0f, 0.03f);
    b.feedback(1, 38.0f);
    b.op(2, 2.0f, 100.0f).env(2, 0.0f, 0.06f, 0.0f, 0.03f);
    b.fm(2, 1, 9.0f);
    b.op(3, 0.5f, 100.0f, 62.0f).env(3, 0.0005f, 0.14f, 0.0f, 0.03f);
    b.filter(kLowPass, true, 450.0f, 22.0f, 45.0f, 0.0f, 0.08f, 0.0f, 0.05f, 0.0f);
    b.drive(kSoftClip, 42.0f);
    b.modEnv(1, 0.0f, 0.015f, 0.0f, 0.02f).slot(ModSource::ModEnv1, ModDest::Pitch, 4.0f);
    standardMacros(b, 2, 1, 18.0f);
    b.slot(ModSource::Macro4, fmsynth::matrixDest(0, 0), 25.0f); // more feedback = buzzier
    return b.build();
}

Preset darkProg() {
    Builder b("Bass", "Deep Prog Roller");
    b.mode(kMono).velocity(30.0f).volume(3.3f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.001f, 0.2f, 0.0f, 0.05f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.09f, 0.0f, 0.05f);
    b.fm(2, 1, 16.0f);
    b.filter(kLowPass, false, 280.0f, 8.0f, 38.0f, 0.0f, 0.1f, 0.0f, 0.06f, 0.0f);
    b.drive(kSoftClip, 15.0f);
    standardMacros(b, 2, 1, 16.0f);
    // Macro 4: a slow 1/4-note filter pump for evolving prog lines.
    b.lfoSet(1, lfo::Triangle, 2.0f, lfo::S4, 0.0f, 0.0f, false);
    b.slot(ModSource::Lfo1, ModDest::FilterCutoff, 12.0f, ModSource::Macro4);
    return b.build();
}

Preset nightKnock() {
    Builder b("Bass", "Night Knock");
    b.mode(kMono).velocity(25.0f).volume(2.6f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0003f, 0.13f, 0.0f, 0.03f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.07f, 0.0f, 0.03f);
    b.fm(2, 1, 12.0f);
    b.op(3, 3.5f, 100.0f).env(3, 0.0f, 0.018f, 0.0f, 0.02f); // inharmonic, metallic click
    b.fm(3, 1, 22.0f);
    b.filter(kLowPass, true, 380.0f, 30.0f, 45.0f, 0.0f, 0.05f, 0.0f, 0.05f, 0.0f);
    b.drive(kFolder, 24.0f, 70.0f);
    standardMacros(b, 3, 1, 25.0f);
    b.slot(ModSource::Macro4, fmsynth::opRatioDest(2), 60.0f); // retunes the metal click
    return b.build();
}

Preset subPluck() {
    Builder b("Bass", "Sub Pluck");
    b.mode(kMono).velocity(25.0f).volume(5.6f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0003f, 0.18f, 0.0f, 0.04f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.025f, 0.0f, 0.02f);
    b.fm(2, 1, 16.0f);
    b.filter(kLowPass, false, 500.0f, 0.0f, 30.0f, 0.0f, 0.04f, 0.0f, 0.05f, 0.0f);
    b.modEnv(1, 0.0f, 0.012f, 0.0f, 0.02f).slot(ModSource::ModEnv1, ModDest::Pitch, 10.0f);
    b.drive(kSoftClip, 0.0f); // gentle; Macro 3 turns it up
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::ModEnv1, ModDest::Pitch, 20.0f, ModSource::Macro4); // deeper pitch click
    return b.build();
}

Preset twistedRoll() {
    Builder b("Bass", "Twisted Morph");
    b.mode(kMono).velocity(25.0f).volume(-0.6f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.15f, 0.0f, 0.03f);
    b.op(2, 2.0f, 100.0f).env(2, 0.0f, 0.12f, 30.0f, 0.03f);
    b.fm(2, 1, 6.0f);
    b.feedback(2, 20.0f);
    b.filter(kLowPass, true, 420.0f, 25.0f, 42.0f, 0.0f, 0.07f, 0.0f, 0.05f, 0.0f);
    b.drive(kSoftClip, 30.0f);
    // A slow, free-running LFO morphs the FM over 4 bars, so every 16th of
    // a long roll sounds a little different.
    b.lfoSet(3, lfo::Triangle, 0.5f, lfo::Bars4);
    b.slot(ModSource::Lfo3, fmsynth::matrixDest(0, 1), 8.0f);
    b.slot(ModSource::Lfo3, ModDest::FilterCutoff, 6.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::Lfo3, fmsynth::matrixDest(0, 1), 16.0f, ModSource::Macro4); // deeper morph
    return b.build();
}

// ------------------------------------------------------------------- Acid
// 303-style lines: Legato with a short glide, so overlapping notes slide
// (draw the notes overlapping in Ableton to slide). A bright saw from
// operator self-feedback goes through a resonant low-pass and then the
// drive (Filter -> Drive), and velocity is the accent: harder notes open the
// filter further and get louder.

Builder& acidCore(Builder& b, float cutoff, float res, float envAmount, float decay) {
    b.mode(kLegato, 0.07f).velocity(35.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0008f, 0.5f, 55.0f, 0.02f).wave(1, wave::SawSine);
    b.feedback(1, 30.0f);
    b.filter(kLowPass, false, cutoff, res, envAmount, 0.0f, decay, 0.0f, 0.04f, 40.0f);
    b.slot(ModSource::Velocity, ModDest::FilterCutoff, 14.0f); // accent
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, 40.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 0), 30.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    return b;
}

Preset acidSquelch() {
    Builder b("Acid", "303 Squelch");
    acidCore(b, 260.0f, 90.0f, 58.0f, 0.2f);
    b.drive(kSoftClip, 40.0f, 100.0f, true).volume(-2.6f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 9.0f); // towards self-oscillation
    b.delayFx(delay::S8Dotted, 30.0f, 14.0f);
    return b.build();
}

Preset acidRubber() {
    Builder b("Acid", "Rubber Square");
    acidCore(b, 300.0f, 88.0f, 52.0f, 0.16f);
    b.wave(1, wave::SquareSine).feedback(1, 18.0f);
    b.op(2, 2.0f, 100.0f).env(2, 0.0f, 0.12f, 20.0f, 0.03f);
    b.fm(2, 1, 5.0f);
    b.drive(kSoftClip, 35.0f, 100.0f, true).volume(-2.6f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 9.0f);
    return b.build();
}

Preset acidScreamer() {
    Builder b("Acid", "Screamer");
    acidCore(b, 420.0f, 93.0f, 50.0f, 0.3f);
    b.drive(kFolder, 30.0f, 85.0f, true).volume(-2.5f);
    // Macro 4: a 1/16 cutoff wobble on top of the envelope.
    b.lfoSet(1, lfo::Sine, 4.0f, lfo::S16, 0.0f, 0.0f, false);
    b.slot(ModSource::Lfo1, ModDest::FilterCutoff, 12.0f, ModSource::Macro4);
    b.delayFx(delay::S8Dotted, 35.0f, 18.0f).reverb(45.0f, 1.5f, 10.0f);
    return b.build();
}

Preset fmAcid() {
    // No filter at all: the "squelch" is the FM index sweeping down, which
    // gives a vocal, rubbery acid that cuts differently from a filter.
    Builder b("Acid", "FM Acid Zapper");
    b.mode(kLegato, 0.06f).velocity(35.0f).volume(-1.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0008f, 0.4f, 60.0f, 0.02f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 1.0f, 100.0f, 0.03f);
    b.feedback(2, 35.0f);
    b.fm(2, 1, 4.0f);
    b.modEnv(1, 0.0f, 0.16f, 0.0f, 0.03f);
    b.slot(ModSource::ModEnv1, fmsynth::matrixDest(0, 1), 22.0f);
    b.slot(ModSource::ModEnv1, fmsynth::matrixDest(0, 1), 10.0f, ModSource::Velocity); // accent
    b.filter(kLowPass, false, 6000.0f, 20.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.05f, 50.0f);
    b.drive(kSoftClip, 30.0f, 100.0f, true);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, -40.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 1), 12.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Macro4, fmsynth::opRatioDest(1), 100.0f); // modulator up an octave: harsher
    b.delayFx(delay::S8Dotted, 30.0f, 14.0f);
    return b.build();
}

// ------------------------------------------------------------------- Lead

Preset psySawLead() {
    Builder b("Lead", "Psy Saw Lead");
    b.mode(kPoly).unison(6, 22.0f, 80.0f).velocity(40.0f).volume(-3.4f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.004f, 0.6f, 85.0f, 0.25f).wave(1, wave::SawSine);
    b.feedback(1, 32.0f);
    b.op(2, 2.0f, 100.0f).env(2, 0.0f, 0.3f, 30.0f, 0.2f);
    b.fm(2, 1, 4.0f);
    b.filter(kLowPass, false, 4200.0f, 15.0f, 18.0f, 0.0f, 0.35f, 0.0f, 0.3f, 30.0f);
    b.drive(kSoftClip, 12.0f);
    b.lfoSet(1, lfo::Sine, 5.5f, lfo::Free, 0.25f, 0.4f);
    b.slot(ModSource::Lfo1, ModDest::Pitch, 1.0f, ModSource::ModWheel); // vibrato on the wheel
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::Lfo1, ModDest::Pitch, 1.2f, ModSource::Macro4); // vibrato on Macro 4 too
    b.delayFx(delay::S8Dotted, 40.0f, 22.0f).reverb(60.0f, 2.2f, 16.0f);
    return b.build();
}

Preset goaScreech() {
    Builder b("Lead", "Goa Screech");
    b.mode(kLegato, 0.09f).velocity(40.0f).volume(-1.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.003f, 0.5f, 90.0f, 0.2f);
    b.op(2, 3.0f, 100.0f).env(2, 0.02f, 0.5f, 75.0f, 0.2f);
    b.fm(2, 1, 14.0f);
    b.feedback(2, 30.0f);
    b.op(3, 1.0f, 92.0f, 60.0f).env(3, 0.003f, 0.5f, 90.0f, 0.2f).detune(3, 7.0f);
    b.op(4, 5.0f, 100.0f).env(4, 0.0f, 0.4f, 40.0f, 0.2f);
    b.fm(4, 3, 8.0f);
    b.drive(kSoftClip, 28.0f);
    b.lfoSet(1, lfo::Sine, 6.0f, lfo::Free, 0.2f, 0.3f);
    b.slot(ModSource::Lfo1, ModDest::Pitch, 1.3f);
    b.slot(ModSource::Macro1, fmsynth::matrixDest(0, 1), 10.0f); // brighter = more index
    b.slot(ModSource::Macro2, fmsynth::matrixDest(1, 1), 30.0f); // modulator feedback
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.lfoSet(2, lfo::Sine, 2.0f, lfo::S16);
    b.slot(ModSource::Lfo2, fmsynth::matrixDest(0, 1), 10.0f, ModSource::Macro4); // 1/16 FM trance gate
    b.delayFx(delay::S8Dotted, 45.0f, 25.0f).reverb(70.0f, 2.8f, 20.0f);
    return b.build();
}

Preset gliderLead() {
    Builder b("Lead", "Mono Glider");
    b.mode(kLegato, 0.14f).velocity(40.0f).volume(1.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.004f, 0.4f, 85.0f, 0.15f);
    b.feedback(1, 26.0f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.3f, 50.0f, 0.15f);
    b.fm(2, 1, 7.0f);
    b.op(3, 0.5f, 92.0f, 70.0f).env(3, 0.004f, 0.4f, 85.0f, 0.15f);
    b.filter(kLowPass, false, 3200.0f, 30.0f, 20.0f, 0.0f, 0.25f, 0.0f, 0.2f, 40.0f);
    b.drive(kSoftClip, 20.0f);
    b.lfoSet(1, lfo::Sine, 5.0f, lfo::Free, 0.3f, 0.4f);
    b.slot(ModSource::Lfo1, ModDest::Pitch, 1.0f, ModSource::ModWheel);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 55.0f);
    b.delayFx(delay::S4Dotted, 35.0f, 18.0f).reverb(55.0f, 2.0f, 14.0f);
    return b.build();
}

Preset hypnoLead() {
    Builder b("Lead", "Hypno Arp Lead");
    b.mode(kPoly).unison(2, 9.0f, 70.0f).velocity(45.0f).volume(1.4f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.002f, 0.35f, 30.0f, 0.15f);
    b.op(2, 4.0f, 100.0f).env(2, 0.0f, 0.15f, 10.0f, 0.1f);
    b.fm(2, 1, 9.0f);
    b.op(3, 2.0f, 95.0f, 55.0f).env(3, 0.002f, 0.25f, 20.0f, 0.15f);
    b.op(4, 1.0f, 100.0f).env(4, 0.0f, 0.2f, 0.0f, 0.1f);
    b.fm(4, 3, 10.0f);
    b.filter(kLowPass, false, 5000.0f, 20.0f, 15.0f, 0.0f, 0.2f, 0.0f, 0.2f, 30.0f);
    b.drive(kSoftClip, 10.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.lfoSet(3, lfo::Triangle, 0.5f, lfo::Bar);
    b.slot(ModSource::Lfo3, fmsynth::matrixDest(0, 1), 10.0f, ModSource::Macro4); // 1-bar FM swell
    b.delayFx(delay::S8Dotted, 50.0f, 28.0f).reverb(65.0f, 2.5f, 18.0f);
    return b.build();
}

// ------------------------------------------------------------------ Pluck

Preset psyPluck() {
    Builder b("Pluck", "Psy Pluck");
    b.mode(kPoly).velocity(50.0f).volume(2.4f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.28f, 0.0f, 0.2f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.08f, 0.0f, 0.08f).velToLevel(2, 40.0f);
    b.fm(2, 1, 22.0f);
    b.op(3, 2.0f, 92.0f, 45.0f).env(3, 0.0005f, 0.15f, 0.0f, 0.15f);
    b.filter(kLowPass, false, 2500.0f, 15.0f, 30.0f, 0.0f, 0.12f, 0.0f, 0.15f, 50.0f);
    b.drive(kSoftClip, 8.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 60.0f);
    b.delayFx(delay::S8Dotted, 45.0f, 28.0f).reverb(55.0f, 1.8f, 14.0f);
    return b.build();
}

Preset bellArp() {
    Builder b("Pluck", "Crystal Bell Arp");
    b.mode(kPoly).velocity(50.0f).volume(-0.3f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.9f, 0.0f, 0.6f);
    b.op(2, 3.5f, 100.0f).env(2, 0.0f, 0.35f, 0.0f, 0.3f);
    b.fm(2, 1, 12.0f);
    b.op(3, 2.0f, 90.0f, 50.0f).env(3, 0.0005f, 0.5f, 0.0f, 0.4f).detune(3, 5.0f).pan(3, 40.0f);
    b.op(4, 7.0f, 100.0f).env(4, 0.0f, 0.2f, 0.0f, 0.2f);
    b.fm(4, 3, 6.0f);
    b.pan(1, -20.0f);
    b.drive(kSoftClip, 0.0f);
    b.filter(kLowPass, false, 12000.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.3f, 0.0f);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, -50.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 1), 15.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Macro4, fmsynth::opRatioDest(1), 28.6f); // 3.5 -> 4.5: a different metal
    b.delayFx(delay::S8Dotted, 50.0f, 30.0f).reverb(75.0f, 3.0f, 22.0f);
    return b.build();
}

Preset rubberPluck() {
    Builder b("Pluck", "Rubber Drop");
    b.mode(kPoly).velocity(50.0f).volume(0.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.22f, 0.0f, 0.12f);
    b.op(2, 0.5f, 100.0f).env(2, 0.0f, 0.1f, 0.0f, 0.1f);
    b.fm(2, 1, 18.0f);
    b.filter(kLowPass, true, 400.0f, 45.0f, 50.0f, 0.0f, 0.1f, 0.0f, 0.1f, 60.0f);
    b.drive(kSoftClip, 15.0f);
    b.modEnv(1, 0.0f, 0.04f, 0.0f, 0.05f).slot(ModSource::ModEnv1, ModDest::Pitch, 12.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::ModEnv1, ModDest::Pitch, 25.0f, ModSource::Macro4); // bigger "drop"
    b.delayFx(delay::S16, 35.0f, 18.0f);
    return b.build();
}

// --------------------------------------------------------------------- FX

Preset laserZap() {
    Builder b("FX", "Laser Zap");
    b.mode(kPoly).velocity(30.0f).volume(3.1f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.35f, 0.0f, 0.2f);
    b.op(2, 2.0f, 100.0f).env(2, 0.0f, 0.25f, 0.0f, 0.2f);
    b.fm(2, 1, 18.0f);
    b.modEnv(1, 0.0f, 0.22f, 0.0f, 0.1f).slot(ModSource::ModEnv1, ModDest::Pitch, 100.0f); // 2-octave dive
    b.drive(kSoftClip, 20.0f);
    b.filter(kLowPass, false, 14000.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.3f, 0.0f);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, -60.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 1), 20.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Macro4, fmsynth::opRatioDest(1), 100.0f); // modulator 2 -> 4: a nastier zap
    b.delayFx(delay::S8Dotted, 50.0f, 30.0f).reverb(60.0f, 2.0f, 15.0f);
    return b.build();
}

Preset riser() {
    Builder b("FX", "Psy Riser 8 Bars");
    b.mode(kPoly).unison(4, 30.0f, 90.0f).velocity(0.0f).volume(-1.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 6.0f, 1.0f, 100.0f, 1.5f).wave(1, wave::SawSine);
    b.feedback(1, 30.0f);
    b.op(3, 1.0f, 100.0f, 70.0f).env(3, 8.0f, 1.0f, 100.0f, 1.5f).wave(3, wave::Noise);
    b.filter(kLowPass, false, 250.0f, 50.0f, 0.0f, 0.0f, 0.3f, 0.0f, 1.5f, 0.0f);
    b.modEnv(1, 13.0f, 1.0f, 100.0f, 1.5f); // 8 bars at 145 BPM
    b.slot(ModSource::ModEnv1, ModDest::FilterCutoff, 75.0f);
    b.slot(ModSource::ModEnv1, ModDest::Pitch, 50.0f);
    b.lfoSet(1, lfo::Sine, 2.0f, lfo::S16);
    b.slot(ModSource::Lfo1, ModDest::FilterCutoff, 6.0f, ModSource::ModEnv1); // 1/16 gate grows
    b.drive(kSoftClip, 10.0f);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, 30.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 0), 30.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 45.0f);
    b.delayFx(delay::S8Dotted, 55.0f, 25.0f).reverb(85.0f, 4.0f, 30.0f);
    return b.build();
}

Preset downlifter() {
    Builder b("FX", "Downlifter");
    b.mode(kPoly).unison(3, 25.0f, 90.0f).velocity(0.0f).volume(-1.5f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.002f, 4.0f, 0.0f, 2.0f);
    b.feedback(1, 35.0f);
    b.op(3, 1.0f, 100.0f, 60.0f).env(3, 0.002f, 3.0f, 0.0f, 2.0f).wave(3, wave::Noise);
    b.filter(kLowPass, false, 300.0f, 35.0f, 90.0f, 0.0f, 3.5f, 0.0f, 2.0f, 0.0f);
    b.modEnv(1, 0.0f, 4.0f, 0.0f, 2.0f).slot(ModSource::ModEnv1, ModDest::Pitch, 60.0f);
    b.drive(kSoftClip, 10.0f);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, 30.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 0), 30.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Macro4, ModDest::FilterResonance, 45.0f);
    b.reverb(85.0f, 5.0f, 35.0f).delayFx(delay::S4Dotted, 50.0f, 20.0f);
    return b.build();
}

Preset alienGurgle() {
    Builder b("FX", "Alien Gurgle");
    b.mode(kPoly).velocity(30.0f).volume(1.9f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.005f, 1.0f, 100.0f, 0.4f);
    b.op(2, 1.41f, 100.0f).env(2, 0.0f, 1.0f, 100.0f, 0.4f);
    b.fm(2, 1, 10.0f);
    b.feedback(2, 25.0f);
    b.filter(kBandPass, false, 900.0f, 70.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.4f, 30.0f);
    b.lfoSet(1, lfo::SampleHold, 8.0f, lfo::S16);
    b.slot(ModSource::Lfo1, fmsynth::matrixDest(0, 1), 18.0f);
    b.slot(ModSource::Lfo1, ModDest::FilterCutoff, 22.0f);
    b.lfoSet(2, lfo::SmoothRandom, 3.0f);
    b.slot(ModSource::Lfo2, fmsynth::opRatioDest(1), 15.0f);
    b.drive(kFolder, 20.0f, 60.0f);
    b.slot(ModSource::Macro1, ModDest::FilterCutoff, 35.0f);
    b.slot(ModSource::Macro2, fmsynth::matrixDest(0, 1), 20.0f);
    b.slot(ModSource::Macro3, ModDest::DriveAmount, 50.0f);
    b.slot(ModSource::Lfo1, fmsynth::matrixDest(0, 1), 20.0f, ModSource::Macro4); // more chaos
    b.delayFx(delay::S16, 55.0f, 25.0f).reverb(70.0f, 2.5f, 20.0f);
    return b.build();
}

Preset bubbleDrops() {
    Builder b("FX", "Bubble Drops");
    b.mode(kPoly).velocity(40.0f).volume(6.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.12f, 0.0f, 0.08f);
    b.op(2, 1.0f, 100.0f).env(2, 0.0f, 0.05f, 0.0f, 0.05f);
    b.fm(2, 1, 10.0f);
    b.filter(kLowPass, false, 1800.0f, 45.0f, 40.0f, 0.0f, 0.08f, 0.0f, 0.08f, 60.0f);
    b.modEnv(1, 0.0f, 0.06f, 0.0f, 0.05f).slot(ModSource::ModEnv1, ModDest::Pitch, 30.0f);
    b.slot(ModSource::Random, ModDest::Pitch, 20.0f); // each drop a different pitch
    b.drive(kSoftClip, 5.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::Random, ModDest::FilterCutoff, 20.0f, ModSource::Macro4);
    b.delayFx(delay::S16, 50.0f, 30.0f).reverb(65.0f, 2.0f, 20.0f);
    return b.build();
}

Preset spaceTom() {
    Builder b("FX", "Space Tom");
    b.mode(kPoly).velocity(40.0f).volume(4.0f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 0.0005f, 0.45f, 0.0f, 0.3f);
    b.op(2, 1.41f, 100.0f).env(2, 0.0f, 0.06f, 0.0f, 0.05f);
    b.fm(2, 1, 20.0f);
    b.modEnv(1, 0.0f, 0.3f, 0.0f, 0.2f).slot(ModSource::ModEnv1, ModDest::Pitch, 50.0f);
    b.drive(kSoftClip, 20.0f);
    b.filter(kLowPass, false, 8000.0f, 10.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.3f, 0.0f);
    standardMacros(b, 2, 1, 15.0f);
    b.slot(ModSource::ModEnv1, ModDest::Pitch, 50.0f, ModSource::Macro4);
    b.delayFx(delay::S8Dotted, 40.0f, 25.0f).reverb(75.0f, 3.0f, 22.0f);
    return b.build();
}

// -------------------------------------------------------------------- Pad

Preset psyAtmosphere() {
    Builder b("Pad", "Psy Atmosphere");
    b.mode(kPoly).unison(3, 14.0f, 90.0f).velocity(20.0f).volume(-7.1f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 1.5f, 2.0f, 85.0f, 3.0f);
    b.op(2, 2.0f, 100.0f).env(2, 2.0f, 2.0f, 80.0f, 3.0f);
    b.fm(2, 1, 4.0f);
    b.op(3, 1.0f, 95.0f, 70.0f).env(3, 2.0f, 2.0f, 85.0f, 3.0f).detune(3, 6.0f);
    b.op(4, 3.0f, 100.0f).env(4, 2.5f, 2.0f, 70.0f, 3.0f);
    b.fm(4, 3, 3.0f);
    b.filter(kLowPass, false, 2200.0f, 15.0f, 0.0f, 0.0f, 0.5f, 0.0f, 3.0f, 30.0f);
    b.lfoSet(3, lfo::Sine, 0.5f, lfo::Bars4);
    b.slot(ModSource::Lfo3, ModDest::FilterCutoff, 12.0f);
    b.lfoSet(1, lfo::Sine, 0.13f, lfo::Free, 0.0f, 0.0f, false);
    b.slot(ModSource::Lfo1, fmsynth::matrixDest(0, 1), 3.0f);
    b.drive(kSoftClip, 0.0f);
    standardMacros(b, 2, 1, 10.0f);
    b.slot(ModSource::Lfo3, ModDest::FilterCutoff, 20.0f, ModSource::Macro4); // deeper sweep
    b.chorus(0.4f, 50.0f, 40.0f).delayFx(delay::S4Dotted, 45.0f, 18.0f).reverb(90.0f, 6.0f, 40.0f);
    return b.build();
}

Preset darkForest() {
    Builder b("Pad", "Dark Forest Drone");
    b.mode(kPoly).velocity(20.0f).volume(-6.2f);
    b.op(1, 1.0f, 100.0f, 100.0f).env(1, 2.0f, 2.0f, 90.0f, 4.0f);
    b.op(2, 1.41f, 100.0f).env(2, 3.0f, 2.0f, 80.0f, 4.0f);
    b.fm(2, 1, 7.0f);
    b.op(3, 0.5f, 100.0f, 70.0f).env(3, 2.0f, 2.0f, 90.0f, 4.0f).detune(3, -4.0f);
    b.op(4, 2.76f, 100.0f).env(4, 4.0f, 2.0f, 70.0f, 4.0f);
    b.fm(4, 3, 5.0f);
    b.filter(kLowPass, false, 900.0f, 40.0f, 0.0f, 0.0f, 0.5f, 0.0f, 4.0f, 20.0f);
    b.lfoSet(1, lfo::SmoothRandom, 0.3f, lfo::Free, 0.0f, 0.0f, false);
    b.slot(ModSource::Lfo1, fmsynth::matrixDest(0, 1), 6.0f);
    b.slot(ModSource::Lfo1, ModDest::FilterCutoff, 10.0f);
    b.lfoSet(2, lfo::Sine, 0.07f, lfo::Free, 0.0f, 0.0f, false);
    b.slot(ModSource::Lfo2, fmsynth::opPanDest(0), 40.0f);
    b.slot(ModSource::Lfo2, fmsynth::opPanDest(2), -40.0f);
    b.drive(kFolder, 10.0f, 40.0f);
    standardMacros(b, 2, 1, 12.0f);
    b.slot(ModSource::Macro4, fmsynth::opRatioDest(3), 25.0f); // shifts the metallic overtone
    b.chorus(0.25f, 60.0f, 35.0f).reverb(95.0f, 8.0f, 45.0f);
    return b.build();
}

std::vector<Preset> makeBank() {
    Preset init;
    init.category = "Init";
    init.name = "Init";
    return {init,
            rollingClassic(), fullOnGrit(), darkProg(), nightKnock(), subPluck(), twistedRoll(),
            acidSquelch(), acidRubber(), acidScreamer(), fmAcid(),
            psySawLead(), goaScreech(), gliderLead(), hypnoLead(),
            psyPluck(), bellArp(), rubberPluck(),
            laserZap(), riser(), downlifter(), alienGurgle(), bubbleDrops(), spaceTom(),
            psyAtmosphere(), darkForest()};
}

} // namespace

const std::vector<Preset>& factory() {
    static const std::vector<Preset> bank = makeBank();
    return bank;
}

void apply(juce::AudioProcessorValueTreeState& state, const Preset& preset) {
    for (auto* p : state.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
            ranged->setValueNotifyingHost(ranged->getDefaultValue());
    for (const auto& [id, value] : preset.values) {
        auto* param = state.getParameter(id);
        jassert(param != nullptr); // a typo in the bank
        if (param != nullptr)
            param->setValueNotifyingHost(param->convertTo0to1(value));
    }
}

} // namespace presets
