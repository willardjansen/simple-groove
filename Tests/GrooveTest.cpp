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

/*
    Headless harness: drives the engine directly, and the processor through a fake play
    head for the transport handling (loop wraps, jumps, stops). Run the GrooveTest
    target; exit code 0 == pass.

    Unless a test says otherwise: 48 kHz, 120 BPM, so a quarter is 24000 samples and a
    1/16 step is 6000.
*/

#include "../Source/PluginProcessor.h"
#include "../Source/GrooveEngine.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <iostream>
#include <map>
#include <vector>

//==============================================================================
namespace
{

constexpr double testSampleRate = 48000.0;
constexpr double samplesPerQuarter = 24000.0;
constexpr long long step = 6000;

int failures = 0;

void check (bool condition, const juce::String& what)
{
    std::cout << (condition ? "  [ok]   " : "  [FAIL] ") << what << std::endl;

    if (! condition)
        ++failures;
}

struct Out
{
    long long sample = 0;
    bool isOn = false;
    bool isNote = true;
    int note = 0;
    int velocity = 0;
};

std::vector<Out> collect (const juce::MidiBuffer& buffer, long long blockStart)
{
    std::vector<Out> result;

    for (const auto meta : buffer)
    {
        const auto m = meta.getMessage();
        result.push_back ({ blockStart + meta.samplePosition, m.isNoteOn(), m.isNoteOnOrOff(),
                            m.getNoteNumber(), m.getVelocity() });
    }

    return result;
}

std::vector<long long> times (const std::vector<Out>& events, bool on, int note = -1)
{
    std::vector<long long> t;

    for (const auto& e : events)
        if (e.isNote && e.isOn == on && (note < 0 || e.note == note))
            t.push_back (e.sample);

    return t;
}

/** Every note-on is followed by its note-off before the next on of that pitch, and
    nothing is left hanging. */
bool balanced (const std::vector<Out>& events)
{
    std::map<int, int> depth;

    for (const auto& e : events)
    {
        if (! e.isNote)
            continue;

        auto& d = depth[e.note];
        d += e.isOn ? 1 : -1;

        if (d < 0 || d > 1)
            return false;
    }

    for (const auto& [note, d] : depth)
        if (d != 0)
            return false;

    return true;
}

template <typename T>
juce::String str (const std::vector<T>& v)
{
    juce::StringArray s;

    for (const auto& x : v)
        s.add (juce::String (x));

    return "[" + s.joinIntoString (", ") + "]";
}

//==============================================================================
struct In
{
    enum class Type { on, off, cc, flush };

