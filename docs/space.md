# How the delay and reverb interact

[Space.cpp](../src/Space.cpp) reconstructs the stereo effects after tremolo and before output gain. Both effects **add** sound to the original signal. Their Mix knobs control the returns, so a 100% setting still passes the incoming signal. The delay return also feeds the reverb. Turning down Delay Mix therefore reduces the echo in the reverb.

For each stereo sample, a shared envelope follows the louder channel. It targets the absolute peak times 2.8, capped at 1, with 4 ms attack and 220 ms release. Each effect reduces its return by up to 85% times its own Duck setting as the envelope rises. Delay and reverb use separate 12 ms fades on their inputs when toggled. Once a send has faded to zero, its buffers stop advancing. Switching it off can cut off a tail.

## Delay

The first two settings are fixed at 85 and 135 ms. The others last ¼, ⅓, ½, ¾, 1, 1½ or 2 quarter-note beats, with tempo floored at 40 BPM and time capped at 2.4 s. Changes greater than one sample crossfade the old and new taps over 30 ms. Each channel passes through a 180 Hz high-pass filter and a one-pole low-pass set by Tone. A hyperbolic tangent limits each write to the delay line.

In ping-pong mode, the sum of both inputs times 0.7 goes into the left line. Each line feeds the opposite side. The left-to-right feed has a 25% minimum, so even zero Feedback gives a second tap on the right. Delay Mix scales the filtered return by up to 1.1 before ducking.

## Reverb

The input is half the sum of the dry channels plus 0.35 times the sum of the audible delay returns. After pre-delay, four all-pass filters diffuse the signal. Eight delay lines then feed one another. Each receives its own damped, decayed sample minus a quarter of the sum of all eight, plus alternating positive and negative copies of half the diffuse input. This mixing rule is a Householder reflection. The first four read positions wobble by up to 0.16 ms, a quarter cycle apart at 0.55 Hz.

| Type | Nominal decay from minimum to maximum Size | Length multiplier | Return gain before Mix |
| --- | --- | --- | --- |
| Room | 0.2–0.9 s | 0.32 | 0.75 |
| Plate | 0.5–3.1 s | 0.62 | 0.52 |
| Hall | 1.2–6.7 s | 1.25 | 0.42 |
| Shimmer | 2–9 s | 1.25 | 0.42 |

Size also multiplies the line lengths by 0.75–1.25. The nominal decay sets the per-line feedback factor for a 60 dB decay. Tone, modulation and the extra Shimmer path affect actual decay. Shimmer reads two moving taps with 50 ms windows half a cycle apart to shift the previous stereo return up an octave, then feeds 42% back before diffusion. Different combinations of the eight outputs create the left and right returns. A low-cut stage removes bass, then Reverb Mix adds up to 1.5 times the result before ducking.

## Evidence and limits

Addresses below refer to the extracted VST3 arm64 slice. The implementation uses static disassembly and little-endian float constants. The structural names and DSP terminology describe the reconstructed operations.

| Location | Evidence |
| --- | --- |
| `0x3e6b68`, `0x3e6ec4–0x3e7358`, `0x3e7ff0–0x3e802c` | Send fade, buffer capacities, initial lengths and fixed delay filter |
| `0x3ea5a0–0x3ea868`, `0x3eacac–0x3eadb8` | Reset and initial send values |
| `0x3ef860–0x3ef894`, `0x3efb30–0x3efccc`, `0x68f86c` | Enable checks, delay selection, dynamics and beat table |
| `0x3efcd4–0x3eff90`, `0x643670` | Reverb decay factors, length smoothing and eight base durations |
| `0x3effb0–0x3f06ac` | All-pass filters, modulation, feedback matrix and stereo decode |
| `0x3f06b0–0x3f0a58` | Summing, envelope, two delay taps, feedback and gain |
| `0x3f0a5c–0x3f0c70` | Reverb send, pre-delay and Shimmer loop |

The REA Hopper record for the enclosing `voco::Engine::sub` is `ev_3828e4f2343fae5365771ff3c4847eb0725fb8a8ca4f50dff41bf5b7d433593c`. Arithmetic and offsets above were checked against the arm64 instructions because the decompiler leaves some vector operations and register assignments unresolved.

Numerical impulse checks on this reconstruction covered all nine delay times at 120 BPM with ping-pong both off and on, reset to silence, and all four room types at 44.1, 48 and 96 kHz. At 48 kHz, the 85 ms delay first returns at sample 4,081 for an impulse at sample 0 because the delay reads before writing. AddressSanitizer and UndefinedBehaviorSanitizer also passed randomized control changes in 1–32 sample blocks at seven rates from 8 to 192 kHz. No runtime comparison against the installed plugin was made. Floating-point rounding, the decay function and the exact behavior during automation may differ.
