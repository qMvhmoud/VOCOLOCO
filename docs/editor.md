# Rebuilding the VOCOLOCO editor

The [Artists page](editor.png) and the Voice page below are offscreen renders of the rebuild. The reference was the arm64 VST3 from the supplied 1.1.0 installer. The [evidence log](evidence.md) identifies the file and its hash. The original plugin was never launched, so pixel accuracy, interactive timing and audio equivalence remain unverified.

![Voice tab with Tune, Voice Shift, Harmony and Doubler controls](voice.png)

## Layout

[Canvas.h](../src/Canvas.h) places components on a 1120 × 700 canvas. [Plugin.cpp](../src/Plugin.cpp) scales the canvas as a single unit between 60% and 200% and saves the scale in the session. The seven large knobs and their corresponding effect controls share host parameters. For example, Clarity controls the EQ air band and Width controls doubler mix.

| Area | Evidence in the arm64 slice | Implementation |
| --- | --- | --- |
| Chassis and display | `Canvas::Canvas` at `0x3d4464`, `Canvas::paint` at `0x3c43bc` | The 2240 × 1400 chassis image covers the canvas. The 711 × 374 display starts at (52, 119). |
| Effect pages | `0x3d68b8–0x3d7110` | Voice, Tone, Drive, Motion and Space contain 17 switchable modules. [Panel.h](../src/Panel.h) lays out their controls. |
| Knobs and switches | `ParamCell::paint` at `0x3bf65c`, `Toggle::paint` at `0x3c1ddc` | [ParamCell.h](../src/ParamCell.h) selects one of 64 frames from an 8 × 8 sheet. Shift slows dragging. Double-click resets continuous controls. |
| Artists | `0x3cc478`, `0x3cc578`, `0x3da42c`, `0x3f8c64` | [ArtistGrid.h](../src/ArtistGrid.h) ranks matches, derives descriptions from the recipes and draws three columns in a scrolling viewport. |
| Washer | `0x3d7c48`, `0x3c522c`, `0x3e044c`, reaction table at `0x6d5908` | [Washer.h](../src/Washer.h) animates the meter, eyes, drum, five loose items, water and bubbles. A door click selects a random preset. |

The editor uses the 13 original images in [assets](../assets). Each file matched the bytes at its corresponding `BinaryData` pointer in the arm64 slice. The button pointer is at `0x6de3e0`. The remaining 12 pointers run from `0x6de4b8` through `0x6de510` in eight-byte steps. The build embeds these images with JUCE. No installer is needed at runtime.

The layout and sprite sheets are based on static evidence. Drawing code, physics and input handling were rewritten. The Windows build uses Arial for Latin and Arabic text. On macOS the main labels use DIN Alternate. The rebuild adds an Open .voco tile under Mine and picks a new filename if a preset already exists. It has separate plugin IDs and no licensing interface.

## Verification

[The host test](../tests/host.cpp) checks all 80 controls, navigates the six pages, searches in Arabic, applies all three variants, compares the results with decoded recipes, exercises undo, redo, A/B, bypass and Lite, and drags and resets a main knob. It also checks the save panel and a resized editor. To export the test renders after a local macOS build, run the following from the project root.

```sh
VOCO_TEST_SNAPSHOT="$PWD/build/artists.png" build/macos/voco_host_tests
```

The analysis records for the constructor and paint routine are `ev_463cd8cea0d624cc20c875e7e89b53d322df8a0245c6d8dd59566f22e830608e` and `ev_92b3c5e187f64fc8780d786762a60b63c2981b2c0dcaec35d54f72e5987b1d2d`. Addresses above are relative to the same unrelocated slice.
