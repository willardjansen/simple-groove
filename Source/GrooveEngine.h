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

#include "GrooveTemplates.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>

//==============================================================================
/** The groove core: a delay line for MIDI where each note's delay depends on where it
    falls on the grid.

    A note at grid position x (in steps, from the host's PPQ) belongs to step
    k = round (x) when |x - k| <= window, and moves by

        shift = -quantize * (x - k) + timingAmount * template[k].timing     (steps)

    Shifts can be negative, but a plugin can't play a note before it arrives, so every
    event also gets a base delay:

      - lookahead on: base = the latency the plugin reports. The host sends everything
        that much early, so a note delayed by exactly base lands on time. A shift earlier
        than -base is clamped (and counted).
      - lookahead off: base = the largest early pull the current settings can ask for.
        No latency, and the whole part sits base samples late.

    A note-off keeps its distance from its own note-on (scaled by the step's length
    factor), so pairs never cross. Everything that isn't a note gets the base delay only.

    With the transport stopped there is no grid: events pass straight through.

    Times are absolute sample counts that run on across blocks and loop wraps, so a note
    delayed past the end of a loop still plays after the wrap.

    Audio-thread only. Allocates nothing.
*/
class GrooveEngine
{
public:
    static constexpr int queueSize = 4096;

    struct Settings
    {
        GrooveTemplate groove;
        double stepQuarters = 0.25;         // grid step in quarter notes (1/16 = 0.25)
        double samplesPerQuarter = 24000.0;
        float timingAmount = 1.0f;          // 0 .. 1.3
        float velocityAmount = 1.0f;        // 0 .. 1
        float lengthAmount = 1.0f;          // 0 .. 1
        float quantize = 0.0f;              // 0 .. 1
        float window = 0.5f;                // 0.1 .. 0.5 of a step
        double humanizeSamples = 0.0;       // +/- random timing
        int humanizeVelocity = 0;           // +/- random velocity
        int lookaheadSamples = 0;           // the reported latency; 0 = lookahead off
    };

    void setSettings (const Settings& s) noexcept  { settings = s; }
    const Settings& getSettings() const noexcept   { return settings; }

    /** The delay every event gets before its own shift, for the current settings. */
    int baseDelay() const noexcept;

    /** Starts a block. `blockStart` is the absolute sample of its first sample;
        `blockPpq` the host position there, ignored when not playing. Events must then
        be fed in time order. */
    void beginBlock (std::int64_t blockStart, double blockPpq, int numSamples, bool playing) noexcept;

    void noteOn (int offset, int channel, int pitch, int velocity, juce::MidiBuffer& out);
    void noteOff (int offset, int channel, int pitch, juce::MidiBuffer& out);

    /** Any non-note message up to 3 bytes. Longer ones (sysex) go straight out. */
    void passThrough (int offset, const juce::MidiMessage&, juce::MidiBuffer& out);

    /** Emits everything due in this block. */
    void endBlock (juce::MidiBuffer& out);

    /** Transport stop or jump: ends every note that has started, drops everything else. */
    void flush (int offset, juce::MidiBuffer& out);

    /** Forgets everything without emitting anything. */
    void reset() noexcept;

    /** Seeds the humanize random generator, for repeatable tests. */
    void setRandomSeed (juce::int64 seed) noexcept  { random.setSeed (seed); }

    //==============================================================================
    /** The template step under the playhead at the start of the block, -1 when stopped. */
    int getCurrentStep() const noexcept       { return currentStep; }

    /** How many notes wanted more early pull than the lookahead allows. */
    int getClampedCount() const noexcept      { return clampedCount; }

private:
    enum class Kind : std::uint8_t { noteOff = 0, other = 1, noteOn = 2 };   // order at equal times

    struct Pending
    {
        std::int64_t time = 0;
        std::int64_t sequence = 0;
        int serial = -1;            // which note this belongs to; -1 for none
        Kind kind = Kind::other;
        std::uint8_t channel = 0;   // 0-based
        std::uint8_t pitch = 0;
        std::uint8_t size = 0;
        std::array<std::uint8_t, 3> bytes {};
    };

    struct Voice
    {
        bool held = false;
        int serial = -1;
        std::int64_t arrival = 0;   // when the note-on came in
        std::int64_t onTime = 0;    // when it is (or was) played
        float lengthFactor = 1.0f;
    };

    static Pending makeEvent (Kind, std::int64_t time, int serial, int channel, int pitch,
                              int size, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept;

    void push (Pending, juce::MidiBuffer& out);
    void emitNow (const Pending&, int offset, juce::MidiBuffer& out) const;
    void resolveSamePitch (int channel, int pitch, std::int64_t onTime);
    void removeSerial (int serial) noexcept;
    bool onIsPending (int serial) const noexcept;
    Voice& voiceFor (int channel, int pitch) noexcept;

    Settings settings;
    std::array<Pending, queueSize> queue;
    int queueCount = 0;
    std::array<Voice, 16 * 128> voices;
    std::array<int, queueSize> due {};

    std::int64_t blockStart = 0;
    int blockLength = 0;
    double blockPpq = 0.0;
    bool playing = false;
    int base = 0;

    std::int64_t nextSequence = 0;
    int nextSerial = 0;
    int currentStep = -1;
    int clampedCount = 0;

    juce::Random random;
};
