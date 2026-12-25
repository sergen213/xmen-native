#pragma once
// Functions and data of the original that are not rewritten yet.
#include "heroes/levels.h"
#include "zge/memory.h"

namespace xmn::heroes::original {
template <class S> consteval port::Original<S> plain(port::addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class S> consteval port::Original<S> cleaning(port::addr at) { return {"xmen", at, port::Convention::Stdcall}; }
template <class S> consteval port::Original<S> method(port::addr at) { return {"xmen", at, port::Convention::Thiscall}; }
using port::addr;

// Mission
inline constexpr auto provide_function = method<void(Mission*, const char*, uint32_t)>(0x5640a0);
inline constexpr auto withdraw_function = method<void(Mission*, const char*)>(0x564100);
inline constexpr auto listen_to_group = method<void(Mission*, uint32_t)>(0x563e80), ignore_group = method<void(Mission*, uint32_t)>(0x563ed0);
inline constexpr auto listen_to_spawn = method<void(Mission*, uint32_t)>(0x563f10), ignore_spawn = method<void(Mission*, uint32_t)>(0x563f60);
inline constexpr auto listen_to_damage = method<void(Mission*, uint32_t)>(0x563fb0), ignore_damage = method<void(Mission*, uint32_t)>(0x564050);
inline constexpr auto listen_to_damage_of = method<void(Mission*, uint32_t)>(0x563ff0);

inline constexpr auto start_mission = method<void(Mission*)>(0x5646e0), reset_mission = method<void(Mission*)>(0x563d70);
inline constexpr auto update_mission = method<void(Mission*, addr)>(0x563d50);
inline constexpr auto send_event = method<void(Mission*, uint32_t, uint32_t, addr)>(0x563ca0);
inline constexpr auto provide_update = method<void(Mission*, addr)>(0x563c40), provide_reset = method<void(Mission*, addr)>(0x563c70);
inline constexpr auto set_code = method<void(void*, addr)>(0x6243f0);

// Directors, scripts, clock
inline constexpr auto play_director = plain<Director*(uint32_t, uint32_t, uint32_t)>(0x505d50);
inline constexpr auto end_director = plain<uint32_t(Director*)>(0x40a3b0);
inline constexpr auto play_later = plain<uint32_t(float, uint32_t, uint32_t)>(0x505c80);
inline constexpr auto call = plain<uint32_t(uint32_t, uint32_t)>(0x505e10);
inline constexpr auto call_later = plain<uint32_t(float, uint32_t, uint32_t, uint32_t)>(0x505bf0);
inline constexpr auto clock = plain<Clock*()>(0x508d80);
inline constexpr auto cancel = method<uint32_t(Clock*, uint32_t)>(0x508ef0);
inline constexpr auto start_countdown = method<uint32_t(Clock*, float, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x508e40);
inline constexpr auto restart_countdown = method<void(Clock*)>(0x508d30);
inline constexpr auto after = method<uint32_t(Clock*, float, uint32_t, uint32_t, uint32_t)>(0x508dd0);
inline constexpr auto listen_to_button = method<void(Mission*, uint32_t)>(0x563e00), ignore_button = method<void(Mission*, uint32_t)>(0x563e40);
inline constexpr auto blast = plain<void(const Vector*, float, BlastDamage*, float, uint32_t, uint32_t, uint32_t)>(0x4e2260);
inline constexpr auto set_objective = plain<void(uint32_t, uint32_t)>(0x505e90);
inline constexpr auto show_hint = plain<void(uint32_t, uint32_t)>(0x505eb0);
inline constexpr auto keep_collected_items = plain<void()>(0x505ef0), drop_collected_items = plain<void()>(0x505f20);
inline constexpr auto difficulty = plain<int32_t()>(0x505cc0);

// Display
inline constexpr auto show_ally = plain<void(uint32_t)>(0x617450), show_boss = plain<void(uint32_t)>(0x6173a0);
inline constexpr auto ally_picture = plain<void(const char*)>(0x61a4b0), boss_picture = plain<void(const char*)>(0x61a470);
inline constexpr auto ally_bars = plain<void(uint32_t, uint32_t)>(0x61a4d0), boss_bars = plain<void(uint32_t, uint32_t)>(0x61a490);
inline constexpr auto ally_health = plain<void(float)>(0x6174a0);
inline constexpr auto boss_health = plain<void(float, float)>(0x6173f0);
inline constexpr addr kHeroPanel = 0x8ddb28, kBossPanel = 0x8ddb2c, kGaugePanel = 0x8ddb34;

// Objects
inline constexpr auto the_hero = plain<Hero*(uint32_t)>(0x5cd600);
inline constexpr auto find_entity = plain<Entity*(uint32_t, uint32_t)>(0x505cd0);
inline constexpr auto require_group = plain<Group*(uint32_t, uint32_t)>(0x537290);
inline constexpr auto group_slot = method<Fighter*(Group*, uint32_t)>(0x5370b0);
inline constexpr auto living_member = method<Fighter*(Group*, uint32_t)>(0x5370d0);
inline constexpr auto allow_power = method<void(Hero*, uint32_t, uint32_t)>(0x5cc930);
inline constexpr auto has_used_power = method<uint32_t(Hero*, uint32_t)>(0x5cc970);
inline constexpr auto healthy = method<uint32_t(Hero*)>(0x567fc0);
inline constexpr auto cooldown = method<zge::x87(Hero*)>(0x589690);
inline constexpr auto teleporting = method<uint32_t(Hero*)>(0x5d6920);
inline constexpr auto dynamic_cast_ = plain<void*(void*, uint32_t, addr, addr, uint32_t)>(0x7759f8);
inline constexpr addr kEntityType = 0x8bafd0, kDamageableType = 0x82512c;
constexpr addr type_of(Kind k) {
    switch (k) {
    case Kind::Group: return 0x8250c8;
    case Kind::Fighter: return 0x823058;
    case Kind::Spawn: return 0x825310;
    case Kind::Character: return 0x82303c;
    case Kind::Wolverine: return 0x823218;
    case Kind::Trigger: return 0x825154;
    case Kind::Sabretooth: return 0x827c54;
    case Kind::Button: return 0x8250f0;
    case Kind::SpawnManager: return 0x8252f0;
    case Kind::Animated: return 0x825460;
    case Kind::Destructible: return 0x82510c;
    case Kind::Target: return 0x826c30;
    }
    return 0;
}
inline constexpr auto load_voice = method<void(Voice*, uint32_t, uint32_t, uint32_t)>(0x60abf0);
inline constexpr auto play_voice = method<uint32_t(Voice*, uint32_t, uint32_t, uint32_t, float)>(0x60ab80);

inline constexpr auto format = plain<const char*(const char*, uint32_t, uint32_t)>(0x407610);
inline constexpr auto complain = plain<void(const char*, uint32_t)>(0x505ed0);
inline constexpr auto make_marker = method<Marker*(Marker*, uint32_t)>(0x501900);
inline constexpr addr kCamera = 0x8bdd48;
inline constexpr auto camera_follows = method<void(void*, Entity*, float)>(0x5c0d50);
inline constexpr auto camera_leaves = method<void(void*, Entity*)>(0x5c1b10);
inline constexpr auto make_damage = method<void(Damage*, float, uint32_t, uint32_t)>(0x4f6400);
inline constexpr auto let_damage_pass = method<uint32_t(uint32_t*, uint32_t, uint32_t)>(0x4cf040);
inline constexpr auto choose_damage_rule = method<void(HealthState*, uint32_t)>(0x4cecb0);
inline constexpr auto set_damage_rule = method<void(HealthState*, uint32_t, float, float, uint32_t, float, uint32_t, uint32_t, uint32_t)>(0x4cfa70);
inline constexpr auto put_hero = method<void(Hero*, const Vector*)>(0x5ce220);
inline constexpr auto turn_hero = method<void(Hero*, const Matrix*)>(0x5cd380);
inline constexpr auto look_at = method<void(Hero*, Entity*, uint32_t)>(0x5cd660);
inline constexpr auto stop_action = method<uint32_t(uint32_t*)>(0x50e200);
inline constexpr auto fade_panel = method<void(uint32_t*, float)>(0x616ef0);
inline constexpr addr kSabretoothListener = 0x7c3994;   // table
inline uint32_t* new_sabretooth_listener() {
    auto* const listener = static_cast<uint32_t*>(zge::operator_new(4));
    if (listener) *listener = kSabretoothListener;
    return listener;
}
inline constexpr auto make_damage_rule = method<void(DamageRule*, int32_t, int32_t, float, int32_t, int32_t)>(0x4ceae0);
inline constexpr auto add_damage_rule = method<void(HealthState*, const DamageRule*)>(0x4cec70);
inline constexpr auto make_relay = plain<Relay*(const char*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x505dc0);
inline constexpr auto find_director = plain<const void*(uint32_t)>(0x4df9b0);
inline constexpr auto allocate_director = plain<void*(uint32_t)>(0x5e5b50);
inline constexpr auto make_director = method<Director*(Director*, const void*, uint32_t)>(0x5e5a80);
inline constexpr auto animation = plain<uint32_t(const char*)>(0x401790);
inline constexpr auto animation_length = plain<zge::x87(uint32_t)>(0x41af20);
inline constexpr auto play_animation = plain<void(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x401b10);
inline constexpr auto set_animation_speed = plain<void(uint32_t, float)>(0x401850);
inline constexpr auto animation_finished = plain<uint32_t(uint32_t)>(0x4018d0);
inline constexpr auto stop_animation = plain<void(uint32_t)>(0x401f50);
inline constexpr auto skeleton = plain<uint32_t(uint32_t)>(0x40cf20);
inline constexpr auto find_bone = plain<uint32_t(uint32_t, uint32_t)>(0x45b180);
inline constexpr auto bone_matrix = plain<Matrix*(uint32_t, uint32_t, Matrix*, uint32_t)>(0x45b370);
inline constexpr auto the_level = plain<uint8_t*()>(0x4cde30);
inline constexpr auto object_of_level = method<Entity*(uint8_t*, uint32_t)>(0x43abd0);
inline Entity* scene_object(uint32_t name) { return object_of_level(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38, name); }
inline constexpr auto tell_behaviour = method<uint32_t(Behaviour*, uint32_t, const void*)>(0x51c620);
inline constexpr auto for_all = method<void(uint8_t*, uint32_t, addr, uint32_t)>(0x43ac50);
inline constexpr addr kLookForMultipleMan = 0x572150;
inline void for_all_of_kind(uint32_t kind, addr visitor, addr argument = 0) { for_all(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38, kind, visitor, argument); }
inline constexpr addr kAddDrone = 0x56a0b0, kListenToMobSpawn = 0x56a070, kIgnoreMobSpawn = 0x56a090;
inline constexpr addr kDroneTrackerTable = 0x7c1b30, kDroneTrackerEntityTable = 0x7c1b24, kEntityListenerTable = 0x7b9848;
inline constexpr auto add_entity_listener = method<void(Entity*, addr)>(0x4139b0), remove_entity_listener = method<void(Entity*, addr)>(0x413a10);
inline constexpr auto bone_place = method<const Vector*(Fighter*, uint32_t)>(0x4ef5d0);
inline constexpr auto speak = plain<void(Fighter*, uint32_t, const Vector*, uint32_t, float, uint32_t, uint32_t)>(0x60b850);
inline constexpr addr kObjectives = 0x8cad90;
inline constexpr auto find_objective = method<Objective*(void*, uint32_t)>(0x500cd0);
inline constexpr auto grow_array = plain<void(void*, uint32_t)>(0x6d2430);
inline constexpr auto make_vortex = method<Vortex*(Vortex*, const Vector*, float, float, float, float, float, float, float)>(0x56eb30);
inline constexpr auto update_vortex = method<void(Vortex*, float)>(0x56eec0);

// Mission data outside the objects
template <class T> struct Global {
    addr at;
    T& operator*() const { return guest::ref<T>(at); }
    T* operator->() const { return &guest::ref<T>(at); }
};
inline constexpr Global<AlkWOB::Progress> alk_wob{0x8cef58};
inline constexpr Global<AlkWOB::Settings> alk_wob_settings{0x82b700};
inline constexpr Global<AlkWOC::Progress> alk_woc{0x8cefd4};
inline constexpr Global<uint32_t> alk_woc_ready{0x82b778};
inline constexpr Global<AlkWOD::Progress> alk_wod{0x8cf054};
inline constexpr Global<AlkWOD::Settings> alk_wod_settings{0x82b858};
inline constexpr Global<AlkWOF::Progress> alk_wof{0x8cf0a0};
inline constexpr Global<AlkWOF::Settings> alk_wof_settings{0x82b96c};

inline constexpr Global<Ptr<Entity>[8]> drones{0x8cee50};
inline constexpr Global<Ptr<DroneTracker>> drone_tracker{0x8cee70};
inline constexpr Global<StatueB::Lesson> statue_b{0x8cfb78};
inline constexpr Global<SamuraiA::Progress> samurai_a{0x8cf9f8};
inline constexpr Global<SamuraiA::Settings> samurai_a_settings{0x82c3c4};
inline constexpr Global<SamuraiB::Progress> samurai_b{0x8cfa28};
inline constexpr Global<SamuraiB::Settings> samurai_b_settings{0x82c474};
inline constexpr Global<SamuraiC::Progress> samurai_c{0x8cfa60};
inline constexpr Global<SamuraiC::Settings> samurai_c_settings{0x82c4e8};
inline constexpr Global<SamuraiE::Progress> samurai_e{0x8cfaac};
inline constexpr Global<SamuraiF::Progress> samurai_f{0x8cfae8};
inline constexpr Global<uint32_t> samurai_f_ready{0x82c694};
inline constexpr Global<BridgeA::Progress> bridge_a{0x8cf110};
inline constexpr Global<float> bridge_a_health{0x8cf1f0};
inline constexpr Global<BridgeB::Progress> bridge_b{0x8cf1f8};
inline constexpr addr kBombTable = 0x7c2594, kButtonListenerTable = 0x7c0de4;
inline constexpr addr kBombTimes = 0x8c4858;       // tuning values: easy, normal, hard, each for five waves
inline constexpr Global<uint32_t> nuclear_a_test_spawn{0x8cf6d0};
inline constexpr Global<uint32_t[10]> used_flocks{0x8cf900};
inline constexpr Global<uint32_t> flock_tries{0x8cf9f0};
inline constexpr Global<uint32_t> unknown_8c17f8{0x8c17f8};
inline constexpr Global<uint32_t> chase_a_sentinels{0x8cf2e8}, chase_a_near{0x82bb3c};
inline constexpr Global<uint32_t> chase_ab_timer{0x8cf31c};
inline constexpr Global<ChaseAB::Voices> chase_ab_voices{0x8cf320};
inline constexpr Global<ChaseBB::Voices> chase_bb_voices{0x8cf394};
inline constexpr Global<MMoldWOA::Progress> mold_woa{0x8cf634};
inline constexpr Global<MMoldWOA::Settings> mold_woa_settings{0x82c034};

// Tuning values
template <class T> struct Tuning {
    addr at;
    operator T() const { return guest::ref<T>(at); }
};
} // namespace xmn::heroes::original
