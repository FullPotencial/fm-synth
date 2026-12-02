#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace {
const juce::Identifier kProgramProperty{"program"};
}

FMSynthProcessor::FMSynthProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "FMSynthState", params::createLayout()),
      bindings(state) {}

void FMSynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    synth.prepare(sampleRate);
    bindings.readInto(patch, isNonRealtime());
    synth.setPatch(patch);
    leftBuffer.assign(static_cast<size_t>(samplesPerBlock), 0.0f);
    rightBuffer.assign(static_cast<size_t>(samplesPerBlock), 0.0f);
}

bool FMSynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FMSynthProcessor::handleMidi(const juce::MidiMessage& message) {
    const int channel = message.getChannel();
    if (message.isNoteOn())
        synth.noteOn(message.getNoteNumber(), message.getFloatVelocity(), channel);
    else if (message.isNoteOff())
        synth.noteOff(message.getNoteNumber(), channel);
    else if (message.isSustainPedalOn())
        synth.setSustainPedal(true);
    else if (message.isSustainPedalOff())
        synth.setSustainPedal(false);
    else if (message.isPitchWheel())
        synth.setPitchBend(static_cast<float>(message.getPitchWheelValue() - 8192) / 8192.0f, channel);
    else if (message.isChannelPressure())
        synth.setChannelPressure(static_cast<float>(message.getChannelPressureValue()) / 127.0f, channel);
    else if (message.isAftertouch())
        synth.setPolyPressure(message.getNoteNumber(), static_cast<float>(message.getAfterTouchValue()) / 127.0f);
    else if (message.isControllerOfType(1))
        synth.setModWheel(static_cast<float>(message.getControllerValue()) / 127.0f);
    else if (message.isControllerOfType(74))
        synth.setSlide(static_cast<float>(message.getControllerValue()) / 127.0f, channel);
    else if (message.isAllSoundOff())
        synth.allSoundOff();
    else if (message.isAllNotesOff())
        synth.allNotesOff();
}

void FMSynthProcessor::render(int start, int count) {
    if (count > 0)
        synth.process(leftBuffer.data() + start, rightBuffer.data() + start, count);
}

void FMSynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (static_cast<int>(leftBuffer.size()) < numSamples) { // host exceeded the announced block size
        leftBuffer.resize(static_cast<size_t>(numSamples));
        rightBuffer.resize(static_cast<size_t>(numSamples));
    }

    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto bpm = position->getBpm())
                synth.setTempo(*bpm);

    bindings.readInto(patch, isNonRealtime());
    synth.setPatch(patch);

    // Render between MIDI events so notes start on the right sample.
    int position = 0;
    for (const auto metadata : midi) {
        const int eventPos = juce::jlimit(0, numSamples, metadata.samplePosition);
        render(position, eventPos - position);
        position = std::max(position, eventPos);
        handleMidi(metadata.getMessage());
    }
    render(position, numSamples - position);

    if (buffer.getNumChannels() == 1) {
        auto* out = buffer.getWritePointer(0);
        for (int i = 0; i < numSamples; ++i)
            out[i] = 0.5f * (leftBuffer[static_cast<size_t>(i)] + rightBuffer[static_cast<size_t>(i)]);
    } else {
        buffer.copyFrom(0, 0, leftBuffer.data(), numSamples);
        buffer.copyFrom(1, 0, rightBuffer.data(), numSamples);
        for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
            buffer.clear(ch, 0, numSamples);
    }
}

int FMSynthProcessor::getNumPrograms() { return static_cast<int>(presets::factory().size()); }

int FMSynthProcessor::getCurrentProgram() {
    return juce::jlimit(0, getNumPrograms() - 1, static_cast<int>(state.state.getProperty(kProgramProperty, 0)));
}

void FMSynthProcessor::setCurrentProgram(int index) {
    const auto& bank = presets::factory();
    if (index < 0 || index >= static_cast<int>(bank.size()))
        return;
    presets::apply(state, bank[static_cast<size_t>(index)]);
    state.state.setProperty(kProgramProperty, index, nullptr);
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

const juce::String FMSynthProcessor::getProgramName(int index) {
    const auto& bank = presets::factory();
    if (index < 0 || index >= static_cast<int>(bank.size()))
        return {};
    return bank[static_cast<size_t>(index)].fullName();
}

juce::AudioProcessorEditor* FMSynthProcessor::createEditor() {
    return new FMSynthEditor(*this);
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
