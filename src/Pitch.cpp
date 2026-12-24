#include "Pitch.h"
#include "Presets.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace voco {
namespace {
constexpr float middleC = 261.6256103515625f;
constexpr float silence = 0.0012f;
constexpr float minDelay = 3.0f;
constexpr float inactive = 0.0001f;
constexpr float noTarget = -9999.0f;

// ARM64 __const at 0x68f578. Each row has an integer count followed by
// twelve floats in cents. Some labels share pitch sets.
struct Scale { int count; float cents[12]; };
constexpr Scale scales[] = {
    {12, {0, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100}}, // Chromatic
    { 7, {0, 200, 400, 500, 700, 900, 1100}}, // Major
    { 7, {0, 200, 300, 500, 700, 800, 1000}}, // Minor
    { 7, {0, 200, 300, 500, 700, 800, 1100}}, // Harm Minor
    { 5, {0, 300, 500, 700, 1000}},           // Pentatonic
    { 6, {0, 300, 500, 600, 700, 1000}},      // Blues
    { 7, {0, 200, 400, 500, 700, 900, 1100}}, // Ajam
    { 7, {0, 200, 300, 500, 700, 800, 1100}}, // Nahawand
    { 7, {0, 100, 400, 500, 700, 800, 1000}}, // Hijaz
    { 7, {0, 100, 300, 500, 700, 800, 1000}}, // Kurd
    { 7, {0, 150, 300, 500, 700, 800, 1000}}, // Bayati
    { 7, {0, 200, 350, 500, 700, 900, 1050}}, // Rast
    { 8, {0, 150, 300, 400, 700, 800, 1000, 1100}}, // Saba
    { 7, {0, 150, 350, 550, 700, 850, 1050}}  // Sikah
};

float nearestNote(float cents, int key, const Scale& scale) {
    const float root = 100.0f * key;
    float relative = cents - root;
    const float octave = std::floor(relative / 1200.0f);
    relative -= 1200.0f * octave;
    float nearest = 0, distance = 1e9f;
    for (float offset : {-1200.0f, 0.0f, 1200.0f}) {
        for (int i = 0; i < scale.count; ++i) {
            const float candidate = scale.cents[i] + offset;
            const float d = std::abs(candidate - relative);
            if (d < distance) {
                distance = d;
                nearest = candidate;
            }
        }
    }
    return root + (octave * 1200.0f + nearest);
}

// 0x3ee128. The chromatic mode has fixed intervals, including -500 and
// -300 cents on the lower voices. Other scales advance by scale degrees.
float harmonyRatio(int selector, float target, int key, const Scale& scale) {
    if (selector < 1 || selector > 6) return 1.0f;
    constexpr int fixed[] = {0, -1200, -500, -300, 400, 700, 1200};
    if (scale.count == 12 || selector == 1 || selector == 6)
        return std::exp2(fixed[selector] / 1200.0f);

    const float root = 100.0f * key;
    const float relative = target - root;
    float octave = std::floor((relative + 1.0f) / 1200.0f);
    const float local = relative - octave * 1200.0f;
    int index = 0;
    for (int i = 1; i < scale.count; ++i)
        if (std::abs(local - scale.cents[i]) < std::abs(local - scale.cents[index]))
            index = i;
    constexpr int small[] = {0, 0, -2, -1, 1, 3};
    constexpr int large[] = {0, 0, -4, -2, 2, 4};
    index += scale.count < 7 ? small[selector] : large[selector];
    if (index < 0) { index += scale.count; --octave; }
    if (index >= scale.count) { index -= scale.count; ++octave; }
    const float to = octave * 1200.0f + scale.cents[index] + root;
    return std::exp2((to - target) / 1200.0f);
}

bool voiceEnabled(const float* targets) {
    return targets[Param::voiceOn] > 0.5f &&
           (std::abs(targets[Param::pitch]) > 0.02f || std::abs(targets[Param::formant]) > 0.02f);
}

float ramp(float& wet, bool on, float step) {
    wet = on ? std::min(1.0f, wet + step) : std::max(0.0f, wet - step);
    return wet;
}
} // namespace

