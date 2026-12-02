#include "FilterPage.h"

namespace ui {

using namespace juce;

namespace {
float load(State& state, const String& id) {
    if (auto* v = state.getRawParameterValue(id))
        return v->load();
    return 0.0f;
}
constexpr float kLowHz = 20.0f, kHighHz = 20000.0f;

const char* const kTypeNames[fmsynth::kNumFilterTypes] = {"SVF", "Ladder 24", "Diode 303", "Comb", "Formant"};
const char* const kTypeHelp[fmsynth::kNumFilterTypes] = {
    "Clean state-variable filter, 12 or 24 dB, in every mode.",
    "Transistor ladder, 24 dB, saturating feedback: fat and squelchy, self-oscillates near full resonance.",
    "Diode ladder, 18 dB with thinner lows: the classic acid filter. Put Drive after it.",
    "Comb tuned to the cutoff: metallic and flanging tones. Low Pass = dark, Band Pass = bright, "
    "High Pass/Notch = hollow (negative feedback).",
    "Three vocal formants: the cutoff sweeps A-E-I-O-U, resonance makes it narrower. Great on FM leads."};
} // namespace

// ---------------------------------------------------------------- FilterGraph

FilterGraph::FilterGraph(State& s) : state(s) {
    filter.allocate(kRate);
    setMouseCursor(MouseCursor::DraggingHandCursor);
    setTooltip("Drag: left/right = cutoff, up/down = resonance. Double-click: reset.");
    startTimerHz(20);
}

Rectangle<float> FilterGraph::plotArea() const { return getLocalBounds().toFloat().reduced(8.0f, 10.0f); }

float FilterGraph::xForHz(float hz) const {
    const auto a = plotArea();
    return a.getX() + a.getWidth() * std::log(hz / kLowHz) / std::log(kHighHz / kLowHz);
}

void FilterGraph::timerCallback() {
    String key;
    for (const char* id : {"filter_on", "filter_type", "filter_mode", "filter_slope", "filter_cutoff", "filter_res"})
        key << String(load(state, id), 3) << ";";
    if (key != lastKey) {
        lastKey = key;
        measure();
        repaint();
    }
}

void FilterGraph::measure() {
    const auto type = static_cast<fmsynth::FilterType>(
        jlimit(0, fmsynth::kNumFilterTypes - 1, roundToInt(load(state, "filter_type"))));
    const auto mode = static_cast<fmsynth::FilterMode>(jlimit(0, 3, roundToInt(load(state, "filter_mode"))));
    const bool steep = roundToInt(load(state, "filter_slope")) == 1;
    filter.reset();
    filter.setup(type, mode, steep, load(state, "filter_cutoff"), load(state, "filter_res") / 100.0f, kRate);
    // A small impulse keeps the saturating models in their linear range.
    constexpr float amplitude = 0.01f;
    std::fill(buffer.begin(), buffer.end(), 0.0f);
    for (int i = 0; i < kFftSize; ++i)
        buffer[static_cast<size_t>(i)] = filter.process(i == 0 ? amplitude : 0.0f) / amplitude;
    fft.performFrequencyOnlyForwardTransform(buffer.data(), true);
    responseDb.resize(kFftSize / 2);
    for (size_t i = 0; i < responseDb.size(); ++i)
        responseDb[i] = Decibels::gainToDecibels(buffer[i], -100.0f);
}

void FilterGraph::paint(Graphics& g) {
    auto box = getLocalBounds().toFloat();
    g.setColour(Colour(0xff121419));
    g.fillRoundedRectangle(box, 8.0f);
    const auto a = plotArea();
    constexpr float topDb = 24.0f, bottomDb = -48.0f;
    const auto yForDb = [&](float db) {
        return a.getY() + a.getHeight() * (topDb - jlimit(bottomDb, topDb, db)) / (topDb - bottomDb);
    };

    g.setFont(FontOptions(10.0f));
    for (float hz : {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f}) {
        const float x = xForHz(hz);
        g.setColour(colours::track.withAlpha(0.6f));
        g.drawVerticalLine(roundToInt(x), a.getY(), a.getBottom());
        g.setColour(colours::dim);
        g.drawText(hz >= 1000.0f ? String(roundToInt(hz / 1000.0f)) + "k" : String(roundToInt(hz)),
                   roundToInt(x) + 3, roundToInt(a.getBottom()) - 14, 40, 12, Justification::centredLeft);
    }
    for (float db : {12.0f, 0.0f, -12.0f, -24.0f, -36.0f}) {
        g.setColour(db == 0.0f ? colours::track : colours::track.withAlpha(0.5f));
        g.drawHorizontalLine(roundToInt(yForDb(db)), a.getX(), a.getRight());
        g.setColour(colours::dim);
        g.drawText(String(roundToInt(db)) + " dB", roundToInt(a.getX()) + 4, roundToInt(yForDb(db)) - 13, 50, 12,
                   Justification::centredLeft);
    }

    const bool on = load(state, "filter_on") >= 0.5f;
    const Colour accent = colours::effects;
    if (!responseDb.empty()) {
        Path curve;
        const int steps = roundToInt(a.getWidth());
        for (int i = 0; i <= steps; ++i) {
            const float hz = kLowHz * std::pow(kHighHz / kLowHz, static_cast<float>(i) / steps);
            const float bin = hz / kRate * kFftSize;
            const auto b0 = static_cast<size_t>(jlimit(0.0f, static_cast<float>(responseDb.size() - 2), bin));
            const float t = jlimit(0.0f, 1.0f, bin - static_cast<float>(b0));
            const float db = responseDb[b0] + t * (responseDb[b0 + 1] - responseDb[b0]);
            const float x = a.getX() + a.getWidth() * i / steps;
            if (i == 0)
                curve.startNewSubPath(x, yForDb(db));
            else
                curve.lineTo(x, yForDb(db));
        }
        Path fill = curve;
        fill.lineTo(a.getRight(), a.getBottom());
        fill.lineTo(a.getX(), a.getBottom());
        fill.closeSubPath();
        g.setColour(accent.withAlpha(on ? 0.15f : 0.05f));
        g.fillPath(fill);
        g.setColour(on ? accent : colours::dim);
        g.strokePath(curve, PathStrokeType(2.4f));
    }

    // The handle: cutoff across, resonance up.
    const float hx = xForHz(jlimit(kLowHz, kHighHz, load(state, "filter_cutoff")));
    const float hy = a.getBottom() - a.getHeight() * load(state, "filter_res") / 100.0f;
    g.setColour(Colours::white);
    g.fillEllipse(hx - 7.0f, hy - 7.0f, 14.0f, 14.0f);
    g.setColour(on ? accent : colours::dim);
    g.drawEllipse(hx - 7.0f, hy - 7.0f, 14.0f, 14.0f, 3.0f);
    if (!on) {
        g.setColour(colours::dim);
        g.setFont(FontOptions(14.0f, Font::bold));
        g.drawText("Filter is off: switch it on to hear it", a.withHeight(30.0f), Justification::centred);
    }
}

void FilterGraph::mouseDown(const MouseEvent& e) {
    dragging = true;
    for (const char* id : {"filter_cutoff", "filter_res"})
        if (auto* p = state.getParameter(id))
            p->beginChangeGesture();
    mouseDrag(e);
}

void FilterGraph::mouseDrag(const MouseEvent& e) {
    const auto a = plotArea();
    const float tx = jlimit(0.0f, 1.0f, (e.position.x - a.getX()) / a.getWidth());
    const float ty = jlimit(0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight());
    const float hz = kLowHz * std::pow(kHighHz / kLowHz, tx);
    if (auto* p = state.getParameter("filter_cutoff"))
        p->setValueNotifyingHost(p->convertTo0to1(hz));
    if (auto* p = state.getParameter("filter_res"))
        p->setValueNotifyingHost(p->convertTo0to1(ty * 100.0f));
}

void FilterGraph::mouseUp(const MouseEvent&) {
    if (!dragging)
        return;
    dragging = false;
    for (const char* id : {"filter_cutoff", "filter_res"})
        if (auto* p = state.getParameter(id))
            p->endChangeGesture();
}

void FilterGraph::mouseDoubleClick(const MouseEvent&) {
    for (const char* id : {"filter_cutoff", "filter_res"})
        if (auto* p = state.getParameter(id)) {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->getDefaultValue());
            p->endChangeGesture();
        }
}

