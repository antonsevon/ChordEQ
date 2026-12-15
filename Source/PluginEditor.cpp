#include <cmath>
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Center EQ Curve Display
EqCurveDisplay::EqCurveDisplay (ChordEQAudioProcessor& p)
    : audioProcessor (p)
{
    refreshCurve();
}

void EqCurveDisplay::refreshCurve()
{
    std::array<int, 7> latest {};
    for (size_t i = 0; i < 7; ++i)
        latest[i] = audioProcessor.activeNotes[i].load();

    if (latest != notes)
    {
        notes = latest;
        repaint();
    }
}

void EqCurveDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff141419));
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (juce::Colour (0xff2c2c36));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

    // Subtle octave grid lines (C4, C5, C6)
    const float minMidi = 57.0f; // A3
    const float maxMidi = 98.0f; // D7
    const float baselineY = bounds.getBottom() - 22.0f;
    const float peakMaxH  = bounds.getHeight() - 36.0f;

    for (int octaveC : { 60, 72, 84 })
    {
        const float normX = (static_cast<float> (octaveC) - minMidi) / (maxMidi - minMidi);
        const float x = bounds.getX() + normX * bounds.getWidth();

        g.setColour (juce::Colour (0xff23232c));
        g.drawVerticalLine (static_cast<int> (x), bounds.getY() + 6.0f, baselineY);

        g.setColour (juce::Colours::grey);
        g.setFont (10.0f);
        g.drawText ("C" + juce::String (octaveC / 12 - 1),
                    static_cast<int> (x) - 10, static_cast<int> (baselineY + 3.0f),
                    20, 14, juce::Justification::centred);
    }

    // Draw resonant EQ peak curve across the panel
    juce::Path curve;
    const int numPoints = static_cast<int> (bounds.getWidth());

    for (int px = 0; px <= numPoints; ++px)
    {
        const float normX = static_cast<float> (px) / static_cast<float> (numPoints);
        const float midiPos = minMidi + normX * (maxMidi - minMidi);

        float response = 0.0f;
        for (int note : notes)
        {
            const float dist = midiPos - static_cast<float> (note);
            // Lorentzian bell approximating a high-Q peak filter
            response += 1.0f / (1.0f + (dist * dist) * 2.2f);
        }

        response = juce::jmin (1.15f, response);
        const float x = bounds.getX() + static_cast<float> (px);
        const float y = baselineY - (response / 1.15f) * peakMaxH;

        if (px == 0)
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }

    g.setColour (juce::Colour (0xff5ce1e6));
    g.strokePath (curve, juce::PathStrokeType (1.8f));
}

//==============================================================================
// Right-side Stereo Peak-o-Meter
StereoPeakMeter::StereoPeakMeter (ChordEQAudioProcessor& p)
    : audioProcessor (p)
{
}

void StereoPeakMeter::refreshMeter()
{
    const float rawL = audioProcessor.peakLevelL.exchange (0.0f);
    const float rawR = audioProcessor.peakLevelR.exchange (0.0f);

    const float dbL = juce::Decibels::gainToDecibels (rawL, -48.0f);
    const float dbR = juce::Decibels::gainToDecibels (rawR, -48.0f);

    const float normL = juce::jlimit (0.0f, 1.0f, (dbL + 48.0f) / 51.0f); // -48 dB to +3 dB
    const float normR = juce::jlimit (0.0f, 1.0f, (dbR + 48.0f) / 51.0f);

    // Fast attack, smooth release decay
    displayLevelL = (normL > displayLevelL) ? normL : displayLevelL * 0.86f;
    displayLevelR = (normR > displayLevelR) ? normR : displayLevelR * 0.86f;

    repaint();
}

void StereoPeakMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff141419));
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (juce::Colour (0xff2c2c36));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

    auto inner = bounds.reduced (4.0f);
    const float gap = 3.0f;
    const float barW = (inner.getWidth() - gap) * 0.5f;

    const std::array<float, 2> levels {{ displayLevelL, displayLevelR }};

    juce::ColourGradient meterGradient (
        juce::Colour (0xff4cd964), 0.0f, inner.getBottom(),
        juce::Colour (0xffff3b30), 0.0f, inner.getY(), false);
    meterGradient.addColour (0.78, juce::Colour (0xffffcc00));

    for (size_t ch = 0; ch < 2; ++ch)
    {
        const float x = inner.getX() + static_cast<float> (ch) * (barW + gap);
        juce::Rectangle<float> trackRect (x, inner.getY(), barW, inner.getHeight());

        g.setColour (juce::Colour (0xff1f1f26));
        g.fillRect (trackRect);

        const float fillH = inner.getHeight() * levels[ch];
        if (fillH > 0.5f)
        {
            g.setGradientFill (meterGradient);
            g.fillRect (x, inner.getBottom() - fillH, barW, fillH);
        }
    }
}

//==============================================================================
// Bottom 3-Octave Visual Keyboard (C4 = 60 to B6 = 95)
ChordKeyboardComponent::ChordKeyboardComponent (ChordEQAudioProcessor& p)
    : audioProcessor (p)
{
    refreshNotes();
}

void ChordKeyboardComponent::refreshNotes()
{
    std::array<int, 7> latest {};
    for (size_t i = 0; i < 7; ++i)
        latest[i] = audioProcessor.activeNotes[i].load();

    if (latest != highlightedNotes)
    {
        highlightedNotes = latest;
        repaint();
    }
}

bool ChordKeyboardComponent::isMidiNoteActive (int midiNote) const
{
    for (int n : highlightedNotes)
        if (n == midiNote)
            return true;
    return false;
}

void ChordKeyboardComponent::paint (juce::Graphics& g)
{
    // 21 white keys across 3 octaves (C4..B6)
    const std::array<int, 21> whiteMidiNotes {{
        60, 62, 64, 65, 67, 69, 71,
        72, 74, 76, 77, 79, 81, 83,
        84, 86, 88, 89, 91, 93, 95
    }};

    const float whiteW = static_cast<float> (getWidth()) / 21.0f;
    const float totalH = static_cast<float> (getHeight());

    for (int w = 0; w < 21; ++w)
    {
        const int midiNote = whiteMidiNotes[static_cast<size_t> (w)];
        const bool active = isMidiNoteActive (midiNote);

        juce::Rectangle<float> keyRect (w * whiteW, 0.0f, whiteW, totalH);
        g.setColour (active ? juce::Colour (0xff5ce1e6) : juce::Colour (0xfff0f0f4));
        g.fillRect (keyRect);

        g.setColour (juce::Colour (0xff23232a));
        g.drawRect (keyRect, 1.0f);

        if (midiNote % 12 == 0)
        {
            g.setColour (active ? juce::Colours::black : juce::Colours::darkgrey);
            g.setFont (9.5f);
            g.drawFittedText ("C" + juce::String (midiNote / 12 - 1),
                              keyRect.toNearestInt().removeFromBottom (14),
                              juce::Justification::centred, 1);
        }
    }

    // 15 black keys across 3 octaves
    const std::array<int, 15> blackAfterWhiteIndex {{
        0, 1, 3, 4, 5,
        7, 8, 10, 11, 12,
        14, 15, 17, 18, 19
    }};
    const std::array<int, 15> blackMidiNotes {{
        61, 63, 66, 68, 70,
        73, 75, 78, 80, 82,
        85, 87, 90, 92, 94
    }};

    const float blackW = whiteW * 0.64f;
    const float blackH = totalH * 0.60f;

    for (size_t b = 0; b < 15; ++b)
    {
        const int w = blackAfterWhiteIndex[b];
        const int midiNote = blackMidiNotes[b];
        const bool active = isMidiNoteActive (midiNote);

        const float x = (static_cast<float> (w) + 1.0f) * whiteW - (blackW * 0.5f);
        juce::Rectangle<float> blackRect (x, 0.0f, blackW, blackH);

        g.setColour (active ? juce::Colour (0xff24b8c2) : juce::Colour (0xff16161b));
        g.fillRect (blackRect);

        g.setColour (active ? juce::Colours::white : juce::Colour (0xff0c0c0f));
        g.drawRect (blackRect, 1.0f);
    }
}

