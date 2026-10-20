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

#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

//==============================================================================
/** The template as three lanes you can draw in: timing offsets above and below a
    centre line, then velocity, then length. Values are the template's own; the
    amount knobs scale them when they play. The playhead's step is lit.

    Drag to draw, across steps if you like. Alt-drag resets what you pass over.
*/
class GrooveView final : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    /** Called on mouse-down, before the first edit. Returns the template to edit. */
    std::function<GrooveTemplate()> onEditStart;

    /** Called with the template after every change while drawing. */
    std::function<void (const GrooveTemplate&)> onEdit;

    void setGroove (const GrooveTemplate&);
    void setCurrentStep (int step);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    enum class Lane { none, timing, velocity, length };

    struct Layout
    {
        juce::Rectangle<float> timing, velocity, length;
        float columnWidth = 1.0f;
    };

    Layout getLayout() const;
    Lane laneAt (juce::Point<float>) const;
    int stepAt (float x) const;
    float valueAt (Lane, float y) const;
    void setStep (Lane, int step, float value);
    void drawTo (juce::Point<float>, bool reset);

    GrooveTemplate groove;
    int currentStep = -1;

    Lane dragLane = Lane::none;
    int lastStep = -1;
    float lastValue = 0.0f;
};

//==============================================================================
class SimpleGrooveAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                               private juce::Timer
{
public:
    explicit SimpleGrooveAudioProcessorEditor (SimpleGrooveAudioProcessor&);
    ~SimpleGrooveAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    static constexpr int numKnobs = 8;
    static constexpr int stepChoices[] = { 4, 8, 12, 16, 24, 32 };

    void timerCallback() override;
    void setUpCaption (juce::Label&, const juce::String& text);
    void stepsChosen();
    void resetGroove();

    SimpleGrooveAudioProcessor& processor;

    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<SliderAttachment>, numKnobs> knobAttachments;

    juce::Label grooveLabel, gridLabel, stepsLabel, linkLabel, linkMembers;
    juce::ComboBox grooveBox, gridBox, stepsBox, linkBox;
    juce::ToggleButton lookaheadButton { "Lookahead (60 ms)" };
    juce::TextButton resetButton { "Reset" };

    GrooveView view;
    juce::Label status;
    juce::TooltipWindow tooltips { this };

    std::unique_ptr<ComboAttachment> grooveAttachment, gridAttachment, linkAttachment;
    std::unique_ptr<ButtonAttachment> lookaheadAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleGrooveAudioProcessorEditor)
};
