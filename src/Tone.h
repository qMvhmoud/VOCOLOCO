#pragma once
#include "Filters.h"
#include "Presets.h"

namespace voco {

struct Tone {
    void gate(float* l, float* r, int n, const Params& p, bool first);
    void process(float* l, float* r, int n, const Params& p, bool first);
    float rate = 48000, compressionDB = 0, deEssGain = 1;

private:
    struct DriveChannel {
        float up[7]{}, down[6]{}, odd = 0, last = 0, dc = 0, lp = 0;
        float run(float x, int type, float gain, float trim, float wet, float lowpass);
    };
    float gatePeak = 0, gateGain = 1, highEnvelope = 0, fullEnvelope = 0, reduction = 0;
    float counter = 0, held[2]{};
    DriveChannel saturation[2];
    detail::Fade gateFade, eqFade, deFade, compFade, satFade, lofiFade;
    detail::SVF eq[5], deFilter, telephone[4];
};

} // namespace voco
