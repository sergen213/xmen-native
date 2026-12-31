#pragma once
// Groups of enemies that belong together (xmenAIMeleeAttackGroup): up to 32 spawners fill them, and when the last member is gone the next group starts.
#include "world/ai_entity.h"
#include "zge/containers.h"

namespace xmn::world {
struct GroupSpawner;                                       // xmenAISpawn
struct GroupListener { addr object; uint32_t value; };     // hears of members that come and go, and of the end
struct AttackGroup {
    static constexpr uint32_t kMembers = 0x80, kSpawners = 0x20;
    struct Place { Ptr<GroupSpawner> spawner; uint8_t done, unknown_05[3]; };
    addr table;
    uint32_t unknown_004[9];
    addr target;
    Ptr<AIEntity> members[kMembers];
    uint32_t member_marks[kMembers];
    uint32_t changed, count, alive, fighting;
    uint32_t spawners_in_use;                              // only the first ones work
    uint32_t cleared_440[4];
    uint32_t active;
    addr owned[8];
    uint32_t fights, over;
    Ptr<zge::PointerArray> listeners;
    float countdown_480, countdown_484;
    uint32_t cleared_488;
    Place places[kSpawners];
    uint32_t has_met_target, may_start_next, next_starts;
    float time_to_next;
    uint32_t next_group;                                   // its name
    int32_t next_at;                                       // starts when so many are left
    uint32_t next_started, shares_spawns, runs, cleared_5b0[2];
    uint8_t cleared_5b8[8];

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    addr properties() { return call<addr>(11); }           // of the level editor
};
static_assert(offsetof(AttackGroup, changed) == 0x42c && offsetof(AttackGroup, active) == 0x450 && offsetof(AttackGroup, places) == 0x48c);
static_assert(offsetof(AttackGroup, next_group) == 0x59c && sizeof(AttackGroup) == 0x5c0);

AttackGroup* construct_group(AttackGroup*, const char* name, const void* source);
AttackGroup* create_group(const char* name, const void* source);
void destruct_group(AttackGroup*);
AttackGroup* destroy_group(AttackGroup*, uint32_t free);
AttackGroup* required_group(uint32_t name, uint32_t kind);
uint32_t group_type(AttackGroup*);
void melee_group_reset(AttackGroup*, uint32_t, uint32_t); // of a change in its members
void mask_members(AttackGroup*, uint32_t key);
int add_spawner(AttackGroup*, GroupSpawner*);              // 0: no room
void start_spawner(AttackGroup*, GroupSpawner*);
void stop_spawner(AttackGroup*, GroupSpawner*);
void tell_spawners(AttackGroup*, int value);
void start_spawners(AttackGroup*);
void stop_spawners(AttackGroup*);
void set_group_active(AttackGroup*, uint32_t on);
void set_group_fights(AttackGroup*, uint32_t on);
void reset_group(AttackGroup*);
void despawn_members(AttackGroup*);
void mark_member(AttackGroup*, uint32_t index);
AIEntity* member_in_place(AttackGroup*, uint32_t index);
AIEntity* nth_member(AttackGroup*, uint32_t n);
void add_member(AttackGroup*, AIEntity*);
void remove_member(AttackGroup*, AIEntity*, uint32_t quietly);
void add_group_listener(AttackGroup*, addr object, uint32_t value);
void remove_group_listener(AttackGroup*, addr object);
void prepare_next_group(AttackGroup*);
void start_next_group(AttackGroup*);
void update_group(AttackGroup*, float dt);
void share_spawns(AttackGroup*);
int group_message(AttackGroup*, uint32_t name, void* data);
// For zge::for_each: element, context.
int tell_end(GroupListener*, uint32_t group);
int tell_new_member(GroupListener*, const uint32_t* group_and_member);
int tell_lost_member(GroupListener*, const uint32_t* group_and_member);
int is_other_listener(GroupListener*, uint32_t* group_object_found);
} // namespace xmn::world
