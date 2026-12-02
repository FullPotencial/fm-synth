#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Theme.h"

#include <memory>
#include <vector>

namespace ui {

using State = juce::AudioProcessorValueTreeState;

// A rotary knob with its name above and value below, bound to a parameter.
class Knob final : public juce::Component {
public:
    Knob(State& state, const juce::String& paramId, const juce::String& name, juce::Colour accent);
    void resized() override;
    juce::Slider& getSlider() noexcept { return slider; }

    static constexpr int kWidth = 60;
    static constexpr int kHeight = 78;

private:
    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<State::SliderAttachment> attachment;
};

// A drop-down list with its name above, bound to a choice parameter.
class Choice final : public juce::Component {
public:
    Choice(State& state, const juce::String& paramId, const juce::String& name, juce::Colour accent);
    void resized() override;
    juce::ComboBox& getBox() noexcept { return box; }

private:
    juce::Label label;
    juce::ComboBox box;
    std::unique_ptr<State::ComboBoxAttachment> attachment;
};

// An on/off switch bound to a bool parameter.
class Switch final : public juce::Component {
public:
    Switch(State& state, const juce::String& paramId, const juce::String& name, juce::Colour accent);
    void resized() override { button.setBounds(getLocalBounds().withSizeKeepingCentre(getWidth(), 24)); }

private:
    juce::ToggleButton button;
    std::unique_ptr<State::ButtonAttachment> attachment;
};

// Picks the right control for a parameter: a switch for bools, a drop-down
// for choices (unless `knob`), a knob otherwise.
std::unique_ptr<juce::Component> makeControl(State& state, const juce::String& paramId, const juce::String& name,
                                             juce::Colour accent, bool knob = false);

// A titled box of controls laid out left to right, wrapping into rows.
class Panel : public juce::Component {
public:
    Panel(juce::String title, juce::Colour accent);
    // `width` 0 = the control's natural width.
    juce::Component& add(std::unique_ptr<juce::Component> control, int width = 0);
    juce::Component& add(State& state, const juce::String& paramId, const juce::String& name, bool knob = false);
    void paint(juce::Graphics&) override;
    void resized() override;
    // Height needed to show every control at this width.
    int heightFor(int width) const;
    juce::Colour getAccent() const noexcept { return accent; }

    static constexpr int kTitleHeight = 24;

private:
    struct Item {
        std::unique_ptr<juce::Component> control;
        int width;
        int height;
    };
    template <typename Fn>
    int layout(int width, Fn&& place) const;

    juce::String title;
    juce::Colour accent;
    std::vector<Item> items;
};

// Short name for a parameter's display: its name minus a prefix.
juce::String shortName(State& state, const juce::String& paramId, const juce::String& prefix);

} // namespace ui
