#pragma once
// Sample format conversion and sample rate conversion of short blocks. Nothing here allocates.
#include <cstdint>

namespace xmn::audio {
struct Format {
    int rate = 22050, channels = 1, bits = 16;      // 8 (unsigned), 16, 24, 32
    bool is_float = false;                          // with 32 bits
    uint32_t speakers = 0;                          // SPEAKER_* bits in channel order; 0 = the usual layout for the channel count
    int frame_bytes() const { return channels * bits / 8; }
};

enum class Quality { Linear, Sinc };
constexpr int kTaps = 32;                           // source frames one output frame of Quality::Sinc depends on
constexpr int kBefore = kTaps / 2 - 1, kAfter = kTaps / 2; // of them before and after the frame at the read position

void prepare_resampler();                           // builds the filter tables once; not real-time safe

// Converts one channel of interleaved samples to float, -1 to 1.
void decode(const Format&, const uint8_t* frame0, int channel, int frames, float* out);

// in[0] is the source frame at `fraction` == 0 and position 0; in[-kBefore] to in[last + kAfter] must be readable.
// step and fraction are in 1/2^32 of a source frame.
void resample(Quality, const float* in, uint32_t fraction, uint64_t step, float* out, int frames);
} // namespace xmn::audio
