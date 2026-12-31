#include "world/objectives.h"
#include "world/level_things.h"
#include "world/attack_group.h"
#include "world/behavior_tree.h"
#include "world/spawner.h"
#include "world/task_runner.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kFightMask = 0x1c;                      // branches of the behaviour tree for combat
constexpr uint32_t kChangeSpawns = 0x41d1548;              // message to a spawner: that many more
uint32_t whole(uint32_t v) { return v; }
}
struct GroupSpawner : Spawner {
    bool is_finished() { return call<bool>(IsDone); }
    uint32_t most_living() { return call<uint32_t>(Most); }
    uint32_t living() { return call<uint32_t>(Spawned); }
    uint32_t most_at_once() { return call<uint32_t>(Total); }
    int has_no_limit() { return call<int>(HasNoLimit); }
    int keeps_spawns() { return call<int>(CountLiving); }
    void change(int32_t by) { call<void>(8, kChangeSpawns, by); }
    void enable(int on) { enable_spawner(this, uint32_t(on)); }
    // How many it can make now.
    uint32_t room() {
        const uint32_t most = most_at_once(), free = most - living();
        if (most_living() < free) return most_living();
        const uint32_t again = most_at_once();
        return again - living();
    }
};

AttackGroup* construct_group(AttackGroup* g, const char* name, const void* source) {
    original::construct_entity(g, name, source);
    g->table = original::kAttackGroupTable;
    g->target = 0;
    g->changed = g->count = g->alive = 0;
    g->spawners_in_use = AttackGroup::kSpawners;
    g->has_met_target = 0;
    const addr properties = original::properties_of(g);
    g->active = zge::has_property(properties, 1, 0);
    g->fights = zge::has_property(properties, 1, 1);
    for (auto& m : g->members) m = {};
    for (addr& o : g->owned) o = 0;
    for (auto& p : g->places) p.spawner = {}, p.done = 0;
    for (uint32_t& u : g->cleared_440) u = 0;
    g->listeners = to_ptr(zge::create_array(3));
    g->countdown_480 = 0;
    g->countdown_484 = 0.5f;
    g->cleared_488 = g->fighting = 0;
    g->next_started = g->next_starts = 0;
    g->time_to_next = 0;
    g->next_group = zge::whole_property(properties, 4, 4);
    g->next_at = zge::whole_property(properties, 4, 8);
    g->shares_spawns = g->may_start_next = g->runs = 1;
    g->over = 0;
    g->cleared_5b0[0] = g->cleared_5b0[1] = 0;
    g->cleared_5b8[0] = 0;
    return g;
}
AttackGroup* create_group(const char* name, const void* source) {
    return construct_group(guest::ptr<AttackGroup>(original::allocate(sizeof(AttackGroup))), name, source);
}
void destruct_group(AttackGroup* g) {
    g->table = original::kAttackGroupTable;
    for (addr& object : g->owned) {
        if (!object) continue;
        port::virtual_call<void>(guest::ptr(object), 0, 1);
        object = 0;
    }
    zge::destroy(g->listeners.get());
    g->table = original::kGameEntityTable;
    original::destruct_entity(g);
}
AttackGroup* destroy_group(AttackGroup* g, uint32_t free) {
    destruct_group(g);
    if (free & 1) zge::operator_delete(g);
    return g;
}
AttackGroup* required_group(uint32_t name, uint32_t kind) {
    void* const object = find_object(name, uint32_t(kind));
    if (!original::cast<AttackGroup>(object, original::kSpawnerType)) show_message(original::format_text(text::kNoEntityWithHash, name), 0);
    return static_cast<AttackGroup*>(object);
}
uint32_t group_type(AttackGroup*) { return original::attack_group_type(); }

