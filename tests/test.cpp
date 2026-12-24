#include "Engine.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <vector>

using namespace voco;
namespace {
void require(bool ok, const char* text) {
    if (!ok) {
        std::cerr << "Failed: " << text << '\n';
        std::exit(1);
    }
}
Params dryControls() {
    auto p = defaults();
    for (size_t j = 0; j < p.size(); ++j)
        if (parameters[j].choices == "Off|On") p[j] = 0;
    return p;
}
void presets() {
    std::set<std::string_view> ids;
    for (auto& s : parameters) {
        require(ids.insert(s.id).second && !s.id.empty(), "unique parameter ID");
        require(s.minimum <= s.initial && s.initial <= s.maximum, "default in range");
        if (!s.choices.empty())
            require(std::count(s.choices.begin(), s.choices.end(), '|') == s.maximum, "choice count");
    }
    std::array<int, 6> count{};
    auto initial = defaults();
    initial[inGain] = -9; initial[key] = 9; initial[scale] = 11;
    initial[bypass] = initial[gateOn] = 1; initial[gateThr] = -41; initial[limOn] = 0;
    for (size_t i = 0; i < factoryPresets.size(); ++i) {
        const auto& item = factoryPresets[i];
        ++count.at(size_t(item.category));
        require(matches(item, item.name) && matches(item, item.keywords), "search identity");
        for (int vibe = 0; vibe < 3; ++vibe) {
            const auto v = loadFactory(i, vibe, initial);
            for (size_t j = 0; j < v.size(); ++j)
                require(v[j] >= parameters[j].minimum && v[j] <= parameters[j].maximum, "preset range");
            for (auto id : {inGain, bypass, gateOn, gateThr, key, scale, limOn})
                require(v[id] == initial[id], "global preserved");
        }
    }
    require(count == std::array<int,6>{63,56,54,59,16,23}, "six factory categories");
    auto v = loadFactory(0);
    require(v[retune] == 48 && v[human] == 25 && v[tuneAmt] == 100 &&
            v[dlyMix] == 14 && v[revPre] == 30 && v[outGain] == 4.3f, "first recipe");
    require(matches(factoryPresets[0], "عَمْرو دِياب") && matches(factoryPresets[0], "Diab Amr"),
            "Arabic and Latin queries");
    std::cout << "80 parameter IDs, 271 presets, three variants and search passed\n";
}

void routing() {
    Engine e;
    e.prepare(48000);
    auto p = dryControls();
    float l[67]{.5f}, r[67]{-.25f};
    e.process(l, r, 67, p);
    require(l[0] == .5f && r[0] == -.25f && l[66] == 0, "stereo identity");
    p[inGain] = -6;
    e.reset();
    e.process(l, nullptr, 67, p);
    require(std::abs(l[0] - .2505936f) < 1.e-6f, "mono gain");
    p = loadFactory(15); p[bypass] = 1;
    e.reset();
    l[0] = 1.5f;
    e.process(l, r, 67, p);
    require(l[0] == 1.5f && r[0] == -.25f, "initial bypass is dry");
    p = dryControls(); p[limOn] = 1;
    e.reset();
    l[0] = 100;
    r[1] = std::numeric_limits<float>::quiet_NaN();
    e.process(l, r, 67, p);
    require(std::abs(l[0] - .966f) < 1.e-6f && r[1] == 0, "limiter knee and nonfinite input");
    p[limOn] = 0; p[compOn] = 1; p[comp] = 50; p[compAtk] = .2f;
    e.reset();
    std::vector<float> signal(4096, 1.f);
    e.process(signal.data(), nullptr, int(signal.size()), p);
    require(std::abs(e.meters().compressionDB - 24 * (1 - 1.f/4.75f)) < .01f, "compressor curve");
    e.reset();
    p = dryControls(); p[dlyOn] = p[dlyPing] = 1; p[dlyTime] = p[dlyFb] = 0; p[dlyMix] = 100;
    std::vector<float> a(9000), b(9000);
    a[0] = .2f;
    e.process(a.data(), b.data(), 9000, p);
    require(a[4080] == 0 && a[4081] != 0 && b[8161] == 0 && b[8162] != 0, "slap and ping-pong timing");
    e.reset();
    std::fill(a.begin(), a.end(), 0); std::fill(b.begin(), b.end(), 0);
    e.process(a.data(), b.data(), 9000, p);
    for (int i = 0; i < 9000; ++i) require(a[i] == 0 && b[i] == 0, "reset cleared taps");
    std::cout << "Routing, bypass, gain, limiter, compression, delay and reset passed\n";
}

// In-memory numerical probes only. No sound device or file I/O.
void pitchAndLearn() {
    Engine e;
    e.prepare(48000);
    auto p = dryControls();
    p[tuneOn] = 1; p[retune] = 100; p[human] = 0;
    PitchTracker check;
    check.prepare(48000);
    e.learn.start();
    float block[32]{};
    for (int i = 0; i < 600; ++i) e.process(block, nullptr, 32, p);
    require(e.learn.progress == 0, "silence ignored");
    for (int offset = 0; offset < 241600; offset += 32) {
        for (int i = 0; i < 32; ++i)
            block[i] = .1f * float(std::sin(6.283185307179586 * 445 * (offset + i) / 48000));
        e.process(block, nullptr, 32, p);
        for (float v : block) check.push(v);
    }
    require(e.learn.complete && !e.learn.active, "five-second learn");
    require(std::abs(e.meters().frequency - 445) < .15f && std::abs(check.frequency() - 440) < .15f,
            "445 Hz test vector corrected to 440 Hz");
    auto profile = e.learn.result;
    require(std::abs(profile.hz - 440) < .2f && std::abs(profile.levelDB + 23.01f) < .1f, "learn measurements");
    auto full = profile.adapt(p, true);
    auto light = profile.adapt(p, false);
    require(full[revOn] && full[dlyOn] && full[dblOn] && full[hpf] == 180 && full[deFreq] == 7000,
            "learn preset");
    require(light[gateOn] && light[deOn] && !light[revOn] && std::abs(light[inGain]-3.01f)<.1f, "learn adjustments");
    std::cout << "Measured " << e.meters().frequency << " Hz, corrected to " << check.frequency()
              << " Hz, Learn RMS " << profile.levelDB << " dBFS\n";
}

void stress() {
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> input(-.15f, .15f);
    Engine e;
    for (int rate : {22050,44100,48000,96000,192000}) {
        e.prepare(rate);
        for (size_t i = 0; i < factoryPresets.size() + 120; ++i) {
            auto p = loadFactory(i, int(i % 3));
            if (i >= factoryPresets.size()) {
                for (size_t j = 0; j < p.size(); ++j) {
                    const auto& s = parameters[j];
                    p[j] = s.choices == "Off|On" ? 1 :
                        std::uniform_real_distribution<float>(s.minimum, s.maximum)(rng);
                }
                p[bypass] = 0;
            }
            float l[257], r[257];
            for (auto& x : l) x = input(rng);
            for (auto& x : r) x = input(rng);
            int n = int(1 + rng() % 257);
            e.process(l, r, n, p, 60 + rng() % 130);
            for (int j = 0; j < n; ++j)
                require(std::isfinite(l[j]) && std::isfinite(r[j]) &&
                        detail::peak(l[j],r[j]) <= .967f, "finite, limited output");
        }
    }
    std::cout << "Preset and automation stress passed at five sample rates\n";
}
}

int main() {
    presets();
    routing();
    pitchAndLearn();
    stress();
}
