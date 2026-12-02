#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ui {

// The factory preset browser in the header: previous / list / next.
class PresetBar final : public juce::Component, private juce::Timer {
public:
    explicit PresetBar(juce::AudioProcessor& processor);
    void resized() override;

private:
    void timerCallback() override; // follows program changes made by the host
    void select(int index);

    juce::AudioProcessor& processor;
    juce::TextButton previous{"<"}, next{">"};
    juce::ComboBox list;
};

} // namespace ui