// ---- spawners
int add_spawner(AttackGroup* g, GroupSpawner* spawner) {
    for (auto& p : g->places) {
        if (p.spawner) continue;
        p.spawner = to_ptr(spawner);
        p.done = 0;
        return 1;
    }
    return 0;
}
void start_spawner(AttackGroup*, GroupSpawner* s) {
    s->enable(1);
    s->call<void>(36);
}
void stop_spawner(AttackGroup*, GroupSpawner* s) { s->enable(0); }
void tell_spawners(AttackGroup* g, int value) {
    for (auto& p : g->places) if (p.spawner) p.spawner->call<void>(47, value);
}
void start_spawners(AttackGroup* g) {
    g->active = 1;
    for (uint32_t i = 0; i < AttackGroup::kSpawners; ++i)
        if (GroupSpawner* const s = g->places[i].spawner.get(); s && i < g->spawners_in_use) s->enable(1);
}
void stop_spawners(AttackGroup* g) {
    g->active = 0;
    for (auto& p : g->places) if (p.spawner) p.spawner->enable(0);
}
void set_group_active(AttackGroup* g, uint32_t on) {
    if (g->active == on) return;
    g->active = on;
    for (uint32_t i = 0; i < AttackGroup::kSpawners; ++i)
        if (GroupSpawner* const s = g->places[i].spawner.get()) g->call<void>(on && i < g->spawners_in_use ? 31 : 32, s);
}
void reset_group(AttackGroup* g) {
    for (auto& p : g->places) {
        if (!p.spawner) continue;
        p.done = 0;
        p.spawner->call<void>(39);
    }
    const addr properties = g->properties();
    g->active = zge::has_property(properties, 1, 0);
    g->fights = zge::has_property(properties, 1, 1);
    g->has_met_target = g->next_starts = g->next_started = g->over = 0;
    g->may_start_next = 1;
}
// Spawners that are finished but have some left give them to the others, by lot.
void share_spawns(AttackGroup* g) {
    uint32_t spare = 0, wanted = 0;
    for (auto& p : g->places) {
        GroupSpawner* const s = p.spawner.get();
        if (!s) continue;
        if (s->is_finished() && !s->keeps_spawns()) {
            if (const uint32_t left = s->most_living()) {
                spare += s->most_living();
                s->change(-int32_t(left));
            }
        } else if (!s->has_no_limit()) wanted += s->room();
        else wanted = s->most_living();                           // forgets the ones before, as in the original
    }
    if (!spare || !wanted) return;
    const uint32_t shared = std::min(spare, wanted);
    uint32_t given = 0, asked = 0;
    for (auto& p : g->places) {
        if (given == shared) return;
        GroupSpawner* const s = p.spawner.get();
        if (!s || s->is_finished()) continue;
        int32_t more = 0;
        const uint32_t room = s->has_no_limit() ? s->most_living() : s->room();
        for (uint32_t i = 0; i < room && given != shared; ++i, ++asked)
            if (random_part() * whole(wanted - asked) < whole(shared - given)) ++more, ++given;
        s->change(more);
    }
}

