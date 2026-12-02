#pragma once

#include "PluginProcessor.h"
#include "ui/FilterPage.h"
#include "ui/OscPage.h"
#include "ui/Pages.h"

#include <array>

class FMSynthEditor final : public juce::AudioProcessorEditor {
public:
    explicit FMSynthEditor(FMSynthProcessor& processor);
    ~FMSynthEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    static constexpr int kWidth = 1240;
    static constexpr int kHeight = 780;

private:
    void showPage(int index);

    ui::Theme theme;
    FMSynthProcessor& processor;
    std::array<juce::TextButton, 6> tabs;
    ui::OscPage osc;
    ui::FilterPage filter;
    ui::OperatorsPage operators;
    ui::MatrixPage matrix;
    ui::ModulationPage modulation;
    ui::EffectsPage effects;
    std::array<juce::Component*, 6> pages{};
    std::vector<std::unique_ptr<ui::Knob>> headerKnobs;
    juce::TooltipWindow tooltips{this, 600};
    int page = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FMSynthEditor)
};
