#include "Space.h"
#include "Presets.h"
#include <algorithm>
#include <cmath>

namespace voco {
namespace {
constexpr float pi = 3.141592654f;
constexpr float inverseQ = 1.0f / 0.70f;

// Tables at arm64 0x68f86c and 0x643670 in the VST3. Times in seconds.
constexpr float beats[] = {0, 0, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1, 1.5f, 2};
constexpr float lineSeconds[] = {0.029700002f, 0.0371f, 0.0411f, 0.043700002f,
                                 0.0533f, 0.059900004f, 0.0677f, 0.0731f};
constexpr float diffusionSeconds[] = {0.00477f, 0.00359f, 0.012730001f, 0.009300001f};

struct Room {
    float baseTime, extraTime, lengthScale, gain;
};
constexpr Room rooms[] = {
    {0.2f, 0.7f, 0.32f, 0.75f}, // Room
    {0.5f, 2.6f, 0.62f, 0.52f}, // Plate
    {1.2f, 5.5f, 1.25f, 0.42f}, // Hall
    {2.0f, 7.0f, 1.25f, 0.42f}  // Shimmer
};

float pole(float hz, float rate) {
    return 1.0f - std::exp(-2.0f * pi * std::min(hz, 0.45f * rate) / rate);
}

float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }

// Polynomial oscillator from 0x3f010c. The negative modulation depth below
// compensates for the phase convention of this approximation.
float wave(float p) {
    const float x = 2.0f * (wrap(p) - 0.5f);
    const float y = 4.0f * x * (1.0f - std::abs(x));
    return y + 0.225f * (y * std::abs(y) - y);
}
} // namespace

void Space::Ring::resize(double n) {
    std::size_t capacity = 1;
    while (capacity < static_cast<std::size_t>(n)) capacity <<= 1;
    samples.resize(capacity);
    mask = capacity - 1;
    head = 0;
}

void Space::Ring::clear() {
    std::fill(samples.begin(), samples.end(), 0.0f);
}

void Space::Ring::push(float sample) {
    head = (head + 1) & mask;
    samples[head] = sample;
}

float Space::Ring::read(float age) const {
    // Age zero denotes the most recent write. The delay and FDN read before
    // writing, whereas the pre-delay and octave shifter write before reading.
    const std::size_t n = static_cast<std::size_t>(age);
    const float t = age - static_cast<float>(n);
    const float recent = samples[(head - n) & mask];
    return recent + t * (samples[(head - n - 1) & mask] - recent);
}

float Space::Ring::diffuse(float sample, std::size_t lag) {
    const float delayed = samples[(head + 1 - lag) & mask];
    const float write = sample - 0.68f * delayed;
    push(write);
    return delayed + 0.68f * write;
}

void Space::prepare(double sampleRate) {
    rate = static_cast<float>(sampleRate);
    ramp = 1.0f / (0.012f * rate);
    attack = 1.0f - std::exp(-1.0f / (0.004f * rate));
    release = 1.0f - std::exp(-1.0f / (0.220f * rate));

    // Fixed high-pass on the delay return, set up at 0x3e7ff0.
    const float g = std::tan(pi * std::min(180.0f, 0.47f * rate) / rate);
    a1 = 1.0f / (1.0f + g * (g + inverseQ));
    a2 = g * a1;
    a3 = g * a2;
    for (auto& side : delay) side.ring.resize(2.6 * sampleRate);
    preDelay.resize(0.20 * sampleRate);
    octave.resize(0.12 * sampleRate);
    for (std::size_t i = 0; i < diffuser.size(); ++i) {
        diffuser[i].resize(0.03 * sampleRate);
        diffusionSamples[i] = static_cast<std::size_t>(rate * diffusionSeconds[i]);
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        lines[i].resize(0.16 * sampleRate);
        length[i] = lineSeconds[i] * rate * rooms[roomType].lengthScale * (0.75f + 0.5f * roomSize);
    }
    reset();
}

void Space::reset() {
    // Verb::reset (0x3ea720) zeros the buffers and filter history while
    // retaining the modulation phases and the most recent room lengths.
    first = true;
    envelope = delayTime = oldTime = octaveInput = 0;
    fade = 1;
    for (auto& side : delay) {
        side.ring.clear();
        side.band = side.low = side.tone = 0;
    }
    preDelay.clear();
    octave.clear();
    for (Ring& r : diffuser) r.clear();
    for (Ring& r : lines) r.clear();
    damped.fill(0);
    lowCut.fill(0);
}

void Space::updateDelay(int time, float bpm) {
    const float seconds = time == 0 ? 0.085f : time == 1 ? 0.135f :
        beats[time] * 60.0f / std::max(bpm, 40.0f);
    const float target = rate * std::min(2.4f, seconds);
    if (delayTime <= 0) delayTime = target;
    if (fade >= 1 && std::abs(target - delayTime) > 1) {
        oldTime = delayTime;
        delayTime = target;
        fade = 0;
    }
}

Space::Stereo Space::echo(Stereo in, bool ping, float feedback, float cutoff) {
    if (fade < 1) fade = std::min(1.0f, fade + 1.0f / (0.030f * rate));
    Stereo wet{};
    for (std::size_t i = 0; i < delay.size(); ++i) {
        auto& ch = delay[i];
        float x = ch.ring.read(delayTime);
        if (fade < 1) {
            const float previous = ch.ring.read(oldTime);
            x = previous + fade * (x - previous);
        }
        const float delta = x - ch.low;
        const float band = a1 * ch.band + a2 * delta;
        const float low = ch.low + a2 * ch.band + a3 * delta;
        ch.band = 2 * band - ch.band;
        ch.low = 2 * low - ch.low;
        const float high = x - inverseQ * band - low;
        ch.tone += cutoff * (high - ch.tone);
        wet[i] = ch.tone;
    }
    if (ping) {
        const float mono = 0.7f * (in[0] + in[1]);
        delay[0].ring.push(std::tanh(delaySend * mono + feedback * wet[1]));
        delay[1].ring.push(std::tanh(std::max(0.25f, feedback) * wet[0]));
    } else {
        for (std::size_t i = 0; i < delay.size(); ++i)
            delay[i].ring.push(std::tanh(delaySend * in[i] + feedback * wet[i]));
    }
    return wet;
}