// ---------------------------------------------------------------- FilterPage

FilterPage::FilterPage(State& s) : state(s), graph(s) {
    const auto accent = colours::effects;
    for (int i = 0; i < fmsynth::kNumFilterTypes; ++i) {
        auto& b = types[static_cast<size_t>(i)];
        b.setButtonText(kTypeNames[i]);
        b.setTooltip(kTypeHelp[i]);
        b.setClickingTogglesState(false);
        setAccent(b, accent);
        b.onClick = [this, i] {
            if (typeAttachment)
                typeAttachment->setValueAsCompleteGesture(static_cast<float>(i));
            // Picking a filter means you want to hear it.
            if (auto* p = state.getParameter("filter_on"); p != nullptr && p->getValue() < 0.5f) {
                p->beginChangeGesture();
                p->setValueNotifyingHost(1.0f);
                p->endChangeGesture();
            }
        };
        addAndMakeVisible(b);
    }
    if (auto* p = state.getParameter("filter_type"))
        typeAttachment = std::make_unique<ParameterAttachment>(*p, [this](float v) {
            const int index = roundToInt(v);
            for (int i = 0; i < fmsynth::kNumFilterTypes; ++i)
                types[static_cast<size_t>(i)].setToggleState(i == index, dontSendNotification);
            repaint();
        });
    if (typeAttachment)
        typeAttachment->sendInitialUpdate();
    addAndMakeVisible(graph);

    main = std::make_unique<Panel>("Filter", accent);
    for (auto [id, name] : {std::pair{"filter_on", "On"}, {"filter_mode", "Mode"}, {"filter_slope", "Slope (SVF)"},
                            {"filter_cutoff", "Cutoff"}, {"filter_res", "Resonance"}, {"filter_keytrack", "Key Track"}})
        main->add(state, id, name);
    fm = std::make_unique<Panel>("Filter FM (audio-rate cutoff)", accent);
    fm->add(state, "filter_fm", "Amount");
    fm->add(state, "filter_fm_src", "Source osc");
    envelope = std::make_unique<Panel>("Filter envelope", accent);
    for (auto [id, name] : {std::pair{"filter_env", "Amount"}, {"filter_attack", "Attack"}, {"filter_decay", "Decay"},
                            {"filter_sustain", "Sustain"}, {"filter_release", "Release"}})
        envelope->add(state, id, name);
    drive = std::make_unique<Panel>("Drive", accent);
    for (auto [id, name] : {std::pair{"drive_on", "On"}, {"drive_type", "Type"}, {"drive_position", "Position"},
                            {"drive_amount", "Amount"}, {"drive_mix", "Mix"}})
        drive->add(state, id, name);
    for (auto* p : {main.get(), fm.get(), envelope.get(), drive.get()})
        addAndMakeVisible(*p);
}

void FilterPage::paint(Graphics& g) {
    g.setColour(colours::dim);
    g.setFont(FontOptions(13.0f));
    const int index = jlimit(0, fmsynth::kNumFilterTypes - 1, roundToInt(load(state, "filter_type")));
    g.drawText(kTypeHelp[index], graphBox.getX(), graphBox.getBottom() + 6, graphBox.getWidth(), 18,
               Justification::centredLeft);
}

void FilterPage::resized() {
    auto area = getLocalBounds().reduced(12);
    auto right = area.removeFromRight(400);
    area.removeFromRight(12);
    auto pills = area.removeFromTop(34);
    const int w = pills.getWidth() / fmsynth::kNumFilterTypes;
    for (auto& b : types)
        b.setBounds(pills.removeFromLeft(w).reduced(3, 0));
    area.removeFromTop(10);
    graphBox = area.withTrimmedBottom(30);
    graph.setBounds(graphBox);

    constexpr int gap = 10;
    for (auto* p : {main.get(), fm.get(), envelope.get(), drive.get()}) {
        p->setBounds(right.removeFromTop(p->heightFor(right.getWidth())));
        right.removeFromTop(gap);
    }
}

} // namespace ui
