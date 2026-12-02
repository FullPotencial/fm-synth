#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "fmsynth/Patch.h"

#include <array>

// Every host-visible parameter, and the code that turns their values into an
// engine Patch. Parameter IDs are permanent: presets and Ableton projects
// store them, so never rename one. Add new ones instead.
namespace params {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Index of the "Custom" entry in the algorithm list (after 1..32).
inline constexpr int kCustomAlgorithm = 32;

class Bindings {
public:
    explicit Bindings(juce::AudioProcessorValueTreeState& state);

    // Reads every parameter (cheap atomic loads) into `patch`. `offline` is
    // true while the host renders/bounces, which uses its own oversampling.
    void readInto(fmsynth::Patch& patch, bool offline) const;

private:
    struct Operator {
        std::atomic<float>* coarse;
        std::atomic<float>* fine;
        std::atomic<float>* fixed;
        std::atomic<float>* fixedHz;
        std::atomic<float>* detuneCents;
        std::atomic<float>* detuneHz;
        std::atomic<float>* level;
        std::atomic<float>* out;
        std::atomic<float>* pan;
        std::atomic<float>* waveform;
        std::atomic<float>* phaseMode;
        std::atomic<float>* phase;
        std::atomic<float>* attack;
        std::atomic<float>* decay;
        std::atomic<float>* sustain;
        std::atomic<float>* release;
        std::atomic<float>* keyBreak;
        std::atomic<float>* keyLeftDepth;
        std::atomic<float>* keyRightDepth;
        std::atomic<float>* keyLeftCurve;
        std::atomic<float>* keyRightCurve;
        std::atomic<float>* rateScaling;
        std::atomic<float>* velLevel;
        std::atomic<float>* velAttack;
        std::atomic<float>* octave;
        std::atomic<float>* semi;
        std::atomic<float>* warp;
        std::atomic<float>* warpSource;
        std::atomic<float>* warpAmount;
    };

    std::array<Operator, fmsynth::kNumOperators> ops{};
    std::array<std::array<std::atomic<float>*, fmsynth::kNumOperators>, fmsynth::kNumOperators> matrix{};
    std::atomic<float>* algorithm = nullptr;
    std::atomic<float>* feedback = nullptr;
    std::atomic<float>* volume = nullptr;
    std::atomic<float>* velocity = nullptr;
    std::atomic<float>* voices = nullptr;
    std::atomic<float>* bendRange = nullptr;
    std::atomic<float>* oversampling = nullptr;
    std::atomic<float>* oversamplingRender = nullptr;
    std::atomic<float>* voiceMode = nullptr;
    std::atomic<float>* glideTime = nullptr;
    std::atomic<float>* unisonVoices = nullptr;
    std::atomic<float>* unisonDetune = nullptr;
    std::atomic<float>* unisonSpread = nullptr;
    std::atomic<float>* drivePosition = nullptr;
    std::atomic<float>* filterType = nullptr;
    std::atomic<float>* filterFm = nullptr;
    std::atomic<float>* filterFmSource = nullptr;

    // Drive, filter and effects. kChainIds lists their parameter IDs in the
    // same order as the Chain enum.
    enum Chain : int {
        DriveOn,
        DriveType,
        DriveAmount,
        DriveMix,
        FilterOn,
        FilterMode,
        FilterSlope,
        FilterCutoff,
        FilterRes,
        FilterKeytrack,
        FilterEnv,
        FilterAttack,
        FilterDecay,
        FilterSustain,
        FilterRelease,
        ChorusOn,
        ChorusRate,
        ChorusDepth,
        ChorusMix,
        DelayOn,
        DelayTime,
        DelaySync,
        DelayFeedback,
        DelayPingpong,
        DelayDamping,
        DelayMix,
        ReverbOn,
        ReverbSize,
        ReverbDecay,
        ReverbDamping,
        ReverbPredelay,
        ReverbMix,
        EqOn,
        EqLowFreq,
        EqLowGain,
        EqMidFreq,
        EqMidGain,
        EqMidQ,
        EqHighFreq,
        EqHighGain,
        kNumChain
    };
    static constexpr const char* kChainIds[kNumChain] = {
        "drive_on",
        "drive_type",
        "drive_amount",
        "drive_mix",
        "filter_on",
        "filter_mode",
        "filter_slope",
        "filter_cutoff",
        "filter_res",
        "filter_keytrack",
        "filter_env",
        "filter_attack",
        "filter_decay",
        "filter_sustain",
        "filter_release",
        "chorus_on",
        "chorus_rate",
        "chorus_depth",
        "chorus_mix",
        "delay_on",
        "delay_time",
        "delay_sync",
        "delay_feedback",
        "delay_pingpong",
        "delay_damping",
        "delay_mix",
        "reverb_on",
        "reverb_size",
        "reverb_decay",
        "reverb_damping",
        "reverb_predelay",
        "reverb_mix",
        "eq_on",
        "eq_low_freq",
        "eq_low_gain",
        "eq_mid_freq",
        "eq_mid_gain",
        "eq_mid_q",
        "eq_high_freq",
        "eq_high_gain",
    };
    std::array<std::atomic<float>*, kNumChain> chain{};

    // Modulation
    struct Lfo {
        std::atomic<float>* shape;
        std::atomic<float>* rate;
        std::atomic<float>* sync;
        std::atomic<float>* delay;
        std::atomic<float>* fade;
        std::atomic<float>* retrig; // null for the global LFO 3
    };
    struct ModEnv {
        std::atomic<float>* attack;
        std::atomic<float>* decay;
        std::atomic<float>* sustain;
        std::atomic<float>* release;
    };
    struct Slot {
        std::atomic<float>* source;
        std::atomic<float>* dest;
        std::atomic<float>* amount;
        std::atomic<float>* via;
    };
    std::array<Lfo, 3> lfos{};
    std::array<ModEnv, 2> modEnvs{};
    std::array<std::atomic<float>*, 4> macros{};
    std::atomic<float>* mpeOn = nullptr;
    std::atomic<float>* mpeBendRange = nullptr;
    std::array<Slot, fmsynth::kMaxModSlots> slots{};
};

} // namespace params
