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
};

} // namespace params
