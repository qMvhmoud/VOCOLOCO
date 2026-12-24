#include "Engine.h"
#include <stdexcept>

namespace voco {
using namespace detail;

void Engine::Ramp::set(float gain, int steps, bool first) {
    if (first) { value = target = gain; remaining = 0; }
    if (target == gain) return;
    remaining = steps;
    target = gain;
    step = (gain - value) / steps;
}

float Engine::Ramp::next() {
    if (remaining > 0) value = --remaining ? value + step : target;
    return value;
}

void Engine::prepare(double sampleRate) {
    if (!std::isfinite(sampleRate) || sampleRate < 8000 || sampleRate > 384000)
        throw std::invalid_argument("Expected a sample rate between 8 and 384 kHz");
    rate = float(sampleRate);
    learn.prepare(rate);
    tuner.prepare(rate);
    layers.prepare(rate);
    motion.prepare(rate);
    space.prepare(rate);
    reset();
}

void Engine::reset() {
    if (rate == 0) return;
    first = true;
    tempo = 120;
    input = output = {};
    limiter = 1;
    levels = {};
    tone = {};
    tone.rate = rate;
    dry = {};
    learn.cancel();
    learn.progress = 0;
    tuner.reset();
    layers.reset();
    motion.reset();
    space.reset();
}

void Engine::process(float* l, float* r, int frames, const Params& controls, float bpm) {
    if (!l || frames < 1 || rate == 0) return;
    if (std::isfinite(bpm) && bpm > 20) tempo = bpm;
    Params target{};
    for (size_t j = 0; j < target.size(); ++j) {
        const auto& spec = parameters[j];
        const float v = std::isfinite(controls[j]) ? controls[j] : spec.initial;
        target[j] = std::clamp(v, spec.minimum, spec.maximum);
        if (!spec.choices.empty()) target[j] = std::round(target[j]);
    }
    for (int i = 0; i < frames;) {
        const int n = std::min(frames - i, 32);
        if (r && r != l) {
            sub(l + i, r + i, n, target);
        } else {
            float other[32];
            std::copy_n(l + i, n, other);
            sub(l + i, other, n, target);
            for (int j = 0; j < n; ++j) l[i+j] = .5f * (l[i+j] + other[j]);
        }
        i += n;
    }
}

namespace {
float ceiling(float x) {
    const float a = std::abs(x);
    return a < .7f ? x : std::copysign(.7f + .266f * std::tanh((a - .7f) / .266f), x);
}
float clean(float x) { return std::isfinite(x) ? x : 0.f; }
}

void Engine::sub(float* l, float* r, int n, const Params& t) {
    const float smooth = 1 - std::exp(-float(n) / (.018f * rate));
    for (size_t j = 0; j < t.size(); ++j)
        p[j] = (first || !parameters[j].choices.empty()) ? t[j] : mix(p[j], t[j], smooth);
    input.set(dbGain(t[inGain]), int(.03 * rate), first);
    output.set(dbGain(t[outGain]), int(.03 * rate), first);
    dry.start(t[bypass] > .5f, first, rate);
    float dryL[32], dryR[32];
    levels.input *= .985f;
    levels.output *= .985f;
    for (int i = 0; i < n; ++i) {
        dryL[i] = clean(l[i]);
        dryR[i] = clean(r[i]);
        const float gain = input.next();
        l[i] = clean(dryL[i] * gain);
        r[i] = clean(dryR[i] * gain);
        levels.input = std::max(levels.input, peak(l[i], r[i]));
    }

    // Stages appear in this order in Engine::sub, independently of the editor tabs.
    learn.analyse(l, r, n, input.value);
    tone.gate(l, r, n, p, first);
    tuner.process(l, r, n, p.data(), false, t.data());
    tone.process(l, r, n, p, first);
    layers.process(l, r, n, p.data(), tuner, false, t.data());
    motion.process(l, r, n, p, first, tempo);
    space.process(l, r, n, p.data(), tempo);
    levels.frequency = tuner.frequency();
    levels.correctionCents = tuner.correctionCents();
    levels.compressionDB = tone.compressionDB;
    levels.deEssGain = tone.deEssGain;

    const float release = speed(.060f, rate);
    for (int i = 0; i < n; ++i) {
        const float gain = output.next();
        float a = l[i] * gain, b = r[i] * gain;
        if (t[limOn] > .5f) {
            const float m = peak(a, b);
            const float want = m > .8f ? .8f / m : 1;
            limiter = mix(limiter, want, want < limiter ? .25f : release);
            a = ceiling(a * limiter);
            b = ceiling(b * limiter);
        }
        const float f = dry.next();
        l[i] = f == 1 ? dryL[i] : clean(mix(a, dryL[i], f));
        r[i] = f == 1 ? dryR[i] : clean(mix(b, dryR[i], f));
        levels.output = std::max(levels.output, peak(l[i], r[i]));
    }
    first = false;
}
} // namespace voco
