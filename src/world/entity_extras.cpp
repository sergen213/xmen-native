#include "world/entity_extras.h"
#include "world/ai_entity.h"
#include "world/ai_task.h"
#include "world/definitions.h"
#include "world/entity.h"
#include "world/health_pools.h"
#include "world/original.h"
#include "zge/animation_player.h"
#include "zge/entity.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kMeleeKind = name_hash(0, "Melee"), kRangedKind = name_hash(0, "Ranged"), kPhantomKind = name_hash(0, "PhantomMelee"),
    kOtherInHand = 0xdf757f5;                              // the fourth kind of weapon, by its number alone
void play_on(addr effect, addr model) {                    // an effect that ends by itself, at a figure
    port::virtual_call<void>(guest::ptr(effect), 19, model);
    guest::ref<uint32_t>(effect + 0x3c) = 0;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
void show_effect(AIEntity* e, uint32_t name) {
    const addr definition = old::find_effect(name);
    if (!definition) return;
    const addr memory = old::ending_effect_memory(0xc0);
    const addr effect = memory ? old::construct_ending_effect(memory, definition, 1) : 0;
    play_on(effect, e->call<addr>(118));
}
void give_delay(AIEntity* e, Task task, PlayTask* t, addr done) {
    t->is_done = done;                                     // the word is a function for these tasks
    add_task(e->tasks.get(), task, t);
    release_task(t);
}
}

int can_block(AIEntity* e, uint32_t attack) {
    ReactionSet* set = reactions_named(&e->definition->reactions, attack);
    ReactionSet* const usual = reactions_named(&e->definition->reactions, name_hash(0, "Default"));
    if (!set) set = usual;
    Reaction* found = reaction_at(set, 0);
    if (e->block_key) {
        found = reaction_against(set, e->block_key);
        if (!found) found = reaction_against(usual, e->block_key);
        if (!found) found = reaction_at(usual, 0);
    }
    if (!found || found->defence_chance == 0) return 0;
    return found->defence == 1;
}
int count_ranged_weapons(AIEntity* e, addr visit, uint32_t context) {
    int count = 0;
    for (int32_t i = 0; i < e->weapon_count; ++i) {
        const WeaponSlot* const w = reinterpret_cast<WeaponSlot*>(e->weapons.get()[i].get());
        if (w->kind != kRangedKind) continue;
        ++count;
        if (!port::Original<int(addr, uint32_t)>::call(visit, port::Convention::Cdecl, w->component, context)) break;
    }
    return count;
}
void switch_hand_weapons(AIEntity* e, uint32_t on, uint32_t name) {
    for (int32_t i = 0; i < e->weapon_count; ++i) {
        const WeaponSlot* const w = reinterpret_cast<WeaponSlot*>(e->weapons.get()[i].get());
        if (w->kind != kMeleeKind && w->kind != kPhantomKind && w->kind != kOtherInHand) continue;
        if (name && name != w->name) continue;
        port::virtual_call<void>(guest::ptr(w->component), 8, uint32_t(uint8_t(on)));
    }
}
void remove_weapons_named(AIEntity* e, uint32_t name) {
    for (int32_t i = 0; i < e->weapon_count; ++i)
        if (name == reinterpret_cast<WeaponSlot*>(e->weapons.get()[i].get())->name) e->call<void>(77, i--);
}
void change_look(AIEntity* e, const void* look) {
    zge::Entity* const itself = reinterpret_cast<zge::Entity*>(e);
    itself->set_model(guest::ptr<zge::ModelInstance>(guest::ref<addr>(guest::to_guest(look) + 0x38)));
    guest::ref<uint32_t>(guest::to_guest(itself->object()) + 0x1c) |= 0x10000;
    if (!e->playing) return;
    if (e->flags_510 & AIEntity::StartsAnew) {
        e->root_place = {};
        e->root_turn = {0, 0, 0, 1};
        if (const Vec* const at = e->call<const Vec*>(13)) e->played_at.x = at->x, e->played_at.y = at->y, e->played_at.z = at->z;
    }
    zge::time_of(guest::ptr<zge::SceneObject>(e->model()), &e->animation_start);
    e->root_time = e->animation_time = e->animation_start;
    e->call<void>(18, e->playing, 0, e->play_flags & 0xffff, 0, 0);
}
void switch_effects(AIEntity* e, uint32_t on, uint32_t off) {
    uint32_t i = 0;
    for (const Director* d = first_director(e->definition.get()); d; d = next_director(e->definition.get()), ++i) {
        const uint32_t group = uint32_t(d->member_of);
        if ((off & group) && (e->effects_on & group)) {
            if (port::virtual_call<uint8_t>(guest::ptr(e->effects[i]), 18)) continue;
            guest::ref<uint32_t>(e->effects[i] + 0x4c) = 0;
            port::virtual_call<void>(guest::ptr(e->effects[i]), 14);
        } else if ((on & group) && !(e->effects_on & group)) {
            if (e->effect_flags[i] & 8) port::virtual_call<void>(guest::ptr(e->effects[i]), 15);
            if (e->effect_flags[i] & 1) guest::ref<uint32_t>(e->effects[i] + 0x4c) = 1;
            port::virtual_call<void>(guest::ptr(e->effects[i]), 3, 0);
            e->effect_flags[i] |= 8;
        }
    }
    e->effects_on = (e->effects_on | on) & ~off;
}
void drop_model(AIEntity* e, uint32_t) {
    reinterpret_cast<zge::Entity*>(e)->set_model(nullptr);
    e->playing = 0;
}
void use_director_named(AIEntity* e, uint32_t name) { e->call<void>(123, director_named(e->definition.get(), name), 0); }
int react_with(AIEntity* e, uint32_t reactions_name) {
    ReactionSet* const found = reactions_named(&e->definition->reactions, reactions_name);
    if (!found) return 0;
    BlockTask* const t = new_task<BlockTask>();
    t->animation = 0;
    t->reactions = to_ptr(found);
    add_task(e->tasks.get(), Task::Unknown1c, t);
    release_task(t);
    return 1;
}
void sentinel_frozen(void* damageable) {
    auto* const e = static_cast<AIEntity*>(zge::dynamic_cast_to(damageable, old::kDamageableType, old::kAIEntityType));
    e->flags_504 |= AIEntity::Stunned;
    HealthPools::set_phase(port::virtual_call<HealthPools*>(damageable, 9), 0, 1);
    HealthPools::protect(reinterpret_cast<HealthPools*>(&e->pools), 0, 0);
    show_effect(e, e->team == 2 ? 0x3c05292 : 0x3c05291);
    give_delay(e, Task::Delay, new_play_task(0, old::sentinel_freeze_seconds(), 1), old::kThaw);
}
void thaw(AIEntity* e) {
    HealthPools::set_phase(port::virtual_call<HealthPools*>(&e->damage_interface, 9), 0, 1);
    HealthPools::protect(reinterpret_cast<HealthPools*>(&e->pools), 1, 0);
    show_effect(e, 0xfc706f7);
    const uint32_t animation = name_hash(e->definition->animation_set, ".breakout");
    if (old::find_animation(animation)) give_delay(e, Task::Evade, new_play_task(animation, 0, 1), old::kEndBreakingOut);
}
void end_breaking_out(AIEntity* e) { e->flags_504 &= ~AIEntity::Stunned; }
} // namespace xmn::world
