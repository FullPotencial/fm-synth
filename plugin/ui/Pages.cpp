#include "Pages.h"

#include "../Parameters.h"
#include "fmsynth/Algorithms.h"

namespace ui {

using namespace juce;

namespace {
String opParam(int op, const char* name) { return "op" + String(op) + "_" + name; }

void setParam(State& state, const String& id, float value) {
    if (auto* p = state.getParameter(id)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(value));
        p->endChangeGesture();
    }
}

// Lays panels out in `columns` columns, filling the shortest column first.
void layoutColumns(std::vector<std::unique_ptr<Panel>>& panels, Rectangle<int> area, int columns) {
    constexpr int gap = 10;
    const int width = (area.getWidth() - gap * (columns - 1)) / columns;
    std::vector<int> heights(static_cast<size_t>(columns), 0);
    for (auto& panel : panels) {
        const auto shortest = static_cast<size_t>(
            std::distance(heights.begin(), std::min_element(heights.begin(), heights.end())));
        const int h = panel->heightFor(width);
        panel->setBounds(area.getX() + static_cast<int>(shortest) * (width + gap), area.getY() + heights[shortest],
                         width, h);
        heights[shortest] += h + gap;
    }
}
} // namespace

// ---------------------------------------------------------------- Operators

OperatorRow::OperatorRow(State& state, int number) : op(number) {
    const auto accent = colours::operators;
    struct Spec {
        const char* id;
        const char* label;
        int width;
        bool knob;
    };
    const Spec specs[] = {
        {"coarse", "Ratio", 52, true},  {"fine", "Fine", 52, false},   {"fixed", "Fixed", 72, false},
        {"fixed_hz", "Hz", 52, false},  {"detune_cents", "Detune", 52, false}, {"level", "Level", 56, false},
        {"out", "Out", 52, false},      {"pan", "Pan", 52, false},     {"waveform", "Wave", 108, false},
        {"attack", "Attack", 52, false}, {"decay", "Decay", 52, false}, {"sustain", "Sustain", 52, false},
        {"release", "Release", 52, false},
    };
    for (const auto& s : specs) {
        auto control = makeControl(state, opParam(op, s.id), s.label, accent, s.knob);
        addAndMakeVisible(*control);
        controls.push_back(std::move(control));
        widths.push_back(s.width);
    }
}

void OperatorRow::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(selected ? colours::panel.brighter(0.06f) : colours::panel);
    g.fillRoundedRectangle(bounds, 6.0f);
    if (selected) {
        g.setColour(colours::operators.withAlpha(0.7f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);
    }
    auto badge = bounds.withWidth(static_cast<float>(kBadgeWidth)).reduced(5.0f, 8.0f);
    g.setColour(selected ? colours::operators : colours::track);
    g.fillRoundedRectangle(badge, 5.0f);
    g.setColour(selected ? colours::background : colours::text);
    g.setFont(FontOptions(16.0f, Font::bold));
    g.drawText(String(op), badge, Justification::centred);
    // Dividers between tuning | level | wave | envelope.
    g.setColour(colours::panelEdge);
    for (size_t index : {size_t(5), size_t(8), size_t(9)}) {
        const int x = controls[index]->getX() - 4;
        g.drawVerticalLine(x, 8.0f, bounds.getBottom() - 8.0f);
    }
}

void OperatorRow::resized() {
    int x = kBadgeWidth + 4;
    for (size_t i = 0; i < controls.size(); ++i) {
        const int extra = (i == 5 || i == 8 || i == 9) ? 8 : 0;
        x += extra;
        const bool tall = dynamic_cast<Knob*>(controls[i].get()) != nullptr;
        const int h = tall ? Knob::kHeight : (dynamic_cast<Choice*>(controls[i].get()) ? 42 : 30);
        controls[i]->setBounds(x, (getHeight() - h) / 2, widths[i], h);
        x += widths[i] + 2;
    }
}

void OperatorRow::mouseUp(const MouseEvent& e) {
    if (e.x < kBadgeWidth + 4 && onSelect)
        onSelect(op);
}