void PitchRing::prepare(double sampleRate, double seconds) {
    resize(static_cast<int>(sampleRate * seconds));
}

void PitchRing::resize(int minSamples) {
    int length = 1;
    while (length < minSamples) length *= 2;
    samples_.assign(length, 0.0f);
    head_ = 0;
    mask_ = length - 1;
}

void PitchRing::reset() {
    std::fill(samples_.begin(), samples_.end(), 0.0f);
    head_ = 0;
}

float PitchRing::read(float delay) const {
    const int d = static_cast<int>(delay);
    const float t = delay - d;
    const float a = at(d - 1), b = at(d), c = at(d + 1), e = at(d + 2);
    const float p = 0.5f * (e - a) + 1.5f * (b - c);
    const float q = a - 2.5f * b + 2.0f * c - 0.5f * e;
    return ((p * t + q) * t + 0.5f * (c - a)) * t + b;
}

float PitchRing::linear(float delay) const {
    const int d = static_cast<int>(delay);
    return at(d) + (at(d + 1) - at(d)) * (delay - d);
}

void PitchTracker::LowPass::prepare(float g, float damping) {
    a1 = 1.0f / (1.0f + g * (g + damping));
    a2 = g * a1;
    a3 = g * a2;
}

float PitchTracker::LowPass::tick(float x) {
    const float v3 = x - z2;
    const float v1 = a1 * z1 + a2 * v3;
    const float v2 = z2 + a2 * z1 + a3 * v3;
    z1 = 2.0f * v1 - z1;
    z2 = 2.0f * v2 - z2;
    return v2;
}

// PitchTracker::prepare at 0x3f1aac. The sample-rate reduction factor is
// integral, so a 48 kHz host uses 12 kHz for the coarse analysis.
void PitchTracker::prepare(double sampleRate) {
    rate_ = static_cast<float>(sampleRate);
    decimation_ = std::max(1, static_cast<int>(std::round(rate_ / 11025.0f)));
    const float reduced = rate_ / decimation_;
    minLag_ = std::max(1, static_cast<int>(reduced / 1100.0f));
    maxLag_ = std::max(minLag_ + 1, static_cast<int>(reduced / 65.0f));
    window_ = std::max(1, static_cast<int>(reduced * 0.021f));
    hop_ = std::max(1, static_cast<int>(reduced * 0.0045f));
    frame_.resize(window_ + maxLag_ + 2);
    difference_.resize(maxLag_ + 2);
    filtered_.resize(window_ + maxLag_ + 8);
    raw_.resize(rate_ > 100000.0f ? 16384 : 8192);
    const float g = std::tan(3.14159265f * std::min(0.47f * rate_, 1800.0f) / rate_);
    filter_[0].prepare(g, 1.85185182f);
    filter_[1].prepare(g, 0.76335883f);
    reset();
}

void PitchTracker::reset() {
    raw_.reset();
    filtered_.reset();
    for (auto& f : filter_) f.z1 = f.z2 = 0;
    period_ = confidence_ = rms_ = 0;
    voiced_ = false;
    decimPhase_ = hopPhase_ = rejectedJumps_ = 0;
}

void PitchTracker::push(float mono) {
    raw_.push(mono);
    const float low = filter_[1].tick(filter_[0].tick(mono));
    if (++decimPhase_ < decimation_) return;
    decimPhase_ = 0;
    filtered_.push(low);
    if (++hopPhase_ < hop_) return;
    hopPhase_ = 0;
    analyse();
}

