#include "sounds/bindings.h"
#include "sounds/sequences.h"
#include "sounds/stream_voices.h"

namespace xmn::sounds {
namespace {
void closest_point(Place* p, const Zone* z) { z->closest(p); }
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
