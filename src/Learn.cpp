#include "Learn.h"

namespace voco {
using namespace detail;
using std::clamp;

void Learn::prepare(double sampleRate) {
    rate = float(sampleRate);
    tracker.prepare(rate);
    cancel();
    progress = 0;
}

void Learn::start() {
    stats = {};
    result = {};
    progress = 0;
    active = true;
    complete = false;
    tracker.reset();
    for (auto& f : filters) f = {};
    filters[0].setup(SVF::HighPass, rate, 5500, .7f);
    filters[1].setup(SVF::LowPass, rate, 350, .7f);
    filters[2].setup(SVF::LowPass, rate, 520, .7f);
    filters[3].setup(SVF::HighPass, rate, 2000, .54f);
    filters[4].setup(SVF::HighPass, rate, 2000, 1.31f);
    filters[5].setup(SVF::LowPass, rate, 5000, .7f);
    filters[6].setup(SVF::HighPass, rate, 9000, .7f);
}

void Learn::analyse(const float* l, const float* r, int n, float inputGain) {
    if (!active || n <= 0) return;
    auto& s = stats;
    const auto square = [](float a) { return a * a; };
    const float inv = .5f / std::max(inputGain, 1.e-6f);
    float total = 0, high = 0, bass = 0, body = 0, mid = 0, top = 0;
    for (int i = 0; i < n; ++i) {
        const float x = inv * (l[i] + r[i]);
        total += square(x);
        high += square(filters[0].run(0, x));
        bass += square(filters[1].run(0, x));
        body += square(filters[2].run(0, x));
        mid += square(filters[5].run(0, filters[4].run(0, filters[3].run(0, x))));
        top += square(filters[6].run(0, x));
        tracker.push(x);
    }
    const float a = 1 - std::exp(-float(n) / (.03f * rate));
    s.energy = mix(s.energy, total / n, a);
    s.treble = mix(s.treble, high / n, a);
    float level = std::sqrt(s.energy);
    s.noise = std::min(s.noise * 1.0005f, std::max(level, 1.e-5f));
    if (level <= clamp(3 * s.noise, .0016f, .01f)) return;
    s.total += total / n;
    s.high += high / n;
    s.low += bass / n;
    s.body += body / n;
    s.presence += mid / n;
    s.air += top / n;
    s.samples += n;
    ++s.frames;
    float db = decibels(level);
    s.sumDB += db;
    s.sumSquaredDB += db * db;
    s.maxTreble = std::max(s.maxTreble * .9997f, std::sqrt(s.treble));
    if (tracker.voiced()) {
        const float semis = 12 * std::log2(tracker.frequency() / 32.7032f);
        const int note = int(std::round(semis));
        ++s.hist[clamp(note, 0, 95)];
        ++s.notes;
        s.dev += std::abs(semis - note) * 100;
    }
    progress = std::min(1.f, s.samples / (5 * rate));
    if (progress >= 1) finish();
}

void Learn::finish() {
    auto& s = stats;
    int count = 0;
    if (s.notes) {
        for (int i = 0; i < 96; ++i) {
            count += s.hist[i];
            if (2 * count >= s.notes) {
                result.hz = 32.7032f * std::exp2(i / 12.f);
                break;
            }
        }
        result.detuning = s.dev / s.notes;
    }
    const float power = std::max(s.total, 1.e-12f);
    const float rms = std::sqrt(power / s.frames);
    result.levelDB = decibels(rms);
    result.noiseDB = decibels(s.noise);
    result.bass = std::sqrt(s.low / power);
    result.body = std::sqrt(s.body / power);
    result.presence = std::sqrt(s.presence / power);
    result.airBand = std::sqrt(s.air / power);
    result.highRatio = s.high / power;
    result.sibilance = s.maxTreble / rms;
    const float avgDB = s.sumDB / s.frames;
    result.variation = std::sqrt(std::max(0.f, s.sumSquaredDB / s.frames - avgDB * avgDB));
    active = false;
    complete = true;
}

// The editor applies either a few corrections or an entire new preset.
// See 0x3c5764 and 0x3c588c in Canvas::timerCallback.
Params VoiceProfile::adapt(Params v, bool makePreset) const {
    const float gain = clamp(-20 - levelDB, -18.f, 18.f);
    const float threshold = clamp(noiseDB + gain + 9, -72.f, -36.f);
    if (!makePreset) {
        v[inGain] = gain;
        v[gateOn] = v[deOn] = v[eqOn] = 1;
        v[gateThr] = threshold;
        // The small adjustment uses the energy ratio, before the square root.
        v[deAmt] = clamp((highRatio - .1f) * 220, 12.f, 75.f);
        const float cut = clamp((.72f - bass) * 14, -5.f, 0.f);
        v[mud] = clamp(std::min(v[mud], cut + .5f * v[mud]), -12.f, 12.f);
        return v;
    }
    auto p = defaults();
    for (std::size_t i = 0; i < p.size(); ++i)
        if (parameters[i].choices == "Off|On") p[i] = 0;
    for (Param id : {bypass, key, scale, limOn}) p[id] = v[id];
    const float median = hz > 0 ? hz : 180;
    const bool highVoice = median > 200;
    const float presenceDB = decibels(.16f / std::max(presence, .0001f));
    const float topDB = decibels(.045f / std::max(airBand, .0001f));
    p[inGain] = gain;
    p[outGain] = 4;
    p[gateThr] = threshold;
    p[gateOn] = p[tuneOn] = p[eqOn] = p[deOn] = p[compOn] = p[satOn] = 1;
    p[retune] = clamp(28 + 1.8f * detuning, 30.f, 85.f);
    p[human] = clamp(45 - detuning, 5.f, 40.f);
    p[hpf] = clamp(.6f * median, 70.f, 180.f);
    p[low] = clamp(9 * (.7f - bass), -3.f, 3.f);
    p[mud] = clamp(14 * (.8f - body) - 1.5f, -5.f, 0.f);
    p[pres] = clamp(1.2f + .17f * presenceDB, -1.5f, 5.5f);
    p[air] = clamp(2.5f + .2f * topDB, .5f, 6.f);
    p[deAmt] = clamp(18 + 45 * sibilance, 18.f, 75.f);
    p[deFreq] = highVoice ? 7000 : 6000;
    p[comp] = clamp(20 + 4 * variation, 28.f, 65.f);
    p[compAtk] = 4;
    p[compRel] = clamp(130 - 6 * variation, 70.f, 120.f);
    p[satType] = bass < .55f ? 1 : 0;
    p[drive] = clamp(presenceDB + 15, 10.f, 28.f);
    p[dblOn] = p[dlyOn] = p[revOn] = p[dlyPing] = 1;
    p[dblDet] = 8; p[dblWidth] = 95; p[dblMix] = highVoice ? 24 : 18;
    p[dlyTime] = 4; p[dlyFb] = 24; p[dlyMix] = 11;
    p[revType] = 1; p[revSize] = highVoice ? 46 : 38;
    p[revPre] = 26; p[revMix] = highVoice ? 18 : 15;
    return p;
}
} // namespace voco