// 0x3f1368–0x3f1838. YIN-style cumulative mean normalized difference.
void PitchTracker::analyse() {
    for (int i = 0; i < window_ + maxLag_; ++i)
        frame_[i] = filtered_.at(i);
    float power = 0;
    for (int i = 0; i < window_; ++i) power += frame_[i] * frame_[i];
    rms_ = std::sqrt(power / window_);
    if (rms_ < silence) {
        voiced_ = false;
        confidence_ = 0;
        return;
    }

    float cumulative = 0;
    difference_[0] = 1;
    for (int lag = 1; lag <= maxLag_; ++lag) {
        float sum = 0;
        for (int i = 0; i < window_; ++i) {
            const float d = frame_[i] - frame_[i + lag];
            sum += d * d;
        }
        cumulative += sum;
        difference_[lag] = (sum * lag) / std::max(1e-12f, cumulative);
    }
    int lag = minLag_;
    for (int k = minLag_; k < maxLag_; ++k) {
        const float d = difference_[k];
        if (d < difference_[lag]) lag = k;
        if (d < 0.14f && d <= difference_[k - 1] && d <= difference_[k + 1]) {
            lag = k;
            break;
        }
    }
    confidence_ = 1.0f - std::min(1.0f, difference_[lag]);
    if (difference_[lag] > 0.32f) {
        voiced_ = false;
        return;
    }

    const float candidate = refine(lag * decimation_);
    if (voiced_ && period_ > 0) {
        const float change = candidate / period_;
        if ((change > 1.8f || change < 0.56f) && rejectedJumps_ < 2) {
            ++rejectedJumps_;
            return;
        }
    }
    rejectedJumps_ = 0;
    voiced_ = true;
    period_ = candidate;
}

// 0x3f1838–0x3f1a08. Search a small neighborhood at the original rate
// and fit a parabola to the best three squared-error values.
float PitchTracker::refine(int approximatePeriod) const {
    const int first = approximatePeriod - decimation_ - 1;
    const int count = std::min(23, 2 * decimation_ + 3);
    const int length = std::min(1400, std::max(approximatePeriod, int(0.012f * rate_)));
    float errors[23]{};
    int best = 0;
    for (int k = 0; k < count; ++k) {
        float sum = 0;
        for (int i = 0; i < length; ++i) {
            const float d = raw_.at(i) - raw_.at(i + first + k);
            sum += d * d;
        }
        errors[k] = sum;
        if (sum < errors[best]) best = k;
    }
    float result = static_cast<float>(first + best);
    if (best > 0 && best + 1 < count) {
        const float a = errors[best - 1], b = errors[best], c = errors[best + 1];
        const float curvature = a - 2 * b + c;
        if (curvature > 1e-12f) result += 0.5f * (a - c) / curvature;
    }
    return result;
}

void GrainShifter::prepare(double sampleRate) {
    rate_ = static_cast<float>(sampleRate);
    reset();
}

void GrainShifter::reset() {
    grains_ = {};
    untilNext_ = 0;
    clock_ = anchor_ = 0;
}

// 0x3f0c88. Grain spacing controls pitch while playback speed within
// a grain controls the formants. The stereo pair shares all grain states.
void GrainShifter::run(const PitchRing* rings, int channels, float* out,
                       float pitchRatio, float formantRatio, float period,
                       float extraDelay) {
    assert(channels == 1 || channels == 2);
    ++clock_;
    if (--untilNext_ <= 0) {
        const float spacing = period / pitchRatio;
        const float length = std::min(rate_ * 0.045f, 2.0f * period / formantRatio);
        // Keep enough history for a grain that reads faster than real time.
        const double reserve = 3.0 + std::max(0.0f, formantRatio - 1.0f) * length;
        anchor_ += std::floor((clock_ - reserve - anchor_) / period) * period;
        for (auto& g : grains_) {
            if (g.active) continue;
            const float norm = 2.0f * spacing / length;
            g = {static_cast<float>(clock_ - anchor_), formantRatio, 0,
                 1.0f / length, norm > 1 ? std::sqrt(norm) : norm, true};
            break;
        }
        untilNext_ += spacing;
        if (untilNext_ < 1) untilNext_ = spacing;
    }

    std::fill_n(out, channels, 0.0f);
    for (auto& g : grains_) {
        if (!g.active) continue;
        // Polynomial cosine approximation used for the Hann-like envelope.
        const float x = 2.0f * ((g.phase + (g.phase < 0.25f ? 0.75f : -0.25f)) - 0.5f);
        const float y = 4.0f * x * (1.0f - std::abs(x));
        const float cosine = y + 0.225f * (y * std::abs(y) - y);
        const float gain = 0.5f * g.gain * (1.0f - cosine);
        for (int c = 0; c < channels; ++c)
            out[c] += gain * rings[c].read(g.delay + extraDelay);
        g.delay = std::max(1.5f, g.delay + 1.0f - g.rate);
        g.phase += g.increment;
        if (g.phase >= 1.0f) g.active = false;
    }
    if (clock_ > 1e7) {
        clock_ -= 5e6;
        anchor_ -= 5e6;
    }
}

