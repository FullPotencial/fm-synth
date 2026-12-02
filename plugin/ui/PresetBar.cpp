#include "PresetBar.h"

#include "../Presets.h"
#include "Theme.h"

namespace ui {

PresetBar::PresetBar(juce::AudioProcessor& p) : processor(p) {
    const auto& bank = presets::factory();
    juce::String category;
    for (size_t i = 0; i < bank.size(); ++i) {
        if (bank[i].category != category) {
            category = bank[i].category;
            if (i > 0)
                list.addSeparator();
            list.addSectionHeading(category);
        }
        list.addItem(bank[i].name, static_cast<int>(i) + 1);
    }
    list.setTooltip("Factory presets. Macro 1 = tone, 2 = FM, 3 = drive, 4 = the preset's special move.");
    list.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    list.onChange = [this] {
        if (const int id = list.getSelectedId(); id > 0 && id - 1 != processor.getCurrentProgram())
            processor.setCurrentProgram(id - 1);
    };
    previous.onClick = [this] { select(processor.getCurrentProgram() - 1); };
    next.onClick = [this] { select(processor.getCurrentProgram() + 1); };
    previous.setTooltip("Previous preset");
    next.setTooltip("Next preset");
    addAndMakeVisible(previous);
    addAndMakeVisible(list);
    addAndMakeVisible(next);
    startTimerHz(4);
}

void PresetBar::select(int index) {
    const int count = processor.getNumPrograms();
    processor.setCurrentProgram((index + count) % count);
    list.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
}

void PresetBar::timerCallback() {
    const int id = processor.getCurrentProgram() + 1;
    if (list.getSelectedId() != id)
        list.setSelectedId(id, juce::dontSendNotification);
}

void PresetBar::resized() {
    auto area = getLocalBounds();
    previous.setBounds(area.removeFromLeft(28));
    next.setBounds(area.removeFromRight(28));
    list.setBounds(area.reduced(4, 0));
}

} // namespace ui
