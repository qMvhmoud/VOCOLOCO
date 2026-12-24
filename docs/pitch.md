# How VOCOLOCO tunes and layers a voice

[Pitch.cpp](../src/Pitch.cpp) reconstructs four different effects. **Tune** follows the singer and corrects the pitch toward a scale. **Voice** shifts the whole signal and lets the formants move separately. **Harmony** adds voices at musical intervals. **Doubler** adds two delayed copies with small, opposing pitch changes.

## Finding and correcting a note

The main tracker analyzes the average of the two channels after the gate. A pair of low-pass filters rolls off frequencies above 1.8 kHz. A coarse search runs on a reduced sample rate near 11 kHz. At a 48 kHz host rate this becomes 12 kHz, with a 252-sample window and a new estimate every 54 reduced-rate samples, or 4.5 ms.

The tracker compares that window with delayed copies over a nominal 65–1,100 Hz range. It normalizes the squared differences by their running mean, a method commonly called YIN. It prefers the first local minimum below 0.14, otherwise takes the lowest value, and rejects values above 0.32. A window RMS below 0.0012 also counts as unvoiced. A second search at the full sample rate refines the period using a parabolic fit. The tracker holds off on very large jumps for up to two estimates.

Every eight samples the tuner converts that period into cents relative to middle C. It searches neighboring octaves of the selected scale, transposed by Key. The 14 scales are explicit tables. For example, Bayati uses 0, 150, 300, 500, 700, 800 and 1,000 cents. Major and Ajam share a table, as do Harm Minor and Nahawand. A new note has to beat the previous one by 14 cents to take over.

Tune Amount scales the error. Retune Speed controls how quickly the correction catches up. With Speed expressed as a fraction, the base time is `0.6 + 220 × (1 − Speed)^2.2` ms. Humanize slows correction on sustained notes, starting at 120 ms and reaching full strength after another 250 ms. The correction stays within ±900 cents. A pair of moving delay reads shifts the audio. The delay changes by one pitch period when a read head reaches its limit, with a short crossfade between positions.

## Shifting and layering

Voice schedules overlapping grains one output period apart. Pitch controls that spacing. Formant controls playback speed inside each grain. Each shifter holds up to 12 grains, with a maximum length of 45 ms, cubic interpolation and a polynomial approximation to a Hann window. A zero Pitch and Formant setting skips this stage.

Harmony takes the latest target note even if Tune is switched off. The two main voices use the selected intervals. In chromatic mode the four non-octave offsets in menu order are −500, −300, +400 and +700 cents. Other scales move by scale degrees. Thick adds two more voices, detuned by factors of 1.0058 and 0.9942, with 17 ms and 24 ms delays.

The doubler follows harmony. It sweeps two delay taps per side over 34 ms, starting at 9 ms on the left and 14 ms on the right. Width moves each side away from the average of the two returns. Both Harmony Mix and Double Mix add signal to the existing channels.

## Static evidence and checks

Addresses refer to the extracted VST3 arm64 slice. These are the REA Hopper records for the enclosing functions. The reconstruction also uses the ARM64 instructions from `otool` to resolve floating-point constants, branches and register assignments missing from the pseudocode.

| Function or data | Address | Evidence |
| --- | --- | --- |
| PitchTracker preparation | `0x3f1aac` | `ev_b221cb904634f10752975e2ce96b1319b68f19a07bf06d847989b13da5dc3523` |
| PitchTracker input and search | `0x3f1250` | `ev_f45bda445360d2b9a5cfee860e60f1ca6ce73dbc8c7061eea919305af4a10833` |
| GrainShifter | `0x3f0c88` | `ev_e92f9c65d9cdf936eba7065e152ddd05f7a28e27f73788fd0995b83964bbaabd` |
| Tune, Voice, Harmony and Doubler | `0x3ebc48–0x3ec6a4`, `0x3ee108–0x3eeaac` | `ev_3828e4f2343fae5365771ff3c4847eb0725fb8a8ca4f50dff41bf5b7d433593c` |
| Scale table | `0x68f578` | Compared all 14 counts and all 168 float slots directly with the extracted slice |

Numerical checks on the reconstruction used periodic inputs, silence, bypass and randomized control changes. At 22.05, 44.1, 48 and 96 kHz the tracker measured a corrected 445 Hz input within 0.03 Hz of 440 Hz at maximum Retune Speed and Tune Amount. A 220 Hz input with a second harmonic shifted up an octave measured within 1 Hz of 440 Hz. A pure sine can cancel under that overlap pattern. AddressSanitizer and UndefinedBehaviorSanitizer passed randomized changes in 1–32 sample blocks at nine rates from 8 to 192 kHz.

The refinement search retains the 23-candidate cap seen at `0x3f186c–0x3f18b0`. At 192 kHz it can miss the best lag. The reconstruction estimated 445 Hz as 447.55 Hz in one test. This is a result from the reconstructed code only. No comparison against the running original was made. Floating-point rounding, detector behavior across resets and automation at block boundaries may differ.