void Pitch::prepare(double sampleRate) {
    rate_ = static_cast<float>(sampleRate);
    fadeStep_ = 1.0f / (0.012f * rate_);
    tracker_.prepare(sampleRate);
    voice_.prepare(sampleRate);
    for (auto& ring : tuneRing_) ring.prepare(sampleRate, 0.05);
    for (auto& ring : voiceRing_) ring.prepare(sampleRate);
    reset();
}

void Pitch::reset() {
    tracker_.reset();
    voice_.reset();
    for (auto& ring : tuneRing_) ring.reset();
    for (auto& ring : voiceRing_) ring.reset();
    first_ = true;
    tracking_ = false;
    tuneWet_ = voiceWet_ = harmonyWet_ = 0;
    delay_ = previousDelay_ = minDelay;
    crossfade_ = 1;
    fadeIncrement_ = 0;
    correction_ = noteAge_ = 0;
    target_ = noTarget;
    ratio_ = 1;
}

// 0x3ebf20–0x3ec204. The nearest-note decision runs every eight samples.
// A new target must improve the pitch error by at least 14 cents.
void Pitch::updateTarget(float period, int key, int scaleIndex, float amount,
                         float retuneTime, float humanTime, bool tuning) {
    float goal = 0, time = 0.020f;
    if (tracker_.voiced()) {
        const float input = 1200.0f * std::log2((rate_ / period) / middleC);
        float chosen = nearestNote(input, key, scales[scaleIndex]);
        if (std::abs(chosen - target_) > 1.0f) {
            if (target_ > -9000.0f &&
                std::abs(input - target_) < std::abs(input - chosen) + 14.0f) {
                chosen = target_;
            } else {
                target_ = chosen;
                noteAge_ = 0;
            }
        }
        noteAge_ += 8.0f / rate_;
        goal = amount * (chosen - input);
        const float held = std::clamp((noteAge_ - 0.120f) * 4.0f, 0.0f, 1.0f);
        time = retuneTime + humanTime * held;
    } else if (tracker_.rms() < silence) {
        target_ = noTarget;
    }
    const float alpha = 1.0f - std::exp(-8.0f / (rate_ * time));
    correction_ = std::clamp(correction_ + alpha * (goal - correction_), -900.0f, 900.0f);
    ratio_ = tuning ? std::exp2(correction_ / 1200.0f) : 1.0f;
}

// 0x3ebe70 and 0x3ec004–0x3ec5a0. This time-varying delay is separate
// from the granular voice shifter. A pitch-period jump swaps read heads.
void Pitch::tune(float& left, float& right, float period, float wet) {
    tuneRing_[0].push(left);
    tuneRing_[1].push(right);
    const float step = 1.0f - ratio_;
    delay_ += step;
    if (crossfade_ < 1.0f) {
        previousDelay_ = std::max(minDelay, previousDelay_ + step);
        crossfade_ += fadeIncrement_;
    } else {
        const float length = std::clamp(period * 0.30f, 24.0f, 400.0f);
        const float lower = minDelay + length * std::max(0.0f, ratio_ - 1.0f);
        float next = delay_;
        float fade = length;
        if (tracker_.voiced()) {
            if (delay_ < lower) next += period;
            else if (delay_ > lower + 1.04f * period) next -= period;
        } else if (delay_ > minDelay + 24.0f) {
            next = minDelay;
            fade = rate_ * 0.004f;
        }
        if (next != delay_) {
            previousDelay_ = delay_;
            delay_ = next;
            crossfade_ = 0;
            fadeIncrement_ = 1.0f / std::max(fade, 24.0f);
        }
    }
    delay_ = std::max(minDelay, delay_);
    const auto read = [this](const PitchRing& ring) {
        const float current = ring.read(delay_);
        if (crossfade_ >= 1) return current;
        const float previous = ring.read(previousDelay_);
        const float w = crossfade_ * crossfade_ * (3.0f - 2.0f * crossfade_);
        return previous + w * (current - previous);
    };
    left += wet * (read(tuneRing_[0]) - left);
    right += wet * (read(tuneRing_[1]) - right);
}

