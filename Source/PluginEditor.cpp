#include <algorithm>
#include <cmath>
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Reactive Parametric EQ 2-style Analyzer
EqCurveDisplay::EqCurveDisplay (ChordEQAudioProcessor& p)
    : audioProcessor (p)
{
    cachedSampleRate = audioProcessor.currentSampleRateAtomic.load();
    cachedPeakGain = audioProcessor.peakGainDb.load();
    rebuildFilterCoefficients();
}

float EqCurveDisplay::freqToNormX (float freqHz)
{
    constexpr float minFreq = 20.0f;
    constexpr float maxFreq = 20000.0f;
    const float clamped = juce::jlimit (minFreq, maxFreq, freqHz);
    return std::log (clamped / minFreq) / std::log (maxFreq / minFreq);
}

float EqCurveDisplay::normXToFreq (float normX)
{
    constexpr float minFreq = 20.0f;
    constexpr float maxFreq = 20000.0f;
    const float clamped = juce::jlimit (0.0f, 1.0f, normX);
    return minFreq * std::pow (maxFreq / minFreq, clamped);
}

float EqCurveDisplay::dbToY (float db, const juce::Rectangle<float>& plotArea)
{
    constexpr float minDb = -18.0f;
    constexpr float maxDb = 24.0f;
    const float norm = (juce::jlimit (minDb, maxDb, db) - minDb) / (maxDb - minDb);
    return plotArea.getBottom() - norm * plotArea.getHeight();
}

void EqCurveDisplay::rebuildFilterCoefficients()
{
    const float qFactor = 40.0f;
    const float gainFactor = juce::Decibels::decibelsToGain (cachedPeakGain);

    for (size_t i = 0; i < 7; ++i)
    {
        const float freqHz = static_cast<float> (
            juce::MidiMessage::getMidiNoteInHertz (notes[i]));
        displayCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
            cachedSampleRate, freqHz, qFactor, gainFactor);
    }
}

void EqCurveDisplay::processNextFFTBlock()
{
    if (! audioProcessor.nextFFTBlockReady.load())
        return;

    // Window the incoming 2048 audio samples and compute the frequency spectrum
    window.multiplyWithWindowingTable (audioProcessor.fftData.data(),
                                       ChordEQAudioProcessor::fftSize);
    forwardFFT.performFrequencyOnlyForwardTransform (audioProcessor.fftData.data());

    const double sr = cachedSampleRate;
    constexpr int fftSize = ChordEQAudioProcessor::fftSize;

    for (int i = 0; i < numScopePoints; ++i)
    {
        const float normX = static_cast<float> (i) / static_cast<float> (numScopePoints - 1);
        const float freq  = normXToFreq (normX);

        const float binFloat = freq * static_cast<float> (fftSize) / static_cast<float> (sr);
        const int bin = juce::jlimit (1, fftSize / 2 - 1, static_cast<int> (binFloat));

        const float mag = audioProcessor.fftData[static_cast<size_t> (bin)]
                          / static_cast<float> (fftSize);
        const float db = juce::Decibels::gainToDecibels (mag, -90.0f);
        const float level = juce::jlimit (0.0f, 1.0f, (db + 84.0f) / 78.0f);

        // Instant upward response, smooth decay tail
        scopeData[static_cast<size_t> (i)] = (level > scopeData[static_cast<size_t> (i)])
                                                 ? level
                                                 : scopeData[static_cast<size_t> (i)] * 0.82f;
    }

    audioProcessor.nextFFTBlockReady.store (false);
}

void EqCurveDisplay::refreshDisplay()
{
    bool needsRepaint = false;

    const double sr = audioProcessor.currentSampleRateAtomic.load();
    const float peakDb = audioProcessor.peakGainDb.load();
    
    std::array<int, 7> latest {};
    for (size_t i = 0; i < 7; ++i)
        latest[i] = audioProcessor.activeNotes[i].load();

    if (latest != notes || std::abs (sr - cachedSampleRate) > 1.0 || peakDb != cachedPeakGain)
    {
        notes = latest;
        cachedSampleRate = sr;
        cachedPeakGain = peakDb;
        rebuildFilterCoefficients();
        needsRepaint = true;
    }

    if (audioProcessor.nextFFTBlockReady.load())
    {
        processNextFFTBlock();
        needsRepaint = true;
    }
    else
    {
        // Continue smooth decay even when audio pauses
        for (float& v : scopeData)
        {
            if (v > 0.002f)
            {
                v *= 0.85f;
                needsRepaint = true;
            }
        }
    }

    if (needsRepaint)
        repaint();
}

void EqCurveDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff141419));
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (juce::Colour (0xff2c2c36));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

    auto plot = bounds.reduced (8.0f, 18.0f);

    // Horizontal dB grid lines (+18, +12, +6, 0, -6, -12, -18 dB)
    for (float db : { 18.0f, 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -18.0f })
    {
        const float y = dbToY (db, plot);
        g.setColour (db == 0.0f ? juce::Colour (0xff353542) : juce::Colour (0xff1e1e26));
        g.drawHorizontalLine (static_cast<int> (y), plot.getX(), plot.getRight());
    }

    // Vertical frequency grid & octave markers (100Hz, C4, C5, C6, 2k, 10k)
    g.setFont (9.5f);
    for (float freq : { 100.0f, 1000.0f, 10000.0f })
    {
        const float x = plot.getX() + freqToNormX (freq) * plot.getWidth();
        g.setColour (juce::Colour (0xff1e1e26));
        g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());

        g.setColour (juce::Colour (0xff6b6b7b));
        const juce::String label = (freq >= 1000.0f)
                                       ? juce::String (static_cast<int> (freq / 1000.0f)) + "k"
                                       : juce::String (static_cast<int> (freq));
        g.drawText (label, static_cast<int> (x) - 14, static_cast<int> (plot.getBottom() + 2.0f),
                    28, 12, juce::Justification::centred);
    }

    for (int octaveC : { 60, 72, 84 })
    {
        const float freq = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (octaveC));
        const float x = plot.getX() + freqToNormX (freq) * plot.getWidth();

        g.setColour (juce::Colour (0xff272732));
        g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());

        g.setColour (juce::Colour (0xff8c8c9e));
        g.drawText ("C" + juce::String (octaveC / 12 - 1),
                    static_cast<int> (x) - 10, static_cast<int> (plot.getY() - 13.0f),
                    20, 12, juce::Justification::centred);
    }

    // Real-time Audio Waves (Parametric EQ 2-style vertical heat bars + filled wave)
    juce::Path spectrumFill;
    juce::Path spectrumLine;
    const float colW = plot.getWidth() / static_cast<float> (numScopePoints);

    for (int i = 0; i < numScopePoints; ++i)
    {
        const float normX = static_cast<float> (i) / static_cast<float> (numScopePoints - 1);
        const float x = plot.getX() + normX * plot.getWidth();
        const float level = scopeData[static_cast<size_t> (i)];
        const float y = plot.getBottom() - level * plot.getHeight();

        if (level > 0.02f)
        {
            // Vertical heat-glow column behind the EQ curve
            g.setColour (juce::Colour (0xff5ce1e6).withAlpha (level * 0.22f));
            g.fillRect (x - colW * 0.5f, plot.getY(), colW + 0.5f, plot.getHeight());
        }

        if (i == 0)
        {
            spectrumFill.startNewSubPath (x, plot.getBottom());
            spectrumFill.lineTo (x, y);
            spectrumLine.startNewSubPath (x, y);
        }
        else
        {
            spectrumFill.lineTo (x, y);
            spectrumLine.lineTo (x, y);
        }
    }

    spectrumFill.lineTo (plot.getRight(), plot.getBottom());
    spectrumFill.closeSubPath();

    g.setColour (juce::Colour (0xff5ce1e6).withAlpha (0.16f));
    g.fillPath (spectrumFill);

    g.setColour (juce::Colour (0xff5ce1e6).withAlpha (0.55f));
    g.strokePath (spectrumLine, juce::PathStrokeType (1.1f));

    // Combined Biquad EQ Frequency Response Curve
    juce::Path eqCurve;
    const int numCurveSteps = static_cast<int> (plot.getWidth());

    for (int px = 0; px <= numCurveSteps; ++px)
    {
        const float normX = static_cast<float> (px) / static_cast<float> (numCurveSteps);
        const float freq  = normXToFreq (normX);

        double totalMagnitude = 1.0;
        for (size_t i = 0; i < 7; ++i)
        {
            if (displayCoeffs[i] != nullptr)
                totalMagnitude *= displayCoeffs[i]->getMagnitudeForFrequency (freq, cachedSampleRate);
        }

        const float totalDb = static_cast<float> (
            juce::Decibels::gainToDecibels (totalMagnitude, -18.0));
        const float x = plot.getX() + static_cast<float> (px);
        const float y = dbToY (totalDb, plot);

        if (px == 0)
            eqCurve.startNewSubPath (x, y);
        else
            eqCurve.lineTo (x, y);
    }

    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.strokePath (eqCurve, juce::PathStrokeType (1.8f));

    // Seven Numbered Band Nodes (1..7) matching Fruity Parametric EQ 2's palette
    const std::array<juce::uint32, 7> bandColors {{
        0xffa855f7, // 1: Purple
        0xffec4899, // 2: Pink
        0xfff97316, // 3: Orange
        0xffeab308, // 4: Yellow
        0xff22c55e, // 5: Green
        0xff06b6d4, // 6: Cyan
        0xff3b82f6  // 7: Blue
    }};

    const float zeroDbY = dbToY (0.0f, plot);
    g.setFont (9.0f);

    for (size_t i = 0; i < 7; ++i)
    {
        const float freqHz = static_cast<float> (
            juce::MidiMessage::getMidiNoteInHertz (notes[i]));
        const float bx = plot.getX() + freqToNormX (freqHz) * plot.getWidth();
        const float by = dbToY (cachedPeakGain, plot);

        const juce::Colour bandCol (bandColors[i]);

        // Subtle vertical stem from 0 dB line up to the band node
        g.setColour (bandCol.withAlpha (0.35f));
        g.drawVerticalLine (static_cast<int> (bx), by, zeroDbY);

        // Node circle + band index number
        const float radius = 6.5f;
        juce::Rectangle<float> nodeRect (bx - radius, by - radius, radius * 2.0f, radius * 2.0f);

        g.setColour (bandCol);
        g.fillEllipse (nodeRect);

        g.setColour (juce::Colours::white);
        g.drawEllipse (nodeRect, 1.0f);
        g.drawText (juce::String (static_cast<int> (i + 1)),
                    nodeRect.toNearestInt(), juce::Justification::centred);
    }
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

    const float normL = juce::jlimit (0.0f, 1.0f, (dbL + 48.0f) / 51.0f);
    const float normR = juce::jlimit (0.0f, 1.0f, (dbR + 48.0f) / 51.0f);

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
    // Root Note Chooser + < > buttons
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

    // Scale / Chord Quality Chooser
    scaleSelector.addItemList (juce::StringArray {
        "Maj", "Min", "Dom", "Maj Pen", "Min Pen", "Dim"
    }, 1);
    scaleSelector.setSelectedId (audioProcessor.selectedScale.load() + 1,
                                 juce::dontSendNotification);
    scaleSelector.onChange = [this]
    {
        audioProcessor.selectedScale.store (scaleSelector.getSelectedId() - 1);
    };

    // Extension Chooser (Basic, 7th, 9th, 11th)
    extensionSelector.addItemList (juce::StringArray {
        "Basic", "7th", "9th", "11th"
    }, 1);
    extensionSelector.setSelectedId (audioProcessor.selectedExtension.load() + 1,
                                     juce::dontSendNotification);
    extensionSelector.onChange = [this]
    {
        audioProcessor.selectedExtension.store (extensionSelector.getSelectedId() - 1);
    };

    // Gain Knob (showing 0.0 dB (actually -12.0dB) default)
    gainKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gainKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    gainKnob.setRange (-24.0, 24.0, 0.1);
    gainKnob.setDoubleClickReturnValue(true, 0.0);
    gainKnob.setTextValueSuffix (" dB");
    gainKnob.setValue (audioProcessor.outputGain.load(), juce::dontSendNotification);
    gainKnob.onValueChange = [this]
    {
        audioProcessor.outputGain.store (static_cast<float> (gainKnob.getValue()));
    };
    
    // Peak knob
    peakKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    peakKnob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
    peakKnob.setRange (0.0, 24.0, 0.1);
    peakKnob.setDoubleClickReturnValue(true, 18.0);
    peakKnob.setTextValueSuffix (" dB");
    peakKnob.setValue (audioProcessor.peakGainDb.load(), juce::dontSendNotification);
    peakKnob.onValueChange = [this]
    {
        audioProcessor.peakGainDb.store (static_cast<float> (peakKnob.getValue()));
    };
    
    peakLabel.setText("Peak Heigth", juce::dontSendNotification);
    peakLabel.setJustificationType(juce::Justification::centred);
    

    addAndMakeVisible (rootSelector);
    addAndMakeVisible (prevRootButton);
    addAndMakeVisible (nextRootButton);
    addAndMakeVisible (scaleSelector);
    addAndMakeVisible (extensionSelector);
    addAndMakeVisible (eqCurveDisplay);
    addAndMakeVisible (gainKnob);
    addAndMakeVisible (peakMeter);
    addAndMakeVisible (keyboardDisplay);
    addAndMakeVisible (peakKnob);
    addAndMakeVisible (peakLabel);

    startTimerHz (30);
    setSize (540, 325);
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
    eqCurveDisplay.refreshDisplay();
    keyboardDisplay.refreshNotes();
    peakMeter.refreshMeter();
}

void ChordEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e1e24));
}

void ChordEQAudioProcessorEditor::resized()
{
    // Left column: Root (+ < >), Scale/Quality, Extension, Peak Knob
    rootSelector.setBounds      (16,  16, 86, 28);
    prevRootButton.setBounds    (106, 16, 26, 28);
    nextRootButton.setBounds    (136, 16, 26, 28);
    scaleSelector.setBounds     (16,  52, 146, 28);
    extensionSelector.setBounds (16,  88, 146, 28);
    
    peakKnob.setBounds          (46, 138, 86, 72);
    peakLabel.setBounds         (16, 122, 146, 16);

    // Center column: Reactive Parametric EQ 2-style Analyzer
    eqCurveDisplay.setBounds    (174, 16, 254, 188);

    // Right column: Gain Knob + Stereo Peak-o-meter
    gainKnob.setBounds          (438, 12, 86, 82);
    peakMeter.setBounds         (465, 102, 32, 102);
    

    // Bottom: 3-Octave Keyboard
    keyboardDisplay.setBounds   (16, 218, getWidth() - 32, 92);
}
