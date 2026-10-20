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
/** The template as two lanes: timing offsets above and below a centre line, and
    velocity underneath, both with the amounts applied. The playhead's step is lit. */
class GrooveView final : public juce::Component
{
public:
    void setGroove (const GrooveTemplate&, float timingAmount, float velocityAmount);
    void setCurrentStep (int step);
    void paint (juce::Graphics&) override;

private:
    GrooveTemplate groove;
    float timingAmount = 1.0f;
    float velocityAmount = 1.0f;
    int currentStep = -1;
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

    void timerCallback() override;
    void setUpCaption (juce::Label&, const juce::String& text);

    SimpleGrooveAudioProcessor& processor;

    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<SliderAttachment>, numKnobs> knobAttachments;

    juce::Label grooveLabel, gridLabel;
    juce::ComboBox grooveBox, gridBox;
    juce::ToggleButton lookaheadButton { "Lookahead (60 ms)" };

    GrooveView view;
    juce::Label status;
    juce::TooltipWindow tooltips { this };

    std::unique_ptr<ComboAttachment> grooveAttachment, gridAttachment;
    std::unique_ptr<ButtonAttachment> lookaheadAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleGrooveAudioProcessorEditor)
};
