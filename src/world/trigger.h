#pragma once
// Rooms and boxes of a level that notice who enters or leaves them (xmenTrigger): doors, cameras, levels, what hurts, what teleports.
#include "world/base.h"
#include "world/physics_original.h"

namespace xmn::world {
struct Entity;
struct Trigger {
    enum Slot : uint32_t { GetModel = 6, Message = 8, OtherProperties = 11, Properties = 12, Place = 13, Axes = 14, Enable = 18, Step, Enters, Leaves, Reset };
    enum LeaveOrder : uint32_t { Each, OnlyFirstAndLast }; // when several are inside
    struct Visitor { addr touched; Ptr<Entity> who; uint32_t name, type; };
    struct Leaver { addr touched; Ptr<Entity> who; float time; };
    template <class T> struct Array {                      // hkArray
        Ptr<T> items;
        int32_t count;
        uint32_t room;
        void append(const T& v) {
            if (count == int32_t(room & 0x3fffffff)) original::grow_array(this, sizeof(T));
            items.get()[count++] = v;
        }
        void remove(int32_t i) { --count, items.get()[i] = items.get()[count]; } // the last one takes its place
        void release() { if (!(room & 0x80000000)) original::release_physics(items.value, (room & 0x3fffffff) * sizeof(T)); }
        T& operator[](int32_t i) const { return items.get()[i]; }
    };
    addr table;
    uint8_t unknown_04[0x28 - 4];
    addr contact_listener;                                 // object inside it
    addr director;                                         // the effect that belongs to it
    uint32_t is_ending, was_switched;
    uint32_t wanted;                                       // whether it shall be enabled; done in the next step
    uint32_t only_once, is_visible, is_box;
    uint32_t leave_order;
    uint32_t resets_itself;                                // when the hero dies
    uint32_t sees_heroes, sees_enemies, sees_mobiles;
    addr phantom, body, shape_callback;                    // one of the first two; body: with shape_callback
    Array<Visitor> inside;                                 // 68
    Array<Leaver> leaving;                                 // 74: gone, if they stay away
    Array<Visitor> entering;                               // 80
    uint32_t sound[2];                                     // 8c
    addr sound_slot[2];
    uint32_t unknown_9c;
    uint8_t zone[0x50];                                    // a0: where the sound is heard
    float zone_offset[3];
    uint32_t unknown_fc, has_zone, unknown_104[7];

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    bool is_enabled() const { return original::is_in_world(phantom ? phantom : body); }