// ---- members
void mark_member(AttackGroup* g, uint32_t index) { g->member_marks[index] = AttackGroup::kMembers + 1; }
AIEntity* member_in_place(AttackGroup* g, uint32_t index) { return index < AttackGroup::kMembers ? g->members[index].get() : nullptr; }
AIEntity* nth_member(AttackGroup* g, uint32_t n) {
    if (n >= g->count) return nullptr;
    uint32_t i = 0;
    for (;; ++i) if (g->members[i] && !n--) return g->members[i].get();
}
static uint32_t place_of(const AttackGroup* g, const AIEntity* e) {
    for (uint32_t i = 0; i < AttackGroup::kMembers; ++i) if (g->members[i].get() == e) return i;
    return AttackGroup::kMembers + 1;
}
void set_group_fights(AttackGroup* g, uint32_t on) {
    g->fights = on;
    for (auto& m : g->members) {
        if (!m) continue;
        uint32_t& mask = m->behaviors->mask;
        mask = on ? mask | kFightMask : mask & ~kFightMask;
    }
}
void despawn_members(AttackGroup* g) {
    for (auto& m : g->members) {
        if (!m) continue;
        m->despawn(1);
        --g->alive;
    }
}
void add_member(AttackGroup* g, AIEntity* e) {
    if (place_of(g, e) < AttackGroup::kMembers) return;
    if (const uint32_t i = place_of(g, nullptr); i < AttackGroup::kMembers) {
        g->call<void>(22, i);
        g->members[i] = to_ptr(e);
        ++g->count;
        g->changed = 1;
        ++g->alive;
        g->call<void>(19);
    }
    Local<Vec> room;
    uint32_t* const context = reinterpret_cast<uint32_t*>(&*room);
    context[0] = guest::to_guest(g);
    context[1] = guest::to_guest(e);
    zge::for_each(g->listeners.get(), {original::kTellNewMember}, context);
    if (g->fights && e) e->behaviors->mask |= kFightMask;
}
static void show_end(AttackGroup* g) {
    const uint32_t name = zge::whole_property(g->properties(), 4, 0x10);
    const addr definition = name ? original::find_transition(name) : 0;
    if (!definition) return;
    const addr memory = original::effect_memory(0xb0);
    const addr effect = memory ? original::construct_effect(memory, definition, 1) : 0;
    guest::ref<addr>(effect + 0x94) = g->call<addr>(6);
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
void remove_member(AttackGroup* g, AIEntity* e, uint32_t quietly) {
    const uint32_t place = place_of(g, e);
    if (place >= AttackGroup::kMembers) return;
    if (!quietly) {
        Local<Vec> room;
        uint32_t* const context = reinterpret_cast<uint32_t*>(&*room);
        context[0] = guest::to_guest(g);
        context[1] = guest::to_guest(e);
        zge::for_each(g->listeners.get(), {original::kTellLostMember}, context);
    }
    g->members[place] = {};
    --g->count;
    g->changed = 1;
    g->call<void>(20);
    bool finished = true;
    for (int32_t i = 0; i < int32_t(AttackGroup::kSpawners) && finished; ++i)
        if (GroupSpawner* const s = g->places[i].spawner.get(); s && i < int32_t(g->spawners_in_use) && !s->is_finished()) finished = false;
    if (finished && !quietly) g->over = 1;
    if (!g->count && g->over && !quietly) {
        show_end(g);
        zge::for_each(g->listeners.get(), {original::kTellEnd}, g);
    }
    if (g->shares_spawns && !g->over && !quietly) share_spawns(g);
}

// ---- listeners
void add_group_listener(AttackGroup* g, addr object, uint32_t value) {
    auto* const l = guest::ptr<GroupListener>(original::allocate(sizeof(GroupListener)));
    *l = {object, value};
    zge::append(g->listeners.get(), l);
}
void remove_group_listener(AttackGroup* g, addr object) {
    Local<Vec> room;
    uint32_t* const context = reinterpret_cast<uint32_t*>(&*room);
    context[0] = guest::to_guest(g);
    context[1] = object;
    zge::for_each(g->listeners.get(), {original::kIsOtherListener}, context);
    if (!context[2]) return;
    zge::remove(g->listeners.get(), guest::ptr(context[2]));
    zge::operator_delete(guest::ptr(context[2]));
}
int tell_end(GroupListener* l, uint32_t) {
    port::virtual_call<void>(guest::ptr(l->object), 0, l->value);
    return 1;
}
int tell_new_member(GroupListener* l, const uint32_t* context) {
    port::virtual_call<void>(guest::ptr(l->object), 1, context[1], l->value);
    return 1;
}
int tell_lost_member(GroupListener* l, const uint32_t* context) {
    if (l->object) port::virtual_call<void>(guest::ptr(l->object), 2, context[1], l->value);
    return 1;
}
int is_other_listener(GroupListener* l, uint32_t* context) {
    if (context[1] != l->object) return 1;
    context[2] = guest::to_guest(l);
    return 0;
}

// ---- the course
void prepare_next_group(AttackGroup* g) {
    if (!g->next_group || g->next_started || !g->may_start_next || !g->over) return;
    for (auto& p : g->places) {
        if (!p.spawner) continue;
        if (p.spawner->call<int32_t>(53) > g->next_at) return; // asks only the first spawner
        g->next_starts = 1;
        g->time_to_next = zge::number_property(g->properties(), 5, 0xc);
        return;
    }
}
void start_next_group(AttackGroup* g) {
    start_spawners(required_group(g->next_group, 0));
    g->next_starts = 0;
    g->next_started = 1;
}
void update_group(AttackGroup* g, float dt) {
    if (!g->runs) return;
    if (g->countdown_480 > 0) g->countdown_480 = g->countdown_480 - x87(dt);
    g->countdown_484 = g->countdown_484 - x87(dt);
    if (g->next_group && !g->next_started && g->may_start_next) {
        if (g->next_starts) {
            const x87 left = g->time_to_next - x87(dt);
            g->time_to_next = left;
            if (left <= 0) start_next_group(g);
        } else prepare_next_group(g);
    }
    g->fighting = 0;
    for (uint32_t i = 0; i < g->count; ++i)
        if (AIEntity* const m = nth_member(g, i); m && m->tasks->current != 0x12) ++g->fighting;
    if (!g->fighting) g->cleared_488 = 0;
    if (!g->active) return;
    auto* const character = original::cast<AIEntity>(guest::ptr(g->target), original::kCharacterType);
    if (g->has_met_target || !character || !port::virtual_call<int>(guest::ptr(guest::to_guest(character) + 0x28), 5)) return;
    g->call<void>(23);
    g->has_met_target = 1;
}
int group_message(AttackGroup* g, uint32_t name, void* data) {
    switch (name) {
    case 0: g->call<void>(26, *static_cast<float*>(data)); break;
    case name_hash(0, "EXIT"): {
        AIEntity* const e = original::cast<AIEntity>(data, original::kAIEntityType);
        if (!e || place_of(g, e) == AttackGroup::kMembers + 1 || !(e->flags_50c & 1) || e->flags_50c & AIEntity::Fixed) break;
        e->despawn(1);
        --g->alive;
        break;
    }
    case name_hash(0, "RESET"): g->call<void>(38); break;
    case 0x17b87b2: add_spawner(g, static_cast<GroupSpawner*>(data)); break;
    case 0x30ada9b: g->call<void>(37, 0); break;
    case 0x7ce8a9b: g->call<void>(37, 1); break;
    case name_hash(0, "Enable"): g->call<void>(33, 0); break; // both the wrong way round?
    case name_hash(0, "Disable"): g->call<void>(33, 1); break;
    case name_hash(0, "DISABLE_POOLING"): g->shares_spawns = 0; break;
    case 0x77503c7: g->shares_spawns = 1; break;
    case 0x4ee23a5: g->runs = 1; break;
    case 0xc201d45: g->runs = 0; break;
    case name_hash(0, "ReSpawn"): g->call<void>(36); break;
    case name_hash(0, "DESPAWN"): g->call<void>(35); break;
    case 0x7a9162b: mask_members(g, *static_cast<uint32_t*>(data)); break;
    case name_hash(0, "DEACTIVATE"):
        g->call<void>(30, 0);
        stop_spawners(g);
        break;
    case name_hash(0, "Activate"):
        if (data) g->spawners_in_use = *static_cast<uint32_t*>(data);
        g->call<void>(30, 1);
        start_spawners(g);
        break;
    case name_hash(0, "DISABLE_NEXT_GROUP_ACTIVATION"): g->may_start_next = 0; break;
    case 0xfa9b30e: g->may_start_next = 1; break;
    default: return 0;
    }
    return 1;
}
void melee_group_reset(AttackGroup* g, uint32_t, uint32_t) {
    if (!g->active || !g->changed) return;
    port::virtual_call<void>(g, 18);
    g->changed = 0;
}
void mask_members(AttackGroup* g, uint32_t key) {
    const uint32_t mask = mask_of_key(key);
    for (const auto& member : g->members)
        if (AIEntity* const e = member.get()) e->behaviors->mask |= mask;
}
} // namespace xmn::world
