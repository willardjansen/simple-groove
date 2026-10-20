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

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
juce::StringArray SimpleGrooveAudioProcessor::getGridNames()
{
    return { "1/8", "1/16", "1/16T", "1/32" };
}

double SimpleGrooveAudioProcessor::quartersForGrid (int gridIndex) noexcept
{
    static constexpr double quarters[] = { 0.5, 0.25, 1.0 / 6.0, 0.125 };
    return quarters[juce::jlimit (0, (int) std::size (quarters) - 1, gridIndex)];
}

juce::StringArray SimpleGrooveAudioProcessor::getLinkNames()
{
    return { "Off", "A", "B", "C", "D" };
}

juce::AudioProcessorValueTreeState::ParameterLayout SimpleGrooveAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = [] (float lo, float hi) { return juce::NormalisableRange<float> (lo, hi, 0.1f); };

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "groove", 1 }, "Groove", GrooveTemplates::getNames(), 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing", percent (50.0f, 75.0f), 60.0f));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "grid", 1 }, "Grid", getGridNames(), 1));   // 1/16

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "timing", 1 }, "Timing", percent (0.0f, 130.0f), 100.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "velocity", 1 }, "Velocity", percent (0.0f, 100.0f), 100.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "length", 1 }, "Length", percent (0.0f, 100.0f), 100.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "quantize", 1 }, "Quantize", percent (0.0f, 100.0f), 0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "window", 1 }, "Window", percent (10.0f, 50.0f), 50.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "humanize", 1 }, "Random timing",
        juce::NormalisableRange<float> (0.0f, 20.0f, 0.1f), 0.0f));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "humanvel", 1 }, "Random velocity", 0, 20, 0));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "lookahead", 1 }, "Lookahead", false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "link", 1 }, "Link", getLinkNames(), 0));

    return layout;
}

//==============================================================================
SimpleGrooveAudioProcessor::SimpleGrooveAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    grooveParam    = apvts.getRawParameterValue ("groove");
    swingParam     = apvts.getRawParameterValue ("swing");
    gridParam      = apvts.getRawParameterValue ("grid");
    timingParam    = apvts.getRawParameterValue ("timing");
    velocityParam  = apvts.getRawParameterValue ("velocity");
    lengthParam    = apvts.getRawParameterValue ("length");
    quantizeParam  = apvts.getRawParameterValue ("quantize");
    windowParam    = apvts.getRawParameterValue ("window");
    humanizeParam  = apvts.getRawParameterValue ("humanize");
    humanVelParam  = apvts.getRawParameterValue ("humanvel");
    lookaheadParam = apvts.getRawParameterValue ("lookahead");
    linkParam      = apvts.getRawParameterValue ("link");

    startTimerHz (20);
}

SimpleGrooveAudioProcessor::~SimpleGrooveAudioProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    leaveLinkGroup();
}

bool SimpleGrooveAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SimpleGrooveAudioProcessor::prepareToPlay (double, int)
{
    outBuffer.ensureSize (8192);
    engine.reset();
    wasPlaying = false;

    const auto latency = wantedLatency();
    setLatencySamples (latency);
    reportedLatency.store (latency);
}

void SimpleGrooveAudioProcessor::reset()
{
    engine.reset();
    wasPlaying = false;
}

//==============================================================================
int SimpleGrooveAudioProcessor::wantedLatency() const noexcept
{
    return lookaheadParam->load() > 0.5f ? juce::roundToInt (lookaheadMs * getSampleRate() / 1000.0) : 0;
}

void SimpleGrooveAudioProcessor::handleAsyncUpdate()
{
    // Latency changes go to the host from the message thread. Until the host has
    // acted on it the engine keeps using the old value, which is what it compensates.
    const auto latency = wantedLatency();
    setLatencySamples (latency);
    reportedLatency.store (latency);
}

GrooveTemplate SimpleGrooveAudioProcessor::currentTemplate() const
{
    const auto groove = (int) grooveParam->load();

    if (groove == GrooveTemplates::customIndex)
        return getCustomTemplate();

    return GrooveTemplates::make (groove, swingParam->load() / 100.0f);
}

GrooveTemplate SimpleGrooveAudioProcessor::getCustomTemplate() const
{
    const juce::SpinLock::ScopedLockType lock (customLock);
    return customTemplate;
}

