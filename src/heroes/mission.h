#pragma once
// The rules of a level. Every level has one class derived from Mission; it is a state machine that starts directors (scripted scenes,
// texts, spawns, sounds) and listens to what happens to groups, buttons and characters.
#include "heroes/hero.h"
#include <initializer_list>

namespace xmn::heroes {
enum class Event : int32_t {
    Update = 1,   // every step; data points to the seconds
    Report = 2,   // something the mission listens to has happened: a group, a button, a spawn, damage
    Call = 3,     // a script of the level, or the clock, calls a function of the mission
    Enter = 4, Leave = 5, // of a state
    Reset = 6,    // the player starts again
};

struct Notice {
    Event event;
    uint32_t name;                                 // Report and Call: of what
    port::addr data;                               // depends on the name; for Call it may be a plain number
    float seconds() const { return guest::ref<float>(data); }
    uint32_t id() const { return guest::ref<uint32_t>(data); }
    template <class T> T* object(uint32_t place) const { return guest::ref<Ptr<T>>(data + place * 4).get(); }
};

// Names of reports.
namespace report {
constexpr uint32_t group_all_dead = "GroupAllDead"_id, member_added = 0x2030ee5, member_removed = "GroupMemberRemove"_id, entity_spawned = "EntitySpawned"_id,
    damage = "Damage"_id, begin_interaction = "BeginInteraction"_id, cancel_interaction = "CancelInteraction"_id, finish_interaction = "ButtonFinishInteraction"_id;
}

struct Mission {
    static constexpr int32_t kAlways = -1;         // state of events that no state has handled; also entered at the start and left at the end

    uint32_t table;
    int32_t state, next_state;
    uint32_t change_state;
    uint32_t group_listener, button_listener, spawn_listener, damage_listener;

    void go(int32_t to) { change_state = 1; next_state = to; }

    // Functions of the mission that scripts may call by name.
    void provide(std::initializer_list<const char*> names);
    void withdraw(std::initializer_list<const char*> names);
    // Reports of these objects.
    void listen_to_group(uint32_t group);
    void ignore_group(uint32_t group);
    void listen_to_groups(std::span<const uint32_t> groups) { for (const uint32_t g : groups) listen_to_group(g); }
    void ignore_groups(std::span<const uint32_t> groups) { for (const uint32_t g : groups) ignore_group(g); }
    void listen_to_spawn(uint32_t spawn);
    void ignore_spawn(uint32_t spawn);
    void listen_to_damage(uint32_t object);
    void listen_to_damage_of(uint32_t entity);     // address; creates the listener first when there is none
    void ignore_damage(uint32_t object);
};
static_assert(sizeof(Mission) == 0x20);

// ---- directors, scripts and the clock ----------------------------------------------------------------------
void play(uint32_t director);
Ptr<Director> play_and_keep(uint32_t director);    // the caller has to end it
void end(Ptr<Director>& kept);                     // nothing happens without one
uint32_t play_later(float seconds, uint32_t director);
void call(uint32_t function);                      // of a mission, now
uint32_t call_later(float seconds, uint32_t function, uint32_t argument = 0);
uint32_t count_down(float seconds, uint32_t function); // the player sees the clock
Clock* the_clock();
// What the levels without rules of their own answer when their state machine hears of something (the test levels of the developers).
uint32_t test_level_event(Mission*, int32_t state, uint32_t event, uint32_t name, port::addr data);
uint32_t fire_raptor_test_event(Mission*, int32_t state, uint32_t event, uint32_t name, port::addr data);
uint32_t raptor_test_event(Mission*, int32_t state, uint32_t event, uint32_t name, port::addr data);

struct ClockPointer {                              // some missions remember the clock of their start
    Ptr<Clock> clock;
    void cancel(uint32_t timer) const;
    void cancel_if_set(uint32_t& timer) const;     // and forgets the timer
};
void cancel(uint32_t timer);
void cancel_if_set(uint32_t& timer);               // and forgets it

void set_objective(uint32_t change, uint32_t objective);
void show_hint(uint32_t text);
void keep_collected_items();                       // at a checkpoint
void drop_collected_items();                       // since the last checkpoint
void say(uint32_t group, uint32_t line);           // the first living member of the group speaks, heard everywhere
void say_nearby(uint32_t group, uint32_t line);    // heard up to 30 metres
enum class Difficulty : int32_t { Easy, Normal, Hard };
Difficulty difficulty();
template <class T> T by_difficulty(T easy, T normal, T hard, T otherwise = {}) {
    switch (difficulty()) {
    case Difficulty::Easy: return easy;
    case Difficulty::Normal: return normal;
    case Difficulty::Hard: return hard;
    }
    return otherwise;
}

// ---- display -----------------------------------------------------------------------------------------------
// The camera keeps this character in the picture together with the hero.
void camera_follows(Entity*);
void camera_leaves(Entity*);
Marker* new_marker(uint32_t place, uint32_t objective); // nullptr without memory

namespace hud {
void show_ally(bool);
void ally_picture(const char* material);
void ally_bars(bool health, bool power);
void ally_health(float percent);
void show_boss(bool);
void boss_picture(const char* material);
void boss_bars(bool health, bool power);
void boss_health(float percent, float second);
enum class Panel { Hero, Boss, Gauge };
void show(Panel, bool);
}
} // namespace xmn::heroes
