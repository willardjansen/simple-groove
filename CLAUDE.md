# Working in this repo

A JUCE 9 VST3 that grooves MIDI in real time. Read `README.md` for the model and
`SPEC.md` for the plan and what is done.

## Build and test

```powershell
.\build.ps1          # configure if needed, build Release, run tests, install
```

CMake is **not on PATH**. Use `C:\Program Files\CMake\bin\cmake.exe` if invoking it
directly. Generator `Visual Studio 17 2022 -A x64`.

**Run `GrooveTest.exe` after every change to the engine or processor.** A clean compile
is not evidence the timing is right.

Installing fails while a host has the plugin open. Ask for the host to be closed rather
than retrying.

## Conventions

- JUCE house style: `juce::` qualified, no `using namespace`, Allman braces, space before
  the argument paren, 4 spaces.
- Keep `juce_recommended_warning_flags` clean.
- Audio-thread code allocates nothing. The editor reads processor state through atomics
  or parameters only.
- Tests set every setting they depend on explicitly. Processor tests must call
  `setRateAndBufferSizeDetails` before `prepareToPlay`, as hosts do.

## Invariants: do not "simplify" these away

- **Times are absolute sample counts**, running on across blocks and loop wraps. A loop
  wrap must not flush the queue, or a note delayed past the loop end is lost or cut.
  `testLoopWrapKeepsDelayedNotes` pins it.
- **A note-off is placed relative to its own note-on**, never by its own grid position, so
  pairs can't cross.
- **Same pitch:** a new note-on moves a later pending off of that pitch to itself, and
  drops a pending note of that pitch that would start after it.
- **The engine uses the latency already reported**, not the Lookahead parameter. The
  host only compensates what it has been told, and the change reaches it asynchronously.
- **Link groups are message-thread only** and synced from the processor's timer. A group
  whose last member leaves is cleared, so a project opened later in the same host
  session doesn't inherit the previous one's groove. `testLinkedInstances` pins both.
- The Custom template is shared through Link and saved in state; the audio thread only
  ever try-locks it.
- The Groove, Grid and Link choice lists are stored by index in users' projects. Add items only
  at the end, or rename the parameter ID.
- Ships as `IS_SYNTH` with a silent bus. Do not set `IS_MIDI_EFFECT`: VST3 has no MIDI
  effect category, and the plugin would load as an audio effect that never receives
  notes.
