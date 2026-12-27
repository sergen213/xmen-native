#pragma once
// Sound data on its way from the files: banks that are loaded with a level, and streams. Both hold headerless IMA ADPCM (formats/audio.h).
#include "port/port.h"

namespace xmn::zge {
using port::Ptr, guest::addr;
struct SoundCode { int32_t samples[2], indices[2]; };       // where the decoder is, for each channel
struct SoundStream {
    addr file;                                              // of Windows
    uint32_t bytes;
    uint8_t unknown_08[2], bits, channels;                  // bits: of a sample, for the silence behind the end
    uint32_t start, position;                               // of the sound in the file; what has been read
    uint32_t unknown_14;
    SoundCode code;
};
static_assert(sizeof(SoundStream) == 0x28);
// Writes at most `room` bytes of sound and returns how many there were.
uint32_t read_stream(SoundStream*, int16_t* to, uint32_t room);

struct DecodedSound { uint32_t bytes; Ptr<int16_t> data; };
struct SoundOfBank {
    uint16_t data;                                          // number of its data; ~0: none
    uint8_t flags, unknown_03[5];                           // flag 4: the data is code
    Ptr<DecodedSound> decoded;
    uint8_t unknown_0c[0x18 - 0xc], channels, unknown_19;
    uint16_t bank;
};
static_assert(sizeof(SoundOfBank) == 0x1c);
struct SoundData {
    uint32_t place, bytes, kind;                            // place: in the bank; kind: 0 samples, 0x6a code
    uint8_t unknown_0c[0x54 - 0xc];
};
static_assert(sizeof(SoundData) == 0x54);
struct SoundCueOfBank { uint8_t unknown_00[0x16]; uint16_t bank; };
struct LoadedBank {                                         // a file .zsd or .zss with places instead of offsets
    uint8_t unknown_00[0x10];
    uint32_t cue_count, unknown_14;
    Ptr<SoundCueOfBank> cues;
    uint32_t sound_count, unknown_20;
    Ptr<SoundOfBank> sounds;
    uint32_t counted, unknown_2c;                           // counted: goes into the numbers of the program
    Ptr<SoundData> data;
};
static_assert(offsetof(LoadedBank, sounds) == 0x24 && offsetof(LoadedBank, data) == 0x30);
int add_bank(uint16_t* number, uint32_t has_data, LoadedBank*); // always 0. A bank without data only names streams

void decode_mono(int16_t* to, const uint8_t* code, uint32_t samples, int32_t* sample, int32_t* index);
void decode_stereo(int16_t* to, const uint8_t* code, uint32_t bytes, int32_t* samples, int32_t* indices); // one byte for both channels
} // namespace xmn::zge
