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

#include "GrooveEngine.h"

#include <cmath>

//==============================================================================
int GrooveEngine::baseDelay() const noexcept
{
    if (settings.lookaheadSamples > 0)
        return settings.lookaheadSamples;

    // The furthest any note can be pulled early: the template's earliest step, plus a
    // late note at the edge of the window being quantized back, plus humanize.
    const auto earlySteps = (double) settings.timingAmount * settings.groove.maxEarlySteps()
                          + (double) settings.quantize * settings.window;

    const auto samples = earlySteps * settings.stepQuarters * settings.samplesPerQuarter + settings.humanizeSamples;
    return (int) std::ceil (juce::jmax (0.0, samples));
}

void GrooveEngine::beginBlock (std::int64_t start, double ppq, int numSamples, bool isPlaying) noexcept
{
    blockStart = start;
    blockLength = numSamples;
    blockPpq = ppq;
    playing = isPlaying;
    base = baseDelay();

    if (playing && settings.stepQuarters > 0.0)
    {
        const auto grid = (long long) std::floor (ppq / settings.stepQuarters + 1.0e-9);
        const auto n = settings.groove.numSteps;
        currentStep = (int) (((grid % n) + n) % n);
    }
    else
    {
        currentStep = -1;
    }
}

//==============================================================================
void GrooveEngine::noteOn (int offset, int channel, int pitch, int velocity, juce::MidiBuffer& out)
{
    if (! playing)
    {
        out.addEvent (juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) velocity), offset);
        return;
    }

    const auto now = blockStart + offset;
    const auto ppq = blockPpq + offset / settings.samplesPerQuarter;
    const auto x = ppq / settings.stepQuarters;
    const auto k = std::llround (x);
    const auto deviation = x - (double) k;

    auto shiftSteps = 0.0;
    auto velocityFactor = 1.0f;
    auto lengthFactor = 1.0f;

    // Notes too far off the grid to belong to a step keep their own timing.
    if (std::abs (deviation) <= settings.window + 1.0e-9)
    {
        const auto& step = settings.groove.stepAt (k);
        shiftSteps = -settings.quantize * deviation + settings.timingAmount * step.timing;
        velocityFactor = 1.0f + settings.velocityAmount * (step.velocity - 1.0f);
        lengthFactor = 1.0f + settings.lengthAmount * (step.length - 1.0f);
    }

    auto shift = shiftSteps * settings.stepQuarters * settings.samplesPerQuarter;

    if (settings.humanizeSamples > 0.0)
        shift += (random.nextDouble() * 2.0 - 1.0) * settings.humanizeSamples;

    auto delay = (std::int64_t) base + std::llround (shift);

    if (delay < 0)
    {
        if (settings.lookaheadSamples > 0)
            ++clampedCount;

        delay = 0;
    }

    const auto onTime = now + delay;

    auto newVelocity = juce::roundToInt ((float) velocity * velocityFactor);

    if (settings.humanizeVelocity > 0)
        newVelocity += random.nextInt (juce::Range<int> (-settings.humanizeVelocity, settings.humanizeVelocity + 1));

    newVelocity = juce::jlimit (1, 127, newVelocity);

    resolveSamePitch (channel, pitch, onTime);

    auto& voice = voiceFor (channel, pitch);

    // A second note-on for a pitch that is still held: end the first one here, unless
    // it was dropped by resolveSamePitch for starting after this one.
    if (voice.held && voice.onTime <= onTime)
        push (makeEvent (Kind::noteOff, onTime, voice.serial, channel, pitch, 3,
                         (std::uint8_t) (0x80 | (channel - 1)), (std::uint8_t) pitch, 0), out);

    const auto serial = nextSerial;
    nextSerial = (nextSerial + 1) & 0x7fffffff;

    voice = { true, serial, now, onTime, lengthFactor };

    push (makeEvent (Kind::noteOn, onTime, serial, channel, pitch, 3,
                     (std::uint8_t) (0x90 | (channel - 1)), (std::uint8_t) pitch, (std::uint8_t) newVelocity), out);
}

void GrooveEngine::noteOff (int offset, int channel, int pitch, juce::MidiBuffer& out)
{
    if (! playing)
    {
        out.addEvent (juce::MidiMessage::noteOff (channel, pitch), offset);
        return;
    }

    const auto now = blockStart + offset;
    auto& voice = voiceFor (channel, pitch);

    std::int64_t offTime = now + base;
    auto serial = -1;

    if (voice.held)
    {
        const auto length = (double) (now - voice.arrival) * voice.lengthFactor;
        offTime = voice.onTime + juce::jmax ((std::int64_t) 1, (std::int64_t) std::llround (length));
        serial = voice.serial;
        voice.held = false;
    }

    push (makeEvent (Kind::noteOff, offTime, serial, channel, pitch, 3,
                     (std::uint8_t) (0x80 | (channel - 1)), (std::uint8_t) pitch, 0), out);
}

void GrooveEngine::passThrough (int offset, const juce::MidiMessage& m, juce::MidiBuffer& out)
{
    const auto size = m.getRawDataSize();

    if (! playing || size > 3 || size < 1)
    {
        out.addEvent (m, offset);
        return;
    }

    const auto* d = m.getRawData();
    push (makeEvent (Kind::other, blockStart + offset + base, -1, 1, 0, size,
                     d[0], size > 1 ? d[1] : 0, size > 2 ? d[2] : 0), out);
}

