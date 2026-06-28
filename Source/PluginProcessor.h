#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PitchShifter.h"

class DropPedalAudioProcessor : public juce::AudioProcessor
{
public:
    DropPedalAudioProcessor();
    ~DropPedalAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Drop Pedal"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    static juce::StringArray getTuningChoices();
    static juce::String describeTuning(int tuningIndex, bool drop);

    static constexpr const char* paramTuning    = "tuning";
    static constexpr const char* paramDrop      = "drop";
    static constexpr const char* paramFineTune  = "fineTune";
    static constexpr const char* paramMix       = "mix";
    static constexpr const char* paramOutput    = "output";
    static constexpr const char* paramCrossover = "crossover";

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    PitchShifter standardShifter;   // whole-signal shift (standard mode)
    PitchShifter lowShifter;        // low band (drop mode, extra -2)
    PitchShifter highShifter;       // high band (drop mode)

    juce::dsp::LinkwitzRileyFilter<float> crossover;
    juce::dsp::DelayLine<float> dryDelay { PitchShifter::kLatencySamples + 4 };
    juce::dsp::Gain<float> outputGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmooth;

    juce::AudioBuffer<float> lowBandBuffer;
    juce::AudioBuffer<float> highBandBuffer;
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DropPedalAudioProcessor)
};