OperatorsPage::OperatorsPage(State& s) : state(s), algorithm(s) {
    addAndMakeVisible(algorithmPanel);
    algorithmPanel.add(state, "algorithm", "Algorithm");
    algorithmPanel.add(state, "feedback", "Feedback");
    algorithmPanel.addAndMakeVisible(algorithm);
    algorithm.onOperatorClicked = [this](int op) { select(op); };
    for (int op = 1; op <= 6; ++op) {
        auto& row = rows[static_cast<size_t>(op - 1)];
        row = std::make_unique<OperatorRow>(state, op);
        row->onSelect = [this](int n) { select(n); };
        addAndMakeVisible(*row);
    }
    select(1);
}

void OperatorsPage::select(int op) {
    selected = op;
    for (int i = 0; i < 6; ++i)
        rows[static_cast<size_t>(i)]->setSelected(i + 1 == op);
    algorithm.setSelected(op);

    const auto accent = colours::operators;
    detail = std::make_unique<Panel>("Operator " + String(op) + "  -  scaling, velocity, phase", accent);
    const std::pair<const char*, const char*> specs[] = {
        {"key_break", "Break"},          {"key_left_depth", "Left Depth"},   {"key_left_curve", "Left Curve"},
        {"key_right_depth", "Right Depth"}, {"key_right_curve", "Right Curve"}, {"rate_scaling", "Rate Scale"},
        {"vel_level", "Vel > Level"},    {"vel_attack", "Vel > Attack"},     {"phase_mode", "Phase Mode"},
        {"phase", "Phase"},              {"detune_hz", "Detune Hz"},
    };
    for (const auto& [id, label] : specs)
        detail->add(state, opParam(op, id), label);
    addAndMakeVisible(*detail);
    resized();
}

void OperatorsPage::paint(Graphics&) {}

void OperatorsPage::resized() {
    auto area = getLocalBounds().reduced(12);
    auto left = area.removeFromLeft(230);
    area.removeFromLeft(10);
    algorithmPanel.setBounds(left);
    // The two controls take the top of the panel; the diagram fills the rest.
    const int top = algorithmPanel.heightFor(left.getWidth());
    algorithm.setBounds(0, top, left.getWidth(), left.getHeight() - top - 6);

    const int rowHeight = 84;
    for (auto& row : rows) {
        row->setBounds(area.removeFromTop(rowHeight));
        area.removeFromTop(4);
    }
    area.removeFromTop(6);
    if (detail != nullptr)
        detail->setBounds(area);
}

// ---------------------------------------------------------------- Matrix

MatrixPage::MatrixPage(State& s) : state(s) {
    for (int target = 1; target <= 6; ++target)
        for (int source = 1; source <= 6; ++source) {
            auto knob = std::make_unique<Knob>(state, "mod_" + String(source) + "_to_" + String(target),
                                               source == target ? "FB" : String(source) + " > " + String(target),
                                               source == target ? colours::modulation : colours::matrix);
            addAndMakeVisible(*knob);
            cells.push_back(std::move(knob));
        }
    for (int op = 1; op <= 6; ++op) {
        auto knob = std::make_unique<Knob>(state, opParam(op, "out"), "Out " + String(op), colours::operators);
        addAndMakeVisible(*knob);
        outs.push_back(std::move(knob));
    }
    setAccent(copyButton, colours::matrix);
    copyButton.onClick = [this] { copyAlgorithm(); };
    addAndMakeVisible(copyButton);
}

void MatrixPage::copyAlgorithm() {
    const int alg = roundToInt(state.getRawParameterValue("algorithm")->load());
    if (alg == params::kCustomAlgorithm)
        return;
    fmsynth::Patch patch;
    fmsynth::applyAlgorithm(patch, alg + 1, state.getRawParameterValue("feedback")->load() / 100.0f);
    for (int target = 1; target <= 6; ++target) {
        for (int source = 1; source <= 6; ++source)
            setParam(state, "mod_" + String(source) + "_to_" + String(target),
                     patch.matrix[static_cast<size_t>(target - 1)][static_cast<size_t>(source - 1)] * 100.0f);
        setParam(state, opParam(target, "out"), patch.ops[static_cast<size_t>(target - 1)].out);
    }
    setParam(state, "algorithm", static_cast<float>(params::kCustomAlgorithm));
}

