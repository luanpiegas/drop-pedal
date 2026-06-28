#include "PluginEditor.h"
#include <juce_audio_basics/juce_audio_basics.h>

using P = DropPedalAudioProcessor;

DropPedalAudioProcessorEditor::DropPedalAudioProcessorEditor(DropPedalAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p)
{
    const auto addLabel = [&](juce::Label& lbl, const juce::String& text)
    {
        addAndMakeVisible(lbl);
        lbl.setText(text, juce::dontSendNotification);
        lbl.setJustificationType(juce::Justification::centred);
        lbl.setFont(juce::Font(juce::FontOptions(11.0f)));
        lbl.setColour(juce::Label::textColourId, findColour(juce::ComboBox::textColourId));
    };

    // --- Tuning Combo ---
    addAndMakeVisible(tuningCombo);
    tuningCombo.addItemList(DropPedalAudioProcessor::getTuningChoices(), 1);
    tuningCombo.setSelectedItemIndex(0);
    tuningAttach = std::make_unique<ComboAttach>(proc.apvts, P::paramTuning, tuningCombo);
    tuningCombo.onChange = [this] { updateTuningLabel(); };

    // --- Drop Button ---
    addAndMakeVisible(dropButton);
    dropButton.setClickingTogglesState(true);
    dropButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff333333));
    dropButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff4488cc));
    dropAttach = std::make_unique<ButtonAttach>(proc.apvts, P::paramDrop, dropButton);
    dropButton.onClick = [this] { updateTuningLabel(); };

    // --- Tuning Display ---
    addAndMakeVisible(tuningDisplay);
    tuningDisplay.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
    tuningDisplay.setJustificationType(juce::Justification::centred);
    tuningDisplay.setColour(juce::Label::textColourId, juce::Colours::white);
    updateTuningLabel();

    // --- Sliders ---
    auto setupSlider = [&](juce::Slider& s)
    {
        addAndMakeVisible(s);
        s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 16);
        s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xff4488cc));
        s.setColour(juce::Slider::textBoxTextColourId, findColour(juce::ComboBox::textColourId));
        s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    };

    setupSlider(fineSlider);
    setupSlider(mixSlider);
    setupSlider(outSlider);
    setupSlider(xoverSlider);

    fineAttach  = std::make_unique<SliderAttach>(proc.apvts, P::paramFineTune,  fineSlider);
    mixAttach   = std::make_unique<SliderAttach>(proc.apvts, P::paramMix,       mixSlider);
    outAttach   = std::make_unique<SliderAttach>(proc.apvts, P::paramOutput,    outSlider);
    xoverAttach = std::make_unique<SliderAttach>(proc.apvts, P::paramCrossover, xoverSlider);

    addLabel(xoverLabel, "Xover");

    setSize(420, 350);
}

void DropPedalAudioProcessorEditor::updateTuningLabel()
{
    const int idx = tuningCombo.getSelectedItemIndex();
    const bool drop = dropButton.getToggleState();
    tuningDisplay.setText(DropPedalAudioProcessor::describeTuning(idx, drop),
                          juce::dontSendNotification);
    // Update drop button text
    dropButton.setButtonText(drop ? "DROP ON" : "DROP");
}

void DropPedalAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(4.0f);

    // Pedal body
    g.setColour(juce::Colour(0xff222222));
    g.fillRoundedRectangle(bounds, 12.0f);
    g.setColour(juce::Colour(0xff555555));
    g.drawRoundedRectangle(bounds, 12.0f, 2.0f);

    // Title strip
    auto titleRect = bounds.removeFromTop(50.0f).reduced(20.0f, 8.0f);
    g.setColour(juce::Colour(0xff4488cc));
    g.setFont(juce::Font(juce::FontOptions(24.0f, juce::Font::bold)));
    g.drawText("DROP PEDAL", titleRect, juce::Justification::centred);

    // Inner panel background
    auto inner = bounds.reduced(10.0f);
    g.setColour(juce::Colour(0xff2a2a2a));
    g.fillRoundedRectangle(inner, 8.0f);
}

void DropPedalAudioProcessorEditor::resized()
{
    auto b = getLocalBounds().reduced(4);

    // Title strip (empty space handled by paint)

    // Combo + drop + display in the middle area
    auto midArea = b.removeFromTop(80.0f).reduced(10.0f, 0);

    {   // Combo
        auto r = midArea.removeFromLeft(160.0f);
        tuningCombo.setBounds(r.reduced(0, 4));

        // Drop button
        midArea.removeFromLeft(12);
        auto btnR = midArea.removeFromLeft(90.0f);
        dropButton.setBounds(btnR.reduced(0, 12));

        // Tuning display
        midArea.removeFromLeft(12);
        tuningDisplay.setBounds(midArea.reduced(0, 12));
    }

    // Bottom knobs row
    auto bottom = b.reduced(12.0f, 4.0f);
    const int sliderW = (bottom.getWidth() - 24) / 4;
    const int sliderH = bottom.getHeight() - 14;

    auto r = bottom;
    fineSlider.setBounds(r.removeFromLeft(sliderW).withHeight(sliderH));
    r.removeFromLeft(8);
    mixSlider.setBounds(r.removeFromLeft(sliderW).withHeight(sliderH));
    r.removeFromLeft(8);
    outSlider.setBounds(r.removeFromLeft(sliderW).withHeight(sliderH));
    r.removeFromLeft(8);
    xoverSlider.setBounds(r.removeFromLeft(sliderW).withHeight(sliderH));

    // Label for crossover
    auto xoverR = xoverSlider.getBounds();
    xoverLabel.setBounds(xoverR.withY(xoverR.getBottom() + 2)
                                  .withHeight(14));
}
