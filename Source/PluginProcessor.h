/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <atomic>
#include <JuceHeader.h>

//==============================================================================
/**
*/
class ChordEQAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    
    // 0 = Single Chord mode, 1 = MIDI Scale Groups mode
    std::atomic<int> operationMode { 0 };
    std::atomic<int> selectedChordIndex { 0 }; // 0..47 (Single Chords)
    std::atomic<int> selectedGroupIndex { 0 }; // 0..23 (12 Major + 12 Minor Scales)
    std::atomic<int> activeScaleDegree { 0 };  // 0..6 (Updated by incoming MIDI notes)
    std::atomic<float> outputGain { -12.0f }; // Default -12 dB output gain
    
    ChordEQAudioProcessor();
    ~ChordEQAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    // Stereo peak filter type using JUCE's DSP module
    using StereoFilter = juce::dsp::ProcessorDuplicator<
        juce::dsp::IIR::Filter<float>,
        juce::dsp::IIR::Coefficients<float>>;

    std::array<StereoFilter, 7> eqFilters;
    
    // Base MIDI notes for C-B
    const std::array<int, 12> rootNotes {
        60, 61, 62, 63, 64, 65, 54, 55, 56, 57, 58, 59
    };
    
    // Single Chord Mode: 4 chord formulas
    const std::array<std::array<int, 7>, 4> chordIntervals {{
        { 0, 4, 7, 12, 16, 19, 24 }, // 0: Major (Root, M3, P5, Octave, M10, P12, 2 Oct)
        { 0, 3, 7, 12, 15, 19, 24 }, // 1: Minor (Root, m3, P5, Octave, m10, P12, 2 Oct)
        { 0, 4, 7, 11, 16, 19, 23 }, // 2: Maj7  (Root, M3, P5, M7, M10, P12, M14)
        { 0, 3, 7, 10, 15, 19, 22 }  // 3: Min7  (Root, m3, P5, m7, m10, P12, m14)
        }};
    
    // MIDI Scale Groups Mode: Major and Natural Minor scale steps
    const std::array<std::array<int, 7>, 2> scaleDegrees {{
            { 0, 2, 4, 5, 7, 9, 11 }, // 0: Major Scale
            { 0, 2, 3, 5, 7, 8, 10 }  // 1: Natural Minor Scale
        }};
    
    double currentSampleRate = 44100.0;
    int lastMode = -1;
    int lastChordIndex = -1;
    int lastGroupIndex = -1;
    int lastScaleDegree = -1;
    
    void updateChordFilters();
    
    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordEQAudioProcessor)
};
