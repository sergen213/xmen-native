#include "audio/resample.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <numbers>

namespace xmn::audio {
namespace {
constexpr int kPhases = 256;
// Pass bands relative to the source's Nyquist frequency. Playing faster than the output rate needs the lower ones against aliases.
constexpr std::array<double, 10> kCutoffs{1, 0.9, 0.8, 0.7, 0.6, 0.5, 0.42, 0.35, 0.29, 0.24};
using Kernel = std::array<float, kTaps>;
using Table = std::array<Kernel, kPhases + 1>;

double bessel_i0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) { term *= (x / 2) / k * (x / 2) / k; sum += term; }
    return sum;
}
std::unique_ptr<std::array<Table, kCutoffs.size()>> build_tables() {
    auto tables = std::make_unique<std::array<Table, kCutoffs.size()>>();
    constexpr double beta = 8;
    const double norm = bessel_i0(beta);
    for (size_t c = 0; c < kCutoffs.size(); ++c) {
        for (int p = 0; p <= kPhases; ++p) {
            std::array<double, kTaps> k;
            double sum = 0;
            for (int i = 0; i < kTaps; ++i) {
                const double x = i - kBefore - double(p) / kPhases, a = std::numbers::pi * x * kCutoffs[c];
                const double edge = x / (kTaps / 2.);
                const double window = std::abs(edge) >= 1 ? 0 : bessel_i0(beta * std::sqrt(1 - edge * edge)) / norm;
                k[size_t(i)] = (std::abs(a) < 1e-9 ? 1 : std::sin(a) / a) * window;
                sum += k[size_t(i)];
            }
            for (int i = 0; i < kTaps; ++i) (*tables)[c][size_t(p)][size_t(i)] = float(k[size_t(i)] / sum);
        }
    }
    return tables;
}
const std::array<Table, kCutoffs.size()>& tables() {
    static const auto t = build_tables();
    return *t;
}
template <class T> T read(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
} // namespace

void prepare_resampler() { tables(); }

void decode(const Format& f, const uint8_t* p, int channel, int frames, float* out) {
    const int stride = f.frame_bytes();
    p += channel * f.bits / 8;
    if (f.is_float) for (int i = 0; i < frames; ++i, p += stride) out[i] = read<float>(p);
    else if (f.bits == 16) for (int i = 0; i < frames; ++i, p += stride) out[i] = float(read<int16_t>(p)) * (1.f / 32768);
    else if (f.bits == 8) for (int i = 0; i < frames; ++i, p += stride) out[i] = float(int(*p) - 128) * (1.f / 128);
    else if (f.bits == 24) for (int i = 0; i < frames; ++i, p += stride) out[i] = float(int32_t(uint32_t(p[0]) << 8 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 24)) * (1.f / 2147483648.f);
    else for (int i = 0; i < frames; ++i, p += stride) out[i] = float(read<int32_t>(p)) * (1.f / 2147483648.f);
}

void resample(Quality q, const float* in, uint32_t fraction, uint64_t step, float* out, int frames) {
    constexpr uint64_t one = uint64_t(1) << 32;
    if (step == one && !fraction) { std::copy_n(in, frames, out); return; }
    uint64_t at = fraction;
    if (q == Quality::Linear) {
        for (int i = 0; i < frames; ++i, at += step) {
            const float* s = in + (at >> 32);
            out[i] = s[0] + (s[1] - s[0]) * (float(uint32_t(at)) * 0x1p-32f);
        }
        return;
    }
    const double wanted = step > one ? double(one) / double(step) : 1;
    size_t c = 0;
    while (c + 1 < kCutoffs.size() && kCutoffs[c] > wanted) ++c;
    const Table& table = tables()[c];
    for (int i = 0; i < frames; ++i, at += step) {
        const float* s = in + (at >> 32) - kBefore;
        const uint32_t low = uint32_t(at);
        const uint32_t phase = low / (uint32_t(one / kPhases));
        const float blend = float(low % uint32_t(one / kPhases)) * (float(kPhases) * 0x1p-32f);
        const Kernel &a = table[phase], &b = table[phase + 1];
        float sum = 0;
        for (size_t t = 0; t < size_t(kTaps); ++t) sum += s[t] * (a[t] + (b[t] - a[t]) * blend);
        out[i] = sum;
    }
}
} // namespace xmn::audio
