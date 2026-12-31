#include "zge/drawable.h"
#include "zge/geometry.h"
#include "zge/engine.h"
#include "world/sound_files.h"
#include "zge/physics_world.h"
#include "world/navigation.h"
#include "world/sound_program.h"
#include "world/engine_hooks.h"
#include "world/program.h"
#include "world/pads.h"
#include "world/player.h"
#include "world/game_state.h"
#include "world/level_objects.h"
#include "world/destructible.h"
#include "world/entity_life.h"
#include "world/level.h"
#include "world/level_things.h"
#include "world/objectives.h"
#include "world/sights.h"
#include "zge/text.h"
#include "zge/text_table.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kStart = 0x4000, kAccept = 0x80;
Game* game() { return guest::ptr<Game>(xmn::world::objects_of_mode()); }
ObjectiveManager* objectives() { return static_cast<ObjectiveManager*>(old::objective_manager()); }
bool still(uint32_t state) { return !old::front_end_runs() && game()->state->number == state; }
bool was_pressed(uint32_t mask) { return is_held(mask, 0) && has_changed(mask, 0); }
void run(addr code) { old::plain<void()>(code)(); }
void set_speeds(float to) {
    old::set_particle_speed(to);
    old::set_effect_speed(to);
    old::set_director_speed(to);
}
void open_menu(uint32_t page) {
    old::open_menu_page(page);
    enter_state(uint32_t(State::Menu));
}
}
void enter_state(uint32_t to) {
    Game* const g = game();
    if (g->state) run(g->state->end);
    g->state = to_ptr(&old::game_states()[to]);
    if (g->state) run(g->state->begin);
}
int step_game(float dt) {
    Game* const g = game();
    if (!g) return 0;
    old::update_target_register();
    port::call_at_depth(24);
    const int result = old::plain<int(float)>(g->state->step)(dt);
    if (old::front_end_runs()) return result;
    run_way_searches(old::way_search_budget(), nullptr, 0, old::way_search_lowest_priority());
    finish_level_objects_frame(0);
    old::update_overlay(old::overlay(), dt);
    if (old::asks_for_menu()) {
        open_wanted_menu();
        old::asks_for_menu() = 0;
    }
    if (!(old::pads()[0].flags & 0x40)) old::controller_is_missing() = 1;
    return result;
}
addr camera_that_follows() { return old::following_camera(); }

