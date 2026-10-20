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

#include <array>

//==============================================================================
/** The groove that linked instances share: one slot per link group (A, B, C, D).

    Every instance in the host process sees the same registry (held through a
    juce::SharedResourcePointer), so this only links instances the host runs in one
    process. Cubase and Live do; Bitwig depends on its plug-in hosting mode.

    Message thread only. Each instance syncs with its group from a timer: if the group
    has moved on since it last looked, it adopts the group's groove; otherwise, if its
    own groove differs, it publishes it. The version number tells the two apart.
*/
struct GrooveLinkRegistry
{
    static constexpr int numGroups = 4;

    struct Shared
    {
        int version = 0;        // 0: nobody has published yet
        int groove = 0;
        float swing = 0.6f;
        int grid = 1;
        GrooveTemplate custom;
        int members = 0;
    };

    std::array<Shared, numGroups> groups;
};
