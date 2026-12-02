#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours and drawing for the whole editor.
namespace ui {

namespace colours {
inline const juce::Colour background{0xff15171c};
inline const juce::Colour header{0xff1b1e24};
inline const juce::Colour panel{0xff20242b};
inline const juce::Colour panelEdge{0xff2e333c};
inline const juce::Colour track{0xff353a44};
inline const juce::Colour text{0xffdde1e8};
inline const juce::Colour dim{0xff8b919c};
inline const juce::Colour operators{0xffff9f43}; // orange
inline const juce::Colour matrix{0xfff6d55c};    // yellow
inline const juce::Colour modulation{0xff2ed5c4}; // teal
inline const juce::Colour effects{0xffa78bfa};   // violet
} // namespace colours

class Theme final : public juce::LookAndFeel_V4 {
public:
    Theme();

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float position, float startAngle,
                          float endAngle, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height, float position, float minPos,
                          float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh,
                      juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(13.0f)); }
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
};

// The colour a control uses for its value arc / highlight.
inline juce::Colour accentOf(const juce::Component& c) {
    const auto& v = c.getProperties()["accent"];
    return v.isVoid() ? colours::operators
                      : juce::Colour(static_cast<juce::uint32>(static_cast<juce::int64>(v)));
}
inline void setAccent(juce::Component& c, juce::Colour colour) {
    c.getProperties().set("accent", static_cast<juce::int64>(colour.getARGB()));
}

} // namespace ui
