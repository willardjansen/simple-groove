# Simple Groove: spec

Simple Groove applies swing and groove templates to MIDI in real time, without changing
the notes in the part. Everything can be tweaked or automated while the track plays,
which Cubase's groove quantize (destructive) can't do. It follows the Simple Arp / Simple
Ratchet conventions: JUCE 9, VST3 shipped as an Instrument, AGPLv3, tag-driven releases.

Status markers: **[done]** is in the scaffold, **[v1]** is still to do for 1.0,
**[later]** is after 1.0.

## 1. Signal flow

MIDI in → match each note to the nearest grid step → apply that step's timing, velocity
and length → MIDI out to a downstream instrument track (same routing as the other
plugins). **[done]**

## 2. Groove model

A **template** is a loop of N steps (default 16) on the chosen grid. Each step holds:

- **Timing**: an offset as a fraction of a step, −50% to +50%
- **Velocity**: a multiplier, 0–200%
- **Length**: a multiplier, 50–200%

Template sources:

- Classic swing generator: 1/8 or 1/16 grid, swing 50–75% MPC-style. **[done]**
- A small factory set of feels. **[done]**, values open to tuning by ear.
- An editable template ("Custom"): draw steps in the editor, saved with the project. Editing a factory groove copies it to Custom first. **[done]**
- Drop a MIDI clip onto the plugin to extract its groove. **[later]**
- Import Ableton `.agr` groove files (XML wrapping a MIDI clip). **[later]**

## 3. Controls (all automatable) **[done]**

| Control | Range | Notes |
|---|---|---|
| Groove | factory list | Which template |
| Swing | 50–75% | Used by the Swing templates |
| Timing amount | 0–130% | Overshooting past 100% exaggerates the feel, like Ableton's Groove Pool |
| Velocity amount | 0–100% | |
| Length amount | 0–100% | |
| Quantize first | 0–100% | Pulls notes toward the grid before the groove is applied |
| Capture window | 10–50% of a step | Notes further off the grid pass through untouched |
| Random timing | 0–20 ms | Humanize |
| Random velocity | 0–20 | Humanize |
| Grid | 1/8, 1/16, 1/16T, 1/32 | |
| Lookahead | Off / On | See §4 |

## 4. Moving notes earlier

- **Lookahead off (default):** zero latency, so the plugin can only delay. All offsets are
  shifted so the earliest possible one lands at 0: the groove keeps its internal feel but
  the whole track sits that much late against other tracks. The editor shows by how much.
  **[done]**
- **Lookahead on:** the plugin reports a fixed 60 ms latency and the host compensates,
  allowing real early offsets down to −60 ms. It is fixed rather than tempo-dependent
  because hosts handle latency changes badly mid-playback. An offset that wants more
  pull is clamped, and the editor counts how often that happened. **[done]**
- **Live playing:** lookahead adds input lag. Turn it off while recording, or use
  Cubase's Constrain Delay Compensation. **[done]** (INSTALL.md)

## 5. Scheduler rules **[done]**

- Positions come from the host's musical position (PPQ). With the transport stopped,
  everything passes straight through.
- A note-off is placed relative to its own note-on (original length × length factor),
  so pairs never cross.
- Same pitch: if a moved note-on lands before a pending note-off of the same pitch, that
  off moves to the new on. If it lands before a pending *on* of the same pitch, the
  earlier note is dropped entirely.
- Transport jump or stop: note-offs for everything sounding, and the queue is cleared.
  A loop wrap is *not* a jump: notes delayed past the loop end still play.
- Other MIDI (CC, bend, aftertouch) is delayed by the base delay only, so it stays in
  time with the un-grooved grid. It isn't grooved itself.

## 6. UI

- Step view: timing offsets as bars above/below a centre line, then velocity and length
  lanes, playhead on the current step. **[done]**
- Drag to draw steps (across steps too), Alt-drag to reset, Steps (4–32) and Reset. **[done]**
- Undo for template edits. **[later]**
- Drop zone for MIDI clips and `.agr`. **[later]**

## 7. State and presets

- All parameters are saved with the project. **[done]**
- The Custom template is saved with the project. **[done]**
- User presets as JSON in `~/Documents/Simple Groove/Grooves/`. **[later]**

## 7b. Linking tracks **[done]**

Each track has its own Simple Groove and plays its own MIDI. Instances set to the same
**Link** letter (A–D) share one groove: Groove, Swing, Grid, Steps and the Custom steps.
The amounts (Timing, Velocity, Length), Quantize, Window, humanize and Lookahead stay per
track. Joining a letter takes on that letter's groove; the window shows how many tracks
share it.

Links only reach instances in the same host process. Cubase and Live run plug-ins in one
process; Bitwig depends on its plug-in hosting mode. If the count stays at "1 track" with
several linked, the host is separating them.

- MIDI export of the groove for Cubase's Quantize Panel (commit it into parts). **[later]**

## 8. Formats and hosts

- VST3 (Instrument category), tested in Cubase, Ableton Live 12 and Bitwig. **[v1]**
- CLAP for Bitwig. **[later]**
- README routing walkthroughs for all three DAWs. **[v1]**

## 9. Tests

- Headless scheduler tests (`GrooveTest`): offsets, clamping, loop wrap, same-pitch
  overlap, note-off pairing, block-size independence. **[done]**
- Real-DAW check: a 16th hi-hat loop against a click at 70/120/174 BPM, lookahead on and
  off, then confirm lookahead lines up with other tracks in Cubase. **[v1]**

## 10. Open questions

1. Lookahead defaults to **Off** for now. Should it be On (better for producing, worse
   for playing live)?
2. Per-pitch filtering (groove only the hats in a drum part)? Adds a key-range control.
3. `.agr` import in v1 rather than later?
4. **To verify in each host:** with lookahead on, does the host report the playhead
   position of the compensated (early) input or of the output? Grid matching assumes the
   former. A hi-hat loop that grooves correctly with lookahead off but lands on the wrong
   steps with it on would mean the latter.
