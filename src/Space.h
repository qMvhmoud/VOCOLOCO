#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace voco {

// Stereo send effects reconstructed from the arm64 Engine::sub in VOCOLOCO 1.1.0.
class Space {
public:
    void prepare(double rate);
    void reset();
    // Call once per engine sub-block (up to 32 stereo samples). p uses the
    // natural units and ordinal order in Presets.h, with smoothing upstream.
    void process(float* left, float* right, int count, const float* p, float bpm);

private:
    struct Ring {
        std::vector<float> samples;
        std::size_t head = 0, mask = 0;
        void resize(double n);
        void clear();
        void push(float sample);
        float read(float age) const;
        float diffuse(float sample, std::size_t lag);
    };

    using Stereo = std::array<float, 2>;
    using Lines = std::array<float, 8>;
    struct DelayChannel {
        Ring ring;
        float band = 0, low = 0, tone = 0;
    };

    void updateDelay(int time, float bpm);
    Stereo echo(Stereo in, bool ping, float feedback, float cutoff);
    void updateRoom(int type, float size, float tone);
    Stereo reverberate(float send, float preSamples);
    float shimmer();

    float rate = 0, ramp = 0, attack = 0, release = 0, envelope = 0;
    float delaySend = 0, verbSend = 0;
    bool first = true;
    std::array<DelayChannel, 2> delay;
    float a1 = 0, a2 = 0, a3 = 0;
    float delayTime = 0, oldTime = 0, fade = 1;

    Ring preDelay, octave;
    std::array<Ring, 4> diffuser;
    std::array<std::size_t, 4> diffusionSamples{};
    std::array<Ring, 8> lines;
    Lines length{}, decay{}, damped{};
    Stereo lowCut{};
    int roomType = 1;
    float roomSize = 0.4f, damping = 0, roomGain = 0;
    float phase = 0, octavePhase = 0, octaveInput = 0;
};

} // namespace voco
