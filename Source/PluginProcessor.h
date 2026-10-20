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

#include "GrooveEngine.h"
#include "GrooveLink.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

//==============================================================================
/** Applies a swing or groove template to incoming MIDI in real time, like Ableton's
    Groove Pool but live and automatable.

    With Lookahead on, the plugin reports a fixed latency so it can move notes earlier
    as well as later. Everything that isn't a note is delayed by the same base amount so
    it stays in step.

    Instances set to the same Link group share one groove (Groove, Swing, Grid and the
    Custom template), so every track can play its own MIDI in the same feel. The
    amounts stay per track.
*/
class SimpleGrooveAudioProcessor final : public juce::AudioProcessor,
                                         private juce::AsyncUpdater,
                                         private juce::Timer
{
public:
    static constexpr double lookaheadMs = 60.0;

    static juce::StringArray getGridNames();
    static double quartersForGrid (int gridIndex) noexcept;
    static juce::StringArray getLinkNames();

    //==============================================================================
    SimpleGrooveAudioProcessor();
    ~SimpleGrooveAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    bool isBusesLayoutSupported (const BusesLayout&) const override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                            { return true; }

    const juce::String getName() const override                { return JucePlugin_Name; }

    bool acceptsMidi() const override                          { return true; }
    bool producesMidi() const override                         { return true; }

    // VST3 has no MIDI-effect plug-in category, so this ships as an Instrument that
    // emits MIDI and outputs silence — the only shape hosts reliably route notes into.
    bool isMidiEffect() const override                         { return false; }
    double getTailLengthSeconds() const override               { return 0.0; }

    int getNumPrograms() override                              { return 1; }
    int getCurrentProgram() override                           { return 0; }
    void setCurrentProgram (int) override                      {}
    const juce::String getProgramName (int) override           { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    /** The template the current Groove and Swing settings make. Message thread. */
    GrooveTemplate currentTemplate() const;

    /** The user's own template, played when Groove is Custom. Message thread; the
        audio thread picks changes up at its next block. */
    GrooveTemplate getCustomTemplate() const;
    void setCustomTemplate (const GrooveTemplate&);

    /** Makes the template on screen the Custom one and selects it, so it can be
        edited. Does nothing if Custom is already selected. */
    void startCustomFromCurrent();

    /** Brings this instance and its Link group into step: adopts the group's groove if
        another instance changed it, otherwise publishes its own. Runs from a timer on
        the message thread; public so tests can drive it. */
    void syncLink();

    /** How many instances in this process share this one's Link group, itself
        included; 0 when Link is off. Message thread. */
    int getLinkMembers() const;

    /** What the engine is doing, for the editor. */
    struct Status
    {
        bool playing = false;
        int currentStep = -1;
        double baseDelayMs = 0.0;
        bool lookahead = false;
        int clampedCount = 0;
    };

    Status getStatus() const noexcept;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void handleAsyncUpdate() override;
    void timerCallback() override  { syncLink(); }
    void leaveLinkGroup();
    void setParameterFromLink (const juce::String& id, float value);
    int wantedLatency() const noexcept;
    GrooveEngine::Settings currentSettings (double samplesPerQuarter);

    //==============================================================================
    std::atomic<float>* grooveParam    = nullptr;
    std::atomic<float>* swingParam     = nullptr;
    std::atomic<float>* gridParam      = nullptr;
    std::atomic<float>* timingParam    = nullptr;
    std::atomic<float>* velocityParam  = nullptr;
    std::atomic<float>* lengthParam    = nullptr;
    std::atomic<float>* quantizeParam  = nullptr;
    std::atomic<float>* windowParam    = nullptr;
    std::atomic<float>* humanizeParam  = nullptr;
    std::atomic<float>* humanVelParam  = nullptr;
    std::atomic<float>* lookaheadParam = nullptr;
    std::atomic<float>* linkParam      = nullptr;

    juce::SharedResourcePointer<GrooveLinkRegistry> links;
    int joinedGroup = -1;       // -1: not linked
    int seenVersion = -1;       // the group version this instance last adopted or published

    GrooveEngine engine;
    juce::MidiBuffer outBuffer;

    // The template is rebuilt only when Groove or Swing change.
    int builtGroove = -1;
    float builtSwing = -1.0f;
    GrooveTemplate builtTemplate;

    // The editor writes this under the lock; the audio thread only try-locks, and on
    // contention keeps playing the copy it already has.
    GrooveTemplate customTemplate;
    mutable juce::SpinLock customLock;
    GrooveTemplate audioCustom;

    std::int64_t sampleCounter = 0;
    bool wasPlaying = false;
    double expectedPpq = 0.0;

    std::atomic<int> reportedLatency { 0 };
    std::atomic<bool> statusPlaying { false };
    std::atomic<int> statusStep { -1 };
    std::atomic<int> statusBaseDelay { 0 };
    std::atomic<int> statusClamped { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleGrooveAudioProcessor)
};
