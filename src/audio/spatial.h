#pragma once
// Where a sound is heard from: DirectSound's 3D model, the pan laws for each speaker layout, and a small binaural filter.
#include "audio/resample.h"
#include <array>
#include <cstdint>

namespace xmn::audio {
struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator-(const Vec& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator*(float f) const { return {x * f, y * f, z * f}; }
};
float dot(const Vec&, const Vec&);
Vec cross(const Vec&, const Vec&);
float length(const Vec&);

float amplitude(int32_t hundredths_of_db);          // 0 at -10000 and below

// ---- DirectSound 3D (left-handed: x right, y up, z forward) ---------------------------------------------------
enum class Mode3D : uint32_t { Normal = 0, HeadRelative = 1, Disable = 2 };
struct Source3D {
    Vec position{}, velocity{};
    uint32_t inside_angle = 360, outside_angle = 360; // degrees, whole cone
    Vec cone{0, 0, 1};
    int32_t cone_outside_volume = 0;
    float min_distance = 1, max_distance = 1e9f;
    Mode3D mode = Mode3D::Normal;
    bool mute_at_max = false;                       // DSBCAPS_MUTE3DATMAXDISTANCE
};
struct Listener3D {
    Vec position{}, velocity{}, front{0, 0, 1}, top{0, 1, 0};
    float distance_factor = 1, rolloff = 1, doppler = 1; // metres per unit; 0 to 10
};
struct Heard { float gain = 1, pitch = 1; Vec direction{}; bool spatial = true; }; // direction: listener space, unit length or zero
Heard hear(const Source3D&, const Listener3D&);

// ---- speakers ---------------------------------------------------------------------------------------------
constexpr int kMaxChannels = 8;
enum Speaker : uint32_t {                           // WAVEFORMATEXTENSIBLE dwChannelMask
    FrontLeft = 1, FrontRight = 2, FrontCentre = 4, LowFrequency = 8, BackLeft = 0x10, BackRight = 0x20,
    FrontLeftOfCentre = 0x40, FrontRightOfCentre = 0x80, BackCentre = 0x100, SideLeft = 0x200, SideRight = 0x400
};
struct Gain {
    float volume = 1, left = 1, right = 1;          // left and right: 2D pan
    bool spatial = false;                           // then `direction` decides instead of the pan
    Vec direction{};
};
using Matrix = std::array<std::array<float, kMaxChannels>, kMaxChannels>; // [output][source]
// Outputs are 2, 6 or 8 channels in SDL order: FL FR FC LFE BL BR SL SR.
void speaker_matrix(const Gain&, const Format& source, int outputs, Matrix&);

// ---- headphones ----------------------------------------------------------------------------------------------
// Spherical head (Brown and Duda, 1998): time difference and head shadow per ear, plus duller sound from behind.
class Binaural {
public:
    void reset() { *this = {}; }
    // Adds the filtered mono block to interleaved stereo; the first block after reset() starts in place.
    void add(const float* mono, const Vec& direction, float gain, float* stereo, int frames);
private:
    static constexpr uint32_t kDelay = 64;          // more than the 0.66 ms between the ears at 48 kHz
    struct Ear { float delay = 0, shadow_b0 = 1, shadow_b1 = 0, x1 = 0, y1 = 0; };
    std::array<float, kDelay> line_{};
    std::array<Ear, 2> ears_{};
    uint32_t at_ = 0;
    float gain_ = 0, dull_ = 0, low_[2]{};
    bool started_ = false;
};
constexpr int kOutputRate = 48000;
} // namespace xmn::audio
