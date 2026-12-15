#pragma once

#include <array>
#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
// Center EQ Curve Display showing the 7 resonant frequency peaks
class EqCurveDisplay : public juce::Component
{
public:
    EqCurveDisplay (ChordEQAudioProcessor& p);
    void paint (juce::Graphics& g) override;
    void refreshCurve();

private:
    ChordEQAudioProcessor& audioProcessor;
    std::array<int, 7> notes {{ 60, 64, 67, 71, 76, 79, 83 }};
};

//==============================================================================
// Right-side Stereo Peak-o-Meter
class StereoPeakMeter : public juce::Component
{
public:
    StereoPeakMeter (ChordEQAudioProcessor& p);
    void paint (juce::Graphics& g) override;
    void refreshMeter();

private:
    ChordEQAudioProcessor& audioProcessor;
    float displayLevelL = 0.0f;
    float displayLevelR = 0.0f;
};

//==============================================================================
// Bottom 3-Octave Visual Keyboard (C4..B6)
class ChordKeyboardComponent : public juce::Component
{
public:
    ChordKeyboardComponent (ChordEQAudioProcessor& p);
    void paint (juce::Graphics& g) override;
    void refreshNotes();

private:
    bool isMidiNoteActive (int midiNote) const;

    ChordEQAudioProcessor& audioProcessor;
    std::array<int, 7> highlightedNotes {{ 60, 64, 67, 71, 76, 79, 83 }};
};

//==============================================================================
class ChordEQAudioProcessorEditor  : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    ChordEQAudioProcessorEditor (ChordEQAudioProcessor&);
    ~ChordEQAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void shiftRoot (int delta);

    ChordEQAudioProcessor& audioProcessor;

    // Left controls (Root + < > buttons, Scale/Quality, Extension)
    juce::ComboBox rootSelector;
    juce::TextButton prevRootButton { "<" };
    juce::TextButton nextRootButton { ">" };
    juce::ComboBox scaleSelector;
    juce::ComboBox extensionSelector;

    // Center & Right controls
    EqCurveDisplay eqCurveDisplay;
    juce::Slider gainKnob;
    StereoPeakMeter peakMeter;

    // Bottom keyboard
    ChordKeyboardComponent keyboardDisplay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordEQAudioProcessorEditor)
};