//==============================================================================
ChordEQAudioProcessorEditor::ChordEQAudioProcessorEditor (ChordEQAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      eqCurveDisplay (p),
      peakMeter (p),
      keyboardDisplay (p)
{
    // 1. Root Note Chooser + < > buttons
    rootSelector.addItemList (juce::StringArray {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    }, 1);
    rootSelector.setSelectedId (audioProcessor.selectedRoot.load() + 1,
                                juce::dontSendNotification);
    rootSelector.onChange = [this]
    {
        audioProcessor.selectedRoot.store (rootSelector.getSelectedId() - 1);
    };

    prevRootButton.onClick = [this] { shiftRoot (-1); };
    nextRootButton.onClick = [this] { shiftRoot (+1); };

    // 2. Scale / Chord Quality Chooser
    scaleSelector.addItemList (juce::StringArray {
        "Maj", "Min", "Dom", "Maj Pen", "Min Pen", "Dim"
    }, 1);
    scaleSelector.setSelectedId (audioProcessor.selectedScale.load() + 1,
                                 juce::dontSendNotification);
    scaleSelector.onChange = [this]
    {
        audioProcessor.selectedScale.store (scaleSelector.getSelectedId() - 1);
    };

    // 3. Extension Chooser (Basic, 7th, 9th, 11th)
    extensionSelector.addItemList (juce::StringArray {
        "Basic", "7th", "9th", "11th"
    }, 1);
    extensionSelector.setSelectedId (audioProcessor.selectedExtension.load() + 1,
                                     juce::dontSendNotification);
    extensionSelector.onChange = [this]
    {
        audioProcessor.selectedExtension.store (extensionSelector.getSelectedId() - 1);
    };

    // 4. Gain Knob (0.0 dB default)
    gainKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gainKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    gainKnob.setRange (-24.0, 12.0, 0.1);
    gainKnob.setTextValueSuffix (" dB");
    gainKnob.setValue (audioProcessor.outputGain.load(), juce::dontSendNotification);
    gainKnob.onValueChange = [this]
    {
        audioProcessor.outputGain.store (static_cast<float> (gainKnob.getValue()));
    };

    addAndMakeVisible (rootSelector);
    addAndMakeVisible (prevRootButton);
    addAndMakeVisible (nextRootButton);
    addAndMakeVisible (scaleSelector);
    addAndMakeVisible (extensionSelector);
    addAndMakeVisible (eqCurveDisplay);
    addAndMakeVisible (gainKnob);
    addAndMakeVisible (peakMeter);
    addAndMakeVisible (keyboardDisplay);

    startTimerHz (30);
    setSize (460, 295);
}

ChordEQAudioProcessorEditor::~ChordEQAudioProcessorEditor()
{
    stopTimer();
}

void ChordEQAudioProcessorEditor::shiftRoot (int delta)
{
    const int current = audioProcessor.selectedRoot.load();
    const int wrapped = (current + delta + 12) % 12;
    audioProcessor.selectedRoot.store (wrapped);
    rootSelector.setSelectedId (wrapped + 1, juce::dontSendNotification);
}

void ChordEQAudioProcessorEditor::timerCallback()
{
    eqCurveDisplay.refreshCurve();
    keyboardDisplay.refreshNotes();
    peakMeter.refreshMeter();
}

void ChordEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1e24));
}

void ChordEQAudioProcessorEditor::resized()
{
    // Left column: Root (+ < >), Scale/Quality, Extension
    rootSelector.setBounds      (16,  16, 86, 28);
    prevRootButton.setBounds    (106, 16, 26, 28);
    nextRootButton.setBounds    (136, 16, 26, 28);
    scaleSelector.setBounds     (16,  52, 146, 28);
    extensionSelector.setBounds (16,  88, 146, 28);

    // Center column: Live EQ Peak Curve
    eqCurveDisplay.setBounds    (174, 16, 174, 158);

    // Right column: Gain Knob + Stereo Peak-o-meter
    gainKnob.setBounds          (358, 12, 86, 82);
    peakMeter.setBounds         (385, 100, 32, 74);

    // Bottom: 3-Octave Keyboard
    keyboardDisplay.setBounds   (16, 188, getWidth() - 32, 92);
}
