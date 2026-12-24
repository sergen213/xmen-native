#pragma once
#include "audio/mixer.h"
#include <cmath>
#include <numbers>
#include <vector>

namespace xmn::audio {
struct Sound {
    std::vector<int16_t> pcm;
    Voice voice;
    explicit Sound(std::vector<int16_t> samples, int rate = Mixer::kRate, Group group = Group::Effects, int channels = 1, bool needs_focus = false)
        : pcm(std::move(samples)), voice(pcm.data(), uint32_t(pcm.size() * 2), Format{rate, channels, 16}, group, needs_focus) {}
};
inline std::vector<int16_t> sine(double hz, int rate, int frames, double level = 0.5) {
    std::vector<int16_t> v(size_t(frames), 0);
    for (int i = 0; i < frames; ++i) v[size_t(i)] = int16_t(std::lround(level * 32767 * std::sin(2 * std::numbers::pi * hz * i / rate)));
    return v;
}
inline std::vector<float> mixed(Mixer& m, int frames, int channels = 2) { std::vector<float> out(size_t(frames * channels)); m.mix(out.data(), frames); return out; }
inline float peak(const std::vector<float>& v) { float p = 0; for (const float x : v) p = std::max(p, std::abs(x)); return p; }
} // namespace xmn::audio