void MatrixPage::paint(Graphics& g) {
    g.setColour(colours::text);
    g.setFont(FontOptions(15.0f, Font::bold));
    g.drawText("MODULATION MATRIX", 16, 10, 400, 22, Justification::centredLeft);
    g.setColour(colours::dim);
    g.setFont(FontOptions(13.0f));
    g.drawText("Each knob is how much one operator (column) modulates another (row). The diagonal is "
               "self-feedback. Used when Algorithm is set to Custom.",
               16, 32, getWidth() - 32, 20, Justification::centredLeft);

    // Row and column headings.
    const int cellW = grid.getWidth() / 6;
    const int cellH = grid.getHeight() / 6;
    g.setFont(FontOptions(13.0f, Font::bold));
    for (int i = 0; i < 6; ++i) {
        g.setColour(colours::dim);
        g.drawText("from " + String(i + 1), grid.getX() + i * cellW, grid.getY() - 20, cellW, 18,
                   Justification::centred);
        g.drawText("to " + String(i + 1), grid.getX() - 60, grid.getY() + i * cellH, 52, cellH,
                   Justification::centredRight);
    }
    // Faint cell backgrounds, the diagonal tinted.
    for (int t = 0; t < 6; ++t)
        for (int s2 = 0; s2 < 6; ++s2) {
            const auto r = Rectangle<int>(grid.getX() + s2 * cellW, grid.getY() + t * cellH, cellW, cellH).reduced(2);
            g.setColour(t == s2 ? colours::modulation.withAlpha(0.08f) : colours::panel);
            g.fillRoundedRectangle(r.toFloat(), 5.0f);
        }
    g.setColour(colours::dim);
    g.drawText("Operator outputs (how loud each operator is heard)", grid.getX(), grid.getBottom() + 10, 500, 18,
               Justification::centredLeft);
}

void MatrixPage::resized() {
    const int cellW = 80;
    const int cellH = 80;
    grid = Rectangle<int>(90, 84, cellW * 6, cellH * 6);
    for (int t = 0; t < 6; ++t)
        for (int s2 = 0; s2 < 6; ++s2)
            cells[static_cast<size_t>(t * 6 + s2)]->setBounds(
                Rectangle<int>(grid.getX() + s2 * cellW, grid.getY() + t * cellH, cellW, cellH)
                    .withSizeKeepingCentre(Knob::kWidth, Knob::kHeight));
    for (int i = 0; i < 6; ++i)
        outs[static_cast<size_t>(i)]->setBounds(
            Rectangle<int>(grid.getX() + i * cellW, grid.getBottom() + 32, cellW, Knob::kHeight)
                .withSizeKeepingCentre(Knob::kWidth, Knob::kHeight));
    copyButton.setBounds(grid.getRight() + 40, grid.getY(), 300, 34);
}

// ---------------------------------------------------------------- Modulation

SlotRow::SlotRow(State& s, int n)
    : state(s), slot(n), source(s, "mod" + String(n) + "_source", {}, colours::modulation),
      via(s, "mod" + String(n) + "_via", {}, colours::modulation) {
    number.setText(String(n), dontSendNotification);
    number.setJustificationType(Justification::centred);
    number.setColour(Label::textColourId, colours::dim);
    number.setFont(FontOptions(12.0f));
    addAndMakeVisible(number);
    addAndMakeVisible(source);
    addAndMakeVisible(via);

    // Destinations grouped under headings (the parameter order is fixed).
    const String destId = "mod" + String(n) + "_dest";
    if (auto* p = dynamic_cast<AudioParameterChoice*>(state.getParameter(destId))) {
        const auto& names = p->choices;
        for (int i = 0; i < names.size(); ++i) {
            const auto d = static_cast<fmsynth::ModDest>(i);
            if (d == fmsynth::ModDest::OpLevelFirst)
                dest.addSectionHeading("Operator level");
            else if (d == fmsynth::ModDest::OpRatioFirst)
                dest.addSectionHeading("Operator ratio");
            else if (d == fmsynth::ModDest::OpPanFirst)
                dest.addSectionHeading("Operator pan");
            else if (d == fmsynth::ModDest::MatrixFirst)
                dest.addSectionHeading("Matrix (modulator > target)");
            else if (d == fmsynth::ModDest::FilterCutoff)
                dest.addSectionHeading("Filter, drive, output");
            dest.addItem(names[i], i + 1);
        }
    }
    setAccent(dest, colours::modulation);
    addAndMakeVisible(dest);
    destAttachment = std::make_unique<State::ComboBoxAttachment>(state, destId, dest);

    amount.setSliderStyle(Slider::LinearHorizontal);
    amount.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    amount.setTextBoxStyle(Slider::TextBoxRight, false, 56, 20);
    setAccent(amount, colours::modulation);
    addAndMakeVisible(amount);
    amountAttachment = std::make_unique<State::SliderAttachment>(state, "mod" + String(n) + "_amount", amount);
    amount.setDoubleClickReturnValue(true, 0.0);

    state.addParameterListener("mod" + String(n) + "_source", this);
    parameterChanged({}, state.getRawParameterValue("mod" + String(n) + "_source")->load());
}

