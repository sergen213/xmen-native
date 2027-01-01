#include "image/start.h"
#include "menus/original_sidecar.h"
#include "menus/original_key_page.h"
#include "menus/bindings.h"
#include "heroes/hero.h"
#include "menus/displays.h"
#include "menus/original.h"
#include "menus/pause.h"
#include "menus/radar.h"
#include "menus/start.h"
#include "world/objectives.h"
#include "zge/bind.h"
#include "zge/memory.h"

namespace xmn::menus {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using zge::plain;

// ---- displays during play. Small functions that missions, scripts and heroes call.
template <uint32_t Slot> int tell_hero() { port::virtual_call<void>(heroes::the_hero(), Slot); return 1; }
template <bool On> void cover() { cover_screen(On); }
template <bool On> void show_all() { show_all_displays(On); }
template <bool On> void set_radar() { show_radar(On); }
int show_named_text(uint32_t, uint32_t name) {
    if (!name) return 0;
    constexpr uint32_t kKind = 5;
    world::ObjectiveManager::show_named_text(static_cast<world::ObjectiveManager*>(world::original::objective_manager()), name, 0, kKind);
    return 1;
}
int show_text_for(uint32_t, const char* text, uint32_t time, addr done, uint32_t kind) {
    original::displays().message->show_message(text, 0, time, done, kind, 0);
    return 1;
}
void close_result() { original::displays().result->fade_out(0.3f); }
void show_result(uint32_t lost) { original::displays().result->show_result(lost); }
void open_objectives() {
    original::displays().screen_of_level->visible.value = 0;
    clear_objectives();
}
void show_state(uint32_t state) { original::displays().hero->show_state(state); }
void set_length_of_health(float factor) { original::displays().hero->set_length_of_health(factor); }

// ---- the pause menu: the game's state 5 and the commands of its scripts
constexpr port::Binding kPause[] = {
    function<&pause::begin>(0x4d9f30, "menus::pause::begin"),
    function<&pause::end>(0x4d9330, "menus::pause::end"),
    function<&pause::step>(0x4da2a0, "menus::pause::step"),
    function<&pause::get_hero>(0x4d92e0, "menus::pause::get_hero"),
    function<&pause::advance>(0x4d9320, "menus::pause::advance"),
    function<&pause::restart_level>(0x4d9740, "menus::pause::restart_level"),
    function<&pause::resume>(0x4d9780, "menus::pause::resume"),
    function<&pause::quit>(0x4d97d0, "menus::pause::quit"),
    function<&pause::get_option>(0x4d9930, "menus::pause::get_option"),
    function<&pause::set_option>(0x4d9a80, "menus::pause::set_option"),
    function<&pause::play_sound>(0x4d9c70, "menus::pause::play_sound"),
};

constexpr port::Binding kDisplays[] = {
    function<&tell_hero<76>>(0x616d60, "menus::tell_hero_76"),
    function<&tell_hero<77>>(0x616d80, "menus::tell_hero_77"),
    function_std<&advance_pulse>(0x616da0, "menus::advance_pulse"),
    function<&player_accepts>(0x616df0, "menus::player_accepts"),
    function<&player_goes_back>(0x616e40, "menus::player_goes_back"),
    method<plain<&Display::enable>>(0x616e90, "menus::Display::enable"),
    method<plain<&Display::show>>(0x616ea0, "menus::Display::show"),
    method<plain<&Display::fade_in>>(0x616ef0, "menus::Display::fade_in"),
    method<plain<&Display::fade_out>>(0x616f20, "menus::Display::fade_out"),
    method<plain<&Display::restart>>(0x616f40, "menus::Display::restart"),
    method<plain<&HeroDisplay::start_healing>>(0x616fa0, "menus::HeroDisplay::start_healing"),
    method<plain<&BossDisplay::set_health>>(0x616fd0, "menus::BossDisplay::set_health"),
    method<plain<&MessageDisplay::restart>>(0x617040, "menus::MessageDisplay::restart"),
    function_std<&cut_incomplete_control>(0x617070, "menus::cut_incomplete_control"),
    function_std<&width_of_letter>(0x6170c0, "menus::width_of_letter"),
    method<plain<&MessageDisplay::next_page>>(0x617190, "menus::MessageDisplay::next_page"),
    method<plain<&MessageDisplay::finish_page>>(0x617270, "menus::MessageDisplay::finish_page"),
    method<plain<&SubtitleDisplay::clear_text>>(0x6172c0, "menus::SubtitleDisplay::clear_text"),
    method<plain<&HelpDisplay::get_control>>(0x617330, "menus::HelpDisplay::get_control"),
    method<plain<&Display::is_shown>>(0x617350, "menus::Display::is_shown"),
    method<plain<&Display::is_enabled>>(0x617360, "menus::Display::is_enabled"),
    function<&show_named_text>(0x617370, "menus::show_named_text"),
    function<&show_boss>(0x6173a0, "menus::show_boss"),
    function<&show_health_of_boss>(0x6173f0, "menus::show_health_of_boss"),
    function<&show_power_of_boss>(0x617420, "menus::show_power_of_boss"),
    function<&show_ally>(0x617450, "menus::show_ally"),
    function<&show_health_of_ally>(0x6174a0, "menus::show_health_of_ally"),
    function<&show_power_of_ally>(0x6174e0, "menus::show_power_of_ally"),
    function<&set_radar<false>>(0x617510, "menus::hide_radar"),
    function<&set_radar<true>>(0x617520, "menus::show_radar"),
    function<&show_objective>(0x617530, "menus::show_objective"),
    function<&clear_objectives>(0x617750, "menus::clear_objectives"),
    function<&close_result>(0x617970, "menus::close_result"),
    method<plain<&Display::fade_corners_of>>(0x617990, "menus::Display::fade_corners_of"),
    function_std<&Display::set_alpha_of_corners>(0x617aa0, "menus::Display::set_alpha_of_corners"),
    method<plain<&Display::fade_colour_of>>(0x617bb0, "menus::Display::fade_colour_of"),
    function_std<&Display::set_alpha_of_colour>(0x617c00, "menus::Display::set_alpha_of_colour"),
    function_std<&Display::mix_corners>(0x617c50, "menus::Display::mix_corners"),
    method<plain<&Display::update>>(0x617d70, "menus::Display::update"),
    method<plain<&HeroDisplay::choose_power_picture>>(0x617e70, "menus::HeroDisplay::choose_power_picture"),
    method<plain<&HeroDisplay::show_state>>(0x617ef0, "menus::HeroDisplay::show_state"),
    method<plain<&HeroDisplay::set_length_of_health>>(0x617fa0, "menus::HeroDisplay::set_length_of_health"),
    method<plain<&HeroDisplay::stop_low>>(0x618080, "menus::HeroDisplay::stop_low"),
    method<plain<&HeroDisplay::stop_fury>>(0x618150, "menus::HeroDisplay::stop_fury"),
    method<plain<&HeroDisplay::stop_healing>>(0x6181c0, "menus::HeroDisplay::stop_healing"),
    method<plain<&HeroDisplay::start_shadow>>(0x618290, "menus::HeroDisplay::start_shadow"),
    method<plain<&HeroDisplay::stop_shadow>>(0x6182d0, "menus::HeroDisplay::stop_shadow"),
    method<plain<&HeroDisplay::show_teleport_ready>>(0x618300, "menus::HeroDisplay::show_teleport_ready"),
    method<plain<&HeroDisplay::update>>(0x618370, "menus::HeroDisplay::update"),
    function_std<&show_bars_of_boss>(0x6186f0, "menus::show_bars_of_boss"),
    method<plain<&BossDisplay::update>>(0x618760, "menus::BossDisplay::update"),
    function_std<&show_bars_of_ally>(0x6187b0, "menus::show_bars_of_ally"),
    method<plain<&Display::update>>(0x6188c0, "menus::AllyDisplay::update"),
    method<plain<&RadarDisplay::restart>>(0x6188d0, "menus::RadarDisplay::restart"),
    method<plain<&RadarDisplay::enable>>(0x618900, "menus::RadarDisplay::enable"),
    method<plain<&RadarDisplay::show>>(0x618930, "menus::RadarDisplay::show"),
    method<plain<&MessageDisplay::fit_frame>>(0x6189a0, "menus::MessageDisplay::fit_frame"),
    method<plain<&MessageDisplay::break_lines>>(0x618c10, "menus::MessageDisplay::break_lines"),
    method<plain<&MessageDisplay::show_message>>(0x618d60, "menus::MessageDisplay::show_message"),
    method<plain<&MessageDisplay::update>>(0x619080, "menus::MessageDisplay::update"),
    method<plain<&SubtitleDisplay::set_text>>(0x619340, "menus::SubtitleDisplay::set_text"),
    method<plain<&SubtitleDisplay::update>>(0x6193c0, "menus::SubtitleDisplay::update"),
    method<plain<&PickupDisplay::show_count>>(0x619480, "menus::PickupDisplay::show_count"),
    method<plain<&PickupDisplay::update>>(0x6195f0, "menus::PickupDisplay::update"),
    method<plain<&ClockDisplay::set_time>>(0x619730, "menus::ClockDisplay::set_time"),
    method<plain<&ClockDisplay::show_change>>(0x6197e0, "menus::ClockDisplay::show_change"),
    method<plain<&ClockDisplay::update>>(0x6198d0, "menus::ClockDisplay::update"),
    method<plain<&ResultDisplay::show_result>>(0x619a60, "menus::ResultDisplay::show_result"),
    method<plain<&ResultDisplay::update>>(0x619bb0, "menus::ResultDisplay::update"),
    method<plain<&ResultDisplay::close>>(0x619d90, "menus::ResultDisplay::close"),
    function<&destroy_displays>(0x619e90, "menus::destroy_displays"),
    method<plain<&DisplayManager::update>>(0x619f90, "menus::DisplayManager::update"),
    function<&cover<true>>(0x61a0c0, "menus::cover_screen"),
    function<&cover<false>>(0x61a0f0, "menus::uncover_screen"),
    function<&show_all<true>>(0x61a120, "menus::show_all_displays"),
    function<&show_all<false>>(0x61a160, "menus::hide_all_displays"),
    function<&place_displays>(0x61a1a0, "menus::place_displays"),
    function<&open_objectives>(0x61a3a0, "menus::open_objectives"),
    function<&show_text_for>(0x61a3c0, "menus::show_text_for"),
    function<&show_state>(0x61a3f0, "menus::show_state"),
    function<&show_fury>(0x61a410, "menus::show_fury"),
    function<&set_length_of_health>(0x61a450, "menus::set_length_of_health"),
    function<&show_picture_of_boss>(0x61a470, "menus::show_picture_of_boss"),
    function<&show_bars_of_boss>(0x61a490, "menus::show_bars_of_boss_2"),
    function<&show_picture_of_ally>(0x61a4b0, "menus::show_picture_of_ally"),
    function<&show_bars_of_ally>(0x61a4d0, "menus::show_bars_of_ally_2"),
    function<&show_result>(0x61a4f0, "menus::show_result"),
    method<plain<&HeroDisplay::set_health>>(0x61a510, "menus::HeroDisplay::set_health"),
    method<plain<&HeroDisplay::set_power>>(0x61a6c0, "menus::HeroDisplay::set_power"),
    method<plain<&RadarDisplay::update>>(0x61a780, "menus::RadarDisplay::update"),
    method<plain<&MessageDisplay::closed>>(0x61a7e0, "menus::MessageDisplay::closed"),
    method<&DisplayManager::destroy>(0x61a840, "menus::DisplayManager::destroy"),
    method<plain<&DisplayList::add>>(0x61a860, "menus::DisplayList::add"),
    function<&restart_displays>(0x61a8b0, "menus::restart_displays"),
    function<&show_health_of_hero>(0x61a990, "menus::show_health_of_hero"),
    function<&begin_displays>(0x61a9e0, "menus::begin_displays"),
    method<&Display::construct>(0x61aa40, "menus::Display::construct"),
    method<&HeroDisplay::construct>(0x61aaf0, "menus::HeroDisplay::construct"),
    method<&HeroDisplay::destroy>(0x61ad10, "menus::HeroDisplay::destroy"),
    method<&BossDisplay::construct>(0x61ad60, "menus::BossDisplay::construct"),
    method<&BossDisplay::destroy>(0x61ae30, "menus::BossDisplay::destroy"),
    method<&AllyDisplay::construct>(0x61ae80, "menus::AllyDisplay::construct"),
    method<&AllyDisplay::destroy>(0x61aee0, "menus::AllyDisplay::destroy"),
    method<&MessageDisplay::construct>(0x61af10, "menus::MessageDisplay::construct"),
    method<&MessageDisplay::destroy>(0x61b000, "menus::MessageDisplay::destroy"),
    method<&SubtitleDisplay::construct>(0x61b050, "menus::SubtitleDisplay::construct"),
    method<&SubtitleDisplay::destroy>(0x61b0e0, "menus::SubtitleDisplay::destroy"),
    method<&PickupDisplay::construct>(0x61b120, "menus::PickupDisplay::construct"),
    method<&PickupDisplay::destroy>(0x61b1c0, "menus::PickupDisplay::destroy"),
    method<&ClockDisplay::construct>(0x61b200, "menus::ClockDisplay::construct"),
    method<&ClockDisplay::destroy>(0x61b2e0, "menus::ClockDisplay::destroy"),
    method<&ResultDisplay::construct>(0x61b320, "menus::ResultDisplay::construct"),
    method<&Display::destroy>(0x61b3c0, "menus::Display::destroy"),
    function<&create_displays>(0x61b3f0, "menus::create_displays"),
};

// ---- start of the menus
template <uint32_t Name> void play_sound() { play_menu_sound(Name); }
constexpr port::Binding kStart[] = {
    function<&play_sound<0x35723a4>>(0x61b6d0, "menus::play_menu_sound_1"),
    function<&play_sound<0x3767e6c>>(0x61b710, "menus::play_menu_sound_2"),
    function<&play_sound<0x1a61df4>>(0x61b750, "menus::play_menu_sound_3"),
    function<&play_sound<0xf3a74d2>>(0x61b790, "menus::play_menu_sound_4"),
    function<&play_sound<0x37c1b45>>(0x61b7d0, "menus::play_menu_sound_5"),
    function<&set_language>(0x61b810, "menus::set_language"),
    function<&load_language>(0x61b8d0, "menus::load_language"),
    function<&end_menus>(0x61b930, "menus::end_menus"),
    function<&open_library>(0x61b970, "menus::open_library"),
    function<&close_library>(0x61b9b0, "menus::close_library"),
    function<&start_menus>(0x61b9f0, "menus::start_menus"),
    function<&raise_assertion>(0x61bc20, "menus::raise_assertion"),
    function<&change_language>(0x61bc70, "menus::change_language"),
};

// ---- radar, points
MarksOfKind* radar_marks() { return original::radar_marks(); }
ScreenElements* screen_elements() { return original::screen_elements(); }
void draw_elements() { draw_screen_elements(); }
int name_ends_with(const char* text, const char* end) {
    const uint32_t length = zge::text_length(text), wanted = zge::text_length(end);
    return length >= wanted && !std::strcmp(text + length - wanted, end);
}
template <class T> T* destroy_map(T* m, uint32_t with_memory) {
    guest::ref<addr>(guest::to_guest(m)) = 0x7d2d94;
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
constexpr port::Binding kRadar[] = {
    function<&radar_marks>(0x61b5c0, "menus::radar_marks"),
    function<&sort_marks>(0x61b600, "menus::sort_marks"),
    registers<&name_ends_with, At::Eax, At::Ebx, At::Edi>(0x61bcc0, "menus::name_ends_with"),
    function<&load_picture>(0x61bd00, "menus::load_picture"),
    function<&load_radar_pictures>(0x61be70, "menus::load_radar_pictures"),
    function<&release_radar_pictures>(0x61beb0, "menus::release_radar_pictures"),
    function<&end_screen_elements>(0x61bef0, "menus::end_screen_elements"),
    function<&area_on_screen>(0x61bf10, "menus::area_on_screen"),
    method<&rotate_on_screen>(0x61bff0, "menus::rotate_on_screen"),
    function<&screen_elements>(0x61c090, "menus::screen_elements"),
    function<&draw_elements>(0x61c0d0, "menus::draw_elements"),
    function<&draw_picture>(0x61c1d0, "menus::draw_picture"),
    function<&draw_picture_far>(0x61c4d0, "menus::draw_picture_far"),
    function<&draw_flashing_picture>(0x61c7c0, "menus::draw_flashing_picture"),
    function<&draw_screen_elements>(0x61c8f0, "menus::draw_screen_elements"),
    function<&start_screen_elements>(0x61c900, "menus::start_screen_elements"),
    method<plain<&ScoreMeter::add_for_move>>(0x61c9b0, "menus::ScoreMeter::add_for_move"),
    method<plain<&ScoreMeter::add>>(0x61c9c0, "menus::ScoreMeter::add"),
    method<plain<&ScoreMeter::raise_factor>>(0x61ca20, "menus::ScoreMeter::raise_factor"),
    method<plain<&ScoreMeter::lower_factor>>(0x61ca40, "menus::ScoreMeter::lower_factor"),
    method<plain<&ScoreMeter::start>>(0x61ca50, "menus::ScoreMeter::start"),
    method<plain<&ScoreMeter::update>>(0x61caa0, "menus::ScoreMeter::update"),
    method<plain<&ScoreMeter::end>>(0x61cae0, "menus::ScoreMeter::end"),
    method<plain<&ScoreMeter::set_needed>>(0x61cb20, "menus::ScoreMeter::set_needed"),
    method<&MarksOfKind::construct>(0x61cb40, "menus::MarksOfKind::construct"),
    method<plain<&ScreenElement::start>>(0x61cb60, "menus::ScreenElement::start"),
    function<&set_radar_range>(0x61cb70, "menus::set_radar_range"),
    registers<&keep_in_circle, At::Eax, At::Ecx, At::Edx>(0x61cb90, "menus::keep_in_circle"),
    registers<&make_radar_matrix, At::None, At::Eax, At::Ebx, At::Esi>(0x61cc00, "menus::make_radar_matrix"),
    method<plain<&Radar::clear>>(0x61cd90, "menus::Radar::clear"),
    method<plain<&Radar::start>>(0x61ce10, "menus::Radar::start"),
    method<plain<&Radar::read_tuning>>(0x61ce60, "menus::Radar::read_tuning"),
    method<plain<&Radar::draw_disk>>(0x61cf30, "menus::Radar::draw_disk"),
    method<plain<&Radar::draw_glass>>(0x61d070, "menus::Radar::draw_glass"),
    method<plain<&Radar::draw_ground>>(0x61d0f0, "menus::Radar::draw_ground"),
    method<plain<&Radar::get_centre>>(0x61d170, "menus::Radar::get_centre"),
    method<plain<&Radar::get_size>>(0x61d1a0, "menus::Radar::get_size"),
    method<&destroy_map<MarksOfKind>>(0x61d1f0, "menus::destroy_map"),
    method<plain<&Radar::look>>(0x61d210, "menus::Radar::look"),
    method<plain<&Radar::draw_mark>>(0x61d2a0, "menus::Radar::draw_mark"),
    method<plain<&FixedMark::read_place>>(0x61d570, "menus::FixedMark::read_place"),
    method<plain<&FixedMark::read_angle>>(0x61d590, "menus::FixedMark::read_angle"),
    method<plain<&FixedMark::read_threat>>(0x61d5a0, "menus::FixedMark::read_threat"),
    method<&FixedMark::destroy>(0x61d5b0, "menus::FixedMark::destroy"),
    method<plain<&ScreenElements::add>>(0x61d5e0, "menus::ScreenElements::add"),
    method<plain<&Radar::update>>(0x61d630, "menus::Radar::update"),
    method<plain<&Radar::draw_mark_of>>(0x61d740, "menus::Radar::draw_mark_of"),
    method<plain<&Radar::draw_marks>>(0x61d7b0, "menus::Radar::draw_marks"),
    method<&ScreenElement::destroy>(0x61d7f0, "menus::ScreenElement::destroy"),
    method<&Radar::construct>(0x61d840, "menus::Radar::construct"),
    method<&Radar::destruct>(0x61d900, "menus::Radar::destruct"),
    method<&Radar::destroy>(0x61d960, "menus::Radar::destroy"),
    method<plain<&Radar::draw>>(0x61d980, "menus::Radar::draw"),
};
} // namespace

std::vector<std::span<const port::Binding>> bindings() {
    std::vector<std::span<const port::Binding>> all = bindings_of_library();
    all.insert(all.end(), {kDisplays, kStart, kRadar, kPause});
    for (const auto table : bindings_of_front_end()) all.push_back(table);
    for (const auto table : bindings_of_input()) all.push_back(table);
    for (const auto table : bindings_of_keys()) all.push_back(table);
    for (const auto table : bindings_of_fonts()) all.push_back(table);
    for (const auto table : bindings_of_program()) all.push_back(table);
    for (const auto table : bindings_of_save_library()) all.push_back(table);
    return all;
}
} // namespace xmn::menus

