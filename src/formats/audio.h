#pragma once
#include "formats/reader.h"

namespace xmn::formats {
struct Sound {
    std::uint32_t id = 0;     // hash by which the game asks for it
    std::uint32_t file_id = 0;
    std::string file;         // name of the .wav it was made from
    std::uint32_t rate = 0;
    std::uint32_t channels = 0;
    bool loop = false;
    std::uint32_t loop_end = 0; // in frames; 0: at the end
    std::uint64_t offset = 0;   // in the file
    std::uint32_t size = 0;

    std::uint32_t frames() const { return size * 2 / channels; }
};
struct SoundCue {
    std::uint32_t id = 0;
    std::uint32_t track_offset = 0; // of its "ZTRK" sequence, in the file
};
// "ZSND" (.zss: streamed, .zsd: loaded with a level)
struct SoundBank {
    std::vector<Sound> sounds;
    std::vector<SoundCue> cues;
    std::uint32_t data_start = 0;
};
Result<SoundBank> read_sound_bank(Bytes file);

// Headerless IMA ADPCM as 0x62da70 and 0x62db80 decode it: low nibble first; in stereo the low nibble is the left channel.
// Returns interleaved samples.
std::vector<std::int16_t> decode_adpcm(Bytes data, std::uint32_t channels);
// The same in parts: `states` go on from part to part, one for each channel. Writes two samples for each byte and returns the place behind them.
struct AdpcmState { std::int32_t sample = 0, index = 0; };
std::int16_t* decode_adpcm(Bytes data, std::uint32_t channels, AdpcmState* states, std::int16_t* to);
} // namespace xmn::formats
