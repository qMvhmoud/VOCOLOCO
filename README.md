# VOCOLOCO Study

**ElSman’s VOCOLOCO 1.1.0, rebuilt in C++17 and JUCE.** This unofficial reconstruction gives you a vocal effects rack with 80 controls, 271 searchable presets and three versions of each chain.

**My take**

ElSman’s original VOCOLOCO was **100% vibecoded**. The presets might not have been.

[Windows x64 ZIP](https://github.com/qMvhmoud/VOCOLOCO/releases/latest/download/VOCOLOCO-Study-Windows-x64.zip) · [macOS Universal DMG](https://github.com/qMvhmoud/VOCOLOCO/releases/latest/download/VOCOLOCO-Study-macOS-Universal.dmg) · [Build guide](compile.md) · [دليل البناء بالعربية](compile.ar.md)

![The rebuilt VOCOLOCO editor with the artist browser, seven main knobs and washer](docs/editor.png)

## Install

On Windows, extract the ZIP and open the EXE. On macOS, open the DMG and drag the app into Applications. For DAW use, copy the **whole plugin bundle** to the appropriate folder below, eject the DMG if applicable, then rescan plugins.

| Platform | Standalone | VST3 folder | Audio Unit folder |
| --- | --- | --- | --- |
| Windows x64 | `VOCOLOCO Study.exe` | `C:\Program Files\Common Files\VST3\` | — |
| macOS Intel and Apple Silicon | `VOCOLOCO Study.app` | `~/Library/Audio/Plug-Ins/VST3/` | `~/Library/Audio/Plug-Ins/Components/` |

Both downloads were built locally. The Windows build is unsigned and cross-compiled on macOS. The macOS bundles have ad hoc signatures and no Apple notarization. Your OS may ask for confirmation or block downloaded builds. You can also [compile locally](compile.md).

## Try a chain

1. In **Voice**, set **Key** and **Scale** for your song. In **Artists**, search for `Amr Diab` or `عمرو دياب` and select the preset.
2. Start with **Lead**. Choose **Hook** for thicker layers or **Adlib** for a higher low cut and more delay and reverb.
3. Use **A / B** to compare settings. Choose **Save** to write a `.voco` file to `Documents/VOCOLOCO Presets`. Find it under **Artists → Mine**. Use **Open .voco** there to load a file from another folder.
4. Click the washer door to try a random preset. **Lite** lowers the animation frame rate.

The artist names are labels for effects settings. They don’t establish what any artist uses in the studio. The processing runs locally and uses conventional DSP. There’s no voice cloning.

## Build and explore

Run `./compile.sh` on macOS or `compile.bat` in a Windows command prompt. See the [English](compile.md) and [Arabic](compile.ar.md) guides for prerequisites, test commands and output paths. The original installer is unnecessary.

- [Engine.cpp](src/Engine.cpp) runs the signal chain. [Plugin.cpp](src/Plugin.cpp) connects it to JUCE, the editor and host automation.
- [Parameters.inc](data/Parameters.inc) and [Factory.inc](data/Factory.inc) contain the extracted controls, names, aliases, recipes and gain trims.
- [Signal flow and recipe walkthrough](docs/signal.md) · [Pitch and layers](docs/pitch.md) · [Delay and reverb](docs/space.md) · [Evidence and tests](docs/evidence.md)

To export all 813 variants, run `python3 tools/export_chains.py` from the project root on macOS with Python 3 and a C++17 compiler. Open `Presets/index.html` for the offline browser. The export also contains a JSON bank, 271 text sheets and 813 XML files. The bank is already built into the plugin.

## What was rebuilt

The reference was the arm64 VST3 from the Mac installer. The DSP was reconstructed from compiled code. The [rebuilt editor](docs/editor.md) uses the original 13 graphics and the 1120 × 700 layout. Its six pages, controls and animated washer were reimplemented in JUCE. The original source, activation system and installer are absent. **VOCOLOCO Study** has separate plugin IDs, so it won’t replace VOCOLOCO in existing sessions.

The layout follows the compiled editor. Fonts and animation timing can differ. Expect some differences in modulation and tuning, particularly at 192 kHz. We haven’t compared output sample by sample with the original or tested the release in a third-party DAW. See the [release notes](https://github.com/qMvhmoud/VOCOLOCO/releases/latest) for platform checks.

The original product belongs to its respective creator. This is an independent project. The wrappers use [JUCE 8.0.8](https://github.com/juce-framework/JUCE/blob/8.0.8/LICENSE.md).
