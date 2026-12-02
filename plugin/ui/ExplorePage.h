#pragma once

#include "Scope.h"
#include "Widgets.h"

#include <array>
#include <memory>

namespace ui {

// The FM Explore pad. One oscillator (the carrier) is FM'd by another (the
// modulator, its Warp source). Left/right sets the modulator's pitch ratio,
// up/down sets how much FM the carrier gets. Vertical lines mark the
// harmonic ratios; between them the tone turns metallic.
class FmPad final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer {
public:
    explicit FmPad(State& state);
    void setCarrier(int op);
    bool snap = true;

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> plotArea() const;
    float xForRatio(float ratio) const;
    float ratioForX(float x) const;
    int modulator() const;

    State& state;
    int carrier = 1;
    juce::String lastKey;
};

class ExplorePage final : public juce::Component, private juce::Timer {
public:
    ExplorePage(State& state, const ScopeBuffer& scopeBuffer);
    void paint(juce::Graphics&) override;
    void resized() override;
    Scope& getScope() noexcept { return scope; }

    static constexpr int kNumCarriers = 4;

private:
    void timerCallback() override;
    void selectCarrier(int op);
    void rebuildPanels();
    void roll(bool metallic);

    State& state;
    int carrier = 1;
    int shownModulator = -1;
    int shownCarrier = -1;
    std::array<juce::TextButton, kNumCarriers> carrierButtons;
    std::array<juce::TextButton, 6> modulatorButtons;
    juce::TextButton snapButton{"Snap"};
    juce::TextButton musical{"Dice: musical"};
    juce::TextButton metallic{"Dice: metallic"};
    FmPad pad;
    Scope scope;
    std::unique_ptr<Panel> modulatorPanel, carrierPanel;
    juce::Rectangle<int> topBar, toolBar, scopeBox, padBox;
    juce::Random random;
};

} // namespace ui
