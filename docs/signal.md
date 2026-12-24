# What happens to a vocal

The host supplies a buffer and the controls. The processor reads the host tempo when available and handles up to **32 stereo samples** at a time. It smooths continuous controls over roughly 18 ms, ramps gain changes over 30 ms, and fades effect switches over about 12 ms. Mono input is duplicated internally and averaged back down for mono output.

1. **Input, analysis and gate.** The processor keeps a dry copy, applies input gain and checks the level. Learn can measure the voice here. The gate uses the louder channel to attenuate quiet passages.
2. **Pitch and voice.** A YIN-style detector estimates the vocal period. Tune selects a nearby note from the chosen key and one of 14 scale tables, including quarter-tone steps in Bayati, Rast and Sikah. Moving delay taps correct the pitch. Voice Shift uses overlapping grains to control pitch and formants separately.
3. **Tone and dynamics.** A high-pass filter precedes Body at 190 Hz, Mud at 380 Hz, Presence at 3.6 kHz and Air at 10 kHz. A de-esser turns down the high band when it is strong relative to the whole signal. A stereo compressor follows with an 8 dB knee and parallel mix.
4. **Drive and lo-fi.** Tape, Tube, Clip and Fuzz use different nonlinear curves at twice the sample rate. Lo-Fi narrows the band, then optionally reduces amplitude resolution and holds samples.
5. **Layers and movement.** Harmony adds interval voices, then the doubler adds slightly detuned copies. Chorus, flanger, an eight-stage phaser and tempo-synced tremolo, auto-pan or chopping follow.
6. **Space and output.** A tempo-synced stereo delay also feeds the reverb. A shared level detector reduces the returns while the vocal is loud. Reverb uses four diffusion stages and eight feedback lines, with an octave path for Shimmer. Output gain, the stereo limiter and dry bypass come last.

## How artist presets work

The preset browser looks up each name in [Factory.inc](../data/Factory.inc). Each entry stores search terms, an effects recipe and a separate output trim.

For example, the first entry, **Amr Diab**, contains the following recipe.

```text
t48,25 e95,0,-2.5,2.5,4 d38 c45,4,80 s0,18 b8,90,22 y5,28,14,1 r1,48,20,30
```

The first token selects 48% Retune Speed and 25% Humanize. The EQ cuts at 95 Hz, removes 2.5 dB of Mud and adds 2.5 dB of Presence and 4 dB of Air. The delay uses a dotted eighth note with 28% feedback and 14% mix, with ping-pong enabled. The last token selects Plate, 48% size, 20% mix and 30 ms pre-delay. A separate table adds 4.3 dB of output gain.

[Presets.cpp](../src/Presets.cpp) maps the 15 recipe letters to the controls. It starts with defaults, turns off absent modules and applies the selected Lead, Hook or Adlib variant. Hook adds thickness and harmonies. Adlib pushes the low cut higher and raises the delay and reverb. Loading a preset preserves input gain, bypass, gate switch and threshold, key, scale and limiter. The six banks contain 63 Arabic Pop, 56 English Pop, 54 Arabic Rap, 59 English Rap, 16 LOCO FX and 23 Backgrounds entries.

**Learn** counts about five seconds of signal above an adaptive noise threshold. It measures pitch, deviation from the nearest semitone, spectral energy, average level and dynamics. The small adjustment targets −20 dBFS RMS and sets the gate, de-essing and mud cut. **Make preset** uses the profile to set up a broader chain. [Learn.cpp](../src/Learn.cpp) contains both mappings.
