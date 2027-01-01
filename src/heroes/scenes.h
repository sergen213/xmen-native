#pragma once
// Running scenes ("directors") of the game: which objects their tracks move, scenes within scenes, and events on their time line.
#include "heroes/hero_parts.h"
#include "zge/containers.h"
#include "zge/physics_memory.h"

namespace xmn::zge { struct Effect; }
namespace xmn::heroes {
// A list of the engine that keeps its own place while it is gone through, so that elements can be removed on the way.
struct CursorArray {
    Ptr<port::addr> data;
    int32_t cursor;
    uint16_t count, room;                          // `room` is what the original calls the number of children
    port::addr first(), next();
};
struct SceneTrack {
    uint8_t unknown_00[0x2c];
    uint32_t object;                               // number in SceneInstance::objects
};
struct SceneInstance {
    uint32_t table;
    uint8_t unknown_04[0x14];
    Ptr<uint8_t> definition;                       // 18
    uint8_t unknown_1c[8];
    Ptr<uint32_t> objects;                         // 24: models
    Ptr<Ptr<const SceneTrack>> tracks;             // 28: one for each object, or none
    zge::List procedures;                          // 2c: that run with the scene
    uint32_t object_count;                         // 38
    uint32_t is_kept, stays_open;
    uint8_t unknown_44[0x4c];
    uint32_t listener_table;                       // 90: tells others that it ends
    uint32_t place;                                // model
    Ptr<CursorArray> children, watchers;           // 98
    Ptr<SceneInstance> next;                       // a0: of all
    uint8_t unknown_a4[0xc];
    port::addr extra;                              // b0: of free scenes: their own model; of others: who finds the objects

    SceneInstance* construct_base(const void* definition_, uint32_t);
    void destroy_base();
    SceneInstance* construct_free(const void* definition_, uint32_t);
    SceneInstance* construct_with_reference(const void* definition_, uint32_t);
    SceneInstance* release_base(uint32_t release), *release_free(uint32_t release), *release_with_reference(uint32_t release);
    SceneInstance* play_within(const void* definition_, uint32_t as_child);
    SceneInstance* play_within_with_reference(const void* definition_, uint32_t as_child);
    void add_watcher(port::addr listener);
    zge::Effect* find_effect_of_reference(uint32_t name) const;
    void tell_watchers();
    void adopt(SceneInstance* child);

    Entity* object_of(const struct SceneEvent*, uint32_t name);
    void start_track(const SceneTrack*);
    uint32_t find_object(uint32_t name, uint32_t, const uint8_t* flags, uint32_t only_existing);
    uint32_t find_object_by_reference(uint32_t name, uint16_t* groups, uint16_t* flags, uint32_t only_existing);
    uint32_t make_object(const uint32_t* from, uint32_t name, uint32_t flags, port::addr text);
    uint8_t* make_picture(uint32_t name, uint32_t, uint32_t place_, uint32_t, uint32_t);
    void release_object(uint32_t node, uint32_t, uint32_t owns);
    bool all_children_done(), done();
    void pause(), go_on();
    uint32_t child_count(), child_at(int32_t i);
};
// A scene that only names what it would play: the line "PLAY name item item" goes to a function that does nothing.
struct UICallbackScene {
    uint8_t scene[0xb0];                           // a SceneInstance
    char name[0x80];
    zge::PhysicsArray<uint32_t> items;             // 130: what it would play
    SceneInstance* base() { return reinterpret_cast<SceneInstance*>(this); }
    UICallbackScene* construct(const void* definition, const char* name_);
    void take_items(const uint32_t* list);         // ends with 0
    bool done();
    void destruct();
    UICallbackScene* release(uint32_t release_);
};
static_assert(offsetof(UICallbackScene, items) == 0x130 && sizeof(UICallbackScene) == 0x13c);
static_assert(offsetof(SceneInstance, objects) == 0x24 && offsetof(SceneInstance, object_count) == 0x38 && offsetof(SceneInstance, listener_table) == 0x90 && offsetof(SceneInstance, extra) == 0xb0);
void forget_child(port::addr listener, uint32_t child); // the table at +90 of the parent
void end_all_scenes();
port::addr find_scene_library(uint32_t name);            // among those that are loaded; 0: there is none of this name
uint32_t place_free_scene(SceneInstance*, const Matrix*);

struct SceneEvent {
    uint32_t table;
    uint8_t unknown_04[0x10];
    uint32_t key;                                  // 14: the name, or the bits of the frame when it has none
    float frame;
    uint32_t name;
    Ptr<const SceneTrack> track;                   // 20
    void start(port::addr table_, const SceneTrack*, float frame_, uint32_t name_);
};
static_assert(offsetof(SceneEvent, track) == 0x20);
struct ActionEvent : SceneEvent {                  // two kinds: go to an event of an animation, stand for a time
    uint32_t values[3];                            // 24: track; animation and argument, or seconds and animation
    void fire_advance(SceneInstance*), fire_idle(SceneInstance*); // queue a task for the computer player
};
struct BehaviourEvent : SceneEvent {               // switches what a computer player decides off and on
    void fire_disable(SceneInstance*), fire_enable(SceneInstance*);
};
uint32_t find_boss(Entity*, uint32_t* to);         // visitor: 0 and the entity when its definition says boss
struct SelectEvent : SceneEvent {                  // plays one of four scenes
    uint32_t library;                              // name; 0: the same as this one
    struct Choice { uint32_t scene; float probability; } choices[4];
    void fire(SceneInstance*);
};
struct BlurEvent : SceneEvent {
    union { uint8_t strength; float seconds; };
    void fire_start(SceneInstance*), fire_stop(SceneInstance*);
};
struct ShakeEvent : SceneEvent {
    float values[8];                               // seconds, periods, magnitudes, focal distance
    void fire(SceneInstance*);
};
struct SplineEvent : SceneEvent {                  // the camera goes over to other curves
    uint32_t place_name, target_name, place, target;
    void fire(SceneInstance*);
};
struct ApplyDamageEvent : SceneEvent {
    uint32_t source;                               // 24: name
    Damage damage;
    void fire(SceneInstance*);
};
struct AddRuleEvent : SceneEvent {
    int32_t state, pool, output, source, kind;     // 24
    float factor;
    void fire(SceneInstance*);
};
struct RulesEvent : SceneEvent {                   // removes rules, changes thresholds
    float percent;
    void fire_reset(SceneInstance*), fire_add_threshold(SceneInstance*), fire_reset_thresholds(SceneInstance*);
};
struct SoundEvent : SceneEvent {
    Voice sound;                                   // 24
    uint32_t tracker;                              // 2c
    PlayingSlot playing;
    uint8_t unknown_38[0x14];
    uint32_t object;                               // 4c: name
    uint8_t stops_with_scene, unknown_51[3];
    void fire(SceneInstance*);
};
static_assert(offsetof(SoundEvent, object) == 0x4c && offsetof(AddRuleEvent, factor) == 0x38 && offsetof(ApplyDamageEvent, damage) == 0x28);
uint32_t read_damage_source(uint32_t node, port::addr name), read_damage_kind(uint32_t node, port::addr name);
} // namespace xmn::heroes
