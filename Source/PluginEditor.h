#pragma once

#include <array>
#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
// Reactive Parametric EQ 2-style Analyzer: Live FFT Audio Waves + EQ Curve + 7 Band Nodes
class EqCurveDisplay : public juce::Component
{
public:
    EqCurveDisplay (ChordEQAudioProcessor& p);
    void paint (juce::Graphics& g) override;
    void refreshDisplay();

private:
    void rebuildFilterCoefficients();
    void processNextFFTBlock();

    float cachedPeakGain = -1.0f;
    static float freqToNormX (float freqHz);
    static float normXToFreq (float normX);
    static float dbToY (float db, const juce::Rectangle<float>& plotArea);

    ChordEQAudioProcessor& audioProcessor;
    std::array<int, 7> notes {{ 60, 64, 67, 71, 76, 79, 83 }};
    std::array<juce::dsp::IIR::Coefficients<float>::Ptr, 7> displayCoeffs;
    double cachedSampleRate = 0.0;

    // FFT Spectrum Analyzer
    juce::dsp::FFT forwardFFT { ChordEQAudioProcessor::fftOrder };
    juce::dsp::WindowingFunction<float> window {
        ChordEQAudioProcessor::fftSize,
        juce::dsp::WindowingFunction<float>::hann
    };

    static constexpr int numScopePoints = 220;
    std::array<float, numScopePoints> scopeData {};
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
    
    // EQ band height control
    juce::Slider peakKnob;
    juce::Label peakLabel;

    // Center & Right controls
    EqCurveDisplay eqCurveDisplay;
    juce::Slider gainKnob;
    StereoPeakMeter peakMeter;

    // Bottom keyboard
    ChordKeyboardComponent keyboardDisplay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordEQAudioProcessorEditor)
};
