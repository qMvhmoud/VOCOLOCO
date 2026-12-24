# Working on VOCOLOCO Study

This is an independent reconstruction of ElSman’s VOCOLOCO 1.1.0. Read [README.md](README.md) for user-facing behavior and [docs/evidence.md](docs/evidence.md) for the limits of the reconstruction. Distinguish extracted values, inferred DSP and new code. The original development process and timeline are unknown.

## Where to make changes

- `src/Engine.cpp` handles preparation, level ramps, smoothing and processing in blocks of up to 32 frames. Keep allocations, file access and UI work off the audio thread.
- `src/Pitch.cpp`, `Tone.cpp`, `Motion.cpp`, `Space.cpp` and `Learn.cpp` implement the individual stages. Document changes to signal order or inferred constants in `docs/`.
- `src/Plugin.cpp` contains the JUCE adapter and host state. `src/Canvas.h` places the controls in a 1120 × 700 coordinate system. See [the editor notes](docs/editor.md) for graphics, animation and testing. Preserve the Study plugin IDs and stable parameter IDs for saved sessions.
- `src/Presets.cpp` expands recipes into Lead, Hook and Adlib. `data/*.inc` contains UTF-8 tables extracted from the reference build. Keep their ordering consistent with `src/Presets.h`.
- `src/UserPreset.h` reads and writes 73 natural-unit controls. Preserve input gain, bypass, the gate switch and threshold, key, scale and limiter when loading presets.

## Check a change

Run `./tools/test-core.sh` on macOS for a quick DSP check. For a wrapper change, run `./compile.sh` or `compile.bat`. [The build guide](compile.md) covers standalone CMake commands and cross-compilation. Keep [the Arabic guide](compile.ar.md) in sync.

For preset changes, run `python3 tools/export_chains.py` in a fresh checkout before building the wrapper. CTest then adds the 813-file XML comparison. The exporter expects a new output directory. Keep generated files out of commits.

## Releases

Build locally. Keep installers, decompiler listings, downloaded dependencies, exported banks, archives and build directories out of Git. The release has two assets, `VOCOLOCO-Study-Windows-x64.zip` and `VOCOLOCO-Study-macOS-Universal.dmg`. Preserve the entire VST3 bundle. Mount the DMG and check the Mac signatures, report which tests ran under emulation and distinguish those checks from DAW testing. There are no GitHub Actions workflows.
