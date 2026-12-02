#include "PluginProcessor.h"

namespace {
// Temporary milestone-1 parameters. They are replaced by the full
// operator parameter set before any preset format exists.
const juce::ParameterID kRatioId{"hello_ratio", 1};
const juce::ParameterID kIndexId{"hello_index", 1};
} // namespace

FMSynthProcessor::FMSynthProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "FMSynthState", createLayout()) {
    ratioParam = state.getRawParameterValue(kRatioId.getParamID());
    indexParam = state.getRawParameterValue(kIndexId.getParamID());
}

juce::AudioProcessorValueTreeState::ParameterLayout FMSynthProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        kRatioId, "Modulator Ratio", juce::NormalisableRange<float>(0.5f, 16.0f, 0.01f, 0.5f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        kIndexId, "Modulation Index", juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), 2.0f));
    return layout;
}

void FMSynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine.prepare(sampleRate);
    monoBuffer.assign(static_cast<size_t>(samplesPerBlock), 0.0f);
}

bool FMSynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FMSynthProcessor::handleMidi(const juce::MidiMessage& message) {
    if (message.isNoteOn())
        engine.noteOn(message.getNoteNumber(), message.getFloatVelocity());
    else if (message.isNoteOff())
        engine.noteOff(message.getNoteNumber());
    else if (message.isAllNotesOff() || message.isAllSoundOff())
        engine.allNotesOff();
}

void FMSynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (static_cast<int>(monoBuffer.size()) < numSamples)
        monoBuffer.resize(static_cast<size_t>(numSamples)); // host exceeded the announced block size

    engine.setModulatorRatio(ratioParam->load());
    engine.setModulationIndex(indexParam->load());

    // Render between MIDI events so notes start on the right sample.
    int position = 0;
    for (const auto metadata : midi) {
        const int eventPos = juce::jlimit(0, numSamples, metadata.samplePosition);
        if (eventPos > position) {
            engine.process(monoBuffer.data() + position, eventPos - position);
            position = eventPos;
        }
        handleMidi(metadata.getMessage());
    }
    if (position < numSamples)
        engine.process(monoBuffer.data() + position, numSamples - position);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom(ch, 0, monoBuffer.data(), numSamples);
}

juce::AudioProcessorEditor* FMSynthProcessor::createEditor() {
    return new juce::GenericAudioProcessorEditor(*this);
}

void FMSynthProcessor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void FMSynthProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new FMSynthProcessor();
}
