# Known limitations

Updated every phase.

## Stutter (module A)
- **Pattern mode needs the host transport running** and Time = Sync. When the transport is stopped, the pattern is idle. The pad, MIDI and auto triggers still work.
- **Quantize only applies while the host is playing.** When stopped, triggers start immediately.
- **"Live" slices:** the first repeat *is* the live vocal, so pitch, reverse and pan start from the second repeat.
- **Pitch is tape-style varispeed.** Pitch and timbre change together (the classic stutter-riser and tape-drop sound). Total shift is limited to ±24 semitones.
- **Rolls toward *longer* rates** (e.g. 1/32 → 1/8) only switch when the stutter is back on that rate's grid, so a slow-down ramp can hold a rate slightly longer than its share. Speed-up rolls (the normal case) are always exact.
- **Swing combined with a roll** can push repeats off the straight grid. That's intended as a feel effect.
- **MIDI-note trigger in Logic (AU):** the AU is a normal audio effect (`aufx`), so Logic won't send it MIDI. In Logic, use the STUTTER/LATCH parameters (automation, Smart Controls or a controller mapping). The MIDI note works in VST3 hosts (Ableton, FL Studio, Reaper, Cubase, etc.) when MIDI is routed to the plugin.
- **Ring buffer is 8 s.** "Just Sung" slices and auto phrase-end can reach back at most about 7 s.

## General
- Module B (Reverse Reverb) is not implemented yet (Phase 3).
- The UI is functional but not final (Phase 4). The waveform display, presets and full visual design come in Phase 4.
