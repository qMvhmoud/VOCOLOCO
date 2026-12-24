#pragma once
#include "Learn.h"
#include "Motion.h"
#include "Space.h"
#include "Tone.h"

namespace voco {

struct Meters {
    float input = 0, output = 0, compressionDB = 0, deEssGain = 1;
    float frequency = 0, correctionCents = 0;
};

// One Engine per stream. Set controls in natural units at each host callback.
// Only prepare() needs buffer allocation. All calls belong to the processing thread.
class Engine {
public:
    void prepare(double sampleRate);
    void reset();
    // In place. A null right channel selects mono (duplicate input, average output).
    void process(float* left, float* right, int frames, const Params& controls, float bpm = 120);
    const Meters& meters() const { return levels; }
    Learn learn;
private:
    struct Ramp {
        float value = 1, target = 1, step = 0;
        int remaining = 0;
        void set(float gain, int steps, bool first);
        float next();
    } input, output;
    void sub(float* l, float* r, int n, const Params& targets);
    Params p{};
    Meters levels{};
    Tone tone;
    Pitch tuner;
    Layers layers;
    Motion motion;
    Space space;
    detail::Fade dry;
    float rate = 0, tempo = 120, limiter = 1;
    bool first = true;
};
} // namespace voco
