#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace voco {

// Parameter ordinals and IDs follow _kParams in the 1.1.0 VST3 arm64 binary.
// Values are in the units printed on the controls. Choice indices start at zero.
enum Param : std::size_t {
    inGain, outGain, bypass, gateOn, gateThr,
    tuneOn, key, scale, retune, tuneAmt, human,
    voiceOn, pitch, formant, voiceMix,
    eqOn, hpf, low, mud, pres, air,
    deOn, deAmt, deFreq,
    compOn, comp, compAtk, compRel, compPar,
    satOn, satType, drive, satMix,
    lofiOn, lofiLo, lofiHi, crush,
    choOn, choRate, choDepth, choMix,
    flaOn, flaRate, flaDepth, flaFb, flaMix,
    phaOn, phaRate, phaDepth, phaFb, phaMix,
    treOn, treMode, treRate, treDepth,
    dblOn, dblDet, dblWidth, dblMix,
    harOn, harA, harB, harMix, harForm, harThick,
    dlyOn, dlyTime, dlyFb, dlyTone, dlyPing, dlyMix, dlyDuck,
    revOn, revType, revSize, revPre, revTone, revMix, revDuck,
    limOn
};

static_assert(limOn + 1 == 80);
using Params = std::array<float, 80>;

struct Parameter {
    std::string_view id, name;
    float minimum, maximum, initial;
    std::string_view unit, choices;  // Choice labels separated by '|', empty for continuous controls.
};

struct FactoryPreset {
    int category;
    std::string_view name, keywords, recipe;
    float outputGain;  // dB, from a separate table indexed by preset number.
};

extern const std::array<Parameter, 80> parameters;
extern const std::array<FactoryPreset, 271> factoryPresets;
inline constexpr std::array<std::string_view, 6> categories = {
    "ARABIC POP", "ENGLISH POP", "ARABIC RAP", "ENGLISH RAP", "LOCO FX", "BACKGROUNDS"
};

Params defaults();
Params decodePreset(std::string_view recipe);
void applyVibe(Params& values, int vibe);
Params loadFactory(std::size_t index, int vibe = 0, Params current = defaults());

// UTF-8 search against name and keywords. The browser sorts positive scores
// in descending order, retaining the factory order for ties.
int matchScore(const FactoryPreset& item, std::string_view query);
bool matches(const FactoryPreset& item, std::string_view query);

} // namespace voco
