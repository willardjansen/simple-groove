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
    const juce::Colour lengthFill { 0xffb07ad8 };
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

    // Lane ranges: timing -0.5 .. 0.5 steps, velocity 0 .. 2x, length 0.5 .. 2x.
    constexpr float maxTiming = 0.5f;
    constexpr float maxVelocity = 2.0f;
    constexpr float minLength = 0.5f, maxLength = 2.0f;

    bool sameTemplate (const GrooveTemplate& a, const GrooveTemplate& b)
    {
        if (a.numSteps != b.numSteps)
            return false;

        for (int i = 0; i < a.numSteps; ++i)
        {
            const auto& x = a.steps[(size_t) i];
            const auto& y = b.steps[(size_t) i];

            if (x.timing != y.timing || x.velocity != y.velocity || x.length != y.length)
                return false;
        }

        return true;
    }
}

//==============================================================================
void GrooveView::setGroove (const GrooveTemplate& t)
{
    // While drawing, the view's copy is the newest one.
    if (dragLane != Lane::none || sameTemplate (t, groove))
        return;

    groove = t;
    repaint();
}

void GrooveView::setCurrentStep (int step)
{
    if (step == currentStep)
        return;

    currentStep = step;
    repaint();
}

GrooveView::Layout GrooveView::getLayout() const
{
    auto area = getLocalBounds().toFloat().reduced (9.0f, 7.0f);

    Layout l;
    const auto h = area.getHeight() - 12.0f;
    l.timing = area.removeFromTop (h * 0.46f);
    area.removeFromTop (6.0f);
    l.velocity = area.removeFromTop (h * 0.30f);
    area.removeFromTop (6.0f);
    l.length = area;
    l.columnWidth = area.getWidth() / (float) juce::jmax (1, groove.numSteps);
    return l;
}

GrooveView::Lane GrooveView::laneAt (juce::Point<float> p) const
{
    const auto l = getLayout();

    if (p.y < l.velocity.getY() - 3.0f)   return Lane::timing;
    if (p.y < l.length.getY() - 3.0f)     return Lane::velocity;
    return Lane::length;
}

int GrooveView::stepAt (float x) const
{
    const auto l = getLayout();
    return juce::jlimit (0, groove.numSteps - 1, (int) std::floor ((x - l.timing.getX()) / l.columnWidth));
}

float GrooveView::valueAt (Lane lane, float y) const
{
    const auto l = getLayout();

    switch (lane)
    {
        case Lane::timing:
        {
            // Up is late. Snap to zero near the centre line, so on-grid is easy to hit.
            const auto v = juce::jlimit (-maxTiming, maxTiming,
                                         (l.timing.getCentreY() - y) / (l.timing.getHeight() * 0.5f) * maxTiming);
            return std::abs (v) < 0.015f ? 0.0f : v;
        }

        case Lane::velocity:
            return juce::jlimit (0.0f, maxVelocity, (l.velocity.getBottom() - y) / l.velocity.getHeight() * maxVelocity);

        case Lane::length:
            return juce::jlimit (minLength, maxLength,
                                 minLength + (l.length.getBottom() - y) / l.length.getHeight() * (maxLength - minLength));

        case Lane::none:
            break;
    }

    return 0.0f;
}

void GrooveView::setStep (Lane lane, int step, float value)
{
    auto& s = groove.steps[(size_t) step];

    switch (lane)
    {
        case Lane::timing:   s.timing = value; break;
        case Lane::velocity: s.velocity = value; break;
        case Lane::length:   s.length = value; break;
        case Lane::none:     break;
    }
}

void GrooveView::drawTo (juce::Point<float> p, bool reset)
{
    const auto step = stepAt (p.x);
    const auto value = reset ? (dragLane == Lane::timing ? 0.0f : 1.0f) : valueAt (dragLane, p.y);

    // A fast drag skips columns: fill the ones in between along a straight line.
    if (lastStep >= 0 && std::abs (step - lastStep) > 1)
    {
        const auto dir = step > lastStep ? 1 : -1;

        for (int i = lastStep + dir; i != step; i += dir)
            setStep (dragLane, i, juce::jmap ((float) (i - lastStep), 0.0f, (float) (step - lastStep), lastValue, value));
    }

    setStep (dragLane, step, value);
    lastStep = step;
    lastValue = value;
    repaint();

    if (onEdit)
        onEdit (groove);
}