    static Trigger* construct(Trigger*, const char* name, const void* source);
    static void destruct(Trigger*);
    static Trigger* create(const char* name, const void* source);
    static Trigger* destroy(Trigger*, uint32_t with_memory);
    static int get_enabled(Trigger*);
    static addr properties(Trigger*);
    static int is_seen_enemy(Trigger*, void* who);
    static int is_seen_mobile(Trigger*, void* who);
    static void show_entry(Trigger*, void* who);           // the effects for who enters and leaves
    static void show_exit(Trigger*, void* who);
    static void start_director(Trigger*);
    static void show_start(Trigger*);
    static void show_end(Trigger*);
    static void switch_to(Trigger*, uint32_t on);
    static int is_seen_hero(Trigger*, void* who);
    static void reset(Trigger*);                           // as new, when the hero dies
    static void play_sound(Trigger*, const void* sound);
    static void switch_sound(Trigger*, uint8_t on);
    // virtual
    static int message(Trigger*, uint32_t name, void* data);
    static void enable(Trigger*, uint32_t on);
    static void step(Trigger*, float dt);
    static void touched(addr contact_listener, const original::PhantomTouches*);
    static void left(addr contact_listener, const original::PhantomTouches*);
};
static_assert(sizeof(Trigger) == 0x120 && offsetof(Trigger, inside) == 0x68 && offsetof(Trigger, sound) == 0x8c && offsetof(Trigger, zone) == 0xa0 && offsetof(Trigger, has_zone) == 0x100);
void shape_touched(void* callback, addr, addr shape_place, addr); // of a trigger that is no box
void shape_left(void* callback, addr, addr shape_place);

struct CameraTrigger : Trigger {
    uint32_t undoes_it;
    static void enable(CameraTrigger*, uint32_t on);
    static CameraTrigger* destroy(CameraTrigger*, uint32_t with_memory);
};
struct SplineTrigger : Trigger {                           // moves the camera along a path
    uint32_t unknown_120[8];
    addr path, look_path, camera;
    uint32_t unknown_14c[5];
    static void enters(SplineTrigger*, void* who);
    static SplineTrigger* create(const char* name, const void* source);
    static SplineTrigger* destroy(SplineTrigger*, uint32_t with_memory);
};
static_assert(sizeof(SplineTrigger) == 0x160);
struct DoorTrigger : Trigger {
    enum Visitors : uint8_t { Enemies, Heroes, Anything, HeroesAndEnemies };
    uint32_t is_open, visitors;
    addr movement;                                         // the effect that opens or closes it
    uint32_t unknown_12c[5];
    static DoorTrigger* create(const char* name, const void* source);
    static DoorTrigger* destroy(DoorTrigger*, uint32_t with_memory);
    static void enable(DoorTrigger*, uint32_t on);
    static void enters(DoorTrigger*, void* who);
    static const uint32_t* carried(const Array<uint32_t>* things, uint32_t name); // the last one of that name, or 0
    static void leaves(DoorTrigger*, void* who);
    static void step(DoorTrigger*, float dt);
};
static_assert(sizeof(DoorTrigger) == 0x140);
struct Victim { uint32_t name, type; float since; };
struct Victims { float age; Trigger::Array<Victim> list; }; // who is hurt or moved again after a time
struct HurtTrigger : Trigger {
    Victims victims;
    uint32_t unknown_130[4];
    static HurtTrigger* create(const char* name, const void* source);
    static HurtTrigger* destroy(HurtTrigger*, uint32_t with_memory);
    static void enters(HurtTrigger*, void* who);
    static void leaves(HurtTrigger*, void* who);
    static void step(HurtTrigger*, float dt);
    static void hurt(HurtTrigger*, void* who);
    static void reset(HurtTrigger*);
};
static_assert(sizeof(HurtTrigger) == 0x140);
struct TeleportTrigger : Trigger {
    static constexpr int kPlaces = 6;
    Ptr<Vec> places[kPlaces];                              // place and rotation
    Victims victims;
    uint32_t unknown_148[6];
    static TeleportTrigger* construct(TeleportTrigger*, const char* name, const void* source);
    static TeleportTrigger* create(const char* name, const void* source);
    static TeleportTrigger* destroy(TeleportTrigger*, uint32_t with_memory);
    static void enters(TeleportTrigger*, void* who);
    static void step(TeleportTrigger*, float dt);
    static void show(TeleportTrigger*, void* who);
    static Vec* free_place(TeleportTrigger*, uint32_t for_enemy);
    static void teleport(TeleportTrigger*, void* who);
    static void reset(TeleportTrigger*);
};
static_assert(sizeof(TeleportTrigger) == 0x160 && offsetof(TeleportTrigger, victims) == 0x138);
struct LevelTrigger : Trigger {
    uint32_t is_reached;
    addr last_effect;
    uint32_t unknown_128[6];
    static LevelTrigger* create(const char* name, const void* source);
    static LevelTrigger* destroy(LevelTrigger*, uint32_t with_memory);
    static void step(LevelTrigger*, float dt);
    static void enters(LevelTrigger*, void* who);
};
struct NotifyTrigger : Trigger {
    addr receiver;                                         // found when it is asked for the first time
    uint32_t unknown_124[7];
    static NotifyTrigger* create(const char* name, const void* source);
    static NotifyTrigger* destroy(NotifyTrigger*, uint32_t with_memory);
    static void* receiver_of(NotifyTrigger*);
    static void enters(NotifyTrigger*, void* who);
    static void leaves(NotifyTrigger*, void* who);
};
struct DeathTrigger : Trigger {
    static DeathTrigger* create(const char* name, const void* source);
    static DeathTrigger* destroy(DeathTrigger*, uint32_t with_memory);
    static void enters(DeathTrigger*, void* who);
};
struct EdgeTrigger : Trigger {                             // xmenOob180Trigger: turns Iceman round at the edge of the world
    static EdgeTrigger* create(const char* name, const void* source);
    static EdgeTrigger* destroy(EdgeTrigger*, uint32_t with_memory);
    static void enters(EdgeTrigger*, void* who);
};
void destruct_camera_trigger(Trigger*);
void destroy_entity(void* entity);                         // 0: nothing happens
} // namespace xmn::world
