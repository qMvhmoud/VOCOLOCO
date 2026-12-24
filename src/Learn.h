#pragma once
#include "Filters.h"
#include "Pitch.h"
#include "Presets.h"

namespace voco {
struct VoiceProfile {
    float hz = 0, bass = 0, body = 0, presence = 0, airBand = 0;
    float highRatio = 0, sibilance = 0, variation = 0, detuning = 0, levelDB = 0, noiseDB = 0;
    Params adapt(Params current, bool makePreset) const;
};

// Call on the same thread as Engine::process. The caller owns control changes.
class Learn {
public:
    void prepare(double sampleRate);
    void start();
    void cancel() { active = complete = false; }
    void analyse(const float* l, const float* r, int n, float inputGain);
    bool active = false, complete = false;
    float progress = 0;
    VoiceProfile result{};
private:
    struct Stats {
        float total = 0, high = 0, low = 0, body = 0, presence = 0, air = 0;
        float energy = 0, treble = 0, noise = .003f, maxTreble = 0;
        float sumDB = 0, sumSquaredDB = 0, dev = 0;
        int hist[96]{}, notes = 0, frames = 0, samples = 0;
    } stats;
    detail::SVF filters[7];
    PitchTracker tracker;
    float rate = 48000;
    void finish();
};
} // namespace voco
