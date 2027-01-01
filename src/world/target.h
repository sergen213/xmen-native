#pragma once
// What can be hurt and aimed at (xmenTarget): the class below enemies and buttons. Also the marks of the radar.
#include "world/anim_object.h"
#include "world/health_pools.h"

namespace xmn::world {
addr* destroy_targetable(addr* watcher, uint32_t with_memory); // of the class xmenTargetable itself
struct Target : AnimObject {
    enum Slot : uint32_t { Properties = 12, Place = 13, Update = 20, Beaten = 22, MiddleOf = 24 };
    addr damage_interface, inner_table, watcher;            // objects inside it
    uint32_t unknown_7c;
    Vec last_middle, velocity;
    uint32_t is_enabled;
    HealthPools pools;                                     // a4
    addr middle_bone;

    static Target* construct(Target*, const char* name, const void* source);
    static Target* create(const char* name, const void* source); // 0 without memory
    static void destruct(Target*);
    static void aim_point(Target*, Vec* to);               // the bone that its property names, or above its feet
    static Target* destroy(Target*, uint32_t with_memory);
    static int is_visible(Target*);
    static void find_middle_bone(Target*);
    static int message(Target*, uint32_t name, void* data);
    static void update(Target*, float dt);
    static void beaten(Target*);
    static int hurt(addr damage_interface, const Damage*, HealthPools::Result*);
};
static_assert(sizeof(Target) == 0x4a8 && offsetof(Target, pools) == 0xa4 && offsetof(Target, middle_bone) == 0x4a4);
bool add_radar_mark(original::Radar*, const addr* mark);   // false: no room
bool remove_radar_mark(original::Radar*, const addr* mark);
} // namespace xmn::world