    long long sample = 0;
    Type type = Type::on;
    int note = 60;
    int velocity = 100;
};

/** A note as an on/off pair. */
void note (std::vector<In>& ins, long long start, long long length, int pitch = 60, int velocity = 100)
{
    ins.push_back ({ start, In::Type::on, pitch, velocity });
    ins.push_back ({ start + length, In::Type::off, pitch, 0 });
}

/** Runs the engine over [0, total) in fixed blocks, playing from PPQ 0. */
std::vector<Out> run (const GrooveEngine::Settings& settings, std::vector<In> ins, long long total,
                      int blockSize = 512, bool playing = true, GrooveEngine* engineOut = nullptr)
{
    std::stable_sort (ins.begin(), ins.end(), [] (const In& a, const In& b) { return a.sample < b.sample; });

    GrooveEngine local;
    auto& engine = engineOut != nullptr ? *engineOut : local;
    engine.setSettings (settings);

    std::vector<Out> result;
    size_t next = 0;

    for (long long start = 0; start < total; start += blockSize)
    {
        const auto n = (int) std::min ((long long) blockSize, total - start);
        juce::MidiBuffer out;

        engine.beginBlock (start, (double) start / samplesPerQuarter, n, playing);

        for (; next < ins.size() && ins[next].sample < start + n; ++next)
        {
            const auto& e = ins[next];
            const auto offset = (int) (e.sample - start);

            switch (e.type)
            {
                case In::Type::on:    engine.noteOn (offset, 1, e.note, e.velocity, out); break;
                case In::Type::off:   engine.noteOff (offset, 1, e.note, out); break;
                case In::Type::cc:    engine.passThrough (offset, juce::MidiMessage::controllerEvent (1, 1, 64), out); break;
                case In::Type::flush: engine.flush (offset, out); break;
            }
        }

        engine.endBlock (out);

        const auto got = collect (out, start);
        result.insert (result.end(), got.begin(), got.end());
    }

    return result;
}

GrooveEngine::Settings settingsFor (int factoryGroove, float swing = 0.6f)
{
    GrooveEngine::Settings s;
    s.groove = GrooveTemplates::make (factoryGroove, swing);
    s.stepQuarters = 0.25;
    s.samplesPerQuarter = samplesPerQuarter;
    s.timingAmount = 1.0f;
    s.velocityAmount = 1.0f;
    s.lengthAmount = 1.0f;
    s.quantize = 0.0f;
    s.window = 0.5f;
    s.humanizeSamples = 0.0;
    s.humanizeVelocity = 0;
    s.lookaheadSamples = 0;
    return s;
}

GrooveEngine::Settings customSettings (std::initializer_list<GrooveStep> steps)
{
    auto s = settingsFor (0);
    s.groove = {};
    s.groove.numSteps = (int) steps.size();

    auto i = 0;
    for (const auto& st : steps)
        s.groove.steps[(size_t) i++] = st;

    return s;
}

enum Factory { swingGroove = 0, laidBack = 2, pushed = 3, drunk = 4, accentsOnly = 5 };

//==============================================================================
void testStraightIsTransparent()
{
    std::cout << "Straight template changes nothing" << std::endl;

    std::vector<In> ins;
    note (ins, 0, 3000);
    note (ins, step, 3000, 62);
    note (ins, 2 * step, 3000, 64);

    const auto out = run (settingsFor (swingGroove, 0.5f), ins, 30000);
    check (times (out, true) == std::vector<long long> { 0, step, 2 * step }, "ons unchanged " + str (times (out, true)));
    check (times (out, false) == std::vector<long long> { 3000, step + 3000, 2 * step + 3000 }, "offs unchanged");
    check (balanced (out), "balanced");
}

void testSwing()
{
    std::cout << "Swing 75% moves offbeats half a step" << std::endl;

    std::vector<In> ins;
    note (ins, 0, 1000);
    note (ins, step, 1000, 62);
    note (ins, 2 * step, 1000, 64);
    note (ins, 3 * step, 1000, 65);

    const auto out = run (settingsFor (swingGroove, 0.75f), ins, 40000);
    check (times (out, true) == std::vector<long long> { 0, 9000, 12000, 21000 }, "ons " + str (times (out, true)));
    check (times (out, false, 62) == std::vector<long long> { 10000 }, "offbeat keeps its length");

    auto half = settingsFor (swingGroove, 0.75f);
    half.timingAmount = 0.5f;
    const auto halfOut = run (half, ins, 40000);
    check (times (halfOut, true, 62) == std::vector<long long> { 7500 }, "Timing 50% moves it a quarter step");
}

void testDelayOnlyBase()
{
    std::cout << "Without lookahead, early steps delay everything else" << std::endl;

    // Pushed pulls offbeats 0.12 step (720 samples) early.
    const auto s = settingsFor (pushed);
    GrooveEngine e;
    e.setSettings (s);
    check (e.baseDelay() == 720, "base delay is the earliest pull: " + juce::String (e.baseDelay()));

    std::vector<In> ins;
    note (ins, 0, 1000);
    note (ins, step, 1000, 62);
    ins.push_back ({ 100, In::Type::cc });

    const auto out = run (s, ins, 20000);
    check (times (out, true) == std::vector<long long> { 720, step }, "downbeat late by base, offbeat on time");

    auto ccAt = -1LL;
    for (const auto& o : out)
        if (! o.isNote)
            ccAt = o.sample;

    check (ccAt == 820, "CC delayed by base only: " + juce::String (ccAt));
}

void testLookahead()
{
    std::cout << "Lookahead allows real early offsets" << std::endl;

    auto s = settingsFor (pushed);
    s.lookaheadSamples = 2880;   // 60 ms

    std::vector<In> ins;
    note (ins, 0, 1000);
    note (ins, step, 1000, 62);

    GrooveEngine e;
    const auto out = run (s, ins, 20000, 512, true, &e);
    check (times (out, true) == std::vector<long long> { 2880, step + 2880 - 720 }, "ons " + str (times (out, true)));
    check (e.getClampedCount() == 0, "nothing clamped");

    s.lookaheadSamples = 100;
    GrooveEngine small;
    const auto clamped = run (s, ins, 20000, 512, true, &small);
    check (times (clamped, true, 62) == std::vector<long long> { step }, "pull beyond lookahead is clamped");
    check (small.getClampedCount() == 1, "and counted");
    check (balanced (clamped), "balanced");
}

void testVelocity()
{
    std::cout << "Velocity accents" << std::endl;

    std::vector<In> ins;
    note (ins, 0, 1000, 60, 100);
    note (ins, step, 1000, 62, 100);
    note (ins, 4 * step, 1000, 64, 120);

    auto s = settingsFor (accentsOnly);
    auto out = run (s, ins, 40000);

    std::vector<int> v;
    for (const auto& o : out)
        if (o.isOn)
            v.push_back (o.velocity);

    check (v == std::vector<int> { 120, 75, 127 }, "accented, softened, clamped " + str (v));

    s.velocityAmount = 0.0f;
    out = run (s, ins, 40000);
    v.clear();
    for (const auto& o : out)
        if (o.isOn)
            v.push_back (o.velocity);

    check (v == std::vector<int> { 100, 100, 120 }, "Velocity 0% leaves them alone");
}

void testLength()
{
    std::cout << "Length factor" << std::endl;

    auto s = customSettings ({ { 0.0f, 1.0f, 2.0f } });
    std::vector<In> ins;
    note (ins, 0, 3000);

    check (times (run (s, ins, 20000), false) == std::vector<long long> { 6000 }, "2x length doubles the note");

    s.lengthAmount = 0.5f;
    check (times (run (s, ins, 20000), false) == std::vector<long long> { 4500 }, "Length 50% gives 1.5x");
}

void testSamePitchOverlap()
{
    std::cout << "Same pitch: a later note ends the earlier one" << std::endl;

    // Step 0 doubles length; step 1 rushes a quarter step.
    auto s = customSettings ({ { 0.0f, 1.0f, 2.0f }, { -0.25f, 1.0f, 1.0f } });
    s.lookaheadSamples = 3000;

    std::vector<In> ins;
    note (ins, 0, 5000);        // on 3000, off would be 3000 + 10000
    note (ins, step, 1000);     // on 6000 + 3000 - 1500 = 7500

    const auto out = run (s, ins, 30000);
    check (times (out, true) == std::vector<long long> { 3000, 7500 }, "ons " + str (times (out, true)));
    check (times (out, false) == std::vector<long long> { 7500, 8500 }, "first note cut at the second " + str (times (out, false)));
    check (balanced (out), "balanced");
}

void testSamePitchReordered()
{
    std::cout << "Same pitch: a note overtaken by the next one is dropped" << std::endl;

    // At 130% the first step lands 0.65 late and the second 0.65 early: they swap.
    auto s = customSettings ({ { 0.5f, 1.0f, 1.0f }, { -0.5f, 1.0f, 1.0f } });
    s.timingAmount = 1.3f;
    s.lookaheadSamples = 6000;

    std::vector<In> ins;
    note (ins, 0, 1000);
    note (ins, step, 1000);

    const auto out = run (s, ins, 40000);
    check (times (out, true) == std::vector<long long> { 8100 }, "only the second note plays " + str (times (out, true)));
    check (balanced (out), "balanced");
}

void testWindow()
{
    std::cout << "Capture window" << std::endl;

    // 0.6 of a step belongs to step 1 (0.4 early), which Pushed pulls 720 early.
    std::vector<In> ins;
    note (ins, 3600, 1000);

    auto s = settingsFor (pushed);
    check (times (run (s, ins, 20000), true) == std::vector<long long> { 3600 }, "inside the window: grooved");

    s.window = 0.3f;
    check (times (run (s, ins, 20000), true) == std::vector<long long> { 3600 + 720 }, "outside: base delay only");
}

void testQuantize()
{
    std::cout << "Quantize first" << std::endl;

    auto s = settingsFor (swingGroove, 0.5f);
    s.quantize = 1.0f;

    std::vector<In> ins;
    note (ins, 1200, 1000);     // 0.2 step late

    check (times (run (s, ins, 20000), true) == std::vector<long long> { 3000 },
           "delay-only: snapped, behind a base of half a step");

    s.lookaheadSamples = 2880;
    check (times (run (s, ins, 20000), true) == std::vector<long long> { 2880 }, "lookahead: snapped to the grid");
}

void testStoppedPassesThrough()
{
    std::cout << "Stopped transport passes through" << std::endl;

    std::vector<In> ins;
    note (ins, step, 1000);

    const auto out = run (settingsFor (swingGroove, 0.75f), ins, 20000, 512, false);
    check (times (out, true) == std::vector<long long> { step }, "not grooved");
    check (balanced (out), "balanced");
}

void testFlush()
{
    std::cout << "Flush ends started notes and drops pending ones" << std::endl;

    std::vector<In> ins;
    ins.push_back ({ 0, In::Type::on, 60 });
    ins.push_back ({ step, In::Type::on, 62 });   // swung to 9000
    ins.push_back ({ 7000, In::Type::flush });
    ins.push_back ({ 8000, In::Type::off, 60 });  // input offs after the flush do no harm
    ins.push_back ({ 8000, In::Type::off, 62 });

    const auto out = run (settingsFor (swingGroove, 0.75f), ins, 20000);
    check (times (out, true) == std::vector<long long> { 0 }, "pending note dropped");
    check (times (out, false, 60).size() >= 1 && times (out, false, 60)[0] == 7000, "started note ended at the flush");

    // The input offs after the flush come out as stray note-offs, which synths ignore,
    // so count depth without letting it go negative.
    std::map<int, int> depth;
    for (const auto& o : out)
        if (o.isNote)
            depth[o.note] = juce::jmax (0, depth[o.note] + (o.isOn ? 1 : -1));

    check (depth[60] == 0 && depth[62] == 0, "nothing left hanging");
}

void testBlockSizeIndependence()
{
    std::cout << "Block size does not change the output" << std::endl;

    auto s = settingsFor (drunk);
    s.lookaheadSamples = 2880;
    s.quantize = 0.5f;

    std::vector<In> ins;
    for (int i = 0; i < 32; ++i)
        note (ins, i * step + (i % 3) * 400, 2500 + (i % 5) * 900, 36 + (i % 4));

    const auto a = run (s, ins, 250000, 512);
    const auto b = run (s, ins, 250000, 64);
    const auto c = run (s, ins, 250000, 1000);

    auto same = [] (const std::vector<Out>& x, const std::vector<Out>& y)
    {
        if (x.size() != y.size())
            return false;

        for (size_t i = 0; i < x.size(); ++i)
            if (x[i].sample != y[i].sample || x[i].isOn != y[i].isOn || x[i].note != y[i].note)
                return false;

        return true;
    };

    check (same (a, b) && same (a, c), "512, 64 and 1000 sample blocks agree");
    check (balanced (a), "balanced");
}

//==============================================================================
struct FakeHead final : juce::AudioPlayHead
{
    PositionInfo info;
    juce::Optional<PositionInfo> getPosition() const override  { return info; }
};

void setParam (SimpleGrooveAudioProcessor& p, const juce::String& id, float value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

/** Plays the processor with a 4-quarter loop. `ppqFor` maps the running sample count
    to the host's position; input events are given in running samples. */
std::vector<Out> runProcessor (SimpleGrooveAudioProcessor& p, std::vector<In> ins, long long total,
                               std::function<double (long long)> ppqFor, std::function<bool (long long)> playingFor,
                               bool looping = false)
{
    constexpr int blockSize = 480;   // divides the loop, as hosts split blocks at loop ends

    FakeHead head;
    p.setPlayHead (&head);
    p.setRateAndBufferSizeDetails (testSampleRate, blockSize);   // as a host does first
    p.prepareToPlay (testSampleRate, blockSize);

    std::stable_sort (ins.begin(), ins.end(), [] (const In& a, const In& b) { return a.sample < b.sample; });

    juce::AudioBuffer<float> audio (2, blockSize);
    std::vector<Out> result;
    size_t next = 0;

    for (long long start = 0; start < total; start += blockSize)
    {
        head.info.setBpm (120.0);
        head.info.setPpqPosition (ppqFor (start));
        head.info.setIsPlaying (playingFor (start));
        head.info.setIsLooping (looping);
        head.info.setLoopPoints (juce::AudioPlayHead::LoopPoints { 0.0, 4.0 });

        juce::MidiBuffer midi;

        for (; next < ins.size() && ins[next].sample < start + blockSize; ++next)
        {
            const auto& e = ins[next];
            const auto offset = (int) (e.sample - start);

            if (e.type == In::Type::on)
                midi.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.velocity), offset);
            else if (e.type == In::Type::off)
                midi.addEvent (juce::MidiMessage::noteOff (1, e.note), offset);
        }

        p.processBlock (audio, midi);

        const auto got = collect (midi, start);
        result.insert (result.end(), got.begin(), got.end());
    }

