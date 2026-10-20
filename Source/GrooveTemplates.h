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

#include <juce_core/juce_core.h>

#include <array>
#include <optional>

//==============================================================================
/** One step of a groove: how far a note on this step moves, and what happens to its
    velocity and length. */
struct GrooveStep
{
    float timing = 0.0f;     // fraction of a step, -0.5 .. 0.5; positive is late
    float velocity = 1.0f;   // multiplier, 0 .. 2
    float length = 1.0f;     // multiplier, 0.5 .. 2
};

/** A loop of steps on the grid. Step i applies to every grid position p with
    p mod numSteps == i. */
struct GrooveTemplate
{
    static constexpr int maxSteps = 32;

    std::array<GrooveStep, maxSteps> steps {};
    int numSteps = 16;

    const GrooveStep& stepAt (long long gridIndex) const noexcept
    {
        const auto i = (int) (((gridIndex % numSteps) + numSteps) % numSteps);
        return steps[(size_t) i];
    }

    /** The most negative timing offset, as a positive number of steps (0 if none). */
    float maxEarlySteps() const noexcept;

    /** Compares the steps in use; anything past numSteps is ignored. */
    bool operator== (const GrooveTemplate&) const noexcept;
    bool operator!= (const GrooveTemplate& other) const noexcept  { return ! operator== (other); }
};

//==============================================================================
namespace GrooveTemplates
{
    /** The Groove-parameter choices. Add only at the end: the index is stored in users'
        projects. The last one is the user's own template. */
    juce::StringArray getNames();

    /** The Groove index of the user's template, which the processor holds. */
    constexpr int customIndex = 6;

    /** Builds factory template `index`. `swing` (0.5 .. 0.75) shapes the Swing ones.
        `customIndex` gives a straight template. */
    GrooveTemplate make (int index, float swing);

    /** A copy of `t` with `numSteps` steps, repeating its pattern to fill new ones. */
    GrooveTemplate resized (const GrooveTemplate& t, int numSteps);

    /** Round-trips a template through text, for saving with the project. */
    juce::String toString (const GrooveTemplate&);
    std::optional<GrooveTemplate> fromString (const juce::String&);

    /** MPC-style swing: the second step of each pair sits at `swing` of the pair, so
        0.5 is straight and 0.6667 is a triplet feel. Returns the offset in steps. */
    float offsetForSwing (float swing) noexcept;
}
