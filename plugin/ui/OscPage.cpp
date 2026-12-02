#include "OscPage.h"

#include "../Parameters.h"
#include "fmsynth/Algorithms.h"
#include "fmsynth/Operator.h"
#include "fmsynth/Patch.h"

namespace ui {

using namespace juce;

namespace {
String opParam(int op, const char* name) { return "op" + String(op) + "_" + name; }
const char* const kLetters = "ABCDEF";

void setParam(State& state, const String& id, float value) {
    if (auto* p = state.getParameter(id)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(value));
        p->endChangeGesture();
    }
}

float load(State& state, const String& id) {
    if (auto* v = state.getRawParameterValue(id))
        return v->load();
    return 0.0f;
}

// Frequency multiple of an operator relative to the note (ignores Fixed).
float ratioOf(State& state, int op) {
    const int coarse = roundToInt(load(state, opParam(op, "coarse")));
    const float base = coarse == 0 ? 0.5f : static_cast<float>(coarse);
    return base * (1.0f + load(state, opParam(op, "fine")) / 100.0f) *
           std::exp2(load(state, opParam(op, "octave")) + load(state, opParam(op, "semi")) / 12.0f +
                     load(state, opParam(op, "detune_cents")) / 1200.0f);
}

fmsynth::Waveform waveOf(State& state, int op) {
    return static_cast<fmsynth::Waveform>(
        jlimit(0, fmsynth::kNumWaveforms - 1, roundToInt(load(state, opParam(op, "waveform")))));
}

float shape(fmsynth::Waveform w, double angle, Random& r) {
    return w == fmsynth::Waveform::Noise ? r.nextFloat() * 2.0f - 1.0f : fmsynth::Operator::shape(w, angle);
}
} // namespace

// ---------------------------------------------------------------- WaveView

WaveView::WaveView(State& s, int o, Colour a) : state(s), op(o), accent(a) {}

float WaveView::value(const String& id) const { return load(state, id); }

void WaveView::paint(Graphics& g) {
    auto area = getLocalBounds().toFloat();
    g.setColour(Colour(0xff121419));
    g.fillRoundedRectangle(area, 6.0f);
    g.setColour(colours::panelEdge);
    g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);
    area = area.reduced(4.0f, 6.0f);
    g.setColour(colours::track);
    g.drawHorizontalLine(roundToInt(area.getCentreY()), area.getX(), area.getRight());

    const auto own = waveOf(state, op);
    const float ownRatio = ratioOf(state, op);
    const int warp = roundToInt(value(opParam(op, "warp")));
    const int src = jlimit(1, 6, roundToInt(value(opParam(op, "warp_src"))) + 1);
    const float amount = value(opParam(op, "warp_amount")) / 100.0f;
    const auto srcWave = waveOf(state, src);
    const float srcRatio = ratioOf(state, src);
    const float srcLevel = fmsynth::levelToGain(value(opParam(src, "level")));
    const bool self = src == op;
    constexpr double twoPi = MathConstants<double>::twoPi;
    Random random(1234);

    // Two cycles of the note's fundamental across the width.
    const int n = jmax(2, roundToInt(area.getWidth() * 2.0f));
    Path p;
    float previous = 0.0f, previous2 = 0.0f;
    for (int i = 0; i < n; ++i) {
        const double t = 2.0 * i / (n - 1);
        const double srcPhase = t * srcRatio;
        const float srcOut = shape(srcWave, twoPi * srcPhase, random) * srcLevel;
        double angle = twoPi * t * ownRatio;
        float y;
        if (warp == 1 && amount > 0.0f) { // FM
            if (self) {
                // Feedback needs small steps; approximate with the running output.
                angle += amount * fmsynth::kMaxFeedback * 0.5f * (previous + previous2);
            } else {
                angle += amount * fmsynth::kMaxModulationIndex * srcOut;
            }
            y = shape(own, angle, random);
        } else if (warp == 2 && !self) { // Sync
            const double frac = srcPhase - std::floor(srcPhase);
            const double mult = std::exp2(4.0 * amount);
            y = shape(own, twoPi * frac * ownRatio * mult / std::max(1e-3f, srcRatio), random);
        } else {
            y = shape(own, angle, random);
            if (warp == 3 && !self) // Ring
                y *= 1.0f - amount + amount * srcOut;
        }
        previous2 = previous;
        previous = y;
        const float x = area.getX() + area.getWidth() * static_cast<float>(i) / (n - 1);
        const float yy = area.getCentreY() - jlimit(-1.0f, 1.0f, y) * area.getHeight() * 0.46f;
        if (i == 0)
            p.startNewSubPath(x, yy);
        else
            p.lineTo(x, yy);
    }
    const bool silent = value(opParam(op, "level")) <= 0.0f;
    g.setColour(accent.withAlpha(silent ? 0.3f : 1.0f));
    g.strokePath(p, PathStrokeType(1.8f));
}

// ---------------------------------------------------------------- OscCard

