# What was recovered and how it was checked

The input was `../VOCOLOCO Mac Installer.pkg`. Apple’s `pkgutil --expand-full` expanded it to a temporary directory. The package metadata identifies sman, product version 1.1.0, package `com.sman.vocoloco.pkg` and three bundles with ID `com.sman.vocoloco`. No source tree or debug-symbol bundle was present.

| Input | SHA-256 |
| --- | --- |
| Installer | `dab700cca55541594ea2be8cf4f4acb03b3a2bc383610f0c3ee498d4841037a3` |
| Universal VST3 executable | `9b7326bd40c7eac67222ea14f2ca202a86a9d526dc941ca80a7e204d1086611d` |
| VST3 arm64 slice | `cb1356304a3225b6590679746de134ef65e039270a6bed94580e405e39bdb58f` |

The VST3 metadata describes an Fx/Vocals processor and controller, SDK 3.8.0. Apple’s `lipo` extracted the arm64 code. `nm` and `c++filt` identified function names. Hopper produced pseudocode for local analysis, and `otool -tvV` supplied independent instructions for checking constant loads, branches and floating-point operations. The Intel code and separate AU and standalone implementations were not independently reconstructed.

## Findings by source location

Addresses refer to the unrelocated arm64 VST3. In the following table, reported code and table contents are static observations. Functional descriptions are interpretations of those observations. Module boundaries inside the optimized `Engine::sub` are inferred.

| Subject | Evidence | What it establishes |
| --- | --- | --- |
| Host | processBlock, `0x3e82d4`, `0x3e83c4`, `0x3e8518` | 80 parameter values, optional tempo, buffers split at 32 samples and sent to the engine. A separate path handles host bypass. |
| Timing | prepareToPlay, `0x3e6b70`, `0x3e6e88`, `0x3e8030`, `0x3ea8c0` | 12 ms fades, 30 ms gain ramps and an 18 ms exponential coefficient for continuous controls. Choice controls skip this smoothing. |
| Control table | `0x6da120` | 80 records of 48 bytes each with two string pointers, three floats, padding, a unit pointer and an optional choice list. |
| Artist bank | factory initialization, maps, `0x6d7f40`, `0x68f894` | 271 records of 32 bytes each with a category and pointers to a name, keywords and recipe. Independent output-gain array. |
| Loading | loadFactory, variants | Apply a recipe, per-preset output gain and optional adjustments. Bit mask `0xdd` skips the low-index global controls and a separate comparison skips the limiter at index 79. |
| Search | normalization, refresh | Search by normalized name and aliases. Prefix, word boundary, compact substring, token and fuzzy matches get different scores. The reconstructed case folding covers ASCII and Latin-1. |
| User presets | save, pick | XML tag `VOCOLOCO_PRESET`, filename suffix `.voco`, 73 natural-unit attributes keyed by ID. Saving and loading omit the same seven global controls. |
| Host state | write, read | JUCE ValueTree serialized as XML with presetName, presetIndexName, vibe, lite and uiScale properties. The Study wrapper persists those properties and parameters. The editor scales with the host window and Lite reduces animation frequency. |
| Editor | [Layout and assets](editor.md), `0x3d4464`, `0x3c43bc` | 1120 × 700 canvas, six pages, artist viewport, 64-frame knob sheets and a separate animated washer. |
| Learn | sub, `0x3eaeec–0x3eb9d4`, editor timer, `0x3c5684–0x3c5ca8` | Five seconds of qualifying input, band energy ratios, a 96-bin pitch histogram and average cent error. Two branches update a subset of controls or construct a preset. Filter roles and learned control mapping are reconstructed. |
| Gate and pitch | `0x3eb9d8–0x3ec6a4`, [pitch evidence](pitch.md) | Gate floor 0.03 and 1.2/110 ms attack and release. Separate pitch tracker, pitch correction and granular voice shift. |
| EQ and dynamics | filter chain, `0x3ec6a8–0x3ecf40` | Five EQ stages, high-band reduction, compressor. With compression amount a from 0 to 1, threshold is −12 − 24a dB and ratio is 1.5 + 6.5a. |
| Drive and lo-fi | `0x3e74f8–0x3e7560`, `0x3ecf44–0x3ee104` | JUCE 2× polyphase IIR oversampling, four transfer curves and DC removal. Lo-Fi has two high-pass and two low-pass sections with sample hold and quantization. |
| Layers and movement | `0x3ee108–0x3ef85c`, `0x68f850` | Harmony and doubling, three chorus taps per channel, flanger, eight all-pass stages per channel, tempo divisions for tremolo. |
| Space and output | [space evidence](space.md), `0x3ef860–0x3f0c70` | A branch jumps to the delay/reverb code and returns to the output stage. The limiter begins gain reduction above 0.8, releases over 60 ms and applies a soft ceiling approaching 0.966. |

## Reproduce the table extraction

The script accepts the supplied universal executable or the thin arm64 slice and checks its SHA-256 before reading the offsets. From the project root on macOS, the following commands write a temporary copy and compare the results with the checked-in data.

```sh
scratch="$(mktemp -d)"
pkgutil --expand-full "../VOCOLOCO Mac Installer.pkg" "$scratch/pkg"
binary="$scratch/pkg/Payload/Library/Audio/Plug-Ins/VST3/VOCOLOCO.vst3/Contents/MacOS/VOCOLOCO"
python3 tools/extract_presets.py "$binary" --out "$scratch/data"
diff -u data/Parameters.inc "$scratch/data/Parameters.inc"
diff -u data/Factory.inc "$scratch/data/Factory.inc"
```

## Verification

- Re-extracted both generated files from the universal binary and compared them byte for byte. Checked the 14 scale rows against the read-only table at `0x68f578`.
- Compiled the C++17 core with Apple Clang. A separate static decoder matched the 271 × 3 × 80 preset values in the reconstruction. The [core tests](../tests/test.cpp) retain range, category, recipe, search, preservation, signal-flow and automation checks.
- With a 48 kHz numerical input at 445 Hz, the engine estimated 444.999 Hz. A tracker on the corrected buffer measured 440 Hz. The Learn result for peak amplitude 0.1 was −23.0103 dBFS RMS. For an impulse at frame 0, the first 85 ms delay tap was at 4,081 samples and the ping-pong return at 8,162.
- AddressSanitizer and UndefinedBehaviorSanitizer passed the engine test run, including variable buffer lengths and randomized controls. The tested host rates in that run were 22.05, 44.1, 48, 96 and 192 kHz.
- Built universal macOS VST3, AU and standalone bundles. Tested arm64 directly and x86_64 under Rosetta. The [JUCE test](../tests/host.cpp) constructs the new processor, verifies all 80 parameters are present, saves and reloads state, round-trips the 73-attribute XML, processes a small buffer and tests preset navigation, undo, A/B, a knob gesture and resizing, and renders all six pages offscreen. Each copied bundle passed local `codesign --verify --strict`. Builds use local signatures and have no notarization.
- Cross-compiled the Windows x64 VST3 and standalone with LLVM-MinGW on macOS. The engine, JUCE host and all 813 XML file checks passed in Wine 11.23. The host test uses software rendering. A native Windows build, hardware rendering and live audio devices remain untested.
- Mounted the release DMG and extracted the Windows ZIP and used the VST3 SDK manifest helper to load each plugin and validate its factory and classes. The macOS checks ran for both architectures. Windows checks ran under Wine.

No original plugin code was executed. These tests establish properties of the reconstruction. Original binary output parity, original-host session compatibility and operation in a third-party DAW remain unverified.
