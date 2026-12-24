#pragma once
#include <algorithm>
#include <cmath>

namespace voco::detail {

constexpr float pi = 3.14159265358979323846f;
inline float mix(float x, float y, float amount) { return x + (y - x) * amount; }
inline float dbGain(float db) { return std::pow(10.f, db * .05f); }
inline float decibels(float x) { return 20 * std::log10(std::max(x, 1.e-7f)); }
inline float peak(float l, float r) { return std::max(std::abs(l), std::abs(r)); }
inline float speed(float seconds, float rate) { return 1 - std::exp(-1 / (seconds * rate)); }

struct Fade {
    float value = 0, step = 0;
    bool start(bool enabled, bool first, float rate) {
        if (first) value = enabled ? 1.f : 0.f;
        step = (enabled ? 1.f : -1.f) / (.012f * rate);
        return enabled || value > .0001f;
    }
    float next() { return value = std::clamp(value + step, 0.f, 1.f); }
};

// Two-integrator state variable filter. Coefficients are common to both channels.
struct SVF {
    enum Mode { HighPass, LowPass, Bell, LowShelf, HighShelf };
    float a1 = 0, a2 = 0, a3 = 0, m0 = 0, m1 = 0, m2 = 0;
    float z1[2]{}, z2[2]{};

    void setup(Mode mode, float rate, float hz, float q, float db = 0) {
        float g = std::tan(pi * std::clamp(hz, 10.f, .47f * rate) / rate);
        float k = 1.f / q;
        const float A = dbGain(.5f * db);
        switch (mode) {
            case LowPass:  m0 = 0; m1 = 0; m2 = 1; break;
            case HighPass: m0 = 1; m1 = -k; m2 = -1; break;
            case Bell:
                k /= A;
                m0 = 1; m1 = k * (A * A - 1); m2 = 0;
                break;
            case LowShelf:
                g /= std::sqrt(A);
                m0 = 1; m1 = k * (A - 1); m2 = A * A - 1;
                break;
            case HighShelf:
                g *= std::sqrt(A);
                m0 = A * A; m1 = A * k * (1 - A); m2 = 1 - A * A;
                break;
        }
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float run(int channel, float x) {
        float& b = z1[channel];
        float& l = z2[channel];
        const float v = x - l;
        const float band = a1 * b + a2 * v;
        const float lp = l + a2 * b + a3 * v;
        b = 2 * band - b;
        l = 2 * lp - l;
        return m0 * x + m1 * band + m2 * lp;
    }
};

} // namespace voco::detail
