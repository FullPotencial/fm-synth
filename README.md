# FM Synth

An FM-focused synth plugin (VST3 / AU / Standalone), built with JUCE.

סינט FM: מנוע של 6 אופרטורי Phase Modulation עם מטריצה מלאה, ושרשרת עיבוד מודרנית אחריו.

Status: early development (milestone 5 of the v1 spec: the voice chain and effects, with a generic JUCE editor).

## What works now

- 6 operators per voice, 9 waveforms, coarse/fine ratio or fixed frequency, detune in cents and Hz, pan.
- A 6×6 modulation matrix with self-feedback on the diagonal (DX7-style two-sample averaging) and cross-feedback loops.
- The 32 DX7 algorithms, or "Custom" to set the matrix by hand.
- A multi-stage envelope per operator (up to 8 points, sustain point, loop, curves). The plugin exposes it as ADSR for now.
- 1–32 voices, voice stealing (oldest released, then quietest), sustain pedal, pitch bend.
- Per-operator key scaling (breakpoint, left/right depth and curve), rate scaling, velocity to level and to attack.
- Oversampling 1x/2x/4x/8x (default 2x live, 4x when the host renders), with polyphase halfband IIR decimation.
- Per voice: Drive (soft clip or wavefolder) and a filter with its own envelope and key tracking. Both off by default. Filter models: SVF (12 or 24 dB), Ladder (24 dB transistor ladder with saturating feedback), Diode (18 dB acid-style diode ladder), Comb (tuned to the cutoff, metallic) and Formant (vowels A-E-I-O-U swept by the cutoff), each with LP/BP/HP/Notch.
- Filter FM: any operator can modulate the cutoff at audio rate (up to 4 octaves), also a modulation destination.
- Filter page: pick the model, see the real response curve, and drag the dot to set cutoff and resonance.
- FM Explore page: pick the oscillator you hear and the one that FMs it, then drag on the pad: left/right is the modulator's pitch ratio (snaps to harmonic ratios, Shift for the metallic ones in between), up/down is the FM depth. Two dice roll a musical or a metallic starting point.
- Global effects in fixed order: Chorus, Delay (free or tempo-synced, ping-pong), Reverb (8-line FDN), 3-band EQ. All off by default.
- Click-free parameter changes (10 ms smoothing on levels, Out, pan and the matrix).
- Voice modes Poly, Mono and Legato with last-note priority and glide on overlapping notes (303-style slide), unison up to 8 voices with detune and stereo spread, and Drive before or after the filter (after = the acid order). A sounding voice that restarts fades its old output out over 2 ms, so fast rolling basslines do not click.

## Layout

| Folder | What is in it |
| --- | --- |
| `engine/` | The sound engine. Plain C++20, no JUCE dependency. |
| `plugin/` | The JUCE plugin wrapper (parameters, MIDI, state). |
| `tests/` | Unit tests (Catch2). |
| `tools/` | `fmsynth_render`: renders a demo phrase to a WAV file (`fmsynth_render --list`, then `fmsynth_render bell bell.wav [oversampling]`). |

## Build

Requires CMake 3.22+ and a C++20 compiler (Xcode on macOS, Visual Studio 2022 on Windows). JUCE and Catch2 are downloaded by CMake.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

The plugins end up in `build/plugin/FMSynthPlugin_artefacts/Release/`. Every push also builds macOS (universal) and Windows versions in GitHub Actions; download them from the run's Artifacts.

## Installing a CI build on macOS

The builds are not signed yet, so macOS blocks them until the quarantine flag is removed:

```sh
cp -R "FM Synth.component" ~/Library/Audio/Plug-Ins/Components/
cp -R "FM Synth.vst3" ~/Library/Audio/Plug-Ins/VST3/
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"FM Synth.component"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"FM Synth.vst3"
```

Then rescan plugins in Ableton Live (Settings > Plug-Ins), with "Use Audio Units v2" or "Use VST3 Plug-In System Folders" turned on.
