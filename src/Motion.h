#pragma once
#include "Filters.h"
#include "Pitch.h"
#include "Presets.h"

namespace voco {
class Motion {
public:
    void prepare(double sampleRate);
    void reset();
    void process(float* l, float* r, int n, const Params& p, bool first, float bpm);
private:
    struct Channel {
        PitchRing chorus, flange;
        float flangeFeedback = 0, phaseFeedback = 0, coefficient = 0;
        float allpass[8]{};
    } ch[2];
    float rate = 48000, choPhase = 0, flaPhase = 0, phaPhase = 0, trePhase = 0, chop = 1;
    detail::Fade choFade, flaFade, phaFade, treFade;
};
} // namespace voco