SlotRow::~SlotRow() { state.removeParameterListener("mod" + String(slot) + "_source", this); }

void SlotRow::parameterChanged(const String&, float value) {
    used = value >= 0.5f;
    MessageManager::callAsync([safe = Component::SafePointer<SlotRow>(this)] {
        if (safe != nullptr)
            safe->repaint();
    });
}

void SlotRow::paint(Graphics& g) {
    g.setColour(used ? colours::panel.brighter(0.04f) : colours::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 4.0f);
    if (used) {
        g.setColour(colours::modulation);
        g.fillRoundedRectangle(0.0f, 4.0f, 3.0f, static_cast<float>(getHeight()) - 8.0f, 1.5f);
    }
}

void SlotRow::resized() {
    auto area = getLocalBounds().reduced(4, 3);
    number.setBounds(area.removeFromLeft(26));
    source.setBounds(area.removeFromLeft(118));
    area.removeFromLeft(6);
    dest.setBounds(area.removeFromLeft(150));
    area.removeFromLeft(6);
    via.setBounds(area.removeFromRight(110));
    area.removeFromRight(6);
    amount.setBounds(area);
}

ModulationPage::ModulationPage(State& state) {
    const auto accent = colours::modulation;
    for (int n = 1; n <= 3; ++n) {
        const String p = "lfo" + String(n) + "_";
        auto panel = std::make_unique<Panel>(n == 3 ? "LFO 3 (global)" : "LFO " + String(n) + " (per voice)", accent);
        panel->add(makeControl(state, p + "shape", "Shape", accent), 112);
        panel->add(makeControl(state, p + "sync", "Sync", accent), 84);
        panel->add(state, p + "rate", "Rate");
        panel->add(state, p + "delay", "Delay");
        panel->add(state, p + "fade", "Fade In");
        if (n < 3)
            panel->add(state, p + "retrig", "Retrigger");
        panels.push_back(std::move(panel));
    }
    for (int n = 1; n <= 2; ++n) {
        const String p = "menv" + String(n) + "_";
        auto panel = std::make_unique<Panel>("Mod Envelope " + String(n), accent);
        for (const char* stage : {"attack", "decay", "sustain", "release"})
            panel->add(state, p + stage, shortName(state, p + stage, "Mod Env " + String(n)));
        panels.push_back(std::move(panel));
    }
    auto mpe = std::make_unique<Panel>("MPE", accent);
    mpe->add(state, "mpe_on", "MPE");
    mpe->add(state, "mpe_bend_range", "Bend Range");
    panels.push_back(std::move(mpe));
    for (auto& p : panels)
        addAndMakeVisible(*p);

    for (int n = 1; n <= fmsynth::kMaxModSlots; ++n) {
        auto row = std::make_unique<SlotRow>(state, n);
        slotList.addAndMakeVisible(*row);
        slots.push_back(std::move(row));
    }
    viewport.setViewedComponent(&slotList, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
}

void ModulationPage::paint(Graphics& g) {
    const auto list = viewport.getBounds();
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText("MOD MATRIX", list.getX() + 4, list.getY() - 46, 300, 20, Justification::centredLeft);
    g.setColour(colours::dim);
    g.setFont(FontOptions(12.0f));
    const int x = list.getX() + 4;
    const int y = list.getY() - 22;
    g.drawText("source", x + 30, y, 118, 20, Justification::centredLeft);
    g.drawText("destination", x + 154, y, 150, 20, Justification::centredLeft);
    g.drawText("amount", x + 310, y, 150, 20, Justification::centredLeft);
    g.drawText("via (scales it)", list.getRight() - 140, y, 120, 20, Justification::centredLeft);
}

void ModulationPage::resized() {
    auto area = getLocalBounds().reduced(12);
    auto left = area.removeFromLeft(560);
    area.removeFromLeft(12);
    // LFOs full width, the two envelopes side by side, then MPE.
    constexpr int gap = 10;
    for (size_t i = 0; i < 3; ++i) {
        panels[i]->setBounds(left.removeFromTop(panels[i]->heightFor(left.getWidth())));
        left.removeFromTop(gap);
    }
    const int half = (left.getWidth() - gap) / 2;
    const int envHeight = panels[3]->heightFor(half);
    auto envRow = left.removeFromTop(envHeight);
    panels[3]->setBounds(envRow.removeFromLeft(half));
    panels[4]->setBounds(envRow.removeFromRight(half));
    left.removeFromTop(gap);
    panels[5]->setBounds(left.removeFromTop(panels[5]->heightFor(left.getWidth())));
    area.removeFromTop(48);
    viewport.setBounds(area);
    const int rowHeight = 34;
    const int width = area.getWidth() - viewport.getScrollBarThickness() - 2;
    slotList.setSize(width, rowHeight * static_cast<int>(slots.size()));
    for (size_t i = 0; i < slots.size(); ++i)
        slots[i]->setBounds(0, static_cast<int>(i) * rowHeight, width, rowHeight - 3);
}

// ---------------------------------------------------------------- Effects

EffectsPage::EffectsPage(State& state) {
    const auto accent = colours::effects;
    const auto make = [&](const String& title, const String& prefix, std::initializer_list<const char*> ids) {
        auto panel = std::make_unique<Panel>(title, accent);
        for (const char* id : ids)
            panel->add(state, id, shortName(state, id, prefix));
        addAndMakeVisible(*panel);
        panels.push_back(std::move(panel));
        return panels.back().get();
    };
    make("Drive (per voice)", "Drive", {"drive_on", "drive_type", "drive_position", "drive_amount", "drive_mix"});
    make("Filter (per voice)", "Filter",
         {"filter_on", "filter_mode", "filter_slope", "filter_cutoff", "filter_res", "filter_keytrack", "filter_env",
          "filter_attack", "filter_decay", "filter_sustain", "filter_release"});
    make("Chorus", "Chorus", {"chorus_on", "chorus_rate", "chorus_depth", "chorus_mix"});
    make("Delay", "Delay",
         {"delay_on", "delay_sync", "delay_pingpong", "delay_time", "delay_feedback", "delay_damping", "delay_mix"});
    make("Reverb", "Reverb",
         {"reverb_on", "reverb_size", "reverb_decay", "reverb_damping", "reverb_predelay", "reverb_mix"});
    make("EQ", "EQ",
         {"eq_on", "eq_low_freq", "eq_low_gain", "eq_mid_freq", "eq_mid_gain", "eq_mid_q", "eq_high_freq",
          "eq_high_gain"});
    auto* voice = make("Voice: mono, glide, unison", "", {});
    voice->add(state, "voice_mode", "Mode");
    voice->add(state, "glide_time", "Glide");
    voice->add(state, "unison_voices", "Unison");
    voice->add(state, "unison_detune", "Detune");
    voice->add(state, "unison_spread", "Spread");
    voice->add(state, "voices", "Voices");
    voice->add(state, "velocity_sens", "Velocity");
    voice->add(state, "bend_range", "Bend Range");
    voice->add(state, "oversampling", "Oversampling (live)");
    voice->add(state, "oversampling_render", "Oversampling (render)");
}

void EffectsPage::resized() { layoutColumns(panels, getLocalBounds().reduced(12), 3); }

} // namespace ui
