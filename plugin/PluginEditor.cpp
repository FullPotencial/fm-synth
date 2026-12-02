#include "PluginEditor.h"

namespace {
const juce::Identifier kPageProperty{"uiPage"};
constexpr int kHeaderHeight = 92;
} // namespace

FMSynthEditor::FMSynthEditor(FMSynthProcessor& p)
    : AudioProcessorEditor(p), processor(p), osc(p.getState(), p.getScopeBuffer()), explore(p.getState(), p.getScopeBuffer()), filter(p.getState()), operators(p.getState()), matrix(p.getState()),
      modulation(p.getState()), effects(p.getState()) {
    setLookAndFeel(&theme);
    auto& state = p.getState();

    pages = {&osc, &explore, &filter, &operators, &matrix, &modulation, &effects};
    const char* names[] = {"OSC", "FM Explore", "Filter", "Operators", "Matrix", "Modulation", "Effects"};
    const juce::Colour accents[] = {ui::colours::operators, juce::Colour(0xff5ee08a), ui::colours::effects, ui::colours::operators,
                                    ui::colours::matrix, ui::colours::modulation, ui::colours::effects};
    for (int i = 0; i < 7; ++i) {
        auto& tab = tabs[static_cast<size_t>(i)];
        tab.setButtonText(names[i]);
        tab.setClickingTogglesState(false);
        ui::setAccent(tab, accents[i]);
        tab.onClick = [this, i] { showPage(i); };
        addAndMakeVisible(tab);
        addChildComponent(*pages[static_cast<size_t>(i)]);
    }

    for (int n = 1; n <= 4; ++n) {
        auto knob = std::make_unique<ui::Knob>(state, "macro" + juce::String(n), "Macro " + juce::String(n),
                                               ui::colours::modulation);
        addAndMakeVisible(*knob);
        headerKnobs.push_back(std::move(knob));
    }
    auto volume = std::make_unique<ui::Knob>(state, "volume", "Volume", ui::colours::text);
    addAndMakeVisible(*volume);
    headerKnobs.push_back(std::move(volume));

    // The last page shown is saved with the project. FMSYNTH_UI_PAGE picks
    // one at startup (used to take screenshots).
    int start = state.state.getProperty(kPageProperty, 0);
    if (const auto env = juce::SystemStats::getEnvironmentVariable("FMSYNTH_UI_PAGE", {}); env.isNotEmpty())
        start = env.getIntValue();
    osc.getScope().setSampleRate(p.getSampleRate());
    explore.getScope().setSampleRate(p.getSampleRate());
    showPage(juce::jlimit(0, 6, start));
    setSize(kWidth, kHeight);
}

FMSynthEditor::~FMSynthEditor() { setLookAndFeel(nullptr); }

void FMSynthEditor::showPage(int index) {
    page = index;
    for (size_t i = 0; i < pages.size(); ++i) {
        pages[i]->setVisible(static_cast<int>(i) == index);
        tabs[i].setToggleState(static_cast<int>(i) == index, juce::dontSendNotification);
    }
    processor.getState().state.setProperty(kPageProperty, index, nullptr);
}

void FMSynthEditor::paint(juce::Graphics& g) {
    g.fillAll(ui::colours::background);
    g.setColour(ui::colours::header);
    g.fillRect(0, 0, getWidth(), kHeaderHeight);
    g.setColour(ui::colours::panelEdge);
    g.drawHorizontalLine(kHeaderHeight - 1, 0.0f, static_cast<float>(getWidth()));

    g.setColour(ui::colours::text);
    g.setFont(juce::FontOptions(26.0f, juce::Font::bold));
    g.drawText("FM", 20, 14, 46, 34, juce::Justification::centredLeft);
    g.setColour(ui::colours::operators);
    g.drawText("SYNTH", 62, 14, 120, 34, juce::Justification::centredLeft);
    g.setColour(ui::colours::dim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("6-operator FM  v" JucePlugin_VersionString, 20, 48, 200, 18, juce::Justification::centredLeft);
}

void FMSynthEditor::resized() {
    auto header = getLocalBounds().removeFromTop(kHeaderHeight);
    header.removeFromLeft(210);
    auto tabArea = header.removeFromLeft(658).withSizeKeepingCentre(658, 38);
    for (auto& tab : tabs)
        tab.setBounds(tabArea.removeFromLeft(94).reduced(2, 0));

    header.removeFromRight(12);
    for (auto it = headerKnobs.rbegin(); it != headerKnobs.rend(); ++it) {
        (*it)->setBounds(header.removeFromRight(ui::Knob::kWidth).withSizeKeepingCentre(ui::Knob::kWidth,
                                                                                         ui::Knob::kHeight));
        header.removeFromRight(it == headerKnobs.rbegin() ? 18 : 4);
    }

    const auto body = getLocalBounds().withTrimmedTop(kHeaderHeight);
    for (auto* p : pages)
        p->setBounds(body);
}