    p.setPlayHead (nullptr);
    return result;
}

void testLoopWrapKeepsDelayedNotes()
{
    std::cout << "Processor: a note delayed past the loop end still ends on time" << std::endl;

    SimpleGrooveAudioProcessor p;
    setParam (p, "grid", 0.0f);        // 1/8: a step is 12000
    setParam (p, "swing", 75.0f);      // offbeats half a step late
    setParam (p, "timing", 130.0f);    // 0.65 of a step: 7800

    // The last 1/8 of a 4-quarter (96000-sample) loop: on 84000 -> 91800, and its off
    // at 90000 -> 97800, which is past the wrap.
    std::vector<In> ins;
    note (ins, 84000, 6000);

    const auto loopLength = 96000LL;
    const auto out = runProcessor (p, ins, 2 * loopLength,
                                   [&] (long long t) { return (double) (t % loopLength) / samplesPerQuarter; },
                                   [] (long long) { return true; }, true);

    check (times (out, true) == std::vector<long long> { 91800 }, "on " + str (times (out, true)));
    check (times (out, false) == std::vector<long long> { 97800 }, "off after the wrap, not cut at it " + str (times (out, false)));
}

void testJumpAndStopEndNotes()
{
    std::cout << "Processor: a jump or a stop ends what is sounding" << std::endl;

    {
        SimpleGrooveAudioProcessor p;
        std::vector<In> ins;
        ins.push_back ({ 0, In::Type::on, 60 });   // never released at the input

        // Jump to bar 9 after 9600 samples.
        const auto out = runProcessor (p, ins, 20000,
                                       [] (long long t) { return t < 9600 ? t / samplesPerQuarter : 32.0 + t / samplesPerQuarter; },
                                       [] (long long) { return true; });
        check (times (out, false) == std::vector<long long> { 9600 }, "jump: off at the jump " + str (times (out, false)));
    }

    {
        SimpleGrooveAudioProcessor p;
        std::vector<In> ins;
        ins.push_back ({ 0, In::Type::on, 60 });

        const auto out = runProcessor (p, ins, 20000,
                                       [] (long long t) { return t / samplesPerQuarter; },
                                       [] (long long t) { return t < 9600; });
        check (times (out, false) == std::vector<long long> { 9600 }, "stop: off at the stop " + str (times (out, false)));
    }
}

