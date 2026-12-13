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

## Reverse Reverb (module B)
- **Swell Into Note adds latency of about 2.25 × the swell length**: 1/4 note at 90 BPM = 1.5 s, 1/2 note = 3.0 s, 1 bar = 6.0 s. Your DAW compensates on playback, so everything stays in time. But it can't be used while recording through the plugin. Use **Reversed Tail** (zero latency) for that, or Capture.
- **Latency only changes while the transport is stopped** (and on the first block after loading). If you change the swell length or the song tempo while playing, the current latency is kept and the swell is shortened to fit. Stop and start playback to apply the new length.
- **"Phrases" decides what counts as a phrase start:** a word after at least 150–500 ms of quieter audio (−20 dB below that window's loudest moment). Very breathy or noisy gaps may not count as quiet. Use "Always" or Capture swells then.
- **The swell peaks about 40 ms before the word.** That's the reverb's own build-up time. It keeps the swell from smearing over the first consonant. Use GAP to push it further ahead.
- **Capture swells are built from the first word of the take**, or from the first word after the purple marker if you click in the Capture waveform. Swell files are exactly one LENGTH long plus a short fade, so drop them that length before the word.
- **Bypass keeps the latency** (the dry signal stays delayed) so tracks stay aligned.

## General
- **Live display** shows the last 6 seconds. With long Swell latencies (over about 5 s), the input lane only shows the most recent part, because it is shifted to line up with the output.
- **Presets** store every sound setting. The Capture TEMPO and the momentary STUTTER/LATCH buttons are left out on purpose.
- **Loading a preset changes many parameters at once**, so DAWs recording automation will record them all. Load presets with automation write off.
