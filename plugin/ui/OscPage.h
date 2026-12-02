#pragma once

#include "Scope.h"
#include "Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace ui {

// Draws what an oscillator's warp does to its wave: two cycles of the note,
// computed from the parameters (no audio involved), so turning the source's
// pitch or the amount reshapes it immediately.
class WaveView final : public juce::Component {
public:
    WaveView(State& state, int op, juce::Colour accent);
    void paint(juce::Graphics&) override;

private:
    float value(const juce::String& id) const;
    State& state;
    int op;
    juce::Colour accent;
};

// One oscillator (an operator) as a Serum-style card.
class OscCard final : public juce::Component, private juce::Timer {
public:
    OscCard(State& state, int op, juce::Colour accent);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    State& state;
    int op;
    juce::Colour accent;
    juce::TextButton audio;
    WaveView wave;
    std::vector<std::unique_ptr<juce::Component>> choices; // wave, warp, source
    std::vector<std::unique_ptr<Knob>> pitch;              // oct, semi, fine, level, pan
    std::unique_ptr<Knob> amount;
    std::vector<std::unique_ptr<Knob>> envelope;           // A D S R
    juce::String amountName;
};

class OscPage final : public juce::Component, private juce::Timer {
public:
    OscPage(State& state, const ScopeBuffer& scopeBuffer);
    void paint(juce::Graphics&) override;
    void resized() override;
    Scope& getScope() noexcept { return scope; }

    static constexpr int kNumOscillators = 4;

private:
    void timerCallback() override;

    State& state;
    std::array<std::unique_ptr<OscCard>, kNumOscillators> cards;
    Scope scope;
    std::unique_ptr<Panel> voice;
    juce::TextButton useCustom{"Algorithm is active: switch to free routing"};
    juce::Rectangle<int> scopeArea;
};

} // namespace ui
