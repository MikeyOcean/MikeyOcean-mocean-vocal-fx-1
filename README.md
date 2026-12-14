# Mocean Vocal FX 1

A free vocal-effects plugin by **Mikey Ocean**, with two modules in one plugin:

- **A · STUTTER**: tempo-synced vocal stutter and glitch, with rate roll build-ups (1/8 → 1/16 → 1/32), manual, auto and pattern triggers.
- **B · REVERSE REVERB**: reverse-reverb swells that lead into words and phrases. It has a lookahead "Swell Into Note" mode, a zero-latency "Reversed Tail" mode, and a Capture → Preview → Drag-to-DAW workflow.

Formats: **VST3** (macOS and Windows), **AU** (macOS, passes `auval`), **Standalone**. **AAX** and **CLAP** are optional build switches (see below).

> **UI:** opens in a beginner-friendly **Simple** view. Stutter: the big pad, one STUTTER knob, RATE (1/8, 1/16, 1/32), AUTO and LATCH. Reverse Reverb: one SWELL knob, LENGTH (1/4, 1/2, 1 bar) and NO LATENCY. **Advanced** shows every setting. The knobs are "water" knobs: the fill shows the value, and the water sloshes when the value moves (by hand, automation or presets).
>
> **Status:** Phase 4 done: final UI with the OCEAN logo, a live waveform display (input vs output, beat grid, stutter and swell markers), 13 factory presets plus your own presets (save, load, delete; factory presets also show up in your DAW's preset menu), click-to-pick the word for Capture swells, and full state recall. Phase 3 recap: Module B (Reverse Reverb) is complete: an original 8-line FDN reverb, "Swell Into Note" (lookahead with host latency compensation, swells only into phrase starts by default), zero-latency "Reversed Tail", tempo-synced chop, and Capture swells you can drag into your DAW. Phase 2 recap: Module A (Stutter) is complete: tempo-synced repeats, 1/8 → 1/32 build-up rolls, manual, MIDI, auto and pattern triggers, per-repeat pitch, reverse, gate, swing, pan and filter, all with click-free slice crossfades. A **Capture** strip records a vocal take (your mic in the standalone app, or the track in your DAW), plays it back through the effects while you perform, and saves or drags the processed WAV into your DAW. See [`docs/DESIGN.md`](docs/DESIGN.md) and [`docs/LIMITATIONS.md`](docs/LIMITATIONS.md).

## Repo layout
| Path | What |
|---|---|
| `dsp/` | `ocean_dsp`: pure C++17 DSP library. **No JUCE, no UI**, so it's reusable in other plugins |
| `plugin/` | JUCE plugin wrapper: processor, parameters (APVTS), editor |
| `tests/` | Catch2 unit tests for the DSP |
| `docs/` | Design doc, plus signing, AAX and limitations notes (added as phases land) |
| `.github/workflows/ci.yml` | macOS universal, Windows and Linux builds. Runs tests, pluginval (strictness 10) and auval |

## Building

Requirements: CMake 3.22 or newer, a C++17 compiler (Xcode 15+, Visual Studio 2022, or GCC 11+/Clang 14+), and Git. JUCE 9.0.7 and Catch2 are fetched automatically on the first configure.

### macOS (universal arm64 + x86_64)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --parallel
```
Outputs go to `build/plugin/MoceanVocalFX1_artefacts/Release/{VST3,AU,Standalone}`.
To install locally, copy the `.component` to `~/Library/Audio/Plug-Ins/Components/` and the `.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.

### Windows
```bash
cmake -B build -A x64
cmake --build build --config Release --parallel
```
Copy `Mocean Vocal FX 1.vst3` to `C:\Program Files\Common Files\VST3\`.

### Linux (development and CI only)
```bash
sudo apt install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev \
  libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libgl-dev
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

### Options
| Option | Default | Purpose |
|---|---|---|
| `MVFX_BUILD_PLUGIN` | ON | Build the plugin targets (turn OFF to build only `ocean_dsp` and its tests) |
| `MVFX_BUILD_TESTS` | ON | Build the unit tests |
| `MVFX_AAX` | OFF | Add the AAX format (JUCE bundles the AAX SDK; shipping it needs PACE signing, see the design doc §10) |
| `MVFX_CLAP` | OFF | Add CLAP via `clap-juce-extensions` |
| `MVFX_JUCE_PATH` | — | Use a local JUCE checkout instead of fetching it |

## Testing
```bash
ctest --test-dir build -C Release --output-on-failure
```
The DSP tests cover slice timing (including 44.1, 96 and 192 kHz with triplets), grid quantize, roll timing, crossfade continuity (no clicks at slice edges, gate edges, start and stop), reverse-read correctness, pattern determinism, auto triggers, and stability under random settings.

Listening and render harness (no DAW needed):
```bash
./build/tests/ocean_render_demo line1.wav line2.wav outdir [--no-beat]   # 48 kHz 16-bit mono inputs
```
CI also runs [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 on every platform, and `auval -strict -v aufx Mvf1 Mkoc` on macOS.

## The one-knob STUTTER control (`aIntensity`)
A real, automatable parameter. At **50%** it changes nothing, so the Advanced settings are exactly what you hear. Below 50% it blends the stutter in (the stutter mix is scaled by 2 × the knob value). From 75% the repeats go one rate step faster, and from 90% a build-up roll is added (from your rate to two steps faster, over 1/2 bar). The big SWELL knob is the Reverse Reverb mix.

## Presets
- 13 factory presets: Init, Hook Roll 1/8 > 1/32, Ad-Lib 1/16 Ping-Pong, Trap Triplet Chop, Pitch-Up Riser, Tape-Stop Drop, Auto Phrase-End Echo, Pattern Bounce 16, Swell Into Hook 1/2, Ghost Swell (Zero Latency), Dreamy Backverb Wash, Chopped Swell 1/16, Stutter Into Swell. They are defined in `plugin/source/Presets.cpp`.
- User presets are saved as `.mvfxpreset` files in:
  - macOS: `~/Library/Application Support/Mikey Ocean/Mocean Vocal FX 1/Presets`
  - Windows: `%APPDATA%\Mikey Ocean\Mocean Vocal FX 1\Presets`

## Plugin IDs (never change these after release)
- Manufacturer code: `Mkoc` · Plugin code: `Mvf1`
- Bundle ID: `com.mikeyocean.moceanvocalfx1`

## Licence
The UI font is [Inter](https://github.com/rsms/inter) (SIL Open Font License 1.1, see `plugin/resources/fonts/Inter-LICENSE.txt`). The OCEAN logo belongs to Mikey Ocean.

Built with [JUCE](https://juce.com), used under the JUCE 9 licence (the free Starter tier covers a free release) or the AGPLv3. The DSP and UI are original work. No third-party plugin code or assets are used.