// ---- class tables (image/start.h): where the code expects them, their classes, and what each entry runs, by name
namespace xmn::menus {
namespace {
const image::Type SidecarSDK_IRegistry_IRegistryNotify_type{".?AVIRegistryNotify@IRegistry@SidecarSDK@@"};
const image::Type CxmenRadarBlip_type{".?AVCxmenRadarBlip@@"};
const image::Type SidecarSDK_IBehavior_type{".?AVIBehavior@SidecarSDK@@"};
const image::Type _0CA__KPAVCxmenRadarBlip__TCimArrayMap_type{".?AV?$TCimArrayMap@KPAVCxmenRadarBlip@@$0CA@@@"};
const image::Table unused_listener_base_table{sidecar::original::kListenerTable, &SidecarSDK_IRegistry_IRegistryNotify_type, {image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table radar_mark_base_table{original::kRadarMarkTable, &CxmenRadarBlip_type, {image::pure, image::bound("world::flag_of_blip"), image::bound("heroes::always_1_for_all"), image::bound("world::no_kind_of_blip"), image::bound("heroes::projectile.zero"), image::none}};
const image::Table no_behavior_table{sidecar::original::kNoBehaviorTable, &SidecarSDK_IBehavior_type, {image::pure, image::pure}};
const image::Table radar_map_table{0x7d2d94, &_0CA__KPAVCxmenRadarBlip__TCimArrayMap_type, {image::bound("menus::destroy_map")}};
} // namespace
} // namespace xmn::menus
