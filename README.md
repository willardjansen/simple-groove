# Simple Groove

A free VST3 that applies swing and groove templates to MIDI in real time, without
changing the notes in the part, in the spirit of Ableton's Groove Pool. Cubase's groove
quantize rewrites the notes. This one is live and automatable, so you can swing a part
harder into a chorus and straighten it again after.

The full design is in [SPEC.md](SPEC.md), which also marks what is done and what is still
to come.

## How it works

Each note is matched to the nearest grid step (1/8, 1/16, 1/16T or 1/32). The groove
template says how far a note on that step moves, and how its velocity and length change.
The Timing, Velocity and Length knobs set how much of each to apply.

A plugin can't play a note before it arrives, so moving notes *earlier* needs a head
start:

- **Lookahead off (default):** no latency. Everything is delayed by the largest early pull
  the settings can ask for, so the groove is right but the part sits slightly late
  against other tracks. The plugin window says by how much.
- **Lookahead on:** the plugin reports 60 ms of latency, the host compensates, and early
  offsets are real. Pulls beyond 60 ms are clamped and counted in the window.

With the transport stopped there's no grid, so notes pass straight through.

## Routing

It ships as an *Instrument* that outputs silence and sends MIDI, the same as Simple Arp
and Simple Ratchet: VST3 has no MIDI-effect category. See [INSTALL.md](INSTALL.md).

## Building

Windows, Visual Studio 2022, CMake:

```powershell
.\build.ps1          # configure if needed, build, run GrooveTest, install the VST3
```

JUCE 9.0.1 is used from a local `JUCE/` checkout if present (gitignored), otherwise
fetched. No JUCE patch is needed.

## Status

The engine, transport handling, factory grooves, the groove editor (Custom) and linked
tracks (one groove across many tracks) are done, with 59 headless checks. Timing,
velocity, the groove editor and Link are confirmed in Cubase. Tested in Cubase on macOS,
and in Cubase, Bitwig and Ableton Live on Windows.

## Licence

GNU AGPLv3, as JUCE's free licence requires. See [LICENSE](LICENSE).
