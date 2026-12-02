#include "ExplorePage.h"

#include "fmsynth/Ratio.h"

namespace ui {

using namespace juce;

namespace {
const juce::Identifier kCarrierProperty{"exploreCarrier"};
const juce::Identifier kSnapProperty{"exploreSnap"};
const char* const kLetters = "ABCDEF";
const Colour kOscColours[6] = {colours::operators,  Colour(0xff3cc8ff), Colour(0xffb07cff),
                               Colour(0xff5ee08a), Colour(0xffffd25e), Colour(0xffff7eb6)};

String opParam(int op, const char* name) { return "op" + String(op) + "_" + name; }

float load(State& state, const String& id) {
    if (auto* v = state.getRawParameterValue(id))
        return v->load();
    return 0.0f;
}

void beginGesture(State& state, const String& id) {
    if (auto* p = state.getParameter(id))
        p->beginChangeGesture();
}
void endGesture(State& state, const String& id) {
    if (auto* p = state.getParameter(id))
        p->endChangeGesture();
}
void setValue(State& state, const String& id, float value) {
    if (auto* p = state.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(value));
}
void setParam(State& state, const String& id, float value) {
    beginGesture(state, id);
    setValue(state, id, value);
    endGesture(state, id);
}

float ratioOf(State& state, int op) {
    const fmsynth::CoarseFine cf{roundToInt(load(state, opParam(op, "coarse"))), load(state, opParam(op, "fine"))};
    return fmsynth::coarseFineToRatio(cf) *
           std::exp2(load(state, opParam(op, "octave")) + load(state, opParam(op, "semi")) / 12.0f +
                     load(state, opParam(op, "detune_cents")) / 1200.0f);
}

// The parameters a drag on the pad writes.
StringArray padParams(int carrier, int modulator) {
    StringArray ids{opParam(carrier, "warp"), opParam(carrier, "warp_amount")};
    for (const char* name : {"coarse", "fine", "octave", "semi", "fixed", "level"})
        ids.add(opParam(modulator, name));
    return ids;
}

// Point the carrier's FM at the modulator, make sure the modulator is loud
// enough to be heard through it, and set the ratio.
void applyRatio(State& state, int carrier, int modulator, float ratio) {
    if (roundToInt(load(state, opParam(carrier, "warp"))) != 1)
        setValue(state, opParam(carrier, "warp"), 1.0f);
    if (modulator == carrier)
        return; // self = feedback, it has no pitch of its own
    if (load(state, opParam(modulator, "fixed")) >= 0.5f)
        setValue(state, opParam(modulator, "fixed"), 0.0f);
    if (load(state, opParam(modulator, "level")) < 1.0f)
        setValue(state, opParam(modulator, "level"), 100.0f);
    // Octave and Semi are folded into the ratio; Fine detune stays.
    const float cents = load(state, opParam(modulator, "detune_cents"));
    const auto cf = fmsynth::ratioToCoarseFine(ratio / std::exp2(cents / 1200.0f));
    setValue(state, opParam(modulator, "octave"), 0.0f);
    setValue(state, opParam(modulator, "semi"), 0.0f);
    setValue(state, opParam(modulator, "coarse"), static_cast<float>(cf.coarseIndex));
    setValue(state, opParam(modulator, "fine"), cf.finePercent);
}
} // namespace

// ---------------------------------------------------------------- FmPad

FmPad::FmPad(State& s) : state(s) {
    setMouseCursor(MouseCursor::CrosshairCursor);
    setTooltip("Left/right: the modulator's pitch. Up/down: how much FM. "
               "On a line = harmonic, between lines = metallic.");
    startTimerHz(20);
}

void FmPad::setCarrier(int op) {
    carrier = op;
    repaint();
}

int FmPad::modulator() const { return jlimit(1, 6, roundToInt(load(state, opParam(carrier, "warp_src"))) + 1); }

Rectangle<float> FmPad::plotArea() const { return getLocalBounds().toFloat().reduced(14.0f, 14.0f).withTrimmedBottom(14.0f); }

float FmPad::xForRatio(float ratio) const {
    const auto a = plotArea();
    const float t = std::log(ratio / fmsynth::kMinRatio) / std::log(fmsynth::kMaxExploreRatio / fmsynth::kMinRatio);
    return a.getX() + a.getWidth() * jlimit(0.0f, 1.0f, t);
}

float FmPad::ratioForX(float x) const {
    const auto a = plotArea();
    const float t = jlimit(0.0f, 1.0f, (x - a.getX()) / a.getWidth());
    return fmsynth::kMinRatio * std::pow(fmsynth::kMaxExploreRatio / fmsynth::kMinRatio, t);
}

void FmPad::timerCallback() {
    const int mod = modulator();
    String key;
    key << carrier << ";" << mod << ";" << load(state, opParam(carrier, "warp")) << ";"
        << load(state, opParam(carrier, "warp_amount")) << ";" << ratioOf(state, mod) << ";" << ratioOf(state, carrier)
        << ";" << (snap ? 1 : 0);
    if (key != lastKey) {
        lastKey = key;
        repaint();
    }
}

void FmPad::paint(Graphics& g) {
    const auto box = getLocalBounds().toFloat();
    const auto a = plotArea();
    const int mod = modulator();
    const bool self = mod == carrier;
    const Colour carrierColour = kOscColours[carrier - 1];
    const Colour modColour = kOscColours[mod - 1];
    const float carrierRatio = ratioOf(state, carrier);

    g.setColour(Colour(0xff111318));
    g.fillRoundedRectangle(box, 10.0f);
    // FM depth rises upward.
    g.setGradientFill(ColourGradient(modColour.withAlpha(0.16f), a.getX(), a.getY(), Colours::transparentBlack,
                                     a.getX(), a.getBottom(), false));
    g.fillRect(a);

    // Harmonic lines: where modulator/carrier is a whole (or half) number.
    g.setFont(FontOptions(11.0f));
    for (const float r : fmsynth::kMusicalRatios) {
        const float x = xForRatio(r);
        const bool octave = r == 0.5f || r == 1.0f || r == 2.0f || r == 4.0f || r == 8.0f || r == 16.0f;
        const float harmonic = 1.0f - fmsynth::inharmonicity(r, carrierRatio);
        g.setColour(Colour(0xff5ee08a).withAlpha((octave ? 0.35f : 0.18f) * (0.3f + 0.7f * harmonic)));
        g.drawVerticalLine(roundToInt(x), a.getY(), a.getBottom());
        g.setColour(colours::dim);
        const String label = r == 0.5f ? String("1/2") : r == 1.5f ? String("1.5") : String(roundToInt(r));
        if (r <= 8.0f || octave || roundToInt(r) % 2 == 0)
            g.drawText(label, roundToInt(x) - 15, roundToInt(a.getBottom()) + 1, 30, 14, Justification::centred);
    }
    g.setColour(colours::dim.withAlpha(0.7f));
    g.setFont(FontOptions(11.0f, Font::bold));
    g.drawText("MORE FM", roundToInt(a.getX()) + 6, roundToInt(a.getY()) + 4, 80, 14, Justification::centredLeft);
    g.drawText("PURE", roundToInt(a.getX()) + 6, roundToInt(a.getBottom()) - 18, 80, 14, Justification::centredLeft);
    g.drawText(String("PITCH OF ") + kLetters[mod - 1] + "  (x note)", roundToInt(a.getRight()) - 220,
               roundToInt(a.getBottom()) - 18, 214, 14, Justification::centredRight);

    // The current point.
    const bool fm = roundToInt(load(state, opParam(carrier, "warp"))) == 1;
    const float amount = load(state, opParam(carrier, "warp_amount")) / 100.0f;
    const float ratio = ratioOf(state, mod);
    const float px = self ? a.getCentreX() : xForRatio(ratio);
    const float py = a.getBottom() - a.getHeight() * (fm ? amount : 0.0f);
    g.setColour(modColour.withAlpha(0.35f));
    g.drawVerticalLine(roundToInt(px), py, a.getBottom());
    g.drawHorizontalLine(roundToInt(py), a.getX(), px);
    g.setColour(modColour.withAlpha(0.25f));
    g.fillEllipse(px - 16.0f, py - 16.0f, 32.0f, 32.0f);
    g.setColour(Colours::white);
    g.fillEllipse(px - 8.0f, py - 8.0f, 16.0f, 16.0f);
    g.setColour(modColour);
    g.drawEllipse(px - 8.0f, py - 8.0f, 16.0f, 16.0f, 3.0f);

    // Readout.
    String text;
    if (self)
        text = String("OSC ") + kLetters[carrier - 1] + " FMs itself (feedback): up/down only";
    else {
        const float in = fmsynth::inharmonicity(ratio, carrierRatio);
        text << kLetters[mod - 1] << " -> " << kLetters[carrier - 1] << "   ratio " << String(ratio, 2) << "   FM "
             << roundToInt(fm ? amount * 100.0f : 0.0f) << "%   "
             << (in < 0.05f ? "harmonic" : in < 0.5f ? "slightly off" : "metallic");
    }
    if (!fm)
        text << "   (FM is off: drag to switch it on)";
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText(text, a.withHeight(22.0f).translated(0.0f, 2.0f), Justification::centred);
    g.setColour(carrierColour.withAlpha(0.8f));
    g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
}

void FmPad::mouseDown(const MouseEvent& e) {
    for (const auto& id : padParams(carrier, modulator()))
        beginGesture(state, id);
    mouseDrag(e);
}

void FmPad::mouseDrag(const MouseEvent& e) {
    const auto a = plotArea();
    const int mod = modulator();
    float ratio = ratioForX(e.position.x);
    if (snap && !e.mods.isShiftDown())
        ratio = fmsynth::snapRatio(ratio);
    applyRatio(state, carrier, mod, ratio);
    const float amount = jlimit(0.0f, 1.0f, (a.getBottom() - e.position.y) / a.getHeight());
    setValue(state, opParam(carrier, "warp_amount"), amount * 100.0f);
}

void FmPad::mouseUp(const MouseEvent&) {
    for (const auto& id : padParams(carrier, modulator()))
        endGesture(state, id);
}

// ---------------------------------------------------------------- ExplorePage

ExplorePage::ExplorePage(State& s, const ScopeBuffer& scopeBuffer) : state(s), pad(s), scope(scopeBuffer) {
    carrier = jlimit(1, kNumCarriers, static_cast<int>(state.state.getProperty(kCarrierProperty, 1)));
    pad.snap = state.state.getProperty(kSnapProperty, true);

    for (int i = 0; i < kNumCarriers; ++i) {
        auto& b = carrierButtons[static_cast<size_t>(i)];
        b.setButtonText(String("OSC ") + kLetters[i]);
        b.setTooltip("The oscillator you hear: it gets the FM.");
        setAccent(b, kOscColours[i]);
        b.onClick = [this, i] { selectCarrier(i + 1); };
        addAndMakeVisible(b);
    }
    for (int i = 0; i < 6; ++i) {
        auto& b = modulatorButtons[static_cast<size_t>(i)];
        b.setButtonText(String::charToString(kLetters[i]));
        b.setTooltip("The oscillator that does the FM. Picking the carrier itself = feedback.");
        setAccent(b, kOscColours[i]);
        b.onClick = [this, i] {
            setParam(state, opParam(carrier, "warp_src"), static_cast<float>(i));
            if (roundToInt(load(state, opParam(carrier, "warp"))) != 1)
                setParam(state, opParam(carrier, "warp"), 1.0f);
        };
        addAndMakeVisible(b);
    }
    snapButton.setButtonText("Snap to harmonics");
    snapButton.setClickingTogglesState(true);
    snapButton.setToggleState(pad.snap, dontSendNotification);
    snapButton.setTooltip("Snap the pitch to harmonic ratios. Hold Shift while dragging to go between them.");
    setAccent(snapButton, Colour(0xff5ee08a));
    snapButton.onClick = [this] {
        pad.snap = snapButton.getToggleState();
        state.state.setProperty(kSnapProperty, pad.snap, nullptr);
    };
    addAndMakeVisible(snapButton);

    setAccent(musical, Colour(0xff5ee08a));
    musical.setTooltip("Random harmonic ratio and FM depth: pitched, lead-friendly tones.");
    musical.onClick = [this] { roll(false); };
    setAccent(metallic, colours::effects);
    metallic.setTooltip("Random in-between ratio and more FM: bells, metal, alien zaps.");
    metallic.onClick = [this] { roll(true); };
    addAndMakeVisible(musical);
    addAndMakeVisible(metallic);

    addAndMakeVisible(pad);
    addAndMakeVisible(scope);
    selectCarrier(carrier);
    startTimerHz(8);
}

void ExplorePage::selectCarrier(int op) {
    carrier = op;
    state.state.setProperty(kCarrierProperty, op, nullptr);
    pad.setCarrier(op);
    for (int i = 0; i < kNumCarriers; ++i)
        carrierButtons[static_cast<size_t>(i)].setToggleState(i + 1 == op, dontSendNotification);
    timerCallback();
}

void ExplorePage::timerCallback() {
    const int mod = jlimit(1, 6, roundToInt(load(state, opParam(carrier, "warp_src"))) + 1);
    for (int i = 0; i < 6; ++i)
        modulatorButtons[static_cast<size_t>(i)].setToggleState(i + 1 == mod, dontSendNotification);
    if (mod != shownModulator || carrier != shownCarrier) {
        shownModulator = mod;
        shownCarrier = carrier;
        rebuildPanels();
    }
}

void ExplorePage::rebuildPanels() {
    const int mod = shownModulator;
    const String m = String::charToString(kLetters[mod - 1]);
    const String c = String::charToString(kLetters[carrier - 1]);

    modulatorPanel = std::make_unique<Panel>("Modulator " + m + ": its envelope = the FM over time",
                                             kOscColours[mod - 1]);
    modulatorPanel->add(state, opParam(mod, "waveform"), "Wave");
    for (auto [id, name] : {std::pair{"level", "Level"}, {"detune_cents", "Fine"}, {"attack", "Attack"},
                            {"decay", "Decay"}, {"sustain", "Sustain"}, {"release", "Release"}})
        modulatorPanel->add(state, opParam(mod, id), name);

    carrierPanel = std::make_unique<Panel>("Carrier " + c + " (what you hear)", kOscColours[carrier - 1]);
    carrierPanel->add(state, opParam(carrier, "waveform"), "Wave");
    for (auto [id, name] : {std::pair{"octave", "Oct"}, {"semi", "Semi"}, {"level", "Level"},
                            {"warp_amount", "FM"}})
        carrierPanel->add(state, opParam(carrier, id), name);
    addAndMakeVisible(*modulatorPanel);
    addAndMakeVisible(*carrierPanel);
    resized();
}

void ExplorePage::roll(bool isMetallic) {
    const int mod = jlimit(1, 6, roundToInt(load(state, opParam(carrier, "warp_src"))) + 1);
    if (mod == carrier)
        return;
    float ratio, amount;
    int wave;
    if (isMetallic) {
        // Keep clear of the harmonic lines.
        do
            ratio = 1.05f + random.nextFloat() * 8.0f;
        while (fmsynth::inharmonicity(ratio, ratioOf(state, carrier)) < 0.5f);
        amount = 45.0f + random.nextFloat() * 45.0f;
        const int waves[] = {0, 0, 2, 6};
        wave = waves[random.nextInt(4)];
    } else {
        const float ratios[] = {0.5f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 3.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f};
        ratio = ratios[random.nextInt(static_cast<int>(std::size(ratios)))];
        amount = 20.0f + random.nextFloat() * 45.0f;
        const int waves[] = {0, 0, 0, 1, 7};
        wave = waves[random.nextInt(5)];
    }
    for (const auto& id : padParams(carrier, mod))
        beginGesture(state, id);
    applyRatio(state, carrier, mod, ratio);
    setValue(state, opParam(carrier, "warp_amount"), amount);
    for (const auto& id : padParams(carrier, mod))
        endGesture(state, id);
    setParam(state, opParam(mod, "waveform"), static_cast<float>(wave));
}

void ExplorePage::paint(Graphics& g) {
    g.setColour(colours::dim);
    g.setFont(FontOptions(12.0f, Font::bold));
    g.drawText("HEAR", topBar.getX(), topBar.getY(), 44, topBar.getHeight(), Justification::centredLeft);
    const int modX = carrierButtons.back().getRight() + 18;
    g.drawText("FM FROM", modX, topBar.getY(), 64, topBar.getHeight(), Justification::centredLeft);
    g.setFont(FontOptions(12.0f));
    g.drawText("Hold Shift while dragging for the in-between, metallic pitches", metallic.getRight() + 14,
               toolBar.getY(), padBox.getRight() - metallic.getRight() - 14, toolBar.getHeight(),
               Justification::centredLeft);

    g.setColour(colours::panel);
    g.fillRoundedRectangle(scopeBox.toFloat(), 9.0f);
    g.setColour(colours::panelEdge);
    g.drawRoundedRectangle(scopeBox.toFloat().reduced(0.5f), 9.0f, 1.0f);
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText("OUTPUT: SCOPE + SPECTRUM", scopeBox.getX() + 12, scopeBox.getY() + 6, 260, 20,
               Justification::centredLeft);
}

void ExplorePage::resized() {
    auto area = getLocalBounds().reduced(12);
    auto right = area.removeFromRight(440);
    area.removeFromRight(12);

    topBar = area.removeFromTop(34);
    auto bar = topBar;
    bar.removeFromLeft(44);
    for (auto& b : carrierButtons)
        b.setBounds(bar.removeFromLeft(70).reduced(2, 0));
    bar.removeFromLeft(18 + 64);
    for (auto& b : modulatorButtons)
        b.setBounds(bar.removeFromLeft(34).reduced(2, 0));
    area.removeFromTop(8);
    toolBar = area.removeFromTop(30);
    auto tools = toolBar;
    snapButton.setBounds(tools.removeFromLeft(150).reduced(2, 0));
    tools.removeFromLeft(16);
    musical.setBounds(tools.removeFromLeft(130).reduced(2, 0));
    metallic.setBounds(tools.removeFromLeft(130).reduced(2, 0));
    area.removeFromTop(10);
    padBox = area;
    pad.setBounds(padBox);

    constexpr int gap = 10;
    if (modulatorPanel != nullptr && carrierPanel != nullptr) {
        carrierPanel->setBounds(right.removeFromBottom(carrierPanel->heightFor(right.getWidth())));
        right.removeFromBottom(gap);
        modulatorPanel->setBounds(right.removeFromBottom(modulatorPanel->heightFor(right.getWidth())));
        right.removeFromBottom(gap);
    }
    scopeBox = right;
    scope.setBounds(right.reduced(10, 8).withTrimmedTop(26));
}

} // namespace ui
