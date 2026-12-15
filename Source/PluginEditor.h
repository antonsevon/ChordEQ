/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
*/
class ChordEQAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    ChordEQAudioProcessorEditor (ChordEQAudioProcessor&);
    ~ChordEQAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void populateChordDropdown();
    
    ChordEQAudioProcessor& audioProcessor;
    juce::ComboBox modeSelector;
    juce::ComboBox chordSelector;
    juce::Slider gainKnob;
    juce::Label gainLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordEQAudioProcessorEditor)
};
