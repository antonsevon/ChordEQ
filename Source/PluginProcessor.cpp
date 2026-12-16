#include <algorithm>
#include <cmath>
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
ChordEQAudioProcessor::ChordEQAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       )
#endif
{
    const std::array<int, 7> defaultNotes {{ 60, 64, 67, 71, 76, 79, 83 }};
    for (size_t i = 0; i < 7; ++i)
        activeNotes[i].store (defaultNotes[i]);
}

ChordEQAudioProcessor::~ChordEQAudioProcessor()
{
}

//==============================================================================
const juce::String ChordEQAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool ChordEQAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool ChordEQAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool ChordEQAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double ChordEQAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int ChordEQAudioProcessor::getNumPrograms()
{
    return 1;
}

int ChordEQAudioProcessor::getCurrentProgram()
{
    return 0;
}

void ChordEQAudioProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String ChordEQAudioProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    return {};
}

void ChordEQAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

//==============================================================================
void ChordEQAudioProcessor::pushNextSampleIntoFifo (float sample) noexcept
{
    if (fifoIndex == fftSize)
    {
        if (! nextFFTBlockReady.load())
        {
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            std::copy (fifo.begin(), fifo.end(), fftData.begin());
            nextFFTBlockReady.store (true);
        }
        fifoIndex = 0;
    }

    fifo[static_cast<size_t> (fifoIndex++)] = sample;
}

void ChordEQAudioProcessor::updatePeakAtomic (std::atomic<float>& target, float newPeak)
{
    float prev = target.load();
    while (newPeak > prev && ! target.compare_exchange_weak (prev, newPeak)) {}
}

void ChordEQAudioProcessor::updateChordFilters()
{
    const float qFactor = 40.0f;
    const float gainFactor = juce::Decibels::decibelsToGain (peakGainDb.load());

    const size_t rootIdx  = static_cast<size_t> (juce::jlimit (0, 11, selectedRoot.load()));
    const size_t scaleIdx = static_cast<size_t> (juce::jlimit (0, 5,  selectedScale.load()));
    const size_t extIdx   = static_cast<size_t> (juce::jlimit (0, 3,  selectedExtension.load()));

    const int rootNote = rootNotes[rootIdx];
    const auto& intervals = chordTable[scaleIdx][extIdx];

    for (size_t i = 0; i < eqFilters.size(); ++i)
    {
        const int midiNote = rootNote + intervals[i];
        activeNotes[i].store (midiNote);

        const float freqHz = static_cast<float> (
            juce::MidiMessage::getMidiNoteInHertz (midiNote));

        *eqFilters[i].state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (
            currentSampleRate, freqHz, qFactor, gainFactor);
    }
}

void ChordEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    currentSampleRateAtomic.store (sampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32> (samplesPerBlock);
    spec.numChannels = static_cast<juce::uint32> (getTotalNumOutputChannels());

    for (auto& filter : eqFilters)
    {
        filter.prepare (spec);
        filter.reset();
    }

    fifoIndex = 0;
    lastRoot = -1;
}

void ChordEQAudioProcessor::releaseResources()
{
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool ChordEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void ChordEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const int rootIdx  = selectedRoot.load();
    const int scaleIdx = selectedScale.load();
    const int extIdx   = selectedExtension.load();
    const float peakGain = peakGainDb.load();

    if (rootIdx != lastRoot || scaleIdx != lastScale || extIdx != lastExtension || peakGain != lastPeakGain)
    {
        updateChordFilters();
        lastRoot = rootIdx;
        lastScale = scaleIdx;
        lastExtension = extIdx;
        lastPeakGain = peakGain;
    }

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> context (block);

    for (auto& filter : eqFilters)
        filter.process (context);

    buffer.applyGain (juce::Decibels::decibelsToGain (outputGain.load() - 12.0f));

    // Feed post-EQ audio into the FFT ring buffer & measure stereo peaks
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (numChannels > 0)
    {
        const auto* left = buffer.getReadPointer (0);
        const auto* right = (numChannels > 1) ? buffer.getReadPointer (1) : left;

        for (int s = 0; s < numSamples; ++s)
            pushNextSampleIntoFifo (0.5f * (left[s] + right[s]));

        const float magL = buffer.getMagnitude (0, 0, numSamples);
        updatePeakAtomic (peakLevelL, magL);

        const float magR = (numChannels > 1)
                               ? buffer.getMagnitude (1, 0, numSamples)
                               : magL;
        updatePeakAtomic (peakLevelR, magR);
    }
}

//==============================================================================
bool ChordEQAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* ChordEQAudioProcessor::createEditor()
{
    return new ChordEQAudioProcessorEditor (*this);
}

//==============================================================================
void ChordEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ignoreUnused (destData);
}

void ChordEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::ignoreUnused (data, sizeInBytes);
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChordEQAudioProcessor();
}