int begin_pause() {
    stop_vibrating();
    port::virtual_call<void>(guest::ptr(guest::ref<addr>(spawned_player() + 0xd4)), 75);
    old::speed_before_pause() = old::director_speed();
    set_speeds(0);
    return 1;
}
void end_pause() { set_speeds(old::speed_before_pause()); }
void forget_slow_motion() { set_time_speed(1); }
int step_pause(float dt) {
    constexpr uint32_t kStepInPause = 0xdec9205;
    old::pause_step() = dt;
    const uint32_t mine = uint32_t(State::Won);
    if (!still(mine)) return 1;
    stop_vibrating();
    old::update_directors(dt);
    if (!still(mine)) return 1;
    port::Temporary<float> step;
    *step = dt;
    old::send_to_all(old::named_objects(), kStepInPause, &*step);
    port::virtual_call<int>(old::objective_manager(), 8, 0, &*step);
    if (!still(mine)) return 1;
    old::update_heroes_things(*step);
    if (!still(mine)) return 1;
    old::update_score(old::score(), *step);
    update_step_timers(float(time_step()));
    return 1;
}
void look_for_menu(float) {
    if (old::controller_is_missing() && objectives()->fade_is_over) {
        tell_controller_is_missing(1);
        open_menu(0);
    }
    if (was_pressed(kStart) && objectives()->fade_is_over) {
        stop_vibrating();
        open_menu(0);
    }
}
int step_play(float dt) {
    // Everything that happens in the level is called from here, and some of it hands on what it finds on the stack: at the original's depth.
    constexpr uint32_t mine = uint32_t(State::Plays), kNightcrawler = 2;
    old::play_step() = dt;
    look_for_menu(dt);
    add_time_played(dt);
    if (!still(mine)) return 1;
    port::call_at_depth(16);
    old::update_directors(dt);
    port::call_at_depth(20);
    old::update_all_animations(dt);
    if (old::hero_kind() == kNightcrawler) old::update_shadows_of_nightcrawler(dt);
    next_turn();
    if (!still(mine)) return 1;
    port::Temporary<float> step;
    *step = dt;
    {
        const port::Deeper deeper(16);
        update_sights(target_manager(), *step);
    }
    port::call_at_depth(20);
    old::send_to_all(old::named_objects(), 0, &*step);
    {
        const port::Deeper deeper(16);
        Clocks::update(clocks(), *step);
    }
    if (!still(mine)) return 1;
    port::call_at_depth(16);
    Player::update(guest::ptr<Player>(spawned_player()), float(time_step()));
    port::call_at_depth(20);
    old::update_heroes_things(*step);
    if (!still(mine)) return 1;
    port::call_at_depth(16);
    old::move_projectiles(*step);
    port::call_at_depth(16);
    old::update_score(old::score(), *step);
    const port::Deeper deeper(16);
    update_step_timers(float(time_step()));
    return 1;
}
int begin_halt() {
    old::halt_time() = 0.5f;
    PadState& p = old::pads()[0];
    if (p.flags & 0x40) p.flags |= 2;
    else p.ignored = p.changed;
    old::speed_before_halt() = old::effect_speed();
    zge::stop_physics();
    set_speeds(0);
    fade_effects(0, 1, -1.0f);
    return 1;
}
void end_halt() {
    old::pads()[0].flags |= 0x15;
    zge::go_on_with_physics();
    set_speeds(old::speed_before_halt());
    fade_effects(1, 1, -1.0f);
}
int step_halt(float dt) {
    if (old::controller_is_missing() && objectives()->fade_is_over) {
        tell_controller_is_missing(1);
        open_menu(3);
    }
    if (was_pressed(kStart) && objectives()->fade_is_over) {
        stop_vibrating();
        open_menu(3);
        return 1;
    }
    if (port::virtual_call<uint8_t>(guest::ptr(old::result_display()), 5)) return 1;
    float& rest = old::halt_time();
    if (!(rest < 0)) rest = rest - x87(dt);
    const bool pressed = was_pressed(kAccept);
    if (rest <= 0 && pressed && old::text_is_complete(old::message_display())) {
        enter_state(uint32_t(State::Plays));
        old::hide_clock(old::message_display(), std::bit_cast<uint32_t>(0.300000012f));
    }
    return 1;
}
int show_halted_text(uint32_t, uint32_t name) {
    if (!name) return 0;
    ObjectiveManager::show_named_text(objectives(), name, 1, 5);
    return 1;
}

// ---- time
x87 time_step() { return old::game_time().step; }
x87 time_played() { return old::game_time().played; }
void add_time_played(float dt) { old::game_time().played = old::game_time().played + x87(dt); }
void set_time_speed(float v) { old::game_time().speed = v; }
x87 time_speed() { return old::game_time().speed; }
void set_time_factor(float v) { old::game_time().factor = v; }
int step_time(float dt) {
    auto& t = old::game_time();
    StepLog::add(dt);
    t.all = t.all + x87(dt);
    const x87 step = old::tuned_time_speed() * x87(dt) * t.factor;
    t.step = step;
    const float slow = t.speed * step;
    xmn::zge::set_frame_time(slow);
    old::update_unknown_440320(t.step);
    old::step_front_end(slow, t.step);
    return 1;
}

// ---- controllers
void set_menu_pad(PadInput* p) { old::pad_of_menu() = to_ptr(p); }
PadInput* menu_pad() { return old::pad_of_menu().get(); }
void tell_controller_is_missing(uint32_t shows) {
    constexpr uint32_t kWhich = 0xf3462e4, kSetNumber = 2, kSetText = 6;
    const auto property = [](Gui* of, const char* name) { return static_cast<Gui*>(old::gui_property(of, name)); };
    Gui* const warning = property(old::screen_gui(), text::kPauseWarning);
    const char* format = zge::text(kWhich);
    if (!format) format = text::kNoText;
    const char* const said = old::format_text(format, old::number_of_pad(menu_pad()) + 1);
    if (uint8_t(shows)) {
        port::virtual_call<void>(property(warning, text::kWarningText), kSetText, said);
        port::virtual_call<void>(property(warning, text::kWarningLabel), kSetText, static_cast<const char*>(text::kNoText));
        port::virtual_call<void>(property(warning, text::kVisibleProperty), kSetNumber, 1);
        port::virtual_call<void>(property(property(old::screen_gui(), text::kKeySniffer), text::kActiveProperty), kSetNumber, 0);
        return;
    }
    port::virtual_call<void>(property(warning, text::kVisibleProperty), kSetNumber, 0);
    old::warning_leaves_in() = 0.5f;
    old::warning_leaves() = 1;
}
x87 button_strength(uint32_t button) {
    const uint32_t bit = 1u << (button & 31);
    const auto strength = [&](const PadInput* p) { return p->is_moved & bit ? p->buttons[button] : 0.0f; };
    if (const PadInput* const p = menu_pad()) return strength(p);
    float most = 0;
    for (uint32_t i = 0; i < 4; ++i)
        if (const float v = strength(old::input_of_pad(i)); !(most > v)) most = v;
    return most;
}
namespace {
uint32_t of_all_pads(uint32_t PadInput::*which) {
    if (const PadInput* const p = menu_pad()) return p->wanted & p->*which;
    uint32_t all = 0;
    for (uint32_t i = 0; i < 4; ++i) if (const PadInput* const p = old::input_of_pad(i)) all |= p->wanted & p->*which;
    return all;
}
}
uint32_t menu_buttons_held() { return of_all_pads(&PadInput::held); }
uint32_t menu_buttons_changed() { return of_all_pads(&PadInput::changed); }
uint32_t menu_buttons_released() { return of_all_pads(&PadInput::released); }

