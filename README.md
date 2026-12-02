# FM Synth

An FM-focused synth plugin (VST3 / AU / Standalone), built with JUCE.

סינט FM: מנוע של 6 אופרטורי Phase Modulation עם מטריצה מלאה, ושרשרת עיבוד מודרנית אחריו.

Status: early development. See the v1 spec for the plan.

## Layout

| Folder | What is in it |
| --- | --- |
| `engine/` | The sound engine. Plain C++20, no JUCE dependency. |
| `plugin/` | The JUCE plugin wrapper (parameters, MIDI, state). |
| `tests/` | Unit tests (Catch2). |
| `tools/` | `fmsynth_render`: renders a note to a WAV file from the command line. |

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