OscCard::OscCard(State& s, int o, Colour a) : state(s), op(o), accent(a), wave(s, o, a) {
    audio.setClickingTogglesState(false);
    setAccent(audio, accent);
    audio.setTooltip("Audio: this oscillator is heard. Mod only: it only warps other oscillators.");
    audio.onClick = [this] {
        const bool on = load(state, opParam(op, "out")) > 0.0f;
        setParam(state, opParam(op, "out"), on ? 0.0f : 100.0f);
        if (!on && load(state, opParam(op, "level")) <= 0.0f)
            setParam(state, opParam(op, "level"), 90.0f);
    };
    addAndMakeVisible(audio);
    addAndMakeVisible(wave);

    choices.push_back(std::make_unique<Choice>(state, opParam(op, "waveform"), "Wave", accent));
    choices.push_back(std::make_unique<Choice>(state, opParam(op, "warp"), "Warp", accent));
    choices.push_back(std::make_unique<Choice>(state, opParam(op, "warp_src"), "Source", accent));
    for (auto& c : choices)
        addAndMakeVisible(*c);

    const std::pair<const char*, const char*> knobs[] = {
        {"octave", "Oct"}, {"semi", "Semi"}, {"detune_cents", "Fine"}, {"level", "Level"}, {"pan", "Pan"}};
    for (const auto& [id, name] : knobs) {
        pitch.push_back(std::make_unique<Knob>(state, opParam(op, id), name, accent));
        addAndMakeVisible(*pitch.back());
    }
    amount = std::make_unique<Knob>(state, opParam(op, "warp_amount"), "Amount", accent);
    addAndMakeVisible(*amount);
    const std::pair<const char*, const char*> env[] = {
        {"attack", "A"}, {"decay", "D"}, {"sustain", "S"}, {"release", "R"}};
    for (const auto& [id, name] : env) {
        envelope.push_back(std::make_unique<Knob>(state, opParam(op, id), name, accent));
        addAndMakeVisible(*envelope.back());
    }
    timerCallback();
    startTimerHz(15);
}

void OscCard::timerCallback() {
    const bool on = load(state, opParam(op, "out")) > 0.0f;
    const String text = on ? "Audio" : "Mod only";
    if (audio.getButtonText() != text) {
        audio.setButtonText(text);
        audio.setToggleState(on, dontSendNotification);
    }
    const int warp = roundToInt(load(state, opParam(op, "warp")));
    const int src = roundToInt(load(state, opParam(op, "warp_src")));
    static const char* const modes[] = {"Warp off", "FM", "Sync", "Ring"};
    String name = modes[jlimit(0, 3, warp)];
    if (warp > 0)
        name += src == op - 1 && warp == 1 ? String(" (self = feedback)") : String(" from ") + kLetters[src];
    if (name != amountName) {
        amountName = name;
        repaint();
    }
    wave.repaint();
}

void OscCard::paint(Graphics& g) {
    auto area = getLocalBounds().toFloat();
    g.setColour(colours::panel);
    g.fillRoundedRectangle(area, 9.0f);
    g.setColour(colours::panelEdge);
    g.drawRoundedRectangle(area.reduced(0.5f), 9.0f, 1.0f);

    const Rectangle<float> badge(10.0f, 9.0f, 24.0f, 24.0f);
    g.setColour(accent);
    g.fillRoundedRectangle(badge, 5.0f);
    g.setColour(colours::background);
    g.setFont(FontOptions(15.0f, Font::bold));
    g.drawText(String::charToString(kLetters[op - 1]), badge, Justification::centred);
    g.setColour(colours::text);
    g.setFont(FontOptions(14.0f, Font::bold));
    g.drawText("OSC " + String::charToString(kLetters[op - 1]), 42, 9, 80, 24, Justification::centredLeft);
    g.setColour(colours::dim);
    g.setFont(FontOptions(11.0f));
    g.drawText("op " + String(op), 98, 9, 40, 24, Justification::centredLeft);

    // The warp box around the amount knob.
    if (amount != nullptr) {
        const auto box = amount->getBounds().toFloat().expanded(4.0f, 2.0f);
        g.setColour(accent.withAlpha(0.08f));
        g.fillRoundedRectangle(box, 6.0f);
        g.setColour(accent.withAlpha(0.6f));
        g.setFont(FontOptions(10.5f, Font::bold));
        g.drawText(amountName, roundToInt(box.getX()) - 20, roundToInt(box.getBottom()),
                   roundToInt(box.getWidth()) + 40, 14, Justification::centred);
    }
}