void SimpleGrooveAudioProcessor::setCustomTemplate (const GrooveTemplate& t)
{
    const juce::SpinLock::ScopedLockType lock (customLock);
    customTemplate = t;
}

void SimpleGrooveAudioProcessor::startCustomFromCurrent()
{
    if ((int) grooveParam->load() == GrooveTemplates::customIndex)
        return;

    setCustomTemplate (currentTemplate());

    auto* param = apvts.getParameter ("groove");
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) GrooveTemplates::customIndex));
    param->endChangeGesture();
}

//==============================================================================
void SimpleGrooveAudioProcessor::leaveLinkGroup()
{
    if (joinedGroup < 0)
        return;

    // The last one out clears the group, so a project opened later in the same
    // session starts from its own saved groove rather than this one.
    auto& g = links->groups[(size_t) joinedGroup];

    if (--g.members <= 0)
        g = {};

    joinedGroup = -1;
}

void SimpleGrooveAudioProcessor::setParameterFromLink (const juce::String& id, float value)
{
    auto* param = apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

void SimpleGrooveAudioProcessor::syncLink()
{
    const auto wanted = (int) linkParam->load() - 1;

    if (wanted != joinedGroup)
    {
        leaveLinkGroup();

        if (wanted >= 0 && wanted < GrooveLinkRegistry::numGroups)
        {
            joinedGroup = wanted;
            ++links->groups[(size_t) joinedGroup].members;
        }

        seenVersion = -1;   // joining adopts the group's groove, if it has one
    }

    if (joinedGroup < 0)
        return;

    auto& g = links->groups[(size_t) joinedGroup];

    const auto groove = (int) grooveParam->load();
    const auto swing = swingParam->load() / 100.0f;
    const auto grid = (int) gridParam->load();
    const auto custom = getCustomTemplate();

    // Swing goes through the parameter's normalised range, so allow for rounding.
    const auto same = g.groove == groove && std::abs (g.swing - swing) < 0.0005f && g.grid == grid && g.custom == custom;

    if (g.version != 0 && g.version != seenVersion)
    {
        if (! same)
        {
            setCustomTemplate (g.custom);
            setParameterFromLink ("groove", (float) g.groove);
            setParameterFromLink ("swing", g.swing * 100.0f);
            setParameterFromLink ("grid", (float) g.grid);
        }

        seenVersion = g.version;
    }
    else if (! same)
    {
        g.groove = groove;
        g.swing = swing;
        g.grid = grid;
        g.custom = custom;
        seenVersion = ++g.version;
    }
}

int SimpleGrooveAudioProcessor::getLinkMembers() const
{
    return joinedGroup >= 0 ? links->groups[(size_t) joinedGroup].members : 0;
}

//==============================================================================
GrooveEngine::Settings SimpleGrooveAudioProcessor::currentSettings (double samplesPerQuarter)
{
    const auto groove = (int) grooveParam->load();
    const auto swing = swingParam->load() / 100.0f;

    GrooveEngine::Settings s;

    if (groove == GrooveTemplates::customIndex)
    {
        const juce::SpinLock::ScopedTryLockType lock (customLock);

        if (lock.isLocked())
            audioCustom = customTemplate;

        s.groove = audioCustom;
    }
    else
    {
        if (groove != builtGroove || swing != builtSwing)
        {
            builtTemplate = GrooveTemplates::make (groove, swing);
            builtGroove = groove;
            builtSwing = swing;
        }

        s.groove = builtTemplate;
    }
    s.stepQuarters = quartersForGrid ((int) gridParam->load());
    s.samplesPerQuarter = samplesPerQuarter;
    s.timingAmount = timingParam->load() / 100.0f;
    s.velocityAmount = velocityParam->load() / 100.0f;
    s.lengthAmount = lengthParam->load() / 100.0f;
    s.quantize = quantizeParam->load() / 100.0f;
    s.window = windowParam->load() / 100.0f;
    s.humanizeSamples = humanizeParam->load() / 1000.0 * getSampleRate();
    s.humanizeVelocity = (int) humanVelParam->load();
    s.lookaheadSamples = reportedLatency.load();
    return s;
}

//==============================================================================
void SimpleGrooveAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const auto numSamples = buffer.getNumSamples();

    auto playing = false;
    auto looping = false;
    auto bpm = 120.0;
    auto ppq = 0.0;
    juce::Optional<juce::AudioPlayHead::LoopPoints> loop;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;

            if (const auto p = pos->getPpqPosition())
            {
                ppq = *p;
                playing = pos->getIsPlaying();
            }

            looping = pos->getIsLooping();
            loop = pos->getLoopPoints();
        }
    }

    const auto samplesPerQuarter = getSampleRate() * 60.0 / bpm;

    engine.setSettings (currentSettings (samplesPerQuarter));
    engine.beginBlock (sampleCounter, ppq, numSamples, playing);
    outBuffer.clear();

    // A stop or a jump ends what is sounding. A loop wrap is not a jump: notes delayed
    // past the loop end are still in the queue and play after it.
    if (wasPlaying)
    {
        constexpr auto tolerance = 0.005;   // quarter notes
        const auto jumped = std::abs (ppq - expectedPpq) > tolerance;

        const auto wrapped = looping && loop.hasValue()
                             && expectedPpq > loop->ppqEnd - tolerance
                             && std::abs (ppq - (loop->ppqStart + (expectedPpq - loop->ppqEnd))) < tolerance;

        if (! playing || (jumped && ! wrapped))
            engine.flush (0, outBuffer);
    }

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const auto offset = meta.samplePosition;

        if (m.isNoteOn())
            engine.noteOn (offset, m.getChannel(), m.getNoteNumber(), m.getVelocity(), outBuffer);
        else if (m.isNoteOff())
            engine.noteOff (offset, m.getChannel(), m.getNoteNumber(), outBuffer);
        else
        {
            if (m.isAllNotesOff() || m.isAllSoundOff())
                engine.flush (offset, outBuffer);

            engine.passThrough (offset, m, outBuffer);
        }
    }

    engine.endBlock (outBuffer);
    midi.swapWith (outBuffer);

    sampleCounter += numSamples;
    expectedPpq = ppq + numSamples / samplesPerQuarter;
    wasPlaying = playing;

    statusPlaying.store (playing);
    statusStep.store (engine.getCurrentStep());
    statusBaseDelay.store (engine.baseDelay());
    statusClamped.store (engine.getClampedCount());

    if (wantedLatency() != reportedLatency.load())
        triggerAsyncUpdate();
}

void SimpleGrooveAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Bypassed: end whatever was grooving, then pass notes through untouched.
    buffer.clear();
    outBuffer.clear();
    engine.beginBlock (sampleCounter, 0.0, buffer.getNumSamples(), false);
    engine.flush (0, outBuffer);

    for (const auto meta : midi)
        outBuffer.addEvent (meta.getMessage(), meta.samplePosition);

    midi.swapWith (outBuffer);
    sampleCounter += buffer.getNumSamples();
    wasPlaying = false;
}

//==============================================================================
SimpleGrooveAudioProcessor::Status SimpleGrooveAudioProcessor::getStatus() const noexcept
{
    Status s;
    s.playing = statusPlaying.load();
    s.currentStep = statusStep.load();
    s.baseDelayMs = getSampleRate() > 0.0 ? statusBaseDelay.load() * 1000.0 / getSampleRate() : 0.0;
    s.lookahead = reportedLatency.load() > 0;
    s.clampedCount = statusClamped.load();
    return s;
}

juce::AudioProcessorEditor* SimpleGrooveAudioProcessor::createEditor()
{
    return new SimpleGrooveAudioProcessorEditor (*this);
}

// The custom template rides along as an extra element next to the parameters.
static const char* const customTag = "CUSTOM";

void SimpleGrooveAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
    {
        xml->createNewChildElement (customTag)->setAttribute ("steps", GrooveTemplates::toString (getCustomTemplate()));
        copyXmlToBinary (*xml, destData);
    }
}

void SimpleGrooveAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            if (auto* custom = xml->getChildByName (customTag))
            {
                if (const auto t = GrooveTemplates::fromString (custom->getStringAttribute ("steps")))
                    setCustomTemplate (*t);

                xml->removeChildElement (custom, true);
            }

            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
    }

    triggerAsyncUpdate();   // Lookahead may have changed
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SimpleGrooveAudioProcessor();
}
