#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class DropPedalAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DropPedalAudioProcessorEditor(DropPedalAudioProcessor& p);
    ~DropPedalAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    DropPedalAudioProcessor& proc;
    void updateTuningLabel();

    juce::ComboBox tuningCombo;
    juce::TextButton dropButton;
    juce::Label tuningDisplay;
    juce::Label xoverLabel;

    juce::Slider fineSlider, mixSlider, outSlider, xoverSlider;

    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttach  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ComboAttach>  tuningAttach;
    std::unique_ptr<ButtonAttach> dropAttach;
    std::unique_ptr<SliderAttach> fineAttach, mixAttach, outAttach, xoverAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DropPedalAudioProcessorEditor)
};