void OscCard::resized() {
    auto area = getLocalBounds().reduced(10, 8);
    auto top = area.removeFromTop(26);
    audio.setBounds(top.removeFromRight(86).reduced(0, 1));
    area.removeFromTop(6);
    wave.setBounds(area.removeFromTop(80));
    area.removeFromTop(4);
    auto row = area.removeFromTop(46);
    const int third = row.getWidth() / 3;
    choices[0]->setBounds(row.removeFromLeft(third).reduced(2, 0));
    choices[1]->setBounds(row.removeFromLeft(third).reduced(2, 0));
    choices[2]->setBounds(row.reduced(2, 0));
    area.removeFromTop(4);
    auto knobs = area.removeFromTop(Knob::kHeight);
    const int w = knobs.getWidth() / static_cast<int>(pitch.size());
    for (auto& k : pitch)
        k->setBounds(knobs.removeFromLeft(w));
    area.removeFromTop(6);
    auto bottom = area.removeFromTop(Knob::kHeight);
    amount->setBounds(bottom.removeFromLeft(70));
    bottom.removeFromLeft(10);
    const int ew = bottom.getWidth() / static_cast<int>(envelope.size());
    for (auto& k : envelope)
        k->setBounds(bottom.removeFromLeft(ew));
}

// ---------------------------------------------------------------- OscPage

OscPage::OscPage(State& s, const ScopeBuffer& scopeBuffer) : state(s), scope(scopeBuffer) {
    const Colour accents[kNumOscillators] = {colours::operators, Colour(0xff3cc8ff), Colour(0xffb07cff),
                                             Colour(0xff5ee08a)};
    for (int i = 0; i < kNumOscillators; ++i) {
        cards[static_cast<size_t>(i)] = std::make_unique<OscCard>(state, i + 1, accents[i]);
        addAndMakeVisible(*cards[static_cast<size_t>(i)]);
    }
    addAndMakeVisible(scope);

    voice = std::make_unique<Panel>("Lead tools", colours::effects);
    voice->add(state, "voice_mode", "Mode");
    voice->add(state, "glide_time", "Glide");
    voice->add(state, "unison_voices", "Unison");
    voice->add(state, "unison_detune", "Detune");
    voice->add(state, "unison_spread", "Spread");
    voice->add(state, "filter_on", "Filter");
    voice->add(state, "filter_cutoff", "Cutoff");
    voice->add(state, "filter_res", "Reso");
    voice->add(state, "filter_env", "Env");
    voice->add(state, "drive_on", "Drive");
    voice->add(state, "drive_amount", "Amount");
    addAndMakeVisible(*voice);

    setAccent(useCustom, colours::matrix);
    useCustom.setTooltip("A DX7 algorithm decides which oscillators are heard. Free routing lets the "
                         "Audio buttons and the Warp settings decide.");
    useCustom.onClick = [this] {
        // Keep the sound: copy the algorithm's routing into the matrix and
        // its carriers into the Audio buttons, then go free.
        const int alg = roundToInt(load(state, "algorithm"));
        if (alg == params::kCustomAlgorithm)
            return;
        fmsynth::Patch patch;
        fmsynth::applyAlgorithm(patch, alg + 1, load(state, "feedback") / 100.0f);
        for (int target = 1; target <= fmsynth::kNumOperators; ++target) {
            for (int source = 1; source <= fmsynth::kNumOperators; ++source)
                setParam(state, "mod_" + String(source) + "_to_" + String(target),
                         patch.matrix[static_cast<size_t>(target - 1)][static_cast<size_t>(source - 1)] * 100.0f);
            setParam(state, opParam(target, "out"), patch.ops[static_cast<size_t>(target - 1)].out);
        }
        setParam(state, "algorithm", static_cast<float>(params::kCustomAlgorithm));
    };
    addChildComponent(useCustom);
    timerCallback();
    startTimerHz(4);
}

void OscPage::timerCallback() {
    const bool custom = roundToInt(load(state, "algorithm")) == params::kCustomAlgorithm;
    if (useCustom.isVisible() == custom)
        useCustom.setVisible(!custom);
}

void OscPage::paint(Graphics& g) {
    g.setColour(colours::panel);
    g.fillRoundedRectangle(scopeArea.toFloat(), 9.0f);
    g.setColour(colours::panelEdge);
    g.drawRoundedRectangle(scopeArea.toFloat().reduced(0.5f), 9.0f, 1.0f);
    g.setColour(colours::text);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText("OUTPUT: SCOPE + SPECTRUM", scopeArea.getX() + 12, scopeArea.getY() + 6, 260, 20,
               Justification::centredLeft);
}

void OscPage::resized() {
    auto area = getLocalBounds().reduced(12);
    constexpr int gap = 10;
    auto top = area.removeFromTop(372);
    const int w = (top.getWidth() - gap * (kNumOscillators - 1)) / kNumOscillators;
    for (auto& c : cards) {
        c->setBounds(top.removeFromLeft(w));
        top.removeFromLeft(gap);
    }
    area.removeFromTop(gap);
    auto right = area.removeFromRight(w * 2 + gap);
    area.removeFromRight(gap);
    scopeArea = area;
    auto inner = area.reduced(10, 8);
    auto title = inner.removeFromTop(22);
    useCustom.setBounds(title.removeFromRight(300).reduced(0, 0));
    inner.removeFromTop(4);
    scope.setBounds(inner);
    voice->setBounds(right);
}

} // namespace ui