// ---- missions
namespace {
const int32_t* first_of_chapter() { return old::first_missions_of_chapters(); }
const int32_t* first_of_part() { return old::first_chapters_of_parts(); }
int32_t open_mission(const MissionProgress* all, int32_t chapter) { // -1: every one is done
    if (chapter < 0 || chapter >= int32_t(kChapters)) return -1;
    for (int32_t m = first_of_chapter()[chapter]; m < first_of_chapter()[chapter + 1]; ++m) if (!all[m].is_done) return m;
    return -1;
}
const char* text_of_level(uint32_t which) {
    const uint8_t mission = mission_of_level(nullptr, old::level_kind());
    if (mission == 0xff) return text::kNoText;
    const Ptr<const char>* const texts = texts_of_mission(nullptr, mission);
    const auto* const progress = guest::ptr<const MissionProgress>(old::saved_games() + 0x84);
    if (mission_is_repeated(progress, int8_t(mission)) && texts[which + 2]) return texts[which + 2].get();
    return texts[which].get();
}
}
MissionInfo* mission_info(void*, uint32_t mission) { return &old::missions()[uint8_t(mission)]; }
uint32_t level_of_mission(void*, uint32_t mission) { return old::missions()[uint8_t(mission)].level; }
Ptr<const char>* texts_of_mission(void*, uint32_t mission) { return old::missions()[uint8_t(mission)].texts; }
uint32_t hero_of_mission(void*, uint32_t mission) { return old::missions()[uint8_t(mission)].hero; }
uint8_t mission_count() { return kMissions; }
uint8_t mission_of_level(void*, uint32_t level) {
    for (uint32_t i = 0; i < kMissions; ++i) if (old::missions()[i].level == level) return uint8_t(i);
    return 0xff;
}
uint8_t special_mission(void* self, uint32_t which) {
    switch (uint8_t(which)) {
    case 1: return mission_of_level(self, 3);
    case 2: return mission_of_level(self, 0x1d);
    case 3: return mission_of_level(self, 0x15);
    default: return 0xff;
    }
}
int32_t begun_chapter(const MissionProgress* all) {
    const int32_t* const first = first_of_chapter();
    for (int32_t i = 0; i < int32_t(kChapters); ++i) if (all[first[i]].is_done && !all[first[i + 1] - 1].is_done) return i;
    return -1;
}
int part_is_done(const MissionProgress* all, int32_t part) {
    if (part < 0 || part >= int32_t(kParts)) return 1;
    for (int32_t c = first_of_part()[part]; c < first_of_part()[part + 1]; ++c) if (open_mission(all, c) != -1) return 0;
    return 1;
}
int mission_is_repeated(const MissionProgress* all, int32_t mission) {
    constexpr int32_t kFirst = 7, kLast = 15;
    if (mission < kFirst || mission > kLast) return 0;
    switch (old::kinds_of_repeated_missions()[mission - kFirst]) {
    case 0: return part_is_done(all, 1) != 0;
    case 1:
        for (int32_t c = first_of_part()[2]; c < first_of_part()[3]; ++c) {
            const int32_t m = first_of_chapter()[c];
            if (m < 0 || m >= int32_t(kMissions) || all[m].is_done) return part_is_done(all, 2) != 0;
        }
        return 1;
    default: return 0;
    }
}
void next_missions(const MissionProgress* all, int32_t* to) {
    to[0] = to[1] = to[2] = -1;
    if (const int32_t m = open_mission(all, begun_chapter(all)); m != -1) {
        to[0] = m;
        return;
    }
    int32_t part = kParts - 1;
    while (part >= 0 && !part_is_done(all, part)) --part;
    ++part;                                                // behind the last one that is done
    if (part >= int32_t(kParts)) return;
    for (int32_t c = first_of_part()[part]; c < first_of_part()[part + 1]; ++c) if (open_mission(all, c) != -1) *to++ = first_of_chapter()[c];
}
const char* first_text_of_level() { return text_of_level(0); }
const char* second_text_of_level() { return text_of_level(1); }

