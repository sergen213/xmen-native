#include "audio/spatial.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace xmn::audio {
namespace {
constexpr float kPi = std::numbers::pi_v<float>, kSqrt2 = std::numbers::sqrt2_v<float>, kHalf = 1 / kSqrt2; // -3 dB
constexpr float kSpeedOfSound = 343.f;              // m/s
Vec unit(const Vec& v) { const float n = length(v); return n > 1e-9f ? v * (1 / n) : Vec{}; }
}
float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(const Vec& a) { return std::sqrt(dot(a, a)); }
float amplitude(int32_t v) { return v <= -10000 ? 0.f : std::pow(10.f, float(v) / 2000.f); }

Heard hear(const Source3D& s, const Listener3D& l) {
    Heard h;
    if (s.mode == Mode3D::Disable) { h.spatial = false; return h; }
    const bool relative = s.mode == Mode3D::HeadRelative;
    const Vec offset = relative ? s.position : s.position - l.position;
    const float distance = length(offset);

    if (s.mute_at_max && distance > s.max_distance) h.gain = 0;
    else {
        // Halves with every doubling of the minimum distance at rolloff 1. X-Men passes minimum 0, maximum 0 and rolloff 0,
        // meaning "no attenuation": the clamp to the maximum comes first, so nothing is divided by zero.
        const float d = std::min(distance, s.max_distance);
        if (d > s.min_distance && l.rolloff > 0) h.gain = s.min_distance / (s.min_distance + l.rolloff * (d - s.min_distance));
    }
    if (distance > 1e-6f) {
        const Vec to = offset * (1 / distance);
        if (relative) h.direction = to;
        else {
            // The two axes need not be perpendicular; the front one wins.
            const Vec front = unit(l.front), right = unit(cross(l.top, front));
            h.direction = {dot(to, right), dot(to, cross(front, right)), dot(to, front)};
        }
        if (s.outside_angle < 360 || s.inside_angle < 360) {
            const float cone = length(s.cone);
            const float angle = cone > 1e-6f ? 2 * std::acos(std::clamp(-dot(to, s.cone) / cone, -1.f, 1.f)) * 180 / kPi : 0;
            const float in = float(s.inside_angle), out = float(std::max(s.inside_angle, s.outside_angle));
            const float t = angle <= in ? 0.f : angle >= out ? 1.f : (angle - in) / (out - in);
            if (t > 0) h.gain *= amplitude(int32_t(std::lround(float(s.cone_outside_volume) * t)));
        }
        if (l.doppler > 0) {
            // Speeds along the line between the two, positive when they come closer.
            const float scale = l.doppler * l.distance_factor;
            const float source = -dot(s.velocity, to) * scale, ear = relative ? 0.f : dot(l.velocity, to) * scale;
            constexpr float limit = kSpeedOfSound * 0.9f;
            h.pitch = (kSpeedOfSound + std::clamp(ear, -limit, limit)) / (kSpeedOfSound - std::clamp(source, -limit, limit));
        }
    }
    return h;
}

// ---- speakers ---------------------------------------------------------------------------------------------
namespace {
enum Out { FL, FR, FC, LFE, BL, BR, SL, SR };
struct Place { Out speaker; float azimuth; };
// The centre speaker is left out: a source in front is a phantom between left and right, as loud as in stereo.
constexpr Place kRing6[] = {{FL, -30}, {FR, 30}, {BR, 110}, {BL, 250}};
constexpr Place kRing8[] = {{FL, -30}, {FR, 30}, {SR, 90}, {BR, 150}, {BL, 210}, {SL, 270}};

uint32_t default_speakers(int channels) {
    switch (channels) {
    case 1: return FrontCentre;
    case 2: return FrontLeft | FrontRight;
    case 3: return FrontLeft | FrontRight | LowFrequency;
    case 4: return FrontLeft | FrontRight | BackLeft | BackRight;
    case 5: return FrontLeft | FrontRight | FrontCentre | BackLeft | BackRight;
    case 6: return FrontLeft | FrontRight | FrontCentre | LowFrequency | BackLeft | BackRight;
    case 7: return FrontLeft | FrontRight | FrontCentre | LowFrequency | BackCentre | SideLeft | SideRight;
    default: return FrontLeft | FrontRight | FrontCentre | LowFrequency | BackLeft | BackRight | SideLeft | SideRight;
    }
}
} // namespace

