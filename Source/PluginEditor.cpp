/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
ChordEQAudioProcessorEditor::ChordEQAudioProcessorEditor (ChordEQAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    // Top dropdown: Operation Mode
    modeSelector.addItem ("Mode: Single Chord", 1);
    modeSelector.addItem ("Mode: MIDI Scale Groups", 2);
    modeSelector.setSelectedId (audioProcessor.operationMode.load() + 1,
                                juce::dontSendNotification);

    modeSelector.onChange = [this]
    {
        audioProcessor.operationMode.store(modeSelector.getSelectedId() - 1);
        populateChordDropdown();
    };

    // Bottom dropdown: Chords or Scale Groups (depending on active mode)
    chordSelector.onChange = [this]
    {
        const int idx = chordSelector.getSelectedId() - 1;
        if (idx < 0) return;

        if (audioProcessor.operationMode.load() == 0)
            audioProcessor.selectedChordIndex.store(idx);
        else
            audioProcessor.selectedGroupIndex.store(idx);
    };

    addAndMakeVisible(modeSelector);
    addAndMakeVisible(chordSelector);

    populateChordDropdown();
    setSize (320, 175);
}

ChordEQAudioProcessorEditor::~ChordEQAudioProcessorEditor()
{
}

void ChordEQAudioProcessorEditor::populateChordDropdown()
{
    chordSelector.clear (juce::dontSendNotification);

    const juce::StringArray noteNames {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };

    if (audioProcessor.operationMode.load() == 0)
    {
        // Populate 48 Single Chords
        const juce::StringArray chordTypes { "Major", "Minor", "Maj7", "Min7" };
        int itemId = 1;

        for (const auto& type : chordTypes)
        {
            chordSelector.addSectionHeading (type);
            for (const auto& note : noteNames)
                chordSelector.addItem (note + " " + type, itemId++);
        }

        chordSelector.setSelectedId (audioProcessor.selectedChordIndex.load() + 1,
                                     juce::dontSendNotification);
    }
    else
    {
        // Populate 24 Diatonic Scale Groups
        const juce::StringArray scaleTypes { "Major Scale", "Minor Scale" };
        int itemId = 1;

        for (const auto& scale : scaleTypes)
        {
            chordSelector.addSectionHeading (scale);
            for (const auto& note : noteNames)
                chordSelector.addItem (note + " " + scale, itemId++);
        }

        chordSelector.setSelectedId (audioProcessor.selectedGroupIndex.load() + 1,
                                     juce::dontSendNotification);
    }
}

void ChordEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1e24));

    g.setColour (juce::Colours::white);
    g.setFont (18.0f);
    g.drawFittedText ("Chord EQ", getLocalBounds().removeFromTop (44),
                      juce::Justification::centred, 1);
}

void ChordEQAudioProcessorEditor::resized()
{
    modeSelector.setBounds  (40, 50, getWidth() - 80, 32);
    chordSelector.setBounds (40, 94, getWidth() - 80, 32);
}