void testLookaheadReportsLatency()
{
    std::cout << "Processor: Lookahead reports 60 ms of latency" << std::endl;

    SimpleGrooveAudioProcessor p;
    p.setRateAndBufferSizeDetails (testSampleRate, 512);
    p.prepareToPlay (testSampleRate, 512);
    check (p.getLatencySamples() == 0, "off: no latency");

    setParam (p, "lookahead", 1.0f);
    p.prepareToPlay (testSampleRate, 512);
    check (p.getLatencySamples() == 2880, "on: 2880 samples at 48 kHz");
}

//==============================================================================
void testTemplateHelpers()
{
    std::cout << "Template helpers" << std::endl;

    const auto names = GrooveTemplates::getNames();
    check (names.size() == GrooveTemplates::customIndex + 1 && names[GrooveTemplates::customIndex] == "Custom",
           "Custom is last in the Groove list");
    check (names[0] == "Swing" && names[5] == "Accents only", "existing choices keep their index");

    auto t = GrooveTemplates::make (drunk, 0.6f);
    t.steps[3].length = 1.75f;
    const auto back = GrooveTemplates::fromString (GrooveTemplates::toString (t));
    check (back.has_value() && back->numSteps == 16
               && std::abs (back->steps[3].timing - 0.22f) < 1e-4f
               && std::abs (back->steps[3].velocity - 0.75f) < 1e-4f
               && std::abs (back->steps[3].length - 1.75f) < 1e-4f,
           "text round-trip");
    check (! GrooveTemplates::fromString ("nonsense").has_value(), "bad text is rejected");

    const auto shorter = GrooveTemplates::resized (t, 4);
    const auto longer = GrooveTemplates::resized (shorter, 8);
    check (shorter.numSteps == 4 && longer.numSteps == 8 && longer.steps[5].timing == t.steps[1].timing,
           "resizing repeats the pattern");
}