void Pitch::process(float* l, float* r, int n, const float* p,
                    bool forceTracking, const float* targets) {
    const auto* t = targets ? targets : p;
    const bool tuneOn = t[Param::tuneOn] > 0.5f, voiceOn = voiceEnabled(t), harmonyOn = t[Param::harOn] > 0.5f;
    if (first_) {
        tuneWet_ = tuneOn ? 1.0f : 0.0f;
        voiceWet_ = voiceOn ? 1.0f : 0.0f;
        harmonyWet_ = harmonyOn ? 1.0f : 0.0f;
        first_ = false;
    }
    const bool tuning = tuneOn || tuneWet_ > inactive;
    const bool shifting = voiceOn || voiceWet_ > inactive;
    tracking_ = forceTracking || tuning || shifting || harmonyOn || harmonyWet_ > inactive;
    if (!tracking_) return;

    const int key = static_cast<int>(t[Param::key]);
    const int scaleIndex = std::clamp(static_cast<int>(t[Param::scale]), 0, 13);
    const float speed = p[Param::retune] * 0.01f;
    const float amount = p[Param::tuneAmt] * 0.01f;
    const float retuneTime = 0.0006f + 0.22f * std::pow(1.0f - speed, 2.2f);
    const float humanTime = p[Param::human] * 0.01f * 0.16f * (1.0f - 0.5f * speed);
    const float pitchRatio = std::exp2(p[Param::pitch] / 12.0f);
    const float formantRatio = std::exp2(p[Param::formant] / 12.0f);
    for (int i = 0; i < n; ++i) {
        ramp(harmonyWet_, harmonyOn, fadeStep_);
        tracker_.push(0.5f * (l[i] + r[i]));
        const float period = tracker_.period() > 0 ? tracker_.period() : rate_ * 0.006f;
        if ((i & 7) == 0)
            updateTarget(period, key, scaleIndex, amount, retuneTime, humanTime, tuning);
        if (tuning) tune(l[i], r[i], period, ramp(tuneWet_, tuneOn, fadeStep_));
        if (shifting) {
            voiceRing_[0].push(l[i]);
            voiceRing_[1].push(r[i]);
            const float adjusted = std::clamp(period / ratio_, rate_ / 1100, rate_ / 65);
            float wet[2];
            voice_.run(voiceRing_, 2, wet, pitchRatio, formantRatio, adjusted);
            const float mix = p[Param::voiceMix] * 0.01f * ramp(voiceWet_, voiceOn, fadeStep_);
            l[i] += mix * (wet[0] - l[i]);
            r[i] += mix * (wet[1] - r[i]);
        }
    }
}

void Layers::prepare(double sampleRate) {
    rate_ = static_cast<float>(sampleRate);
    fadeStep_ = 1.0f / (0.012f * rate_);
    harmonyRing_.prepare(sampleRate);
    doublerRing_.prepare(sampleRate, 0.12);
    for (auto& v : voices_) v.prepare(sampleRate);
    reset();
}

void Layers::reset() {
    harmonyRing_.reset();
    doublerRing_.reset();
    for (auto& v : voices_) v.reset();
    harmonyWet_ = doublerWet_ = phase_ = 0;
    first_ = true;
}

void Layers::process(float* l, float* r, int n, const float* p, const Pitch& pitch,
                     bool /*lite*/, const float* targets) {
    const auto* t = targets ? targets : p;
    const bool harmonize = t[Param::harOn] > 0.5f, doubleVoice = t[Param::dblOn] > 0.5f;
    if (first_) {
        harmonyWet_ = harmonize ? 1.0f : 0.0f;
        doublerWet_ = doubleVoice ? 1.0f : 0.0f;
        first_ = false;
    }
    if (harmonize || harmonyWet_ > inactive) harmony(l, r, n, p, t, pitch);
    if (doubleVoice || doublerWet_ > inactive) doubler(l, r, n, p, doubleVoice);
}

