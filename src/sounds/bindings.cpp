#include "sounds/bindings.h"
#include "sounds/sequences.h"
#include "sounds/stream_voices.h"

namespace xmn::sounds {
namespace {
void closest_point(Place* p, const Zone* z) { z->closest(p); }
// The forms in which the original calls the steps of a voice.
void end_voice_of(uint32_t, Voice* v, uint32_t why) { end_voice(v, why); } // the number is the voice's own
float loudness_of(const Falloff* f, const Bus* bus, float distance) { return loudness_at(*f, distance, bus); }
void pan_of(const Ears* e, const Place* p, float distance, float side, float front, float* pan, float* front_pan) { find_pan(*e, *p, distance, side, front, pan, front_pan); }
void hear_of(float* pan, float* loudness, uint32_t ears, float distance, const Falloff* f, const Place* p, const Place* velocity, float* front_pan, int16_t* steps, float side, float front, const Bus* bus, float seconds) {
    hear(uint8_t(ears), distance, f, p, velocity, {loudness, pan, front_pan, steps}, side, front, bus, seconds);
}
uint8_t nearest_of(const Place* p, uint32_t fast, float* distance) { return nearest_ears(p, fast != 0, distance); }
// and of a voice of a stream
uint32_t take_player_of(StreamVoice* v) { return take_player(v); }
uint32_t give_player_back_of(StreamVoice* v, uint32_t for_same_stream, uint32_t in_any_case) { return give_player_back(v, for_same_stream != 0, in_any_case != 0); }
float volume_of(const Stream* s) { return random_volume(*s); }
int32_t steps_of(const Stream* s) { return random_steps(*s); }
uint32_t wants_of(Stream* s) { return wants_to_play(s); }
uint32_t muted_of(const StreamVoice* v) { return is_muted(*v); }
uint16_t file_number_of(uint32_t bank) { return uint16_t(file_of_bank(uint16_t(bank))); }
void close_file_number(uint32_t number) { close_file(guest::ptr<StreamFile>(original::kFiles) + uint16_t(number)); }
void apply_volume_of(const StreamVoice* v) { apply_volume(*v); }
using port::function;
void construct_zone(Zone* z, const zge::Vector* size, const zge::Matrix* axes, uint32_t kind) { z->construct(size, axes, kind); }
constexpr port::Binding kBanksAndBuses[] = {
    function<&open_bank>(0x47e160, "sounds::open_bank"),
    function<&close_bank>(0x47daf0, "sounds::close_bank"),
    function<&find_stream>(0x47db40, "sounds::find_stream"),
    function<&find_tone>(0x47dba0, "sounds::find_tone"),
    function<&name_of_sample>(0x47dc00, "sounds::name_of_sample"),
    function<&find_cue>(0x47dc40, "sounds::find_cue"),
    function<&checked_tone>(0x47dca0, "sounds::checked_tone"),
    function<&checked_cue>(0x47dcf0, "sounds::checked_cue"),
    function<&checked_stream>(0x47dd30, "sounds::checked_stream"),
    function<&falloff_of>(0x47e6f0, "sounds::falloff_of"),
    function<&master_bus>(0x479c30, "sounds::master_bus"),
    function<&find_bus>(0x479be0, "sounds::find_bus"),
    function<&level_of_fade>(0x479c40, "sounds::level_of_fade"),
    function<&connect_buses>(0x479650, "sounds::connect_buses"),
    function<&forget_buses>(0x4799f0, "sounds::forget_buses"),
    function<&release_bus>(0x479b70, "sounds::release_bus"),
    function<&update_bus>(0x479ca0, "sounds::update_bus"),
    function<&update_buses>(0x479db0, "sounds::update_buses"),
};
constexpr port::Binding kTones[] = {
    function<&open_sound_library>(0x47a000, "sounds::open_sound_library"),
    function<&close_sound_library>(0x47a320, "sounds::close_sound_library"),
    function<&reset_sound_library>(0x47a4c0, "sounds::reset_sound_library"),
    function<&update_sound_library>(0x47a400, "sounds::update_sound_library"),
    function<&set_in_3d>(0x47b220, "sounds::set_in_3d"),
};
constexpr port::Binding kSequencesAndStreams[] = {
    function<&start_mixer>(0x47b380, "sounds::start_mixer"),
    function<&end_mixer>(0x47b3c0, "sounds::end_mixer"),
    function<&update_mixer>(0x47b3f0, "sounds::update_mixer"),
    function<&open_streams>(0x47cc20, "sounds::open_streams"),
    function<&close_streams>(0x47ccb0, "sounds::close_streams"),
    function<&update_streams>(0x47cd20, "sounds::update_streams"),
    function<&fill_streams>(0x47cd80, "sounds::fill_streams"),
};
constexpr port::Binding kVoicesOfCues[] = {
    function<&start_voices>(0x463c40, "sounds::start_voices"),
    function<&end_voices>(0x463cd0, "sounds::end_voices"),
    function<&forget_movement>(0x463cf0, "sounds::forget_movement"),
    port::registers<&update_one_voice, port::At::None, port::At::Edi>(0x463d20, "sounds::update_one_voice"),
    function<&update_voices>(0x463ee0, "sounds::update_voices"),
    port::registers<&limit_to_box, port::At::None, port::At::Eax, port::At::Edx, port::At::Stack>(0x468ab0, "sounds::limit_to_box"),
    port::registers<&closest_point, port::At::None, port::At::Eax, port::At::Esi>(0x468bd0, "sounds::Zone::closest"),
    function<&end_voice_of>(0x464bb0, "sounds::end_voice"),
    port::registers<&loudness_of, port::At::Xmm0, port::At::Ecx, port::At::Edx, port::At::Xmm0>(0x464dd0, "sounds::loudness_at"),
    port::registers<&pan_of, port::At::None, port::At::Ecx, port::At::Edx, port::At::Xmm1, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Esi>(0x464e70, "sounds::find_pan"),
    port::registers<&hear_of, port::At::None, port::At::Ecx, port::At::Edx, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack,
                    port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack>(0x465050, "sounds::hear"),
    port::registers<&hear_from, port::At::None, port::At::Esi, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack,
                    port::At::Stack, port::At::Stack, port::At::Stack>(0x465370, "sounds::hear_from"),
    port::registers<&nearest_of, port::At::Eax, port::At::Ecx, port::At::Edi, port::At::Stack>(0x465440, "sounds::nearest_ears"),
    port::registers<&halt_stream, port::At::None, port::At::Edi>(0x466c40, "sounds::halt_stream"),
    port::registers<&take_player_of, port::At::Eax, port::At::Eax>(0x466c90, "sounds::take_player"),
    port::registers<&give_player_back_of, port::At::Eax, port::At::Eax, port::At::Stack, port::At::Stack>(0x466d10, "sounds::give_player_back"),
    port::registers<&choose_element, port::At::Eax, port::At::Eax>(0x466e40, "sounds::choose_element"),
    port::registers<&next_element, port::At::Eax, port::At::Eax>(0x467040, "sounds::next_element"),
    port::registers<&volume_of, port::At::Xmm0, port::At::Ecx>(0x4670c0, "sounds::random_volume"),
    port::registers<&steps_of, port::At::Eax, port::At::Ecx>(0x467170, "sounds::random_steps"),
    port::registers<&wants_of, port::At::Eax, port::At::Edx>(0x467280, "sounds::wants_to_play"),
    port::registers<&muted_of, port::At::Eax, port::At::Eax>(0x467340, "sounds::is_muted"),
    function<&update_file>(0x467360, "sounds::update_file"),
    port::registers<&file_number_of, port::At::Eax, port::At::Edx>(0x467870, "sounds::file_of_bank"),
    port::registers<&open_slot, port::At::Eax, port::At::Stack, port::At::Ecx, port::At::Stack, port::At::Stack, port::At::Edi>(0x4678b0, "sounds::open_slot"),
    port::registers<&close_slot, port::At::None, port::At::Esi>(0x467990, "sounds::close_slot"),
    port::registers<&load_element, port::At::Eax, port::At::Ebx, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack, port::At::Stack>(0x4679f0, "sounds::load_element"),
    port::registers<&close_file_number, port::At::None, port::At::Eax>(0x467b90, "sounds::close_file"),
    function<&close_all_files>(0x467c40, "sounds::close_all_files"),
    function<&hear_stream>(0x468060, "sounds::hear_stream"),
    port::registers<&apply_volume_of, port::At::None, port::At::Eax>(0x4683f0, "sounds::apply_volume"),
    function<&stop_all_voices>(0x464540, "sounds::stop_all_voices"),
    function<&play_tone>(0x464610, "sounds::play_tone"),
    function<&play_cue>(0x464620, "sounds::play_cue"),
    function<&play>(0x464630, "sounds::play"),
    function<&on_voice_end>(0x464b90, "sounds::on_voice_end"),
    function<&stop_voice>(0x464c80, "sounds::stop_voice"),
    function<&place_voice>(0x464ca0, "sounds::place_voice"),
    function<&move_voice>(0x464ce0, "sounds::move_voice"),
    function<&set_voice_steps>(0x464d20, "sounds::set_voice_steps"),
    function<&set_voice_volume>(0x464d40, "sounds::set_voice_volume"),
    function<&voice_plays>(0x464d60, "sounds::voice_plays"),
    function<&logarithm>(0x464d80, "sounds::logarithm"),
    function<&set_doppler_factor>(0x4653e0, "sounds::set_doppler_factor"),
    function<&doppler_factor>(0x4653f0, "sounds::doppler_factor"),
    function<&set_distance_factor>(0x465400, "sounds::set_distance_factor"),
    function<&set_side_pan>(0x465420, "sounds::set_side_pan"),
    function<&set_front_pan>(0x465430, "sounds::set_front_pan"),
    function<&place_ears>(0x465600, "sounds::place_ears"),
    function<&place_of_ears>(0x465740, "sounds::place_of_ears"),
    function<&turn_ears>(0x465750, "sounds::turn_ears"),
    function<&set_ears_velocity>(0x465770, "sounds::set_ears_velocity"),
    function<&velocity_of_ears>(0x4657a0, "sounds::velocity_of_ears"),
    function<&switch_ears>(0x4657b0, "sounds::switch_ears"),
};
constexpr port::Binding kVoicesOfStreams[] = {
    function<&start_stream_voices>(0x466a80, "sounds::start_stream_voices"),
    function<&end_stream_voices>(0x466bd0, "sounds::end_stream_voices"),
    function<&update_stream_voices>(0x466bf0, "sounds::update_stream_voices"),
    function<&may_start>(0x467260, "sounds::may_start"),
    function<&open_stream_file>(0x467aa0, "sounds::open_stream_file"),
    function<&bank_of_file>(0x467c20, "sounds::bank_of_file"),
    function<&play_stream>(0x467c80, "sounds::play_stream"),
    function<&on_stream_end>(0x467f10, "sounds::on_stream_end"),
    function<&on_file_change>(0x467f30, "sounds::on_file_change"),
    function<&visit_voices>(0x467f60, "sounds::visit_voices"),
    function<&set_stream_state>(0x467fc0, "sounds::set_stream_state"),
    function<&stream_plays>(0x468010, "sounds::stream_plays"),
    function<&stream_sounds>(0x468030, "sounds::stream_sounds"),
    function<&stop_stream>(0x468460, "sounds::stop_stream"),
    function<&stream_stays>(0x4684e0, "sounds::stream_stays"),
    function<&place_stream>(0x468500, "sounds::place_stream"),
    function<&place_of_stream>(0x468540, "sounds::place_of_stream"),
    function<&move_stream>(0x468560, "sounds::move_stream"),
    function<&add_zone>(0x4685a0, "sounds::add_zone"),
    function<&has_zone>(0x4685e0, "sounds::has_zone"),
    function<&remove_zone>(0x468620, "sounds::remove_zone"),
    function<&has_any_zone>(0x468690, "sounds::has_any_zone"),
    function<&set_stream_volume>(0x4686b0, "sounds::set_stream_volume"),
    function<&stop_stream_in>(0x4686d0, "sounds::stop_stream_in"),
    function<&voice_of_stream>(0x468710, "sounds::voice_of_stream"),
    function<&end_with_scene>(0x468790, "sounds::end_with_scene"),
    function<&ends_with_scene>(0x4687b0, "sounds::ends_with_scene"),
    function<&construct_zone>(0x4687d0, "sounds::Zone::construct"),
};
}
std::vector<std::span<const port::Binding>> bindings() { return {kBanksAndBuses, kTones, kSequencesAndStreams, kVoicesOfCues, kVoicesOfStreams}; }
} // namespace xmn::sounds
