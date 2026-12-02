#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "Parameters.h"
#include "fmsynth/Synth.h"
#include "ui/Scope.h"

class FMSynthProcessor final : public juce::AudioProcessor {
public:
    FMSynthProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; } // reverb and delay

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    const ui::ScopeBuffer& getScopeBuffer() const noexcept { return scopeBuffer; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

private:
    void handleMidi(const juce::MidiMessage& message);
    void render(int start, int count);

    juce::AudioProcessorValueTreeState state;
    params::Bindings bindings;
    fmsynth::Patch patch;
    fmsynth::Synth synth;
    std::vector<float> leftBuffer, rightBuffer;
    ui::ScopeBuffer scopeBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FMSynthProcessor)
};
