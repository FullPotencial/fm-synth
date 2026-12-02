#include "Widgets.h"

namespace ui {

using namespace juce;

namespace {
void styleLabel(Label& label, const String& text) {
    label.setText(text, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(FontOptions(12.0f));
    label.setColour(Label::textColourId, colours::text.withAlpha(0.85f));
    label.setInterceptsMouseClicks(false, false);
}
} // namespace

Knob::Knob(State& state, const String& paramId, const String& name, Colour accent) {
    styleLabel(label, name);
    addAndMakeVisible(label);
    slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(Slider::TextBoxBelow, false, kWidth, 16);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setAccent(slider, accent);
    if (auto* p = state.getParameter(paramId))
        slider.setTooltip(p->getName(64));
    addAndMakeVisible(slider);
    attachment = std::make_unique<State::SliderAttachment>(state, paramId, slider);
    // Double-click returns to the default, as in most synths.
    if (auto* p = state.getParameter(paramId))
        slider.setDoubleClickReturnValue(true, static_cast<double>(p->convertFrom0to1(p->getDefaultValue())));

    // Friendlier numbers for times and frequencies.
    if (auto* f = dynamic_cast<AudioParameterFloat*>(state.getParameter(paramId))) {
        const String unit = f->getLabel();
        if (unit == "s") {
            slider.textFromValueFunction = [](double v) {
                return v < 1.0 ? String(roundToInt(v * 1000.0)) + " ms" : String(v, 2) + " s";
            };
            slider.valueFromTextFunction = [](const String& t) {
                const double v = t.getDoubleValue();
                return t.containsIgnoreCase("ms") ? v / 1000.0 : v;
            };
        } else if (unit == "Hz") {
            slider.textFromValueFunction = [](double v) {
                if (v >= 1000.0)
                    return String(v / 1000.0, 2) + " k";
                return String(v, v < 10.0 ? 2 : (v < 100.0 ? 1 : 0)) + " Hz";
            };
            slider.valueFromTextFunction = [](const String& t) {
                const double v = t.getDoubleValue();
                return t.containsIgnoreCase("k") ? v * 1000.0 : v;
            };
        } else if (unit.isNotEmpty()) {
            slider.textFromValueFunction = [unit](double v) {
                return String(v, std::abs(v) < 10.0 && unit != "%" ? 2 : 1) + (unit == "%" ? "%" : " " + unit);
            };
            slider.valueFromTextFunction = [](const String& t) { return t.getDoubleValue(); };
        }
        slider.updateText();
    }
}

void Knob::resized() {
    auto area = getLocalBounds();
    label.setBounds(area.removeFromTop(16));
    slider.setBounds(area);
}

Choice::Choice(State& state, const String& paramId, const String& name, Colour accent) {
    styleLabel(label, name);
    addAndMakeVisible(label);
    setAccent(box, accent);
    if (auto* p = dynamic_cast<AudioParameterChoice*>(state.getParameter(paramId)))
        box.addItemList(p->choices, 1);
    addAndMakeVisible(box);
    attachment = std::make_unique<State::ComboBoxAttachment>(state, paramId, box);
}

void Choice::resized() {
    auto area = getLocalBounds();
    if (label.getText().isNotEmpty())
        label.setBounds(area.removeFromTop(16));
    box.setBounds(area.withSizeKeepingCentre(area.getWidth(), jmin(area.getHeight(), 24)));
}

Switch::Switch(State& state, const String& paramId, const String& name, Colour accent) {
    button.setButtonText(name);
    setAccent(button, accent);
    addAndMakeVisible(button);
    attachment = std::make_unique<State::ButtonAttachment>(state, paramId, button);
}

std::unique_ptr<Component> makeControl(State& state, const String& paramId, const String& name, Colour accent,
                                       bool knob) {
    auto* param = state.getParameter(paramId);
    jassert(param != nullptr);
    if (dynamic_cast<AudioParameterBool*>(param) != nullptr)
        return std::make_unique<Switch>(state, paramId, name, accent);
    if (!knob && dynamic_cast<AudioParameterChoice*>(param) != nullptr)
        return std::make_unique<Choice>(state, paramId, name, accent);
    return std::make_unique<Knob>(state, paramId, name, accent);
}

String shortName(State& state, const String& paramId, const String& prefix) {
    auto* p = state.getParameter(paramId);
    const String name = p != nullptr ? p->getName(64) : paramId;
    return name.startsWith(prefix) ? name.substring(prefix.length()).trim() : name;
}

Panel::Panel(String panelTitle, Colour panelAccent) : title(std::move(panelTitle)), accent(panelAccent) {}

Component& Panel::add(std::unique_ptr<Component> control, int width) {
    int w = width;
    int h = Knob::kHeight;
    if (dynamic_cast<Choice*>(control.get()) != nullptr) {
        w = w > 0 ? w : 120;
        h = 42;
    } else if (dynamic_cast<Switch*>(control.get()) != nullptr) {
        w = w > 0 ? w : 90;
        h = 30;
    } else if (w == 0) {
        w = Knob::kWidth;
    }
    addAndMakeVisible(*control);
    items.push_back({std::move(control), w, h});
    return *items.back().control;
}

Component& Panel::add(State& state, const String& paramId, const String& name, bool knob) {
    return add(makeControl(state, paramId, name, accent, knob));
}

template <typename Fn>
int Panel::layout(int width, Fn&& place) const {
    constexpr int gap = 6;
    constexpr int pad = 8;
    int x = pad;
    int y = kTitleHeight + 2;
    int rowHeight = 0;
    for (const auto& item : items) {
        if (x > pad && x + item.width > width - pad) {
            x = pad;
            y += rowHeight + gap;
            rowHeight = 0;
        }
        place(item, Rectangle<int>(x, y, item.width, item.height));
        x += item.width + gap;
        rowHeight = jmax(rowHeight, item.height);
    }
    return y + rowHeight + pad;
}

int Panel::heightFor(int width) const {
    return layout(width, [](const Item&, Rectangle<int>) {});
}

void Panel::resized() {
    // Controls shorter than the row are centred vertically in it.
    std::vector<std::pair<const Item*, Rectangle<int>>> placed;
    layout(getWidth(), [&placed](const Item& item, Rectangle<int> r) { placed.emplace_back(&item, r); });
    for (size_t i = 0; i < placed.size();) {
        size_t j = i;
        int rowHeight = 0;
        while (j < placed.size() && placed[j].second.getY() == placed[i].second.getY())
            rowHeight = jmax(rowHeight, placed[j++].second.getHeight());
        for (size_t k = i; k < j; ++k) {
            auto r = placed[k].second;
            r.setY(r.getY() + (rowHeight - r.getHeight()) / 2);
            placed[k].first->control->setBounds(r);
        }
        i = j;
    }
}

void Panel::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(colours::panel);
    g.fillRoundedRectangle(bounds, 8.0f);
    g.setColour(colours::panelEdge);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 8.0f, 1.0f);
    g.setColour(accent);
    g.fillRoundedRectangle(10.0f, 9.0f, 4.0f, 10.0f, 2.0f);
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText(title.toUpperCase(), 20, 4, getWidth() - 28, 20, Justification::centredLeft);
}

} // namespace ui
