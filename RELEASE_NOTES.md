## Simple Groove 0.1.1

The first macOS build. The plugin itself is unchanged from 0.1.0, so on Windows there is no
need to update.

- **macOS download**, VST3, universal (Apple Silicon and Intel), for macOS 11 or later.
  It is not notarised, so you need to clear the quarantine flag once: see `INSTALL.md`.

## Simple Groove 0.1.0

The first release: a VST3 that applies swing and groove templates to MIDI in real time,
in the spirit of Ableton's Groove Pool. The notes in your part are never changed, so you
can push the swing harder into a chorus and straighten it again after.

- **Six built-in grooves:** Swing, Swing + accents, Laid back, Pushed, Drunk and Accents
  only, on a 1/8, 1/16, 1/16T or 1/32 grid.
- **Draw your own.** Timing, velocity and length per step, 4 to 32 steps. Editing a
  built-in groove makes a Custom copy, which is saved with the project.
- **One groove across the whole project.** Set tracks to the same Link letter (A–D) and
  they share one groove. Each track still plays its own MIDI, with its own amounts.
- **Lookahead** lets the groove pull notes *earlier* as well as later, using 60 ms of
  latency that the DAW compensates. Turn it off while recording live.

**Tested only in Cubase on Windows.** Ableton Live and Bitwig should work but are
untested. The macOS build (universal) has not been tested in a DAW
yet. See `INSTALL.md` in the download for setup.
