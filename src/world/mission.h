#pragma once
// What all missions have in common (class XmenMission): a state machine that hears of groups, buttons, spawns and damage. The rules of the
// single levels are in src/heroes. Also what each level brings along: functions for its scripts.
#include "world/anim_object.h"

namespace xmn::world {
struct Mission;
struct MissionListener { addr table; Ptr<Mission> mission; };
struct Mission {
    enum Slot : uint32_t { Provide = 3, OnEvent = 4 };
    enum Event : int32_t { Update = 1, Report, Call, Enter, Leave, Reset, Unknown7 };
    static constexpr int32_t kAlways = -1;                 // the state that hears of what the present one did not handle
    addr table;
    int32_t state, next_state;
    uint32_t changes_state;
    Ptr<MissionListener> of_groups, of_buttons, of_spawns, of_damage;

    static Mission* construct(Mission*);
    static void destruct(Mission*);
    static Mission* destroy(Mission*, uint32_t with_memory);
    static void reset(Mission*);                          // as the scripts ask when a level starts again
    static void go_to(Mission*, int32_t state);
    static void begin(Mission*);
    static void end(Mission*);
    static void event(Mission*, int32_t event, uint32_t name, addr data);
    static void update(Mission*, addr seconds);
    static void listen_to_button(Mission*, uint32_t name);
    static void ignore_button(Mission*, uint32_t name);
    static void listen_to_group(Mission*, uint32_t name);
    static void ignore_group(Mission*, uint32_t name);
    static void listen_to_spawn(Mission*, uint32_t name);
    static void ignore_spawn(Mission*, uint32_t name);
    static void listen_to_damage(Mission*, uint32_t name);
    static void listen_to_damage_of(Mission*, void* entity);
    static void ignore_damage(Mission*, uint32_t name);
    static void provide(Mission*, const char* name, uint32_t message); // a function for scripts
    static void withdraw(Mission*, const char* name);
    static void provide_update(void*, addr code);
    static void provide_reset(void*, addr code);
};
static_assert(sizeof(Mission) == 0x20);
struct MissionButton { uint32_t unknown_00[3], name; };
void group_ended(MissionListener*, uint32_t group);
void group_grew(MissionListener*, uint32_t group, uint32_t member);
void group_shrank(MissionListener*, uint32_t group, uint32_t member);
void button_begins(MissionListener*, const MissionButton*);
void button_finished(MissionListener*, const MissionButton*);
void button_cancelled(MissionListener*, const MissionButton*);
void entity_spawned(MissionListener*, uint32_t spawner, uint32_t entity);
void entity_hurt(MissionListener*, uint32_t entity, uint32_t damage);
MissionListener* destroy_button_listener(MissionListener*, uint32_t with_memory);

int open_program(uint32_t index);
int close_program(uint32_t index);
void start_program(uint32_t index);
void end_program(uint32_t index);
int director_function(uint32_t, uint32_t name);                // function for scripts
void prepare_white_materials();
void provide_level_functions();
void withdraw_level_functions();
struct FunctionData { uint8_t unknown_00[0x28]; addr data; addr code; uint32_t message; }; // xmenFunction
void set_function_data(FunctionData*, const void* data, uint32_t bytes);
} // namespace xmn::world
