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

#include "GrooveTemplates.h"

float GrooveTemplate::maxEarlySteps() const noexcept
{
    auto early = 0.0f;

    for (int i = 0; i < numSteps; ++i)
        early = juce::jmax (early, -steps[(size_t) i].timing);

    return early;
}

//==============================================================================
namespace GrooveTemplates
{

juce::StringArray getNames()
{
    return { "Swing", "Swing + accents", "Laid back", "Pushed", "Drunk", "Accents only" };
}

float offsetForSwing (float swing) noexcept
{
    return (juce::jlimit (0.5f, 0.75f, swing) - 0.5f) * 2.0f;
}

GrooveTemplate make (int index, float swing)
{
    GrooveTemplate t;
    t.numSteps = 16;

    const auto swingOffset = offsetForSwing (swing);

    for (int i = 0; i < t.numSteps; ++i)
    {
        auto& s = t.steps[(size_t) i];
        const auto offbeat = (i % 2) == 1;
        const auto downbeat = (i % 4) == 0;

        switch (index)
        {
            case 0:     // Swing
                s.timing = offbeat ? swingOffset : 0.0f;
                break;

            case 1:     // Swing + accents
                s.timing = offbeat ? swingOffset : 0.0f;
                s.velocity = downbeat ? 1.15f : (offbeat ? 0.8f : 1.0f);
                break;

            case 2:     // Laid back: everything a little late, offbeats more so
                s.timing = offbeat ? 0.18f : 0.06f;
                s.velocity = offbeat ? 0.85f : 1.0f;
                break;

            case 3:     // Pushed: offbeats rush
                s.timing = offbeat ? -0.12f : 0.0f;
                s.velocity = offbeat ? 1.05f : 1.0f;
                break;

            case 4:     // Drunk: irregular, mostly late
            {
                static constexpr float timing[] = { 0.0f, 0.14f, -0.04f, 0.22f, 0.02f, 0.10f, -0.06f, 0.18f,
                                                    0.0f, 0.16f, -0.02f, 0.24f, 0.04f, 0.08f, -0.08f, 0.20f };
                static constexpr float velocity[] = { 1.1f, 0.8f, 0.95f, 0.75f, 1.0f, 0.85f, 0.9f, 0.7f,
                                                      1.05f, 0.8f, 0.9f, 0.8f, 1.0f, 0.75f, 0.95f, 0.7f };
                s.timing = timing[i];
                s.velocity = velocity[i];
                break;
            }

            case 5:     // Accents only: velocity, no timing
                s.velocity = downbeat ? 1.2f : (offbeat ? 0.75f : 0.95f);
                break;

            default:
                break;
        }
    }

    return t;
}

} // namespace GrooveTemplates