//==============================================================================
void GrooveEngine::endBlock (juce::MidiBuffer& out)
{
    const auto end = blockStart + blockLength;
    auto numDue = 0;

    for (int i = 0; i < queueCount; ++i)
        if (queue[(size_t) i].time < end)
            due[(size_t) numDue++] = i;

    auto before = [this] (int a, int b)
    {
        const auto& x = queue[(size_t) a];
        const auto& y = queue[(size_t) b];

        if (x.time != y.time)       return x.time < y.time;
        if (x.kind != y.kind)       return x.kind < y.kind;
        return x.sequence < y.sequence;
    };

    // Insertion sort: allocation-free, and the due list is short.
    for (int i = 1; i < numDue; ++i)
        for (int j = i; j > 0 && before (due[(size_t) j], due[(size_t) j - 1]); --j)
            std::swap (due[(size_t) j], due[(size_t) j - 1]);

    for (int i = 0; i < numDue; ++i)
    {
        const auto& e = queue[(size_t) due[(size_t) i]];
        emitNow (e, (int) juce::jlimit ((std::int64_t) 0, (std::int64_t) blockLength - 1, e.time - blockStart), out);
    }

    auto kept = 0;

    for (int i = 0; i < queueCount; ++i)
        if (queue[(size_t) i].time >= end)
            queue[(size_t) kept++] = queue[(size_t) i];

    queueCount = kept;
}

void GrooveEngine::flush (int offset, juce::MidiBuffer& out)
{
    const auto now = blockStart + offset;

    // Note-offs whose note has already started play now; everything else is dropped.
    for (int i = 0; i < queueCount; ++i)
    {
        const auto& e = queue[(size_t) i];

        if (e.kind == Kind::noteOff && (e.serial < 0 || ! onIsPending (e.serial)))
            emitNow (e, offset, out);
    }

    // Notes still held at the input, with nothing scheduled to end them yet.
    for (int i = 0; i < (int) voices.size(); ++i)
    {
        const auto& v = voices[(size_t) i];

        if (v.held && v.onTime <= now && ! onIsPending (v.serial))
            out.addEvent (juce::MidiMessage::noteOff (i / 128 + 1, i % 128), offset);
    }

    queueCount = 0;
    voices.fill ({});
}

void GrooveEngine::reset() noexcept
{
    queueCount = 0;
    voices.fill ({});
    currentStep = -1;
}

//==============================================================================
GrooveEngine::Pending GrooveEngine::makeEvent (Kind kind, std::int64_t time, int serial, int channel, int pitch,
                                               int size, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept
{
    Pending e;
    e.time = time;
    e.serial = serial;
    e.kind = kind;
    e.channel = (std::uint8_t) juce::jlimit (0, 15, channel - 1);
    e.pitch = (std::uint8_t) juce::jlimit (0, 127, pitch);
    e.size = (std::uint8_t) size;
    e.bytes = { b0, b1, b2 };
    return e;
}

void GrooveEngine::push (Pending e, juce::MidiBuffer& out)
{
    e.sequence = nextSequence++;

    if (queueCount < queueSize)
    {
        queue[(size_t) queueCount++] = e;
        return;
    }

    // Full. A lost note-off hangs a note, so those go out now; anything else is dropped.
    if (e.kind == Kind::noteOff)
        emitNow (e, (int) juce::jlimit ((std::int64_t) 0, (std::int64_t) blockLength - 1, e.time - blockStart), out);
}

void GrooveEngine::emitNow (const Pending& e, int offset, juce::MidiBuffer& out) const
{
    switch (e.size)
    {
        case 1:  out.addEvent (juce::MidiMessage (e.bytes[0]), offset); break;
        case 2:  out.addEvent (juce::MidiMessage (e.bytes[0], e.bytes[1]), offset); break;
        default: out.addEvent (juce::MidiMessage (e.bytes[0], e.bytes[1], e.bytes[2]), offset); break;
    }
}

void GrooveEngine::resolveSamePitch (int channel, int pitch, std::int64_t onTime)
{
    const auto ch = (std::uint8_t) (channel - 1);
    const auto p = (std::uint8_t) pitch;

    for (int i = 0; i < queueCount; ++i)
    {
        auto& e = queue[(size_t) i];

        if (e.serial < 0 || e.channel != ch || e.pitch != p || e.time <= onTime)
            continue;

        if (e.kind == Kind::noteOff)
        {
            // An earlier note of this pitch would still be sounding: end it here.
            e.time = onTime;
        }
        else if (e.kind == Kind::noteOn)
        {
            // An earlier note now starts after this one. Drop it, on and off.
            removeSerial (e.serial);
            i = -1;
        }
    }
}

void GrooveEngine::removeSerial (int serial) noexcept
{
    auto kept = 0;

    for (int i = 0; i < queueCount; ++i)
        if (queue[(size_t) i].serial != serial)
            queue[(size_t) kept++] = queue[(size_t) i];

    queueCount = kept;
}

bool GrooveEngine::onIsPending (int serial) const noexcept
{
    for (int i = 0; i < queueCount; ++i)
        if (queue[(size_t) i].serial == serial && queue[(size_t) i].kind == Kind::noteOn)
            return true;

    return false;
}

GrooveEngine::Voice& GrooveEngine::voiceFor (int channel, int pitch) noexcept
{
    return voices[(size_t) (juce::jlimit (0, 15, channel - 1) * 128 + juce::jlimit (0, 127, pitch))];
}
