/*
    Simple Groove -- real-time swing and groove templates for MIDI.
    Copyright (C) 2026 Willard Jansen

    This program is free software: you can redistribute it and/or modify it under the
    terms of the GNU Affero General Public License as published by the Free Software
    Foundation, either version 3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
    PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License along with
    this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "PluginEditor.h"

namespace
{
    const juce::Colour background { 0xff1e2226 };
    const juce::Colour panel      { 0xff2a3036 };
    const juce::Colour timingFill { 0xff5aa0d8 };
    const juce::Colour velocityFill { 0xff5aa86e };
    const juce::Colour playhead   { 0xffe8b04a };
    const juce::Colour textDim    { 0xff9aa4ad };

    struct KnobSpec
    {
        const char* id;
        const char* name;
        const char* suffix;
        const char* tooltip;
    };

    const KnobSpec knobSpecs[] = {
        { "swing",    "Swing",     "%",   "Where the second step of each pair falls, for the Swing grooves. 50% is straight, 66.7% a triplet feel." },
        { "timing",   "Timing",    "%",   "How much of the groove's timing to apply. Past 100% exaggerates it." },
        { "velocity", "Velocity",  "%",   "How much of the groove's accents to apply." },
        { "length",   "Length",    "%",   "How much of the groove's note-length changes to apply." },
        { "quantize", "Quantize",  "%",   "Pulls notes onto the grid before the groove is applied." },
        { "window",   "Window",    "%",   "Notes further than this from a grid step (as a share of a step) pass through untouched." },
        { "humanize", "Rnd time",  " ms", "Random timing, plus or minus." },
        { "humanvel", "Rnd vel",   "",    "Random velocity, plus or minus." },
    };
}

//==============================================================================
void GrooveView::setGroove (const GrooveTemplate& t, float timing, float velocity)
{
    groove = t;
    timingAmount = timing;
    velocityAmount = velocity;
    repaint();
}

void GrooveView::setCurrentStep (int step)
{
    if (step == currentStep)
        return;

    currentStep = step;
    repaint();
}

void GrooveView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (panel);
    g.fillRoundedRectangle (area, 4.0f);

    area = area.reduced (8.0f, 6.0f);
    auto timingLane = area.removeFromTop (area.getHeight() * 0.6f);
    area.removeFromTop (6.0f);
    auto velocityLane = area;

    const auto n = juce::jmax (1, groove.numSteps);
    const auto columnWidth = timingLane.getWidth() / (float) n;
    const auto centreY = timingLane.getCentreY();

    // Full scale is the largest offset Timing can reach (half a step at 130%).
    const auto timingScale = timingLane.getHeight() * 0.5f / 0.65f;

    for (int i = 0; i < n; ++i)
    {
        const auto x = timingLane.getX() + (float) i * columnWidth;
        const auto& step = groove.steps[(size_t) i];

        if (i == currentStep)
        {
            g.setColour (playhead.withAlpha (0.18f));
            g.fillRect (x, timingLane.getY(), columnWidth, velocityLane.getBottom() - timingLane.getY());
        }

        if (i % 4 == 0)
        {
            g.setColour (background.withAlpha (0.7f));
            g.drawVerticalLine (juce::roundToInt (x), timingLane.getY(), velocityLane.getBottom());
        }

        const auto bar = juce::Rectangle<float> (x + 2.0f, 0.0f, juce::jmax (1.0f, columnWidth - 4.0f), 0.0f);

        // Timing: up is late, down is early.
        const auto offset = step.timing * timingAmount * timingScale;
        g.setColour (i == currentStep ? playhead : timingFill);
        g.fillRect (bar.withY (offset >= 0.0f ? centreY - offset : centreY).withHeight (juce::jmax (1.0f, std::abs (offset))));

        // Velocity, out of 2x.
        const auto v = juce::jlimit (0.0f, 2.0f, 1.0f + velocityAmount * (step.velocity - 1.0f));
        const auto h = velocityLane.getHeight() * v * 0.5f;
        g.setColour (velocityFill.withAlpha (0.85f));
        g.fillRect (bar.withY (velocityLane.getBottom() - h).withHeight (h));
    }

    g.setColour (textDim.withAlpha (0.5f));
    g.drawHorizontalLine (juce::roundToInt (centreY), timingLane.getX(), timingLane.getRight());
    g.drawHorizontalLine (juce::roundToInt (velocityLane.getCentreY()), velocityLane.getX(), velocityLane.getRight());

    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("late", timingLane.withHeight (14.0f), juce::Justification::topRight);
    g.drawText ("early", timingLane.withTrimmedTop (timingLane.getHeight() - 14.0f), juce::Justification::bottomRight);
}

//==============================================================================
SimpleGrooveAudioProcessorEditor::SimpleGrooveAudioProcessorEditor (SimpleGrooveAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    for (int i = 0; i < numKnobs; ++i)
    {
        const auto& spec = knobSpecs[i];
        auto& knob = knobs[(size_t) i];

        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
        knob.setColour (juce::Slider::rotarySliderFillColourId, velocityFill);
        knob.setTooltip (spec.tooltip);
        addAndMakeVisible (knob);

        auto& label = knobLabels[(size_t) i];
        label.setText (spec.name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (label);

        knobAttachments[(size_t) i] = std::make_unique<SliderAttachment> (processor.apvts, spec.id, knob);
        knob.setTextValueSuffix (spec.suffix);
    }

    setUpCaption (grooveLabel, "Groove");
    grooveBox.addItemList (GrooveTemplates::getNames(), 1);
    addAndMakeVisible (grooveBox);

    setUpCaption (gridLabel, "Grid");
    gridBox.addItemList (SimpleGrooveAudioProcessor::getGridNames(), 1);
    addAndMakeVisible (gridBox);

    lookaheadButton.setTooltip ("Lets the groove move notes earlier, not just later, by delaying the "
                                "track 60 ms and letting the host compensate. Turn off while "
                                "recording live.");
    addAndMakeVisible (lookaheadButton);

    addAndMakeVisible (view);

    status.setColour (juce::Label::textColourId, textDim);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (status);

    grooveAttachment    = std::make_unique<ComboAttachment> (processor.apvts, "groove", grooveBox);
    gridAttachment      = std::make_unique<ComboAttachment> (processor.apvts, "grid", gridBox);
    lookaheadAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "lookahead", lookaheadButton);

    setSize (780, 390);
    timerCallback();
    startTimerHz (30);
}

void SimpleGrooveAudioProcessorEditor::setUpCaption (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

void SimpleGrooveAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Simple Groove", 16, 10, 300, 24, juce::Justification::centredLeft);
}

void SimpleGrooveAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (30);

    status.setBounds (area.removeFromBottom (22));
    area.removeFromBottom (6);

    auto controls = area.removeFromBottom (130);
    area.removeFromBottom (10);
    view.setBounds (area);

    auto left = controls.removeFromLeft (170);
    grooveLabel.setBounds (left.removeFromTop (20));
    grooveBox.setBounds (left.removeFromTop (26));
    left.removeFromTop (6);
    gridLabel.setBounds (left.removeFromTop (20));
    gridBox.setBounds (left.removeFromTop (26));
    left.removeFromTop (6);
    lookaheadButton.setBounds (left.removeFromTop (26));

    controls.removeFromLeft (8);
    const auto columnWidth = controls.getWidth() / numKnobs;

    for (int i = 0; i < numKnobs; ++i)
    {
        auto column = controls.removeFromLeft (columnWidth);
        knobLabels[(size_t) i].setBounds (column.removeFromTop (20));
        knobs[(size_t) i].setBounds (column);
    }
}

void SimpleGrooveAudioProcessorEditor::timerCallback()
{
    view.setGroove (processor.currentTemplate(),
                    (float) knobs[1].getValue() / 100.0f,
                    (float) knobs[2].getValue() / 100.0f);

    // Swing only does anything on the Swing grooves; the others have their timing built in.
    const auto swingApplies = grooveBox.getSelectedItemIndex() <= 1;
    knobs[0].setEnabled (swingApplies);
    knobLabels[0].setColour (juce::Label::textColourId, swingApplies ? juce::Colours::white : textDim.withAlpha (0.6f));
    knobLabels[0].setTooltip (swingApplies ? juce::String() : "Only used by the Swing grooves. This groove has its own timing.");

    const auto s = processor.getStatus();
    view.setCurrentStep (s.currentStep);

    juce::String text;

    if (! s.playing)
        text = "Stopped: notes pass straight through.";
    else if (s.lookahead)
        text = "Lookahead: grooving against a 60 ms head start.";
    else if (s.baseDelayMs > 0.05)
        text = "No lookahead: the part plays " + juce::String (s.baseDelayMs, 1)
               + " ms late so early steps can be pulled forward. Turn Lookahead on to fix.";
    else
        text = "Grooving, no added delay.";

    if (s.clampedCount > 0)
        text << "  " << s.clampedCount << " note(s) wanted more than 60 ms early and were clamped.";

    status.setText (text, juce::dontSendNotification);
}
