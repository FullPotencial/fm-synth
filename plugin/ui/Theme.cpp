#include "Theme.h"

namespace ui {

using namespace juce;

Theme::Theme() {
    setColour(ResizableWindow::backgroundColourId, colours::background);
    setColour(Label::textColourId, colours::text);
    setColour(Slider::textBoxTextColourId, colours::text);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(ComboBox::backgroundColourId, colours::track);
    setColour(ComboBox::textColourId, colours::text);
    setColour(ComboBox::outlineColourId, Colours::transparentBlack);
    setColour(ComboBox::arrowColourId, colours::dim);
    setColour(PopupMenu::backgroundColourId, colours::header);
    setColour(PopupMenu::textColourId, colours::text);
    setColour(PopupMenu::highlightedBackgroundColourId, colours::track);
    setColour(PopupMenu::headerTextColourId, colours::dim);
    setColour(TextButton::textColourOffId, colours::dim);
    setColour(TextButton::textColourOnId, colours::text);
    setColour(ToggleButton::textColourId, colours::text);
    setColour(ScrollBar::thumbColourId, colours::track);
}

void Theme::drawRotarySlider(Graphics& g, int x, int y, int width, int height, float position, float startAngle,
                             float endAngle, Slider& slider) {
    const auto accent = accentOf(slider);
    const auto bounds = Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                                         static_cast<float>(height))
                            .reduced(3.0f);
    const float radius = jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineWidth = jmax(2.5f, radius * 0.16f);
    const float arcRadius = radius - lineWidth * 0.5f;
    const float angle = startAngle + position * (endAngle - startAngle);

    Path track;
    track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour(colours::track);
    g.strokePath(track, PathStrokeType(lineWidth, PathStrokeType::curved, PathStrokeType::rounded));

    // Bipolar parameters (range crossing zero) draw from the centre.
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float from = bipolar ? startAngle + static_cast<float>(slider.valueToProportionOfLength(0.0)) *
                                                   (endAngle - startAngle)
                               : startAngle;
    if (std::abs(angle - from) > 0.001f) {
        Path value;
        value.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, jmin(from, angle), jmax(from, angle),
                            true);
        g.setColour(slider.isEnabled() ? accent : colours::dim);
        g.strokePath(value, PathStrokeType(lineWidth, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float knobRadius = arcRadius - lineWidth * 1.2f;
    g.setColour(colours::panelEdge.brighter(0.15f));
    g.fillEllipse(Rectangle<float>(knobRadius * 2.0f, knobRadius * 2.0f).withCentre(centre));
    const Point<float> tip = centre.getPointOnCircumference(knobRadius * 0.85f, angle);
    g.setColour(colours::text);
    g.drawLine(Line<float>(centre.getPointOnCircumference(knobRadius * 0.3f, angle), tip), 2.0f);
}

void Theme::drawLinearSlider(Graphics& g, int x, int y, int width, int height, float position, float minPos,
                             float maxPos, Slider::SliderStyle style, Slider& slider) {
    if (style != Slider::LinearBar && style != Slider::LinearHorizontal) {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, minPos, maxPos, style, slider);
        return;
    }
    const auto accent = accentOf(slider);
    auto bounds = Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                                   static_cast<float>(height));
    g.setColour(colours::track);
    g.fillRoundedRectangle(bounds, 3.0f);
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float zero = bipolar ? static_cast<float>(x) + static_cast<float>(slider.valueToProportionOfLength(0.0)) *
                                                             static_cast<float>(width)
                               : static_cast<float>(x);
    const float left = jmin(zero, position);
    const float right = jmax(zero, position);
    g.setColour(accent.withAlpha(0.75f));
    g.fillRoundedRectangle(bounds.withLeft(left).withRight(right), 3.0f);
    if (bipolar) {
        g.setColour(colours::dim);
        g.drawVerticalLine(roundToInt(zero), bounds.getY(), bounds.getBottom());
    }
}

void Theme::drawComboBox(Graphics& g, int width, int height, bool, int, int, int, int, ComboBox& box) {
    const auto bounds = Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    g.setColour(box.findColour(ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 4.0f);
    Path arrow;
    const float cx = static_cast<float>(width) - 11.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    arrow.addTriangle(cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
    g.setColour(colours::dim);
    g.fillPath(arrow);
}

void Theme::drawButtonBackground(Graphics& g, Button& button, const Colour&, bool over, bool) {
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool on = button.getToggleState();
    const auto accent = accentOf(button);
    g.setColour(on ? accent.withAlpha(0.22f) : (over ? colours::track : colours::panel));
    g.fillRoundedRectangle(bounds, 5.0f);
    if (on) {
        g.setColour(accent);
        g.fillRoundedRectangle(bounds.withTop(bounds.getBottom() - 3.0f), 1.5f);
    }
}

void Theme::drawToggleButton(Graphics& g, ToggleButton& button, bool over, bool) {
    const auto accent = accentOf(button);
    auto bounds = button.getLocalBounds().toFloat();
    const auto box = bounds.removeFromLeft(30.0f).withSizeKeepingCentre(26.0f, 14.0f);
    const bool on = button.getToggleState();
    g.setColour(on ? accent : (over ? colours::track.brighter(0.2f) : colours::track));
    g.fillRoundedRectangle(box, 7.0f);
    g.setColour(on ? colours::background : colours::dim);
    const float dot = 10.0f;
    g.fillEllipse(on ? box.getRight() - dot - 2.0f : box.getX() + 2.0f, box.getCentreY() - dot * 0.5f, dot, dot);
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f));
    g.drawText(button.getButtonText(), bounds.reduced(2.0f, 0.0f), Justification::centredLeft);
}

Label* Theme::createSliderTextBox(Slider& slider) {
    auto* label = LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(FontOptions(11.5f));
    label->setColour(Label::textColourId, colours::dim);
    label->setColour(Label::outlineWhenEditingColourId, colours::track);
    label->setColour(Label::outlineColourId, Colours::transparentBlack);
    label->setColour(Label::backgroundColourId, Colours::transparentBlack);
    return label;
}

} // namespace ui
