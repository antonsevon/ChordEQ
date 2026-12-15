/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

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
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int ChordEQAudioProcessor::getCurrentProgram()
{
    return 0;
}

void ChordEQAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String ChordEQAudioProcessor::getProgramName (int index)
{
    return {};
}

void ChordEQAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================

void ChordEQAudioProcessor::updateChordFilters()
{
    const float qFactor = 40.0f; //High Q creates narrow spikes
    const float gainFactor = juce::Decibels::decibelsToGain(18.0f); //Boosts by +18 dB
    
    std::array<int, 7> notesToPlay {};
    
    if (operationMode.load() == 0)
    {
        // Mode 0: Single Chord Mode
        
        // Clamp to 0..47 (12 roots x 4 chord types = 48 total chords)
        const int safeIndex = juce::jlimit (0, 47, selectedChordIndex.load());
        const size_t chordType = static_cast<size_t> (safeIndex / 12);
        const size_t rootIndex = static_cast<size_t> (safeIndex % 12);
        
        const int rootNote = rootNotes[rootIndex];
        const auto& intervals = chordIntervals[chordType];
        
        for (size_t i=0; i < 7; ++i)
            notesToPlay[i] = rootNote + intervals[i];
    }
    else
    {
        // Mode 1: Midi Scale Groups Mode
        const int safeGroup = juce::jlimit (0, 23, selectedGroupIndex.load());
        const size_t scaleType = static_cast<size_t> (safeGroup / 12); // 0 = Major, 1 = Minor
        const size_t rootIndex = static_cast<size_t> (safeGroup % 12);
        const int degree = juce::jlimit (0, 6, activeScaleDegree.load());

        const int rootNote = rootNotes[rootIndex];
        const auto& scale = scaleDegrees[scaleType];
        const std::array<int, 7> stackOffsets { 0, 2, 4, 6, 7, 9, 11 };

        for (size_t k = 0; k < 7; ++k)
        {
            const int step = degree + stackOffsets[k];
            const int semitone = scale[static_cast<size_t> (step % 7)] + 12 * (step / 7);
            notesToPlay[k] = rootNote + semitone;
        }
    }

    for (size_t i = 0; i < eqFilters.size(); ++i)
    {
        const float freqHz = static_cast<float> (
            juce::MidiMessage::getMidiNoteInHertz(notesToPlay[i]));

        *eqFilters[i].state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (
            currentSampleRate, freqHz, qFactor, gainFactor);
    }
}

void ChordEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
    // Use this method as the place to do any pre-playback
    // initialisation that you need..
{
    currentSampleRate = sampleRate;
    
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(samplesPerBlock);
    spec.numChannels = static_cast<juce::uint32>(getTotalNumInputChannels());
    
    for (auto& filter : eqFilters)
    {
        filter.prepare(spec);
        filter.reset();
    }
    
    // Foreces filter update on first audio block
    lastMode = -1;
}

void ChordEQAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool ChordEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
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
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    // In case we have more outputs than inputs, this code clears any output
    // channels that didn't contain input data, (because these aren't
    // guaranteed to be empty - they may contain garbage).
    // This is here to avoid people getting screaming feedback
    // when they first compile a plugin, but obviously you don't need to keep
    // this code if your algorithm always overwrites all the output channels.
    
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());
    
    if (operationMode.load() == 1)
    {
        const int safeGroup = juce::jlimit(0, 23, selectedChordIndex.load());
        const size_t scaleType = static_cast<size_t>(safeGroup / 12);
        const int scaleRoot = safeGroup % 12;
        const auto& scale = scaleDegrees[scaleType];
        
        for (const auto metadata : midiMessages)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn())
            {
                // Finds the note's distance (0...11) from the selected scale's root
                const int relSemitone = (msg.getNoteNumber() - scaleRoot + 120) % 12;
                
                // Match or snap down to the closest scale degeree 0...6
                int matchedDegree = 0;
                
                for (int d=0; d < 7; ++d)
                {
                    if (scale[static_cast<size_t> (d)] <= relSemitone)
                        matchedDegree = d;
                }
                activeScaleDegree.store(matchedDegree);
            }
        }
    }
    
    // Only recalculates filters if mode, selection, or played MIDI degree changed
    const int mode = operationMode.load();
    const int chordIndex = selectedChordIndex.load();
    const int groupIndex = selectedGroupIndex.load();
    const int degree = activeScaleDegree.load();
    
    if (mode != lastMode || chordIndex != lastChordIndex || groupIndex != lastChordIndex || degree != lastScaleDegree)
    {
        updateChordFilters();
        lastMode = mode;
        lastChordIndex = chordIndex;
        lastGroupIndex = groupIndex;
        lastScaleDegree = degree;
    }
    
    // Wraps the incoming audio buffer for JUCE's DSP module
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> context (block);
    
    // Runs the audio through the 7 resonant EQ bands in series
    for (auto& filter : eqFilters)
        filter.process(context);
    
    // Trims the output by -12 dB to prevent mixer peaking
    buffer.applyGain(juce::Decibels::decibelsToGain(outputGain.load()));
}

//==============================================================================
bool ChordEQAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* ChordEQAudioProcessor::createEditor()
{
    return new ChordEQAudioProcessorEditor (*this);
}

//==============================================================================
void ChordEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // You should use this method to store your parameters in the memory block.
    // You could do that either as raw data, or use the XML or ValueTree classes
    // as intermediaries to make it easy to save and load complex data.
}

void ChordEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // You should use this method to restore your parameters from this memory block,
    // whose contents will have been created by the getStateInformation() call.
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChordEQAudioProcessor();
}
