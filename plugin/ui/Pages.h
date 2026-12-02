#pragma once

#include "AlgorithmView.h"
#include "Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace ui {

// One operator as a horizontal strip: tuning, level, output, waveform, envelope.
class OperatorRow final : public juce::Component {
public:
    OperatorRow(State& state, int op);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void setSelected(bool s) {
        selected = s;
        repaint();
    }
    std::function<void(int)> onSelect;

    static constexpr int kBadgeWidth = 34;

private:
    int op;
    bool selected = false;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<int> widths;
};

class OperatorsPage final : public juce::Component {
public:
    explicit OperatorsPage(State& state);
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void select(int op);

    State& state;
    Panel algorithmPanel{"Algorithm", colours::operators};
    AlgorithmView algorithm;
    std::array<std::unique_ptr<OperatorRow>, 6> rows;
    std::unique_ptr<Panel> detail;
    int selected = 1;
};

class MatrixPage final : public juce::Component {
public:
    explicit MatrixPage(State& state);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void copyAlgorithm();

    State& state;
    std::vector<std::unique_ptr<Knob>> cells;  // [target][source]
    std::vector<std::unique_ptr<Knob>> outs;
    juce::TextButton copyButton{"Copy current algorithm into the matrix"};
    juce::Rectangle<int> grid;
};

// One row of the modulation matrix: source, destination, amount, via.
class SlotRow final : public juce::Component, private juce::AudioProcessorValueTreeState::Listener {
public:
    SlotRow(State& state, int slot);
    ~SlotRow() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void parameterChanged(const juce::String&, float) override;

    State& state;
    int slot;
    juce::Label number;
    Choice source, via;
    juce::ComboBox dest;
    std::unique_ptr<State::ComboBoxAttachment> destAttachment;
    juce::Slider amount;
    std::unique_ptr<State::SliderAttachment> amountAttachment;
    std::atomic<bool> used{false};
};

class ModulationPage final : public juce::Component {
public:
    explicit ModulationPage(State& state);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    std::vector<std::unique_ptr<Panel>> panels;
    juce::Viewport viewport;
    juce::Component slotList;
    std::vector<std::unique_ptr<SlotRow>> slots;
};

class EffectsPage final : public juce::Component {
public:
    explicit EffectsPage(State& state);
    void resized() override;

private:
    std::vector<std::unique_ptr<Panel>> panels;
};

} // namespace ui
