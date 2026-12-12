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

## Capture (record → play through FX → save/drag)
- **Takes are up to 32 s** and live in memory. They are **not saved with your DAW session or project**, so save or drag the result before closing.
- **The FX file is whatever played last.** It's recorded during the most recent PLAY FX pass. If you stop halfway, only the part that played is saved. With LOOP on, each loop overwrites the previous pass.
- **Standalone app:** JUCE mutes the mic by default to avoid feedback. Click **Settings…** and untick the mute option, and use headphones.
- **Drag to DAW** writes the WAV to `Music/Mocean Vocal FX 1` and drags that file. Most DAWs accept it (Ableton, FL Studio, Logic, Reaper, Studio One). If a DAW won't accept the drop (Pro Tools can be strict), use SAVE… and import the file.
- **Stutter tempo while previewing:** the DAW's tempo is used if it reports one. Otherwise the TEMPO box (default 90 BPM) sets the beat grid, so the pattern and quantize still work in the standalone app.

## General
- Module B (Reverse Reverb) is not implemented yet (Phase 3).
- The UI is functional but not final (Phase 4). The waveform display, presets and full visual design come in Phase 4.
