#pragma once

#include "Widgets.h"
#include "fmsynth/Filters.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>
#include <vector>

namespace ui {

// The filter's frequency response, measured by running the real filter on
// an impulse. Drag the dot: left/right = cutoff, up/down = resonance.
class FilterGraph final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer {
public:
    explicit FilterGraph(State& state);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void measure();
    juce::Rectangle<float> plotArea() const;
    float xForHz(float hz) const;

    static constexpr int kFftOrder = 13;
    static constexpr int kFftSize = 1 << kFftOrder;
    static constexpr float kRate = 48000.0f;

    State& state;
    fmsynth::VoiceFilter filter;
    juce::dsp::FFT fft{kFftOrder};
    std::array<float, kFftSize * 2> buffer{};
    std::vector<float> responseDb; // per FFT bin
    juce::String lastKey;
    bool dragging = false;
};

class FilterPage final : public juce::Component {
public:
    explicit FilterPage(State& state);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    State& state;
    std::array<juce::TextButton, fmsynth::kNumFilterTypes> types;
    FilterGraph graph;
    std::unique_ptr<Panel> main, fm, envelope, drive;
    juce::Rectangle<int> graphBox;
    std::unique_ptr<juce::ParameterAttachment> typeAttachment;
};

} // namespace ui
