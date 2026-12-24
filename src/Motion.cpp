#include "Motion.h"

namespace voco {
using namespace detail;

namespace {
float wrap(float t) { return t - std::floor(t); }

// Parabolic approximation plus a curvature correction, U(0) = 0, U(.25) = 1.
float wave(float t) {
    const float x = 1 - 2 * wrap(t);
    const float y = 4 * x * (1 - std::abs(x));
    return y + .225f * (std::abs(y) * y - y);
}
}

void Motion::prepare(double sampleRate) {
    rate = float(sampleRate);
    for (auto& side : ch) {
        side.chorus.prepare(rate, .05);
        side.flange.prepare(rate, .02);
    }
    reset();
}

void Motion::reset() {
    for (auto& side : ch) {
        side.chorus.reset();
        side.flange.reset();
        side.flangeFeedback = side.phaseFeedback = side.coefficient = 0;
        for (auto& mem : side.allpass) mem = 0;
    }
    choPhase = flaPhase = phaPhase = trePhase = 0;
    chop = 1;
}

// VST3 arm64 Engine::sub, 0x3eeab0 to 0x3ef85c.
void Motion::process(float* l, float* r, int n, const Params& p, bool first, float bpm) {
    float* samples[] = {l, r};
    if (choFade.start(p[choOn] > .5f, first, rate)) {
        const float span = rate * .0065f * p[choDepth] * .01f;
        constexpr float base[] = {.0085f, .0117f, .0149f};
        for (int i = 0; i < n; ++i) {
            choPhase = wrap(choPhase + p[choRate] / rate);
            const float m = p[choMix] * .01f * choFade.next();
            for (int c = 0; c < 2; ++c) {
                float& x = samples[c][i];
                auto& ring = ch[c].chorus;
                ring.push(x);
                float delayed = 0;
                for (int j = 0; j < 3; ++j) {
                    const float t = choPhase + j / 3.f + c * .25f;
                    delayed += ring.linear(rate * base[j] + span * wave(t));
                }
                x = (1 - .4f * m) * x + .5f * m * delayed;
            }
        }
    }
    if (flaFade.start(p[flaOn] > .5f, first, rate)) {
        const float span = .0068f * p[flaDepth] * .01f;
        const float m = p[flaMix] * .01f;
        for (int i = 0; i < n; ++i) {
            flaPhase = wrap(flaPhase + p[flaRate] / rate);
            const float fade = flaFade.next();
            for (int c = 0; c < 2; ++c) {
                auto& s = ch[c];
                float& x = samples[c][i];
                const float f = .5f + .5f * wave(flaPhase + c * .22f);
                s.flange.push(x + .01f * p[flaFb] * s.flangeFeedback);
                const float delayed = s.flange.read(std::max(2.f, rate * (.0004f + span * f * f)));
                s.flangeFeedback = std::tanh(delayed);
                x = mix(x, (1 - .3f * m) * (x + 1.4f * m * delayed), fade);
            }
        }
    }
    if (phaFade.start(p[phaOn] > .5f, first, rate)) {
        phaPhase = wrap(phaPhase + p[phaRate] * n / rate);
        float target[2];
        for (int c = 0; c < 2; ++c) {
            const float f = .5f + .005f * p[phaDepth] * wave(phaPhase + c * .2f);
            const float hz = std::min(.45f * rate, 320 * std::exp2(4.2f * f));
            const float g = std::tan(pi * hz / rate);
            target[c] = (g - 1) / (g + 1);
        }
        for (int i = 0; i < n; ++i) {
            const float m = .005f * p[phaMix] * phaFade.next();
            for (int c = 0; c < 2; ++c) {
                auto& s = ch[c];
                float& x = samples[c][i];
                s.coefficient = mix(s.coefficient, target[c], .03f);
                float y = x + s.phaseFeedback * p[phaFb] * .01f;
                for (float& mem : s.allpass) {
                    float v = s.coefficient * y + mem;
                    mem = y - s.coefficient * v;
                    y = v;
                }
                s.phaseFeedback = std::tanh(y);
                x = mix(x, y, m);
            }
        }
    }
    if (treFade.start(p[treOn] > .5f, first, rate)) {
        constexpr float beats[] = {4, 2, 1, .5f, 1.f / 3, .25f, .125f}; // 0x68f850
        const float step = bpm / (60 * beats[int(p[treRate])] * rate);
        const float edge = speed(.0015f, rate);
        for (int i = 0; i < n; ++i) {
            trePhase = wrap(trePhase + step);
            const float d = p[treDepth] * .01f * treFade.next();
            const float osc = wave(trePhase);
            if (int(p[treMode]) == 1) {
                l[i] *= 1 - .45f * d * (1 + osc);
                r[i] *= 1 - .45f * d * (1 - osc);
            } else {
                float u = .5f + .5f * osc;
                if (int(p[treMode]) == 2) {
                    chop = mix(chop, trePhase < .5f ? 1.f : 0.f, edge);
                    u = chop;
                }
                l[i] *= mix(1, u, d);
                r[i] *= mix(1, u, d);
            }
        }
    }
}
} // namespace voco