void testCustomGroove()
{
    std::cout << "Processor: Custom groove" << std::endl;

    SimpleGrooveAudioProcessor p;
    setParam (p, "groove", (float) pushed);
    p.startCustomFromCurrent();

    check ((int) p.apvts.getRawParameterValue ("groove")->load() == GrooveTemplates::customIndex,
           "editing a factory groove selects Custom");
    check (std::abs (p.getCustomTemplate().steps[1].timing + 0.12f) < 1e-6f, "starting from the factory values");

    // Offbeats half a step late, then play it.
    GrooveTemplate custom;
    custom.numSteps = 2;
    custom.steps[1].timing = 0.5f;
    p.setCustomTemplate (custom);

    std::vector<In> ins;
    note (ins, 0, 1000);
    note (ins, step, 1000, 62);

    const auto out = runProcessor (p, ins, 20000,
                                   [] (long long t) { return t / samplesPerQuarter; },
                                   [] (long long) { return true; });
    check (times (out, true) == std::vector<long long> { 0, step + 3000 }, "plays the custom template " + str (times (out, true)));

    // Saved with the project.
    juce::MemoryBlock state;
    p.getStateInformation (state);

    SimpleGrooveAudioProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    const auto r = restored.getCustomTemplate();
    check (r.numSteps == 2 && std::abs (r.steps[1].timing - 0.5f) < 1e-4f, "custom template restored from state");
    check ((int) restored.apvts.getRawParameterValue ("groove")->load() == GrooveTemplates::customIndex,
           "parameters restored alongside it");
}