// ---- geometry
namespace {
addr unaligned(addr at) { return guest::ref<addr>(at); }
addr properties_of_shape(addr shape) {
    const addr all = unaligned(guest::ref<addr>(shape + 0xc) + 7);
    return all ? zge::property(all, 0) : 0;
}
}
addr geometry_of(addr object) {
    if (!object) return 0;
    const addr shape = guest::ref<addr>(object + 0x18) + 4;
    return shape && guest::ref<uint8_t>(shape) & 1 ? guest::ref<addr>(shape + 4) : 0;
}
int surface_of_part(addr object, uint32_t part, uint32_t* to) {
    *to = 0;
    const addr properties = object ? zge::user_data_of_part(guest::ptr<zge::Shape>(object), int32_t(part)) : 0;
    if (!properties) return 0;
    *to = zge::flag_property(properties, 2, 0);
    return 1;
}
addr corner_properties(addr object, uint32_t corner) {
    const addr g = geometry_of(object);
    const addr all = g ? unaligned(g + 0x67) : 0;
    return all ? zge::properties_numbered(all, corner) : 0;
}
addr face_properties(addr object, uint32_t face) {
    if (!object || face == 0xffffffff) return 0;
    const addr g = geometry_of(object);
    const addr all = g ? unaligned(g + 0x5f) : 0;
    return all ? zge::properties_numbered(all, face) : 0;
}
addr first_properties(addr shape) { return properties_of_shape(shape); }
uint32_t shape_has_flag(addr shape) {
    const addr p = properties_of_shape(shape);
    return p ? zge::has_property(p, 1, 8) : 0;
}
uint32_t can_be_climbed(addr object) {
    if (const addr named = guest::ref<addr>(object + 0x180); named && zge::kind_of_properties(named) == name_hash(0, "Floor")) return 0;
    const addr p = properties_of_shape(object);
    return p ? zge::has_property(p, 1, 0) : 1;
}
int visit_shadows(addr geometry, addr visitor, uint32_t context) {
    for (int32_t i = old::detail_count(geometry); i; ) if (!old::plain<int(addr, uint32_t)>(visitor)(old::shadow_of_detail(old::detail_of(geometry, --i)), context)) return 0;
    return 1;
}
int number_faces(addr mesh, uint32_t) {
    enum : uint32_t { OwnNumber = 4, FaceOfCorner = 8, NumberOfFace = 0xc };
    if (!mesh || !xmn::zge::has_part(guest::ptr<const zge::Mesh>(mesh), 1)) return 1;
    const addr faces = unaligned(mesh + 0x5f), corners = unaligned(mesh + 0x67);
    const uint32_t count = guest::ref<uint16_t>(mesh + 0x44);
    const auto note = [](addr properties, uint32_t at, uint32_t value) { if (properties) zge::set_number_property(properties, 4, at, value); };
    if (faces || corners)
        for (uint32_t i = 0; i < count; ++i) {
            if (corners) for (uint32_t c = 0; c < 3; ++c) note(zge::properties_numbered(corners, xmn::zge::edge_number(mesh, i, c)), FaceOfCorner, i);
            if (faces) note(zge::properties_numbered(faces, i), NumberOfFace, i);
        }
    if (const addr all = unaligned(mesh + 0x67)) for (uint32_t i = 0; i < count * 3; ++i) note(zge::properties_numbered(all, i), OwnNumber, i);
    return 1;
}
int number_faces_of_geometry(addr geometry) {
    visit_shadows(geometry, old::kNumberFaces, 0);
    return 1;
}
void prepare_walls() {
    old::wall_names()[0] = name_hash(0, "Wall");
    old::wall_names()[1] = name_hash(0, "WallProp");
    old::visit_geometries(old::kNumberFacesOfGeometry, 0);
}
} // namespace xmn::world
