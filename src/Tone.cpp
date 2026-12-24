#include "Tone.h"

namespace voco {
using namespace detail;

// Engine::sub + 0x116c. The detector follows the louder channel.
void Tone::gate(float* l, float* r, int n, const Params& p, bool first) {
    if (!gateFade.start(p[gateOn] > .5f, first, rate)) {
        gateGain = 1;
        return;
    }
    const float threshold = dbGain(p[gateThr]);
    const float attack = speed(.0012f, rate), release = speed(.110f, rate);
    const float decay = speed(.025f, rate);
    for (int i = 0; i < n; ++i) {
        float v = peak(l[i], r[i]);
        gatePeak = std::max(v, mix(gatePeak, v, decay));
        const float open = std::clamp((gatePeak - .6f * threshold) / (.4f * threshold), 0.f, 1.f);
        gateGain = mix(gateGain, open, open > gateGain ? attack : release);
        const float gain = mix(1, .03f + .97f * gateGain, gateFade.next());
        l[i] *= gain;
        r[i] *= gain;
    }
}

namespace {
// Alternating branches of a two-times polyphase half-band IIR.
// Designed for the (width, dB) pairs at 0x3e74f8 and 0x3e7550.
constexpr float upCoeffs[] = {.045728148f, .168087546f, .332501112f, .50448575f,
                              .663202022f, .803780868f, .933855804f};
constexpr float downCoeffs[] = {.054217526f, .19679797f, .383087327f, .573136411f,
                                .748720944f, .91429371f};
template <size_t N>
float branch(float x, const float (&a)[N], float (&memory)[N], int parity) {
    for (size_t j = parity; j < N; j += 2) {
        const float y = memory[j] + a[j] * x;
        memory[j] = x - a[j] * y;
        x = y;
    }
    return x;
}

float shape(float x, int type) {
    switch (type) {
        case 0: return std::tanh(x);
        case 1:
            x += .22f;
            return (x > 0 ? std::tanh(x) : std::tanh(.7f * x) / .85f) - .2165f;
        case 2: return x / std::pow(1 + x * x * x * x, .25f);
        default: {
            const float fuzz = std::tanh(2.2f * x);
            return .85f * fuzz + .15f * std::sin(4 * fuzz);
        }
    }
}
} // namespace

float Tone::DriveChannel::run(float x, int type, float gain, float trim, float wet, float lowpass) {
    auto pass = [&](int parity) {
        const float v = branch(x, upCoeffs, up, parity);
        return branch(mix(v, trim * shape(v * gain, type), wet), downCoeffs, down, parity);
    };
    const float y = .5f * (pass(0) + odd);
    odd = pass(1);
    dc = y - last + .9985f * dc;
    last = y;
    return lp = mix(lp, dc, lowpass);
}

void Tone::process(float* l, float* r, int n, const Params& p, bool first) {
    float* channels[] = {l, r};
    if (eqFade.start(p[eqOn] > .5f, first, rate)) {
        eq[0].setup(SVF::HighPass, rate, p[hpf], .71f);
        eq[1].setup(SVF::LowShelf, rate, 190, .7f, p[low]);
        eq[2].setup(SVF::Bell, rate, 380, 1, p[mud]);
        eq[3].setup(SVF::Bell, rate, 3600, .8f, p[pres]);
        eq[4].setup(SVF::HighShelf, rate, 10000, .7f, p[air]);
        for (int i = 0; i < n; ++i) {
            const float fade = eqFade.next();
            for (int c = 0; c < 2; ++c) {
                float& x = channels[c][i];
                float y = x;
                for (auto& f : eq) y = f.run(c, y);
                x = mix(x, y, fade);
            }
        }
    }
    deEssGain = 1;
    if (deFade.start(p[deOn] > .5f, first, rate)) {
        deFilter.setup(SVF::HighPass, rate, p[deFreq], .71f);
        const float amount = .01f * p[deAmt];
        const float attack = speed(.0004f, rate);
        const float trebleDecay = speed(.035f, rate), totalDecay = speed(.060f, rate);
        for (int i = 0; i < n; ++i) {
            const float hl = deFilter.run(0, l[i]), hr = deFilter.run(1, r[i]);
            const float hi = peak(hl, hr), full = peak(l[i], r[i]);
            highEnvelope = mix(highEnvelope, hi, hi > highEnvelope ? attack : trebleDecay);
            fullEnvelope = mix(fullEnvelope, full, full > fullEnvelope ? attack : totalDecay);
            const float limit = std::max(.004f, .75f * (.9f - .78f * amount) * fullEnvelope);
            const float gain = highEnvelope > limit ? std::max(1 - .9f * amount, limit / highEnvelope) : 1;
            const float delta = deFade.next() * (gain - 1);
            l[i] += delta * hl;
            r[i] += delta * hr;
            deEssGain = std::min(deEssGain, gain);
        }
    }
    compressionDB = 0;
    if (compFade.start(p[compOn] > .5f, first, rate)) {
        const float a = .01f * p[comp];
        const float threshold = -12 - 24 * a;
        const float slope = 1 - 1 / (1.5f + 6.5f * a);
        const float makeup = dbGain(-.42f * a * threshold * slope);
        const float attack = speed(.001f * p[compAtk], rate);
        const float release = speed(.001f * p[compRel], rate);
        for (int i = 0; i < n; ++i) {
            const float over = decibels(peak(l[i], r[i])) - threshold;
            const float knee = over < -4 ? 0 : over > 4 ? over : (over + 4) * (over + 4) / 16;
            const float target = slope * knee;
            reduction = mix(reduction, target, target > reduction ? attack : release);
            const float gain = mix(1, makeup * dbGain(-reduction), .01f * p[compPar] * compFade.next());
            l[i] *= gain;
            r[i] *= gain;
            compressionDB = std::max(compressionDB, reduction);
        }
    }
    if (satFade.start(p[satOn] > .5f, first, rate)) {
        const int type = int(p[satType]);
        const float amount = .01f * p[drive];
        const float gain = dbGain((type == 3 ? 34 : 26) * amount);
        const float trim = (type == 3 ? .8f : 1.f) * std::pow(gain, -.62f);
        const float lp = type == 0 ? 1 - std::exp(-2 * pi * (18000 - 9000 * amount) / rate) : 1;
        for (int i = 0; i < n; ++i) {
            const float fade = satFade.next();
            for (int c = 0; c < 2; ++c) {
                float& x = channels[c][i];
                x = mix(x, saturation[c].run(x, type, gain, trim, .01f * p[satMix], lp), fade);
            }
        }
    }
    if (lofiFade.start(p[lofiOn] > .5f, first, rate)) {
        telephone[0].setup(SVF::HighPass, rate, p[lofiLo], .6f);
        telephone[1].setup(SVF::HighPass, rate, p[lofiLo], 1);
        telephone[2].setup(SVF::LowPass, rate, p[lofiHi], .6f);
        telephone[3].setup(SVF::LowPass, rate, p[lofiHi], 1);
        const float amount = p[crush] * .01f;
        const float interval = 1 + 22 * amount * amount * rate / 48000;
        const float steps = std::exp2(15 - 11 * amount);
        for (int i = 0; i < n; ++i) {
            const float fade = lofiFade.next();
            const bool update = amount > .005f && ++counter >= interval;
            if (update) counter -= interval;
            for (int c = 0; c < 2; ++c) {
                float& x = channels[c][i];
                float y = x;
                for (auto& f : telephone) y = f.run(c, y);
                if (update) held[c] = std::round(y * steps) / steps;
                x = mix(x, amount > .005f ? held[c] : y, fade);
            }
        }
    }
}
} // namespace voco