void GrooveView::mouseDown (const juce::MouseEvent& e)
{
    if (onEditStart)
        groove = onEditStart();

    dragLane = laneAt (e.position);
    lastStep = -1;
    drawTo (e.position, e.mods.isAltDown());
}

void GrooveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLane != Lane::none)
        drawTo (e.position, e.mods.isAltDown());
}

void GrooveView::mouseUp (const juce::MouseEvent&)
{
    dragLane = Lane::none;
}

void GrooveView::paint (juce::Graphics& g)
{
    g.setColour (panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f);

    const auto l = getLayout();
    const auto n = juce::jmax (1, groove.numSteps);
    const auto centreY = l.timing.getCentreY();

    for (int i = 0; i < n; ++i)
    {
        const auto x = l.timing.getX() + (float) i * l.columnWidth;
        const auto& step = groove.steps[(size_t) i];

        if (i == currentStep)
        {
            g.setColour (playhead.withAlpha (0.18f));
            g.fillRect (x, l.timing.getY(), l.columnWidth, l.length.getBottom() - l.timing.getY());
        }

        if (i % 4 == 0)
        {
            g.setColour (background.withAlpha (0.7f));
            g.drawVerticalLine (juce::roundToInt (x), l.timing.getY(), l.length.getBottom());
        }

        const auto bar = juce::Rectangle<float> (x + 2.0f, 0.0f, juce::jmax (1.0f, l.columnWidth - 4.0f), 0.0f);

        // Timing: up is late, down is early.
        const auto offset = step.timing / maxTiming * l.timing.getHeight() * 0.5f;
        g.setColour (i == currentStep ? playhead : timingFill);
        g.fillRect (bar.withY (offset >= 0.0f ? centreY - offset : centreY).withHeight (juce::jmax (1.0f, std::abs (offset))));

        const auto v = step.velocity / maxVelocity * l.velocity.getHeight();
        g.setColour (velocityFill.withAlpha (0.85f));
        g.fillRect (bar.withY (l.velocity.getBottom() - v).withHeight (v));

        const auto len = (step.length - minLength) / (maxLength - minLength) * l.length.getHeight();
        g.setColour (lengthFill.withAlpha (0.85f));
        g.fillRect (bar.withY (l.length.getBottom() - len).withHeight (juce::jmax (1.0f, len)));
    }

    // Reference lines: on the grid, 1x velocity, 1x length.
    g.setColour (textDim.withAlpha (0.5f));
    g.drawHorizontalLine (juce::roundToInt (centreY), l.timing.getX(), l.timing.getRight());
    g.drawHorizontalLine (juce::roundToInt (l.velocity.getCentreY()), l.velocity.getX(), l.velocity.getRight());
    g.drawHorizontalLine (juce::roundToInt (l.length.getBottom() - (1.0f - minLength) / (maxLength - minLength) * l.length.getHeight()),
                          l.length.getX(), l.length.getRight());

    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("late", l.timing.withHeight (14.0f), juce::Justification::topRight);
    g.drawText ("early", l.timing.withTrimmedTop (l.timing.getHeight() - 14.0f), juce::Justification::bottomRight);
    g.drawText ("velocity", l.velocity.withHeight (14.0f), juce::Justification::topRight);
    g.drawText ("length", l.length.withHeight (14.0f), juce::Justification::topRight);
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

    setUpCaption (stepsLabel, "Steps");
    stepsLabel.setJustificationType (juce::Justification::centredRight);

    for (int i = 0; i < (int) std::size (stepChoices); ++i)
        stepsBox.addItem (juce::String (stepChoices[i]), i + 1);

    stepsBox.setTooltip ("How many grid steps the groove spans before it repeats. Changing it on a "
                         "factory groove makes a Custom copy.");
    stepsBox.onChange = [this] { stepsChosen(); };
    addAndMakeVisible (stepsBox);

    setUpCaption (linkLabel, "Link");
    linkLabel.setJustificationType (juce::Justification::centredRight);
    linkBox.addItemList (SimpleGrooveAudioProcessor::getLinkNames(), 1);
    linkBox.setTooltip ("Tracks on the same letter share one groove (Groove, Swing, Grid, Steps and "
                        "the Custom steps). Each still plays its own MIDI, with its own Timing, "
                        "Velocity and Length amounts. Joining a letter takes on that letter's groove.");
    addAndMakeVisible (linkBox);

    linkMembers.setColour (juce::Label::textColourId, textDim);
    addAndMakeVisible (linkMembers);

    resetButton.setTooltip ("Straightens the groove: on the grid, 1x velocity, 1x length.");
    resetButton.onClick = [this] { resetGroove(); };
    addAndMakeVisible (resetButton);

    lookaheadButton.setTooltip ("Lets the groove move notes earlier, not just later, by delaying the "
                                "track 60 ms and letting the host compensate. Turn off while "
                                "recording live.");
    addAndMakeVisible (lookaheadButton);

    view.setTooltip ("Drag to draw timing, velocity and length per step. Alt-drag resets. "
                     "Editing a factory groove makes a Custom copy.");
    view.onEditStart = [this]
    {
        processor.startCustomFromCurrent();
        return processor.getCustomTemplate();
    };
    view.onEdit = [this] (const GrooveTemplate& t)
    {
        processor.setCustomTemplate (t);
        processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
    };
    addAndMakeVisible (view);

    status.setColour (juce::Label::textColourId, textDim);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (status);

    grooveAttachment    = std::make_unique<ComboAttachment> (processor.apvts, "groove", grooveBox);
    gridAttachment      = std::make_unique<ComboAttachment> (processor.apvts, "grid", gridBox);
    lookaheadAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "lookahead", lookaheadButton);
    linkAttachment      = std::make_unique<ComboAttachment> (processor.apvts, "link", linkBox);

    setSize (780, 450);
    timerCallback();
    startTimerHz (30);
}