void Space::updateRoom(int type, float size, float tone) {
    roomType = type;
    roomSize = size;
    const Room room = rooms[type];
    const float rt60 = room.baseTime + room.extraTime * size;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const float target = lineSeconds[i] * rate * room.lengthScale * (0.75f + 0.5f * size);
        length[i] += 0.08f * (target - length[i]);
        decay[i] = std::pow(10.0f, -3.0f * length[i] / (rt60 * rate));
    }
    damping = pole(tone, rate);
    roomGain = room.gain;
}

float Space::shimmer() {
    // Two shrinking delay taps one half-cycle apart, triangular crossfade.
    octave.push(octaveInput);
    const float window = 0.050f * rate;
    octavePhase = wrap(octavePhase + 1.0f / window);
    const auto tap = [&](float p) {
        const float weight = 1.0f - std::abs(2.0f * p - 1.0f);
        return weight * octave.read(2.0f + (1.0f - p) * window);
    };
    return tap(octavePhase) + tap(wrap(octavePhase + 0.5f));
}

Space::Stereo Space::reverberate(float send, float preSamples) {
    preDelay.push(send);
    float x = preDelay.read(preSamples);
    if (roomType == 3) x += 0.42f * shimmer();
    for (std::size_t i = 0; i < diffuser.size(); ++i)
        x = diffuser[i].diffuse(x, diffusionSamples[i]);

    phase = wrap(phase + 0.55f / rate);
    Lines feedback{};
    float sum = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        float age = length[i];
        if (i < 4) age += rate * (-0.00016f * wave(phase + 0.25f * static_cast<float>(i)));
        damped[i] += damping * (lines[i].read(age) - damped[i]);
        feedback[i] = decay[i] * damped[i];
        sum += feedback[i];
    }
    // Eight-way Householder reflection, with alternating polarity on the input.
    for (std::size_t i = 0; i < lines.size(); ++i)
        lines[i].push(feedback[i] - 0.25f * sum + (i % 2 ? -0.5f : 0.5f) * x);

    const auto& d = damped;
    Stereo wet{
        roomGain * (d[0] - d[2] + d[4] - d[6] + 0.4f * (d[1] + d[5])),
        roomGain * (d[1] - d[3] + d[5] - d[7] + 0.4f * (d[2] + d[6]))
    };
    for (std::size_t i = 0; i < wet.size(); ++i) {
        lowCut[i] += (2.0f * pi * 160.0f / rate) * (wet[i] - lowCut[i]);
        wet[i] -= lowCut[i];
    }
    octaveInput = roomType == 3 ? 0.5f * (wet[0] + wet[1]) : 0.0f;
    return wet;
}

void Space::process(float* left, float* right, int count, const float* p, float bpm) {
    if (count <= 0 || rate <= 0) return;
    const bool delayOn = p[dlyOn] > 0.5f;
    const bool verbOn = p[revOn] > 0.5f;
    if (first) {
        delaySend = delayOn ? 1.0f : 0.0f;
        verbSend = verbOn ? 1.0f : 0.0f;
        first = false;
    }
    const bool runDelay = delayOn || delaySend > 0.0001f;
    const bool runVerb = verbOn || verbSend > 0.0001f;
    if (!runDelay && !runVerb) return;

    updateDelay(static_cast<int>(std::clamp(p[dlyTime], 0.0f, 8.0f)), bpm);
    const float delayPole = pole(p[dlyTone], rate);
    const float preSamples = std::max(1.0f, p[revPre] * 0.001f * rate);
    if (runVerb)
        updateRoom(static_cast<int>(std::clamp(p[revType], 0.0f, 3.0f)),
                   p[revSize] * 0.01f, p[revTone]);

    for (int i = 0; i < count; ++i) {
        const Stereo in{left[i], right[i]};
        const float level = std::min(1.0f, 2.8f * std::max(std::abs(in[0]), std::abs(in[1])));
        envelope += (level > envelope ? attack : release) * (level - envelope);

        Stereo echoes{}, tail{};
        if (runDelay) {
            delaySend = std::clamp(delaySend + (delayOn ? ramp : -ramp), 0.0f, 1.0f);
            echoes = echo(in, p[dlyPing] > 0.5f, p[dlyFb] * 0.01f, delayPole);
            const float gain = p[dlyMix] * 0.01f * (1.0f - 0.85f * p[dlyDuck] * 0.01f * envelope) * 1.1f;
            for (float& sample : echoes) sample *= gain;
        }
        if (runVerb) {
            verbSend = std::clamp(verbSend + (verbOn ? ramp : -ramp), 0.0f, 1.0f);
            const float mono = 0.5f * (in[0] + in[1]) + 0.35f * (echoes[0] + echoes[1]);
            tail = reverberate(verbSend * mono, preSamples);
            const float gain = p[revMix] * 0.01f * 1.5f * (1.0f - 0.85f * p[revDuck] * 0.01f * envelope);
            for (float& sample : tail) sample *= gain;
        }
        left[i] = in[0] + echoes[0] + tail[0];
        right[i] = in[1] + echoes[1] + tail[1];
    }
}

} // namespace voco
