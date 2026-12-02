#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <vector>

namespace ui {

// Draws the current routing: which operator modulates which, the carriers
// at the bottom and the feedback path. Follows the Algorithm parameter, or
// the matrix when Algorithm is "Custom".
class AlgorithmView final : public juce::Component, private juce::Timer {
public:
    explicit AlgorithmView(juce::AudioProcessorValueTreeState& state);
    ~AlgorithmView() override { stopTimer(); }
    void paint(juce::Graphics&) override;

    // The routing, independent of how it is drawn (public for testing).
    struct Routing {
        struct Edge {
            int from, to; // 1..6
        };
        std::vector<Edge> edges;
        std::vector<Edge> feedback; // from == to: self feedback
        std::array<bool, 6> carrier{};
        std::array<bool, 6> active{}; // level > 0
    };
    struct Layout {
        std::array<float, 6> column{}; // horizontal slot, 0-based, may be fractional
        std::array<int, 6> row{};      // 0 = bottom (carriers)
        float numColumns = 1.0f;
        int numRows = 1;
    };
    static Layout layoutFor(const Routing& routing);

    std::function<void(int op)> onOperatorClicked;
    void setSelected(int op) {
        selected = op;
        repaint();
    }

private:
    void timerCallback() override;
    Routing read() const;
    void mouseUp(const juce::MouseEvent&) override;

    juce::AudioProcessorValueTreeState& state;
    Routing routing;
    Layout layout;
    std::array<juce::Rectangle<float>, 6> boxes{};
    juce::String signature;
    int selected = 1;
};

} // namespace ui