// 0x3ee108–0x3ee830. Blend two panned harmony voices, optionally adding
// a pair of quieter detuned grains with different delays and formants.
void Layers::harmony(float* l, float* r, int n, const float* p, const float* t,
                     const Pitch& pitch) {
    const auto& scale = scales[std::clamp(static_cast<int>(t[Param::scale]), 0, 13)];
    const float note = pitch.targetCents() > -9000 ? pitch.targetCents() : 0;
    const int key = static_cast<int>(t[Param::key]);
    const int left = static_cast<int>(t[Param::harA]), right = static_cast<int>(t[Param::harB]);
    const float a = harmonyRatio(left, note, key, scale);
    const float b = harmonyRatio(right, note, key, scale);
    const float voiceRatio = voiceEnabled(t) ? std::exp2(p[Param::pitch] / 12.0f) : 1;
    const float raw = pitch.period() > 0 ? pitch.period() : rate_ * 0.006f;
    const float period = std::clamp(raw / (pitch.ratio() * voiceRatio), rate_ / 1100, rate_ / 65);
    const float mix = p[Param::harMix] * 0.01f;
    const float throat = std::exp2(p[Param::harForm] / 12.0f);
    const float thick = p[Param::harThick] * 0.01f;
    for (int i = 0; i < n; ++i) {
        harmonyRing_.push(0.5f * (l[i] + r[i]));
        const float wet = mix * ramp(harmonyWet_, t[Param::harOn] > 0.5f, fadeStep_);
        float mainL = 0, mainR = 0, extraL = 0, extraR = 0;
        if (left) voices_[0].run(&harmonyRing_, 1, &mainL, a, throat, period);
        if (right) voices_[1].run(&harmonyRing_, 1, &mainR, b, throat, period, rate_ * 0.004f);
        if (thick > 0.005f) {
            if (left) voices_[2].run(&harmonyRing_, 1, &extraL, a * 1.0058f,
                                     throat * 0.96f, period, rate_ * 0.017f);
            if (right) voices_[3].run(&harmonyRing_, 1, &extraR, b * 0.9942f,
                                      throat * 1.04f, period, rate_ * 0.024f);
        }
        l[i] += wet * (0.95f * mainL + 0.35f * mainR + thick * (0.20f * extraL + 0.90f * extraR));
        r[i] += wet * (0.35f * mainL + 0.95f * mainR + thick * (0.90f * extraL + 0.20f * extraR));
    }
}

// 0x3ee834–0x3eeaac. The two linearly interpolated delay taps on each
// side are half a cycle apart. Each pair sweeps in the opposite direction.
void Layers::doubler(float* l, float* r, int n, const float* p, bool on) {
    const float span = rate_ * 0.034f;
    const float step = (std::exp2(p[Param::dblDet] / 1200.0f) - 1.0f) / span;
    const float width = p[Param::dblWidth] * 0.01f, mix = p[Param::dblMix] * 0.01f;
    const float leftOffset = rate_ * 0.009f, rightOffset = rate_ * 0.014f;
    for (int i = 0; i < n; ++i) {
        doublerRing_.push(0.5f * (l[i] + r[i]));
        phase_ += step;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        const float other = phase_ < 0.5f ? phase_ + 0.5f : phase_ - 0.5f;
        const float w = 1.0f - std::abs(2.0f * phase_ - 1.0f);
        const float a = w * doublerRing_.linear(leftOffset + (1.0f - phase_) * span)
                     + (1.0f - w) * doublerRing_.linear(leftOffset + (1.0f - other) * span);
        const float b = w * doublerRing_.linear(rightOffset + phase_ * span)
                     + (1.0f - w) * doublerRing_.linear(rightOffset + other * span);
        const float mid = 0.5f * (a + b);
        const float wet = mix * ramp(doublerWet_, on, fadeStep_);
        l[i] += wet * (mid + width * (a - mid));
        r[i] += wet * (mid + width * (b - mid));
    }
}

} // namespace voco
