#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <utility>
#include <vector>

// The factory preset bank. A preset lists parameter values (in the units the
// plugin shows: 0..100, seconds, Hz, choice index); every parameter it does
// not mention goes back to its default. The bank is aimed at psytrance:
// rolling basslines, acid lines, leads, plucks, FX and pads.
namespace presets {

struct Preset {
    juce::String category;
    juce::String name;
    std::vector<std::pair<juce::String, float>> values;

    // "Bass - Rolling Classic"
    juce::String fullName() const { return category + " - " + name; }
};

// Every factory preset, grouped by category in display order. The first one
// is "Init": the plugin's defaults.
const std::vector<Preset>& factory();

// Resets every parameter of `state` to its default, then applies `preset`.
// Call on the message thread; the host is told about each change.
void apply(juce::AudioProcessorValueTreeState& state, const Preset& preset);

} // namespace presets
