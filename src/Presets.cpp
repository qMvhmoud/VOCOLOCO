#include "Presets.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <locale>
#include <sstream>
#include <string>

namespace voco {

const std::array<Parameter, 80> parameters = {{
#include "../data/Parameters.inc"
}};

const std::array<FactoryPreset, 271> factoryPresets = {{
#include "../data/Factory.inc"
}};

namespace {

// maps() at 0x3f8564 constructs 15 rows. The number order in a recipe differs
// from parameter order for tuning, delay and reverb.
struct Module {
    char token;
    Param enabled;
    std::initializer_list<Param> fields;
};

constexpr Module modules[] = {
    {'t', tuneOn,  {retune, human, tuneAmt}},
    {'v', voiceOn, {pitch, formant, voiceMix}},
    {'e', eqOn,    {hpf, low, mud, pres, air}},
    {'d', deOn,    {deAmt, deFreq}},
    {'c', compOn,  {comp, compAtk, compRel, compPar}},
    {'s', satOn,   {satType, drive, satMix}},
    {'l', lofiOn,  {lofiLo, lofiHi, crush}},
    {'h', choOn,   {choRate, choDepth, choMix}},
    {'f', flaOn,   {flaRate, flaDepth, flaFb, flaMix}},
    {'p', phaOn,   {phaRate, phaDepth, phaFb, phaMix}},
    {'m', treOn,   {treMode, treRate, treDepth}},
    {'b', dblOn,   {dblDet, dblWidth, dblMix}},
    {'k', harOn,   {harA, harB, harMix, harForm, harThick}},
    {'y', dlyOn,   {dlyTime, dlyFb, dlyMix, dlyPing, dlyTone, dlyDuck}},
    {'r', revOn,   {revType, revSize, revMix, revPre, revTone, revDuck}}
};

float bounded(Param field, float value) {
    const auto& spec = parameters[field];
    return std::clamp(value, spec.minimum, spec.maximum);
}

std::string_view next(std::string_view& text, char delimiter) {
    const auto end = text.find(delimiter);
    const auto result = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    return result;
}

// Parsing runs when selecting a preset, outside the audio callback.
float decimal(std::string_view text) {
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    double value = 0;
    if (!(input >> value) || !std::isfinite(value))
        return 0;
    return static_cast<float>(value);
}

} // namespace

Params defaults() {
    Params values{};
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameters[i].initial;
    return values;
}

Params decodePreset(std::string_view recipe) {
    // factoryPresets() at 0x3f7630..0x3f7aec starts with defaults, turns off
    // all mapped modules, then enables only the modules present in the recipe.
    auto values = defaults();
    for (const auto& module : modules)
        values[module.enabled] = 0;

    while (!recipe.empty()) {
        auto token = next(recipe, ' ');
        if (token.empty())
            continue;
        for (const auto& module : modules) {
            if (module.token != token.front())
                continue;
            values[module.enabled] = 1;
            token.remove_prefix(1);
            for (const auto field : module.fields) {
                if (token.empty())
                    break;  // A short recipe leaves the remaining controls unchanged.
                values[field] = bounded(field, decimal(next(token, ',')));
            }
            break;
        }
    }
    return values;
}

void applyVibe(Params& v, int vibe) {
    // 0x3f9e60..0x3fa124. Both variants change the stored output trim.
    auto adjust = [&](Param id, float amount) { v[id] = bounded(id, v[id] + amount); };
    if (vibe == 1) {
        if (v[dblOn] < 0.5f) {
            v[dblDet] = 10;
            v[dblWidth] = 100;
            v[dblMix] = 40;
        } else {
            adjust(dblMix, 18);
        }
        v[dblOn] = 1;
        adjust(retune, 8);
        adjust(air, 1);
        adjust(revMix, 7);
        adjust(dlyMix, 4);
        adjust(outGain, -0.8f);
        if (v[harOn] < 0.5f) {
            v[harA] = 3;
            v[harB] = 4;
            v[harMix] = 14;
        }
        v[harOn] = 1;
    } else if (vibe == 2) {
        adjust(hpf, 170);
        adjust(low, -2);
        adjust(pres, 1.5f);
        adjust(comp, 12);
        v[dlyMix] = v[dlyOn] < 0.5f ? 25 : bounded(dlyMix, v[dlyMix] + 15);
        v[dlyOn] = v[dlyPing] = 1;
        adjust(dlyFb, 12);
        adjust(dlyDuck, -25);
        v[revMix] = v[revOn] < 0.5f ? 22 : bounded(revMix, v[revMix] + 12);
        v[revOn] = 1;
        adjust(revSize, 10);
        adjust(outGain, -2.5f);
    }
}

Params loadFactory(std::size_t index, int vibe, Params current) {
    if (index >= factoryPresets.size())
        return current;
    const auto& item = factoryPresets[index];
    auto result = decodePreset(item.recipe);
    result[outGain] = item.outputGain;
    applyVibe(result, vibe);
    // VocoProcessor::loadFactory at 0x3f7228..0x3f7264 skips the low eight
    // ordinals selected by 0xdd, and skips index 79 separately.
    for (const auto id : {inGain, bypass, gateOn, gateThr, key, scale, limOn})
        result[id] = current[id];
    return result;
}

namespace {

// Keep the comparison length in Unicode code points, including for Arabic.
char32_t readCodePoint(std::string_view& text) {
    const auto first = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (first < 0x80)
        return first;
    if (first < 0xc2 || first > 0xf4)
        return 0xfffd;
    const int count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    char32_t value = first & (0x3f >> count);
    for (int i = 0; i < count; ++i) {
        if (text.empty() || (text.front() & 0xc0) != 0x80)
            return 0xfffd;
        value = (value << 6) | (text.front() & 0x3f);
        text.remove_prefix(1);
    }
    if ((count == 2 && value < 0x800) || (count == 3 && value < 0x10000) ||
        (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff)
        return 0xfffd;
    return value;
}

// normaliseForSearch at 0x3f8194. Case folding here covers ASCII and Latin-1
// letters in place of the host's locale-dependent tolower().
std::u32string normaliseForSearch(std::string_view text) {
    std::u32string result;
    bool space = false;
    while (!text.empty()) {
        char32_t c = readCodePoint(text);
        if (c == 0)
            break;
        if ((c >= U'A' && c <= U'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7))
            c += 32;
        if (c == 0x640 || (c >= 0x64b && c <= 0x65f))
            continue;  // Arabic tatweel and vowel marks.
        switch (c) {
            case U'آ': case U'أ': case U'إ': case U'ٱ': c = U'ا'; break;
            case U'ة': c = U'ه'; break;
            case U'ى': case U'ئ': c = U'ي'; break;
            case U'ؤ': c = U'و'; break;
            case U'$': c = U's'; break;
            case U'è': case U'é': c = U'e'; break;
            case U'á': c = U'a'; break;
            case U'í': c = U'i'; break;
            case U' ': case U'&': case U'-': case U'/': case U'_':
                space = !result.empty();
                continue;
            case U'\'': case U',': case U'.':
                continue;
        }
        if (space)
            result += U' ';
        space = false;
        result += c;
    }
    return result;
}

using Text = std::u32string_view;

std::u32string withoutSpaces(Text s) {
    std::u32string result;
    for (char32_t c : s)
        if (c != U' ')
            result += c;
    return result;
}

template<typename Test>
bool allWords(Text s, Test test) {
    while (!s.empty()) {
        const auto end = s.find(U' ');
        if (!test(s.substr(0, end)))
            return false;
        if (end == Text::npos)
            break;
        s.remove_prefix(end + 1);
    }
    return true;
}

bool approximate(Text word, Text query) {
    if (word.size() + 1 < query.size())
        return false;
    // Test a prefix after dropping one query character or replacing it.
    // Only the first mismatch needs checking, even if a letter repeats.
    std::size_t pos = 0;
    while (pos < word.size() && pos < query.size() && word[pos] == query[pos])
        ++pos;
    if (pos == query.size())
        return true;
    const auto suffix = query.substr(pos + 1);
    if (word.substr(pos, suffix.size()) == suffix ||
        (pos < word.size() && word.substr(pos + 1, suffix.size()) == suffix))
        return true;
    // The remaining path tolerates up to two extra letters inside a word.
    if (word.size() > query.size() + 2)
        return false;
    for (char32_t c : word) {
        if (c == query.front()) {
            query.remove_prefix(1);
            if (query.empty())
                return true;
        }
    }
    return false;
}

} // namespace

int matchScore(const FactoryPreset& item, std::string_view query) {
    // Canvas::refresh at 0x3da42c..0x3daeac contains the inlined search.
    const auto q = normaliseForSearch(query);
    if (q.empty())
        return 1000;
    const auto text = normaliseForSearch(std::string(item.name) + " " + std::string(item.keywords));
    if (text.compare(0, q.size(), q) == 0)
        return 1000;
    if (text.find(U" " + q) != Text::npos)
        return 900;
    if (withoutSpaces(text).find(withoutSpaces(q)) != Text::npos)
        return 800;
    if (allWords(q, [&](Text token) { return text.find(token) != Text::npos; }))
        return 700;
    if (q.size() >= 4 && !allWords(text, [&](Text word) { return !approximate(word, q); }))
        return 400;
    return -1;
}

bool matches(const FactoryPreset& item, std::string_view query) {
    return matchScore(item, query) > 0;
}

} // namespace voco
