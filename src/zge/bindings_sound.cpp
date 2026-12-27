#include "zge/bindings.h"
#include "zge/sound_data.h"

namespace xmn::zge {
namespace {
using At = port::At;
void decode_mono_from_start(int16_t* to, const uint8_t* code, uint32_t samples) {
    int32_t sample = 0, index = 0;
    decode_mono(to, code, samples, &sample, &index);
}
void decode_stereo_from_start(int16_t* to, const uint8_t* code, uint32_t bytes) {
    int32_t samples[2] = {}, indices[2] = {};
    decode_stereo(to, code, bytes, samples, indices);
}
constexpr port::Binding kSoundData[] = {
    port::registers<&read_stream, At::Eax, At::Esi, At::Ecx>(0x47d9f0, "zge::read_stream"),
    port::registers<&add_bank, At::Eax, At::Eax, At::Ecx>(0x47e320, "zge::add_bank"),
    port::function<&decode_mono>(0x62da70, "zge::decode_mono"),
    port::function<&decode_stereo>(0x62db80, "zge::decode_stereo"),
    port::function<&decode_mono_from_start>(0x62e3d0, "zge::decode_mono_from_start"),
    port::function<&decode_stereo_from_start>(0x62e400, "zge::decode_stereo_from_start"),
};
} // namespace
std::vector<std::span<const port::Binding>> sound_bindings() { return {kSoundData}; }
} // namespace xmn::zge
