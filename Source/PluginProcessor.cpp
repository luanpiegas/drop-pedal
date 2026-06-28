#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>

juce::StringArray DropPedalAudioProcessor::getTuningChoices()
{
    return {
        "E  Standard",   "Eb Standard",   "D  Standard",
        "C# Standard",   "C  Standard",   "B  Standard",
        "Bb Standard",   "A  Standard",   "Ab Standard",
        "G  Standard",   "F# Standard",   "F  Standard",
        "E  (Octave Dn)"
    };
}

juce::String DropPedalAudioProcessor::describeTuning(int index, bool drop)
{
    static constexpr const char* notes[] = {
        "E", "Eb", "D", "C#", "C", "B", "Bb", "A", "Ab", "G", "F#", "F", "E"
    };
    if (index < 0 || index > 12) return {};
    if (!drop) return notes[index];
    // Drop tuning: low string goes 2 semitones below "Standard"
    int dropIdx = index + 2; // extra -2 semitones from standard's semis
    if (dropIdx > 12) dropIdx = 12;
    return juce::String(notes[index]) + " Drop " + notes[dropIdx];
}

DropPedalAudioProcessor::DropPedalAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DropPedal", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout DropPedalAudioProcessor::createLayout()
{
    auto choices = getTuningChoices();
    juce::NormalisableRange<float> mixRange   (0.0f, 1.0f, 0.01f);
    juce::NormalisableRange<float> fineRange  (-50.0f, 50.0f, 1.0f);
    juce::NormalisableRange<float> outRange   (-24.0f, 12.0f, 0.1f);
    juce::NormalisableRange<float> xoverRange (50.0f, 400.0f, 1.0f);

    return {
        std::make_unique<juce::AudioParameterChoice>   (paramTuning,   "Tuning", choices, 0),
        std::make_unique<juce::AudioParameterBool>     (paramDrop,     "Drop",   false),
        std::make_unique<juce::AudioParameterFloat>    (paramFineTune, "Fine",   fineRange,  0.0f),
        std::make_unique<juce::AudioParameterFloat>    (paramMix,      "Mix",    mixRange,   1.0f),
        std::make_unique<juce::AudioParameterFloat>    (paramOutput,   "Output", outRange,   0.0f),
        std::make_unique<juce::AudioParameterFloat>    (paramCrossover,"Crossover", xoverRange, 130.0f)
    };
}

void DropPedalAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, (juce::uint32) getTotalNumOutputChannels() };

    crossover.prepare(spec);
    crossover.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
    crossover.setCutoffFrequency(130.0f);

    dryDelay.prepare(spec);
    dryDelay.reset();

    outputGain.prepare(spec);
    outputGain.setGainDecibels(0.0f);

    setLatencySamples(PitchShifter::kLatencySamples);

    standardShifter.prepare(sampleRate, getTotalNumOutputChannels(), samplesPerBlock);
    lowShifter.prepare(sampleRate, getTotalNumOutputChannels(), samplesPerBlock);
    highShifter.prepare(sampleRate, getTotalNumOutputChannels(), samplesPerBlock);

    lowBandBuffer.setSize(getTotalNumOutputChannels(), samplesPerBlock);
    highBandBuffer.setSize(getTotalNumOutputChannels(), samplesPerBlock);
    dryBuffer.setSize(getTotalNumOutputChannels(), samplesPerBlock);
    highBandBuffer.setSize(getTotalNumOutputChannels(), samplesPerBlock);

    mixSmooth.reset(sampleRate, 0.02);
    mixSmooth.setCurrentAndTargetValue(1.0f);
}

bool DropPedalAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in.size() > 2 || out.size() > 2) return false;
    if (in != out) return false;
    if (in.size() == 0) return false;
    return true;
}

void DropPedalAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (buffer.getNumSamples() == 0) return;

    const int numChannels = buffer.getNumChannels();
    const int numSamples  = buffer.getNumSamples();

    // --- read parameters ---
    const int   tuneIdx   = (int) *apvts.getRawParameterValue(paramTuning);
    const bool  dropOn    = apvts.getRawParameterValue(paramDrop)->load() > 0.5f;
    const float fineCents = apvts.getRawParameterValue(paramFineTune)->load();
    const float mixTarget  = apvts.getRawParameterValue(paramMix)->load();
    const float outDb      = apvts.getRawParameterValue(paramOutput)->load();
    const float xoverHz    = apvts.getRawParameterValue(paramCrossover)->load();

    const float baseSemis = -(float) tuneIdx + fineCents / 100.0f;

    // --- keep all shifters tracking so toggling drop is glitch-free ---
    standardShifter.setSemitones(baseSemis);
    lowShifter.setSemitones(baseSemis - 2.0f);
    highShifter.setSemitones(baseSemis);

    // --- setup ---
    mixSmooth.setTargetValue(mixTarget);
    outputGain.setGainDecibels(outDb);
    crossover.setCutoffFrequency(xoverHz);

    // --- dry buffer (delayed to match wet latency) ---
    dryBuffer.makeCopyOf(buffer);
    auto dryBlock = juce::dsp::AudioBlock<float>(dryBuffer);
    dryDelay.process(juce::dsp::ProcessContextReplacing<float>(dryBlock));

    // --- process wet ---
    if (dropOn)
    {
        // crossover split: write lowBand and highBand per sample
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* inData  = buffer.getReadPointer(ch);
            auto* lowData = lowBandBuffer.getWritePointer(ch);
            auto* highData= highBandBuffer.getWritePointer(ch);

            for (int i = 0; i < numSamples; ++i)
            {
                float low, high;
                crossover.processSample(ch, inData[i], low, high);
                lowData[i] = low;
                highData[i] = high;
            }
        }

        lowShifter.process(lowBandBuffer);
        highShifter.process(highBandBuffer);

        // sum bands into buffer
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* outData = buffer.getWritePointer(ch);
            auto* lowData = lowBandBuffer.getReadPointer(ch);
            auto* highData= highBandBuffer.getReadPointer(ch);
            for (int i = 0; i < numSamples; ++i)
                outData[i] = lowData[i] + highData[i];
        }
    }
    else
    {
        standardShifter.process(buffer);
    }

    // --- mix dry/wet ---
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = buffer.getWritePointer(ch);
        auto* dry  = dryBuffer.getReadPointer(ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const float mix = mixSmooth.getNextValue();
            data[i] = data[i] * mix + dry[i] * (1.0f - mix);
        }
    }

    // --- output gain ---
    auto block = juce::dsp::AudioBlock<float>(buffer);
    outputGain.process(juce::dsp::ProcessContextReplacing<float>(block));
}

juce::AudioProcessorEditor* DropPedalAudioProcessor::createEditor()
{
    return new DropPedalAudioProcessorEditor (*this);
}

void DropPedalAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream mos(destData, false);
    apvts.state.writeToStream(mos);
}

void DropPedalAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto tree = juce::ValueTree::readFromData(data, (size_t) sizeInBytes);
    if (tree.isValid())
        apvts.replaceState(tree);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DropPedalAudioProcessor();
}
