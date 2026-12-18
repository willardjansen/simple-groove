# Simple Groove: installing and routing

Applies swing and groove templates to MIDI in real time.

---

## Install

### Windows

Unzip and put `Simple Groove.vst3` in:

```
C:\Program Files\Common Files\VST3\
```

Then rescan plugins in your DAW.

### macOS

The build is universal (Apple Silicon and Intel) and needs macOS 11 or later. It has not
been tested in a DAW on macOS yet. Unzip and put `Simple Groove.vst3` in:

```
/Library/Audio/Plug-Ins/VST3/
```

To install for your user only, use the same folders under `~/Library/Audio/Plug-Ins/`.

The build is not signed with a Developer ID or notarised, so macOS blocks a downloaded
copy and your DAW may report it as broken. Clear the quarantine flag once, in Terminal:

```
xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Simple Groove.vst3"
```

Then rescan plugins in your DAW.

---

## It's an instrument that emits MIDI, so route it that way

VST3 has no category for plugins that only make MIDI, so Simple Groove ships as an
*Instrument*. It outputs silence and sends MIDI. You'll find it under instruments, and it
needs two tracks.

### Cubase / Nuendo (tested in Cubase)

1. Create an instrument track with **Simple Groove** on it. Draw or record your part on
   this track.
2. On the synth's track, set **MIDI input** to **Simple Groove**.
3. Turn monitoring on for the synth's track.

### Ableton Live (untested)

1. Create a MIDI track with **Simple Groove** on it.
2. Create a second MIDI track with your synth. Set its **MIDI From** to the Simple Groove
   track, and in the dropdown underneath pick **Simple Groove**.
3. Arm the second track, with **Monitor** set to `In` or `Auto`.

### Bitwig Studio (untested)

Put **Simple Groove** before your synth on the same track. Bitwig passes a plugin's MIDI
output on to the next device.

---

## Controls

| Control | What it does |
| --- | --- |
| **Groove** | The template: Swing, Swing + accents, Laid back, Pushed, Drunk, Accents only, or Custom (your own). |
| **Step lanes** | Draw timing (up is late), velocity and length per step. Alt-drag resets. Drawing on a built-in groove copies it to Custom first, so the original is never lost. |
| **Steps / Reset** | How many steps the groove spans before it repeats. Reset straightens it. |
| **Link** | Put Simple Groove on every track you want in the same feel and set them all to the same letter. They share the groove; each track still plays its own MIDI, with its own Timing, Velocity and Length. Joining a letter takes on that letter's groove. |
| **Grid** | Which notes count as steps: 1/8, 1/16, 1/16T or 1/32. |
| **Swing** | For the Swing grooves: where the second note of each pair falls. 50% is straight, 66.7% a triplet feel. |
| **Timing** | How much of the groove's timing to apply. Past 100% exaggerates it. |
| **Velocity** | How much of the groove's accents to apply. |
| **Length** | How much of the groove's note-length changes to apply. |
| **Quantize** | Pulls notes onto the grid first. |
| **Window** | Notes further than this from a grid step are left alone. |
| **Rnd time / Rnd vel** | Random timing and velocity, for a looser feel. |
| **Lookahead** | Lets the groove pull notes *earlier* by delaying the track 60 ms, which the DAW compensates. Without it, the whole part sits slightly late (the window says how much). **Turn it off while recording live**, or you'll feel the delay. |

---

Free and open source under the GNU AGPLv3.
