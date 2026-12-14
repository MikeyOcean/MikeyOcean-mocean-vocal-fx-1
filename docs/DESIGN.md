# Design Doc — Phase 0
**Plugin:** Mocean Vocal FX 1 · **Maker:** Mikey Ocean
**IDs:** manufacturer code `Mkoc` · plugin code `Mvf1` · bundle ID `com.mikeyocean.moceanvocalfx1`
**Modules:** A = STUTTER · B = REVERSE REVERB
**Status:** Phase 0 approved — no plugin code written yet
**Date:** 2026-12-08

---

## 1. Reference study

### Backverb (Yoshi Audio) — reverse reverb
**What it does:** It's a *capture-and-render* tool, not a live insert effect. You press **Capture** and play the vocal from your session. Then you shape the result (Length 1/4, 1/2 or 1 bar, Size, Tone, Width, plus a Tremolo of Off/1/8/1/16/1/32 with Depth and Output), **Preview** it, and **drag a finished WAV** into the DAW. It replaces the manual chore of adding reverb, bouncing, reversing, positioning, trimming and fading. It has Vocal and Instrument "source" modes. The page doesn't mention latency, because an offline render has none.

**What we take:**
- The **Capture button** (Mikey's favourite part). Because the plugin has the *whole* captured phrase, it can render a perfect swell that lands exactly on the word, with zero latency at playback time.
- Bar-based Length (1/4, 1/2, 1 bar) as the main control. Musicians think in bars, not milliseconds.
- **Tremolo/chop on the swell** (1/8, 1/16, 1/32). It's cheap to build and very "now". We'll add it as an option.
- **Drag-to-DAW** of the rendered audio.
- A small set of macro controls (Size, Tone, Width) on the front, with the detailed controls one layer down.

### StutterVox (Yoshi Audio) — vocal stutter
**What it does:** It's also capture-based. You capture a vocal, pick a word, and set Repeats (2, 4, 8) and Rate (1/16, 1/8). The plugin builds a stutter locked to the grid, with tempo read from the host. Per-repeat Fade In shape, Pan, and Effects (Phone, Chorus, Backverb) are available, and you drag the result into the DAW. The product page has a before/after A/B demo.

**What we take:**
- **Word-level capture:** pick a word, and the plugin auto-aligns the stutter to the grid.
- **Repeats × Rate** as the two headline controls, plus a **build-up**: rate goes from 1/8 to 1/16 to 1/32 across the repeats, the classic rap stutter roll. StutterVox doesn't spell out a build-up curve. **We make it a first-class feature.**
- Per-repeat **Fade shape** and **Pan**.
- **Before/After** toggle in the UI. It's useful in our plugin too.
- An effects send from the stutter into module B (the backverb), which is the natural A → B link.

### The design consequence
Both references are **offline capture tools**. Mikey's spec asks for **live, real-time insert effects** (host sync, auto-trigger, step sequencer, PDC). These fit together well, so the plugin will have **two workflows sharing one DSP core**:

| Workflow | How it works | Best for |
|---|---|---|
| **LIVE** | Real-time insert: tempo-synced, triggered manually, automatically, or by pattern | Automating stutters across a whole song, playing it live, reverse reverb on a whole vocal bus |
| **CAPTURE** | Capture a phrase, render it in the background, preview, drag a WAV to the DAW | One-off transitions into hooks. A perfect reverse swell with no latency in the session |

We won't copy any code, presets, names or UI assets from Yoshi. All DSP and UI will be original.

---

## 2. Signal flow

```
                    ┌────────────────────────── PLUGIN ───────────────────────────────┐
 Host audio in ──►  │ Input trim ─► [Capture recorder (ring, 30 s)] ──► Offline Renderer │──► WAV (drag to DAW)
 (mono/stereo)      │      │                                     (bg thread)  │        │
                    │      ▼                                                  ▼        │
                    │  ┌──────────── MODULE A: STUTTER ───────────┐   Preview player   │
                    │  │ Ring buffer ─► Slice engine ─► per-repeat │        │           │
 Host playhead ───► │  │ (pitch/rev/fade/pan) ─► HP/LP ─► A mix    │        │           │
 (BPM, ppq, play)   │  └─────────────┬──────────────────────────────┘        │           │
 MIDI in (trigger)  │       Trigger: Manual | Auto | Pattern                 │           │
                    │                ▼  (routing: A→B serial | parallel | B→A)           │
                    │  ┌──────────── MODULE B: REVERSE REVERB ─────┐         │           │
                    │  │ Mode: Swell-Into-Note (lookahead, PDC)    │         │           │
                    │  │       Reversed-Tail   (zero latency)      │         │           │
                    │  │ Window buffer ─► FDN reverb ─► reverse ─► │         │           │
                    │  │ crossfade ─► tremolo ─► cuts ─► width ─►  │         │           │
                    │  │ B mix                                     │         │           │
                    │  └─────────────┬──────────────────────────────┘        │           │
                    │                ▼                                        ▼           │
                    │       Latency-aligned dry ─► Output gain ─► Bypass xfade ─► Out    │
                    └────────────────────────────────────────────────────────────────────┘
```

- **Routing (default A → B serial):** stutter repeats feed the reverse reverb, so the swell grows out of the stutter. Parallel and B → A are alternatives.
- **Dry-path alignment:** when module B is in Swell mode, the whole plugin (dry signal and A) is delayed by the reported latency, so everything stays in sync after PDC.
- **A/B enable:** each module has its own on/off with a click-free 10 ms crossfade, a solo, and a Before/After toggle.

---

## 3. Module A — Stutter DSP

### 3.1 Core
- **Capture ring buffer:** stereo, pre-allocated in `prepareToPlay`, sized for the worst case: 4 s × the maximum sample rate (192 kHz). That covers a 1/4 note at 20 BPM plus headroom. It records continuously.
- **Slice engine:** on a trigger, it freezes a slice. The default **slice start** is the grid-quantised point *before* the trigger, so the repeated audio is the word that was just sung. An option grabs "from trigger" instead. **Slice length** is the current rate. The engine then plays **N repeats** (2, 4, 8, 16 or ∞ while held/latched) using **up to 4 overlapping voices**, which allow crossfaded repeat boundaries and pitch-shifted repeats.
- **Tempo math (unit-tested):**
  `samplesPerBeat = sr · 60 / bpm`
  `sliceLen = samplesPerBeat · 4 · division`, where division is 1/4, 1/8, … 1/64
  Triplet: × 2/3. Dotted: × 3/2. Swing: every odd repeat is delayed by `swing · sliceLen/2`.
  Grid position comes from `ppqPosition` when the host is playing. When it's stopped, an internal clock runs from the last known BPM.
- **Free mode:** slice length in ms (10 to 2000 ms) when there's no host tempo or the user picks Free.

### 3.2 The build-up / roll (key feature)
**Rate Ramp:** the start and end rates (for example 1/8 → 1/32), with a curve (linear, exponential, steps) and a ramp length in beats or bars. Each new repeat takes the rate given by the curve at that point in time, snapped to grid subdivisions, so it stays musical. The **Gain ramp** and **Pitch ramp** follow the same curve. This makes the "8th notes into 16ths into 32nds" rap roll into the next line from one button press.

### 3.3 Per-repeat shaping
| Control | Behaviour |
|---|---|
| Decay | Gain multiplier per repeat (0 to -12 dB per repeat) |
| Pitch step | -12 to +12 st per repeat. Ramp option. Done by varispeed resampling (Hermite or 4-point cubic) so the repeat keeps its slice length (tape-style) |
| Reverse | Off, all, or alternate repeats |
| Gate | 5 to 100 % of the slice. A shorter gate makes choppier repeats |
| Swing | 0 to 75 % |
| Pan | Spread, or ping-pong L/R, with a width amount |
| Fade shape | Linear, equal-power, or exponential fade-in across the repeats ("swell in") |
| Slice-edge crossfade | Equal-power raised cosine, 1 to 10 ms (default 3 ms), on every slice start, end and gate edge. The test checks for no discontinuity larger than a threshold |
| Filter | TPT state-variable HP and LP on the stutter signal only, smoothed |
| Mix | Dry/wet. Plus a "duck dry while stuttering" option (default on, which is the usual rap sound) |

### 3.4 Triggers
- **Manual:** `stutterHold` (momentary) and `stutterLatch` are both host-automatable bool parameters. Most DAWs can then MIDI-map them. A built-in **MIDI note trigger** is also included (default C1, learnable). Some hosts such as FL Studio and Ableton need MIDI routed to an effect. This will be documented.
- **Auto:** an envelope follower with threshold, hold and release, with two sub-modes:
  - *Phrase end:* the level drops below threshold for longer than Hold, which fires a stutter of the last slice so it leads into the next line.
  - *Transient:* detects onset using spectral-flux-lite (fast/slow envelope ratio), with a re-trigger cooldown.
- **Pattern:** 8 or 16 steps. Each step has on/off and a probability (0 to 100 %). Step length equals the rate. The pattern is locked to host ppq. Randomness is seeded by the bar number, so a render is **repeatable** (same output on every bounce). A "Re-roll" button picks a new seed.

---

## 4. Module B — Reverse Reverb DSP

### 4.1 Reverb core (original, tunable)
An **8-line FDN**:
- Input diffuser: 4 stages of Hadamard-mixed delay diffusion with randomised, mutually-prime delays.
- Householder feedback matrix.
- Per-line **modulated** delays: slow, slightly detuned LFOs, which avoid metallic ringing on vocals.
- Per-line one-pole **damping** (frequency-dependent RT60).
- **Size** scales all delay lengths. **Decay** sets RT60 directly through the per-line gains `g = 10^(-3·len/(RT60·sr))`.
- Stereo out from orthogonal taps. **Width** uses mid/side.

A Dattorro-style plate can be added later as a second "Plate" character. The FDN is built first because it gives the smoothest swell on vocals.

### 4.2 Mode "Swell Into Note" (lookahead, latency)
- Input is cut into windows of length **W** (synced: 1/4 or 1/2 note, 1/2 or 1 bar; or 50 to 4000 ms).
- For each window *k*: the window's audio is fed into a dedicated render reverb instance plus a tail of length W. The result is reversed, faded with an equal-power fade, and scheduled so **its peak ends exactly where window k's dry audio begins**.
- **Why the latency is 2·W:** to play the swell *before* the word, the plugin needs the word's whole window (W), then a further W of output time to play the swell. So the reported latency is `2·W + one block margin`. For example, W = 1/4 note at 90 BPM gives about 1.33 s of latency.
- **Render cost:** the tail is rendered faster than real time, spread across the next blocks. This uses a fixed CPU budget per block, with no spikes and no allocation.
- **Phrase-aware option:** windows can align to detected onsets instead of the grid, so swells hit words, not bar lines (at the cost of more variance).
- Neighbouring windows overlap and crossfade (the "crossfade between chunks" control).
- **Tradeoffs:** sample-accurate swells into every word, but a large latency. The host compensates on playback, but the mode is **unusable while tracking**. Latency changes when W or BPM changes. Many hosts only re-read latency when playback stops, so we **only update latency when stopped** and otherwise hold the last value (documented).

### 4.3 Mode "Reversed Tail" (zero latency)
- The reverb runs live. Its tail from the last window (or since the last phrase end) is captured into a buffer and played **reversed into the next window or phrase**.
- **Tradeoffs:** no latency, so it's safe for tracking and live use. But the swell comes from *what was just sung*, not from the coming word. It sounds like a backwards echo of the previous line building into the next. Musically it's great for transitions and ad-libs, but it isn't the "word swells out of nothing" effect.

### 4.4 Mode "Capture" (Backverb-style, no latency at playback)
- Press **Capture** and play the phrase. Capture stops when the user presses Stop, after 30 s, or on silence followed by transport stop.
- A background thread (lock-free handoff, never on the audio thread) renders a **perfect** reverse swell with full lookahead, plus optional stutter and tremolo.
- **Preview** plays it in the plugin, locked to the transport if the host is playing.
- **Drag to DAW** writes a 24-bit WAV at session sample rate to a temp or user folder. The file is padded so that **the swell's end equals Length** (for example exactly 1 bar). Dropped one bar before the word, it lands on the grid.
- The same flow handles the stutter: capture → auto-detect words (onsets) → pick one → Repeats and Rate → render → drag.

### 4.5 Parameters (module B)
Mode · Window (sync/ms) · Size · Decay · Pre-delay (0–250 ms) · Damping · Low cut · High cut · Mix · Feedback (the reversed swell is fed back into the next window, capped below 0.95 to stay stable) · Width · Chunk crossfade · Swell curve · Tremolo (Off, 1/8, 1/16, 1/32) · Tremolo depth · Duck dry under swell.

---

## 5. Parameter list (APVTS)
All parameters are smoothed (20 ms by default; gains use multiplicative smoothing). IDs are stable strings so they survive refactors, and the parameter version is tracked for future migration.

**Global:** `inGain, outGain, routing, aOn, bOn, beforeAfter, bypassXfade`
**A:** `aRate, aRateMode(sync/triplet/dotted/free), aFreeMs, aRepeats, aRampOn, aRampStart, aRampEnd, aRampLen, aRampCurve, aDecay, aPitchStep, aPitchRamp, aReverse, aGate, aSwing, aPanMode, aPanAmt, aFadeShape, aXfadeMs, aHP, aLP, aMix, aDuckDry, aTrigMode, aHold, aLatch, aMidiNote, aThresh, aAutoHold, aAutoRelease, aStep01..16 (on), aProb01..16, aSteps(8/16), aSeed`
**B:** `bMode, bWindowSync, bWindowMs, bSize, bDecay, bPreDelay, bDamp, bLowCut, bHighCut, bMix, bFeedback, bWidth, bXfade, bCurve, bTrem, bTremDepth, bDuckDry`

That's about 95 parameters. Every one can be automated in Ableton, FL Studio, Logic and Pro Tools.

---

## 6. Architecture & repo layout
```
mocean-vocal-fx-1/
├─ dsp/            # ocean::dsp — pure C++17, NO JUCE, NO UI → reusable (e.g. in Mocean)
│   ├─ core/       # RingBuffer, Smoothed, SVF, EnvFollower, Interp, Fades, Rng, TempoClock
│   ├─ stutter/    # SliceEngine, StutterVoice, TriggerAuto, PatternSeq, StutterProcessor
│   ├─ reverb/     # FDN8, Diffuser, ReverseReverb (Swell/Tail), OfflineRenderer
│   └─ CMakeLists.txt  (static lib `ocean_dsp`)
├─ plugin/         # JUCE AudioProcessor, APVTS, presets, state, editor (UI)
├─ tests/          # Catch2 unit tests on ocean_dsp (+ a headless render harness)
├─ presets/        # factory presets (XML), embedded as binary data
├─ cmake/          # JUCE fetch, CLAP, AAX toggles, signing helpers
├─ .github/workflows/ci.yml   # macOS universal + Windows; tests, pluginval, auval
└─ docs/           # this doc, BUILD.md, SIGNING.md, AAX.md, LIMITATIONS.md
```
- **JUCE:** fetched with CMake `FetchContent`, pinned to the latest stable tag at Phase 1 (JUCE 9 is now out; I'll confirm the exact tag).
- **Formats:** `juce_add_plugin(FORMATS VST3 AU Standalone)`. `AAX` is added when `-DOCEAN_AAX=ON`. CLAP comes from `clap-juce-extensions`.
- **Real-time rules:** everything is pre-allocated in `prepareToPlay`. No allocation, locks, logging or file I/O in `processBlock`. `ScopedNoDenormals` is used. Audio-to-UI data (waveform/meter) goes through lock-free SPSC FIFOs. The offline renderer runs on a worker thread, with communication through atomic flags and pre-allocated buffers.
- **Mono/stereo:** mono→stereo and stereo→stereo layouts are supported. The stutter pan stays meaningful in mono→stereo.
- **CI checks (each phase):** unit tests, **pluginval strictness 10** (above the requested 5+), and `auval -v aufx` on the macOS runner.

---

## 7. UI plan (Phase 4; a basic version comes in Phases 2–3)
- Dark navy/charcoal background with an **ocean-teal accent** (about #19C3B5) and a coral secondary colour for the active stutter.
- Layout: a header (presets, A/B on, routing, Before/After), then **Section A on the left**, **Section B on the right**, and a **shared waveform strip** along the bottom. The strip shows live input, highlighted stutter slices and the reverse-swell envelope, plus the Capture, Preview and Drag-to-DAW controls.
- **A big round STUTTER pad** (hold), a latch toggle beside it, a rate selector, a ramp start→end display, and a 16-step sequencer with probability shown as bar height.
- Vector-drawn LookAndFeel, no bitmaps. Resizable 75–200 % with a fixed aspect ratio. Every control has a tooltip.

---

## 8. Factory presets (12)
1. Hook Roll 8→32 · 2. Ad-lib Stutter (1/16, ping-pong) · 3. Trap Triplet Chop · 4. Pitch-Up Riser · 5. Tape-Stop Down Stutter · 6. Phrase-End Echo-Stutter (auto) · 7. Pattern: Bounce 16 · 8. Swell Into Hook (1/2 bar) · 9. Ghost Swell (reversed tail, zero latency) · 10. Dreamy Backverb Wash (1 bar) · 11. Chopped Swell (tremolo 1/16) · 12. Stutter Into Swell (A→B combo)

---

## 9. Risks
| Risk | Mitigation |
|---|---|
| Swell mode latency (up to several seconds) is a shock, and some hosts handle *changing* latency badly | Update latency only when stopped, show a latency readout in the UI, and point to Capture or Reversed Tail for tracking |
| AU validation and `auval` quirks (bus layouts, parameter ranges, state) | Run auval in CI from Phase 1 |
| FL Studio and Ableton route MIDI to effects awkwardly | Parameter automation is the main path; MIDI note is a bonus. Document per DAW |
| Drag-to-DAW behaves differently per host (Pro Tools is the strictest) | Also provide "Export to folder" plus "Reveal in Finder/Explorer" as a fallback |
| Pitch-shifted repeats alias at high step values | 4-point interpolation plus an optional 2× oversampled read path; listening test |
| CPU spikes rendering the Swell tail | A fixed per-block render budget; profile in Phase 5 |
| Repeatable randomness vs "live" feel | Seed per bar, plus Re-roll |
| **Testing limits on my side:** my build machine is Linux, and I can't open Logic, Pro Tools or FL Studio | macOS and Windows builds, auval and pluginval run in GitHub Actions. The real-DAW latency and feel check in Phase 5 needs you, or me driving your computer, with a checklist I'll provide |
| Licensing | JUCE 8+ is free under the **Starter** tier up to $20k a year in revenue, with no splash screen. Above that, Indie or Pro. I'll re-check the JUCE 9 terms at Phase 1. Selling VST3 also means accepting Steinberg's VST3 licence (free) |

---

## 10. AAX (Phase 6) — what you'll need to do
JUCE 8+ ships the AAX SDK, so the code side is just a CMake switch. Your side:
1. Apply to the **Avid Developer Program** (free, but it takes approval) and get access to **Pro Tools Developer** for unsigned testing.
2. Get an **iLok account** and sign up with **PACE** for the **Eden/wraptool** signing tools. Retail Pro Tools refuses unsigned AAX plugins.
3. Send me (or set as CI secrets) the PACE credentials and a signing GUID. I'll wire signing into the release workflow.
4. For macOS distribution (all formats): an **Apple Developer account** ($99/yr) for Developer ID signing and notarisation. On Windows, a code-signing certificate is recommended (it avoids SmartScreen warnings) but not required.

---

## 11. Decisions (answered 2026-12-08)
- **Repo:** a new standalone GitHub repo under MikeyOcean (not inside moceanfx). `ocean_dsp` stays JUCE-free so Mocean can reuse it.
- **Workflow:** both. LIVE insert modes and the CAPTURE → Preview → Drag-to-DAW mode, sharing one DSP core.
- **Name:** Mocean Vocal FX 1, by Mikey Ocean.
- **Distribution:** free release. The JUCE Starter tier covers this. Apple Developer ID signing and notarisation are still strongly recommended, because unsigned free downloads get blocked by macOS Gatekeeper. Free AAX still needs Avid developer access and PACE signing to load in retail Pro Tools.


---

## 12. Phase 3 implementation notes (2026-12-13)
- **Latency** is `2·W + ⌈W/4⌉`: W to collect the window, W/4 to render its swell (spread over time at a fixed rate, no CPU spikes), and W for the swell itself. That's slightly more than the `2·W + one block` estimated in §4.2, because the render is amortised instead of done in one block.
- **Swell on: Phrases (default) / Always.** The live mode renders a swell only when a window's first word follows a 150–500 ms quiet stretch, and peaks it on that word rather than on the window edge. "Always" gives a continuous reverse wash.
- **Reversed Tail** applies a built-in rising envelope per window, so each reversed window always swells into the next grid line.
- **Capture swell:** `renderOfflineSwell()` finds the first word of the take, builds the swell with full lookahead, and writes a file exactly one window long (+ fade) that peaks where the word starts.
- **Measured:** Swell Into Note ≈ 1.6 % and Reversed Tail ≈ 1.0 % of one core at 48 kHz. The worst 512-sample block used under 25 % of its time budget. FDN RT60 is within ±20 % of the setting.


## 13. Phase 4 implementation notes (2026-12-13)
- **Header:** the OCEAN logo (`plugin/resources/ocean_logo.png`, embedded with `juce_add_binary_data`), the title, a preset browser (previous/next, list, save, delete) and input/output gain.
- **Live display:** the audio thread writes one bin per 256 samples (input peak, output peak, stutter active, swell level, beat/bar flags) to a lock-free FIFO. The UI keeps 6 s of history and shifts the input lane by the reported latency so swells line up before the words.
- **Presets:** factory presets are defined in code on top of the defaults (adding parameters never breaks them) and exposed to hosts as programs. User presets are XML files in the app-data folder. The preset name is part of the saved state.
- **State recall:** after `replaceState`, every parameter is pushed explicitly so switch and choice parameters come back to their exact saved value (pluginval checks this).
- **Capture:** clicking the take waveform places a marker, and the swell is built from the first word after it.


## 14. Simple view + visual polish (2026-12-13)
- **Simple view by default** ("one-knobish", for beginners): pad + STUTTER knob (`aIntensity` macro) + RATE / AUTO / LATCH, and SWELL knob (`bMix`) + LENGTH + NO LATENCY. The Simple/Advanced choice is stored in the session (`uiAdvanced` state property, not automatable).
- **`aIntensity`** is applied in `StutterParamRefs::read()` on top of the detailed settings and is neutral at 0.5. It only touches mix, rate and roll, so the Advanced controls stay truthful.
- **Water knobs:** the fill level shows the value, with two wave layers, a surface sheen, bubbles and tilt. A 60 fps animator runs only while a knob is moving (any value change: mouse, automation, presets) and stops once the water settles (about 1.5 s). The STUTTER pad is a pool that ripples on every stutter repeat.
- **Look:** embedded Inter font, deep-ocean gradient background, soft cards with shadows, pill switches with status LEDs, cleaner combo boxes and buttons.