void speaker_matrix(const Gain& g, const Format& f, int outputs, Matrix& m) {
    for (auto& row : m) row.fill(0);
    const int sources = std::min(f.channels, kMaxChannels);
    if (g.spatial) {
        std::array<float, kMaxChannels> out{};
        const bool centred = std::hypot(g.direction.x, g.direction.z) < 1e-4f;
        if (outputs == 2 || centred) {
            const float angle = (centred ? 1.f : std::clamp(g.direction.x, -1.f, 1.f) + 1) * kPi / 4; // equal power, unity in the centre
            out[FL] = std::min(1.f, std::cos(angle) * kSqrt2);
            out[FR] = std::min(1.f, std::sin(angle) * kSqrt2);
        } else {
            const std::span<const Place> ring = outputs == 6 ? std::span<const Place>(kRing6) : std::span<const Place>(kRing8);
            float azimuth = std::atan2(g.direction.x, g.direction.z) * 180 / kPi;
            if (azimuth < ring[0].azimuth) azimuth += 360;
            for (size_t i = 0; i < ring.size(); ++i) {
                const Place &a = ring[i], &b = ring[(i + 1) % ring.size()];
                const float end = i + 1 < ring.size() ? b.azimuth : b.azimuth + 360;
                if (azimuth < a.azimuth || azimuth > end) continue;
                const float angle = (azimuth - a.azimuth) / (end - a.azimuth) * kPi / 2;
                out[a.speaker] = std::min(1.f, std::cos(angle) * kSqrt2);
                out[b.speaker] = std::min(1.f, std::sin(angle) * kSqrt2);
                break;
            }
        }
        for (int o = 0; o < outputs; ++o) for (int s = 0; s < sources; ++s) m[size_t(o)][size_t(s)] = out[size_t(o)] * g.volume / float(sources);
        return;
    }
    const float left = g.volume * g.left, right = g.volume * g.right;
    if (sources == 1 && (!f.speakers || f.speakers == FrontCentre)) { m[FL][0] = left; m[FR][0] = right; return; }
    uint32_t mask = f.speakers ? f.speakers : default_speakers(f.channels);
    const bool surround = outputs >= 6, sides = outputs == 8;
    for (int s = 0; s < sources; ++s) {
        const uint32_t bit = mask & (~mask + 1);     // channels follow the order of the mask bits
        mask &= mask - 1;
        const auto set = [&](int o, float v) { m[size_t(o)][size_t(s)] = v; };
        switch (bit) {
        case FrontLeft: case FrontLeftOfCentre: set(FL, left); break;
        case FrontRight: case FrontRightOfCentre: set(FR, right); break;
        case FrontCentre: if (surround) set(FC, g.volume); else { set(FL, left * kHalf); set(FR, right * kHalf); } break;
        case LowFrequency: if (surround) set(LFE, g.volume); break; // small speakers cannot play it
        case BackLeft: if (surround) set(BL, left); else set(FL, left * kHalf); break;
        case BackRight: if (surround) set(BR, right); else set(FR, right * kHalf); break;
        case SideLeft: if (sides) set(SL, left); else if (surround) set(BL, left); else set(FL, left * kHalf); break;
        case SideRight: if (sides) set(SR, right); else if (surround) set(BR, right); else set(FR, right * kHalf); break;
        case BackCentre: set(surround ? BL : FL, left * 0.5f); set(surround ? BR : FR, right * 0.5f); break;
        default: set(FL, left * kHalf); set(FR, right * kHalf); break; // speakers above the listener, or none named
        }
    }
}

// ---- headphones ----------------------------------------------------------------------------------------------
void Binaural::add(const float* mono, const Vec& direction, float gain, float* out, int frames) {
    constexpr float radius = 0.0875f, rate = float(kOutputRate);
    constexpr float beta = 2 * kSpeedOfSound / radius, k = 2 * rate; // bilinear transform
    constexpr float a0 = k + beta, a1 = beta - k;
    const bool nowhere = length(direction) < 1e-4f;
    struct Target { float delay, b0, b1; } target[2];
    for (int e = 0; e < 2; ++e) {
        const float c = nowhere ? 0.f : std::clamp(e ? direction.x : -direction.x, -1.f, 1.f); // cosine of the angle to this ear
        const float theta = std::acos(c);
        const float path = theta < kPi / 2 ? 1 - c : 1 + theta - kPi / 2; // in head radii, 0 for the nearest point
        constexpr float least = 0.1f, darkest = 150.f / 180.f * kPi;
        const float alpha = (1 + least / 2) + (1 - least / 2) * std::cos(theta / darkest * kPi);
        target[e] = {path * radius / kSpeedOfSound * rate, (alpha * k + beta) / a0, (beta - alpha * k) / a0};
    }
    const float dull = nowhere ? 0.f : std::clamp(-direction.z, 0.f, 1.f) * 0.55f;
    if (!started_) {
        for (int e = 0; e < 2; ++e) { ears_[size_t(e)].delay = target[e].delay; ears_[size_t(e)].shadow_b0 = target[e].b0; ears_[size_t(e)].shadow_b1 = target[e].b1; }
        gain_ = gain; dull_ = dull; started_ = true;
    }
    const float per = 1.f / float(frames);
    const float gain_step = (gain - gain_) * per, dull_step = (dull - dull_) * per;
    float delay_step[2], b0_step[2], b1_step[2];
    for (size_t e = 0; e < 2; ++e) {
        delay_step[e] = (target[e].delay - ears_[e].delay) * per;
        b0_step[e] = (target[e].b0 - ears_[e].shadow_b0) * per;
        b1_step[e] = (target[e].b1 - ears_[e].shadow_b1) * per;
    }
    for (int i = 0; i < frames; ++i) {
        gain_ += gain_step; dull_ += dull_step;
        line_[at_ % kDelay] = mono[i] * gain_;
        for (size_t e = 0; e < 2; ++e) {
            Ear& ear = ears_[e];
            ear.delay += delay_step[e]; ear.shadow_b0 += b0_step[e]; ear.shadow_b1 += b1_step[e];
            const uint32_t whole = uint32_t(ear.delay);
            const float part = ear.delay - float(whole);
            const float x = line_[(at_ - whole) % kDelay] * (1 - part) + line_[(at_ - whole - 1) % kDelay] * part;
            const float y = ear.shadow_b0 * x + ear.shadow_b1 * ear.x1 - a1 / a0 * ear.y1;
            ear.x1 = x; ear.y1 = y;
            low_[e] += (y - low_[e]) * 0.35f;
            out[i * 2 + int(e)] += y + (low_[e] - y) * dull_;
        }
        ++at_;
    }
}
} // namespace xmn::audio
