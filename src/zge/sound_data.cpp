#include "zge/sound_data.h"
#include "formats/audio.h"
#include "sounds/banks.h"
#include "zge/callback.h"
#include "zge/original.h"
#include "zge/memory.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace xmn::zge {
namespace {
constexpr uint32_t kCode = 0x6a;
constexpr uint8_t kDataIsCode = 4;
constexpr uint32_t kStereo = 2;
}

void decode_mono(int16_t* to, const uint8_t* code, uint32_t samples, int32_t* sample, int32_t* index) {
    formats::AdpcmState s{*sample, *index};
    formats::decode_adpcm({code, samples / 2}, 1, &s, to);
    *sample = s.sample, *index = s.index;
}
void decode_stereo(int16_t* to, const uint8_t* code, uint32_t bytes, int32_t* samples, int32_t* indices) {
    formats::AdpcmState s[] = {{samples[0], indices[0]}, {samples[1], indices[1]}};
    formats::decode_adpcm({code, bytes}, kStereo, s, to);
    for (uint32_t i = 0; i < kStereo; ++i) samples[i] = s[i].sample, indices[i] = s[i].index;
}

uint32_t read_stream(SoundStream* s, int16_t* to, uint32_t room) {
    constexpr uint32_t kPart = 0x4000, kGrows = 4;          // bytes of sound for one byte of code
    const port::Temporary<std::array<uint8_t, kPart>> code;
    const port::Temporary<uint32_t> got;
    uint32_t written = 0;
    for (uint32_t wanted = room / kGrows;;) {
        const uint32_t part = std::min({wanted, s->bytes - s->position, kPart});
        if (!part) break;
        port::Original<int32_t(addr, void*, uint32_t, uint32_t*, uint32_t)>::call(guest::ref<addr>(original::kReadFile), port::Convention::Stdcall, s->file, code->data(), part, &*got, 0u);
        s->position += part;
        wanted -= part;
        if (s->channels == kStereo) decode_stereo(to, code->data(), *got, s->code.samples, s->code.indices);
        else decode_mono(to, code->data(), *got * 2, s->code.samples, s->code.indices);
        const size_t samples = *got * kGrows / sizeof *to;
        to += samples;
        written += *got * kGrows;
    }
    return written;
}

int add_bank(uint16_t* number, uint32_t has_data, LoadedBank* bank) {
    constexpr uint16_t kNone = 0xffff;
    *number = uint16_t(sounds::take_bank_number(has_data));
    original::sound_banks()[*number].bank = ptr_to(bank);
    sounds::link_bank_tables(*number);
    for (uint32_t i = 0; i < bank->cue_count; ++i) bank->cues.get()[i].bank = *number;
    for (uint32_t i = 0; i < bank->sound_count; ++i) bank->sounds.get()[i].bank = *number;
    if (!has_data) {
        original::bytes_of_stream_banks() += bank->counted;
        return 0;
    }
    for (uint32_t i = 0; i < bank->sound_count; ++i) {
        SoundOfBank& sound = bank->sounds.get()[i];
        sound.decoded = {};
        if (sound.data == kNone) continue;
        SoundData& data = bank->data.get()[sound.data];
        if (data.kind != kCode) continue;
        const uint32_t bytes = data.bytes * 4 - 4;          // the last byte of the code is left out
        data.bytes = bytes;
        const uint32_t count = bytes / (sound.channels * 2u); // of samples for each channel
        DecodedSound* const decoded = static_cast<DecodedSound*>(c_malloc(sizeof(DecodedSound)));
        sound.decoded = ptr_to(decoded);
        decoded->data = ptr_to(static_cast<int16_t*>(c_malloc(bytes)));
        decoded->bytes = bytes;
        std::memset(decoded->data.get(), 0, bytes);
        const auto* const code = reinterpret_cast<const uint8_t*>(bank) + data.place;
        int32_t samples[2] = {}, indices[2] = {};
        if (sound.channels == kStereo) decode_stereo(decoded->data.get(), code, count, samples, indices);
        else decode_mono(decoded->data.get(), code, count, samples, indices);
        data.kind = 0;
        sound.flags &= uint8_t(~kDataIsCode);
    }
    original::bytes_of_loaded_banks() += bank->counted;
    return 0;
}
} // namespace xmn::zge