void testLinkedInstances()
{
    std::cout << "Processor: linked instances share the groove, not the amounts" << std::endl;

    auto groove = [] (SimpleGrooveAudioProcessor& p) { return (int) p.apvts.getRawParameterValue ("groove")->load(); };
    auto value = [] (SimpleGrooveAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };

    {
        SimpleGrooveAudioProcessor a, b, other;

        setParam (a, "groove", (float) laidBack);
        setParam (a, "link", 1.0f);         // A
        a.syncLink();                        // first in: publishes Laid back

        setParam (b, "link", 1.0f);
        b.syncLink();                        // joins: adopts it
        check (groove (b) == laidBack, "joining adopts the group's groove");
        check (a.getLinkMembers() == 2 && b.getLinkMembers() == 2, "both counted as members");

        // Edit on b: a Custom groove, swing and grid all travel.
        GrooveTemplate custom;
        custom.numSteps = 8;
        custom.steps[3].timing = 0.3f;
        b.startCustomFromCurrent();
        b.setCustomTemplate (custom);
        setParam (b, "grid", 0.0f);
        setParam (b, "swing", 70.0f);
        setParam (b, "timing", 40.0f);       // per track: must not travel
        b.syncLink();
        a.syncLink();

        check (groove (a) == GrooveTemplates::customIndex && a.getCustomTemplate() == custom, "Custom steps follow");
        check ((int) value (a, "grid") == 0 && std::abs (value (a, "swing") - 70.0f) < 0.01f, "Grid and Swing follow");
        check (std::abs (value (a, "timing") - 100.0f) < 0.01f, "Timing amount stays per track");

        // A second sync with nothing changed must not bounce versions back and forth.
        a.syncLink();
        b.syncLink();
        a.syncLink();
        check (groove (a) == GrooveTemplates::customIndex && groove (b) == GrooveTemplates::customIndex, "settles");

        // Other groups and unlinked instances are left alone.
        setParam (other, "link", 2.0f);      // B
        other.syncLink();
        check (groove (other) == 0 && other.getLinkMembers() == 1, "group B is separate");

        setParam (a, "link", 0.0f);
        a.syncLink();
        check (a.getLinkMembers() == 0 && b.getLinkMembers() == 1, "leaving updates the count");
    }

    // Everyone has gone: the group starts clean, as for a new project in the same session.
    SimpleGrooveAudioProcessor fresh;
    setParam (fresh, "groove", (float) drunk);
    setParam (fresh, "link", 1.0f);
    fresh.syncLink();
    check (groove (fresh) == drunk, "an emptied group does not leak into the next project");
}

} // namespace

//==============================================================================
int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    testStraightIsTransparent();
    testSwing();
    testDelayOnlyBase();
    testLookahead();
    testVelocity();
    testLength();
    testSamePitchOverlap();
    testSamePitchReordered();
    testWindow();
    testQuantize();
    testStoppedPassesThrough();
    testFlush();
    testBlockSizeIndependence();
    testLoopWrapKeepsDelayedNotes();
    testJumpAndStopEndNotes();
    testLookaheadReportsLatency();
    testTemplateHelpers();
    testCustomGroove();
    testLinkedInstances();

    std::cout << std::endl << (failures == 0 ? "All tests passed." : juce::String (failures) + " test(s) FAILED.")
              << std::endl;

    return failures == 0 ? 0 : 1;
}