void SimpleGrooveAudioProcessorEditor::setUpCaption (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

void SimpleGrooveAudioProcessorEditor::stepsChosen()
{
    const auto index = stepsBox.getSelectedItemIndex();

    if (index < 0)
        return;

    const auto steps = stepChoices[index];

    if (steps == processor.currentTemplate().numSteps)
        return;

    processor.startCustomFromCurrent();
    processor.setCustomTemplate (GrooveTemplates::resized (processor.getCustomTemplate(), steps));
    processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
}

void SimpleGrooveAudioProcessorEditor::resetGroove()
{
    GrooveTemplate straight;
    straight.numSteps = processor.currentTemplate().numSteps;

    processor.startCustomFromCurrent();
    processor.setCustomTemplate (straight);
    processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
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

    auto header = area.removeFromTop (26);
    resetButton.setBounds (header.removeFromRight (70));
    header.removeFromRight (8);
    stepsBox.setBounds (header.removeFromRight (70));
    stepsLabel.setBounds (header.removeFromRight (60));
    header.removeFromRight (16);
    linkMembers.setBounds (header.removeFromRight (80));
    linkBox.setBounds (header.removeFromRight (64));
    linkLabel.setBounds (header.removeFromRight (40));
    area.removeFromTop (8);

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
    const auto groove = processor.currentTemplate();
    view.setGroove (groove);

    for (int i = 0; i < (int) std::size (stepChoices); ++i)
        if (stepChoices[i] == groove.numSteps)
            stepsBox.setSelectedItemIndex (i, juce::dontSendNotification);

    // Swing only does anything on the Swing grooves; the others have their timing built in.
    const auto swingApplies = grooveBox.getSelectedItemIndex() <= 1;
    knobs[0].setEnabled (swingApplies);
    knobLabels[0].setColour (juce::Label::textColourId, swingApplies ? juce::Colours::white : textDim.withAlpha (0.6f));
    knobLabels[0].setTooltip (swingApplies ? juce::String() : "Only used by the Swing grooves. This groove has its own timing.");

    // Counts instances in this process. In a host that runs each plug-in separately
    // (Bitwig, in some modes) this stays at 1, which is the clue that links can't work.
    const auto members = processor.getLinkMembers();
    linkMembers.setText (members == 0 ? juce::String()
                                      : members == 1 ? "1 track" : juce::String (members) + " tracks",
                         juce::dontSendNotification);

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
