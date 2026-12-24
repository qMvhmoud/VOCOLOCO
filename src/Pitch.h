#pragma once

// C++17 reconstruction from the VOCOLOCO 1.1.0 ARM64 VST3.
// All delays and periods are measured in samples at the host rate.
// Call prepare() before use. Processing does not resize or allocate buffers.

#include <array>
#include <cstddef>
#include <vector>

namespace voco {

class PitchRing {
public:
    void prepare(double sampleRate, double seconds = 0.14);
    void resize(int minSamples);
    void reset();
    void push(float sample) {
        head_ = (head_ + 1) & mask_;
        samples_[head_] = sample;
    }
    float at(int delay) const {
        return samples_[(head_ - static_cast<std::size_t>(delay)) & mask_];
    }
    float read(float delay) const;    // Four-point cubic
    float linear(float delay) const;
private:
    std::vector<float> samples_;
    std::size_t head_ = 0, mask_ = 0;
};

class PitchTracker {
public:
    void prepare(double sampleRate);
    void reset();
    void push(float mono);
    bool voiced() const { return voiced_; }
    float period() const { return period_; } // Last accepted period, initially 0
    float frequency() const { return voiced_ && period_ > 0 ? rate_ / period_ : 0; }
    float rms() const { return rms_; }
    float confidence() const { return confidence_; }
private:
    struct LowPass {
        float a1 = 0, a2 = 0, a3 = 0;
        float z1 = 0, z2 = 0;
        void prepare(float g, float damping);
        float tick(float x);
    } filter_[2];
    void analyse();
    float refine(int approximatePeriod) const;
    float rate_ = 48000, period_ = 0, rms_ = 0, confidence_ = 0;
    bool voiced_ = false;
    int decimation_ = 1, hop_ = 1, window_ = 0, minLag_ = 0, maxLag_ = 0;
    int decimPhase_ = 0, hopPhase_ = 0, rejectedJumps_ = 0;
    PitchRing raw_, filtered_;
    std::vector<float> frame_, difference_;
};

class GrainShifter {
public:
    void prepare(double sampleRate);
    void reset();
    // One output frame. The caller has already pushed each input into its ring.
    void run(const PitchRing* rings, int channels, float* out, float pitchRatio,
             float formantRatio, float period, float extraDelay = 0);
private:
    struct Grain {
        float delay = 0, rate = 0, phase = 0, increment = 0, gain = 0;
        bool active = false;
    };
    float rate_ = 48000, untilNext_ = 0;
    double clock_ = 0, anchor_ = 0;
    std::array<Grain, 12> grains_{};
};

// Runs after the gate. p points to smoothed controls in plugin units.
// targets, when provided, holds unsmoothed controls in the same order.
class Pitch {
public:
    void prepare(double sampleRate);
    void reset();
    void process(float* l, float* r, int n, const float* p,
                 bool forceTracking = false, const float* targets = nullptr);
    bool voiced() const { return tracking_ && tracker_.voiced(); }
    float period() const { return tracker_.period(); }
    float frequency() const { return tracking_ ? tracker_.frequency() : 0; }
    float correctionCents() const { return correction_; }
    float targetCents() const { return target_; } // Relative to middle C
    float ratio() const { return ratio_; }
private:
    void tune(float& left, float& right, float period, float wet);
    void updateTarget(float period, int key, int scaleIndex, float amount,
                      float retuneTime, float humanTime, bool tuning);
    PitchTracker tracker_;
    PitchRing tuneRing_[2], voiceRing_[2];
    GrainShifter voice_;
    float rate_ = 48000, fadeStep_ = 0;
    float tuneWet_ = 0, voiceWet_ = 0, harmonyWet_ = 0;
    float delay_ = 3, previousDelay_ = 3, crossfade_ = 1, fadeIncrement_ = 0;
    float correction_ = 0, noteAge_ = 0, target_ = -9999, ratio_ = 1;
    bool first_ = true, tracking_ = false;
};

// Runs after lo-fi and before chorus. Harmony feeds the doubler.
class Layers {
public:
    void prepare(double sampleRate);
    void reset();
    void process(float* l, float* r, int n, const float* p, const Pitch& pitch,
                 bool lite, const float* targets = nullptr);
private:
    void harmony(float* l, float* r, int n, const float* p, const float* targets,
                 const Pitch& pitch);
    void doubler(float* l, float* r, int n, const float* p, bool on);
    float rate_ = 48000, fadeStep_ = 0, harmonyWet_ = 0, doublerWet_ = 0, phase_ = 0;
    bool first_ = true;
    PitchRing harmonyRing_, doublerRing_;
    GrainShifter voices_[4];
};

} // namespace voco
