#pragma once

#include <atomic>
#include <array>
#include <JuceHeader.h>

//==============================================================================
class ChordEQAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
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

    //==============================================================================
    // FFT constants & lock-free audio-to-UI spectrum handoff
    static constexpr int fftOrder = 11;             // 2^11 = 2048 samples
    static constexpr int fftSize  = 1 << fftOrder;

    std::array<float, fftSize * 2> fftData {};
    std::atomic<bool> nextFFTBlockReady { false };
    std::atomic<double> currentSampleRateAtomic { 44100.0 };

    // UI <-> Audio thread parameters
    std::atomic<int> selectedRoot { 0 };       // 0..11 (C through B)
    std::atomic<int> selectedScale { 0 };      // 0..5 (Maj, Min, Dom, Maj Pen, Min Pen, Dim)
    std::atomic<int> selectedExtension { 1 };  // 0..3 (Basic, 7th, 9th, 11th)
    std::atomic<float> outputGain { 0.0f };    // Output gain in dB

    // Live metering & keyboard highlights
    std::atomic<float> peakLevelL { 0.0f };
    std::atomic<float> peakLevelR { 0.0f };
    std::array<std::atomic<int>, 7> activeNotes;

private:
    //==============================================================================
    using StereoFilter = juce::dsp::ProcessorDuplicator<
        juce::dsp::IIR::Filter<float>,
        juce::dsp::IIR::Coefficients<float>>;

    std::array<StereoFilter, 7> eqFilters;

    std::array<float, fftSize> fifo {};
    int fifoIndex = 0;

    // C4 (60) through B4 (71)
    const std::array<int, 12> rootNotes {{
        60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71
    }};

    // [Scale/Quality 0..5][Extension 0..3][7 EQ Bands]
    const std::array<std::array<std::array<int, 7>, 4>, 6> chordTable {{
        // 0: Major (Maj)
        {{
            {{ 0, 4, 7, 12, 16, 19, 24 }}, // Basic
            {{ 0, 4, 7, 11, 16, 19, 23 }}, // 7th (Maj7)
            {{ 0, 4, 7, 11, 14, 16, 19 }}, // 9th (Maj9)
            {{ 0, 4, 7, 11, 14, 17, 19 }}  // 11th (Maj11)
        }},
        // 1: Minor (Min)
        {{
            {{ 0, 3, 7, 12, 15, 19, 24 }}, // Basic
            {{ 0, 3, 7, 10, 15, 19, 22 }}, // 7th (Min7)
            {{ 0, 3, 7, 10, 14, 15, 19 }}, // 9th (Min9)
            {{ 0, 3, 7, 10, 14, 17, 19 }}  // 11th (Min11)
        }},
        // 2: Dominant (Dom)
        {{
            {{ 0, 4, 7, 12, 16, 19, 24 }}, // Basic
            {{ 0, 4, 7, 10, 16, 19, 22 }}, // 7th (Dom7)
            {{ 0, 4, 7, 10, 14, 16, 19 }}, // 9th (Dom9)
            {{ 0, 4, 7, 10, 14, 17, 19 }}  // 11th (Dom11)
        }},
        // 3: Major Pentatonic (Maj Pen)
        {{
            {{ 0, 2, 4, 7, 9, 12, 16 }},  // Basic
            {{ 0, 4, 7, 9, 11, 14, 16 }}, // 7th
            {{ 0, 2, 4, 7, 9, 14, 16 }},  // 9th
            {{ 0, 2, 4, 7, 9, 17, 21 }}   // 11th
        }},
        // 4: Minor Pentatonic (Min Pen)
        {{
            {{ 0, 3, 5, 7, 10, 12, 15 }}, // Basic
            {{ 0, 3, 7, 10, 12, 15, 19 }},// 7th
            {{ 0, 3, 7, 10, 14, 15, 19 }},// 9th
            {{ 0, 3, 5, 7, 10, 14, 17 }}  // 11th
        }},
        // 5: Diminished (Dim)
        {{
            {{ 0, 3, 6, 12, 15, 18, 24 }},// Basic
            {{ 0, 3, 6, 10, 15, 18, 22 }},// 7th (m7b5)
            {{ 0, 3, 6, 9, 12, 15, 18 }}, // 9th (Dim7)
            {{ 0, 3, 6, 10, 14, 18, 22 }} // 11th
        }}
    }};

    double currentSampleRate = 44100.0;
    int lastRoot = -1;
    int lastScale = -1;
    int lastExtension = -1;

    void pushNextSampleIntoFifo (float sample) noexcept;
    void updateChordFilters();
    static void updatePeakAtomic (std::atomic<float>& target, float newPeak);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordEQAudioProcessor)
};
