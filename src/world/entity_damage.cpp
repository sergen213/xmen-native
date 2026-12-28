#include "sounds/stream_voices.h"
#include "world/sound_slot.h"
#include "world/setters.h"
#include "world/target.h"
#include "world/anim_object.h"
#include "world/aiming.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/sights.h"
#include "world/task_runner.h"
#include "world/teams.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr int kArmor = 2;                                  // pool
constexpr uint32_t kFrozenDamage = 5;                      // type
struct PushOfDamage { Vec place, force; uint32_t unknown_20[4]; Vec direction; };
struct ImpactPush { uint8_t unknown_00[0x50]; Vec place, direction; };
bool dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }

// The armor takes damage until it is used up; health gets a part of it, and more of what was too much for the armor.
void damage_armor(AIEntity* e, Damage* damage, float percent) {
    const float armor = guest::ref<float>(guest::to_guest(e) + 0x148);
    float rest = 0;
    if (armor < damage->amount) {
        rest = (damage->amount - x87(armor)) * e->definition->serious_factor;
        port::virtual_call<void>(&e->pools, 3, 0, kArmor);
    } else port::virtual_call<void>(&e->pools, 16, damage->amount, kArmor);
    damage->amount = percent * x87(0.00999999978f) * damage->amount + rest;
}
void tell_friend(AIEntity* e, AIEntity* killer) {
    Team* const team = team_of(team_manager(), e);
    AIEntity* const near = team ? nearest_member(team, e) : nullptr;
    if (!near) return;
    const char* const what = team->count < 3 ? ".killedFriend" : ".killedFriendPanic";
    say(near, name_hash(port::virtual_call<uint32_t>(killer, 10), what));
}
// Away from the killer, at least as steep as `up` says, and as strong as the hit.
void push_away(AIEntity* e, AIEntity* killer, float strength, float up, Vec* way) {
    if (killer->name == name_hash(0, "Colossus_0")) strength = strength * x87(130);
    const Vec& there = killer->position();
    const Vec& here = e->position();
    way->x = here.x - x87(there.x), way->y = here.y - x87(there.y), way->z = here.z - x87(there.z);
    if (is_nowhere(*way)) return;
    normalize(*way, root(squared_zyx(way->x, way->y, way->z)));
    const x87 xx = way->x * x87(way->x), zz = way->z * x87(way->z);
    const x87 flat = root(absolute(float(xx + zz))) * up;
    if (flat > -way->y) way->y = -flat;
    const x87 length = root(way->y * x87(way->y) + xx + zz);
    x87 z;
    if (length > 0) {
        const x87 part = 1 / length;
        way->x = way->x * part;
        way->y = way->y * part;
        z = way->z * part;
    } else {
        normalize(*way, length);
        z = way->z;
    }
    way->x = way->x * x87(strength);
    way->y = way->y * x87(strength);
    way->z = z * strength;
}
void fall_as_ragdoll(AIEntity* e, const Damage* damage) {
    const Impact* const impact = damage->impact.get();
    const bool heavy = impact && (impact->attack_name == name_hash(0, "wolverine.attack.heavy2") || impact->attack_name == name_hash(0, "wolverine.attack.jab4"));
    const auto force = original::ragdoll_force(heavy);
    e->ragdoll_change = 0;
    Local<Vec> way;
    addr bone;
    if (damage->push) {
        const auto& push = guest::ref<PushOfDamage>(damage->push);
        bone = bone_at_height(e, &push.place);
        way->x = push.force.x, way->y = push.force.y, way->z = push.force.z;
    } else {
        const auto& push = guest::ref<ImpactPush>(damage->impact.value);
        bone = bone_at_height(e, &push.place);
        const x87 strength = -(force.push * x87(damage->amount));
        way->x = strength * push.direction.x, way->y = strength * push.direction.y, way->z = strength * push.direction.z;
    }
    if (!bone) return;
    const float strength = root(x87(way->x) * way->x + x87(way->z) * way->z + x87(way->y) * way->y);
    if (AIEntity* const killer = damage->from.get()) {
        push_away(e, killer, strength, force.up, &*way);
        port::garbage(&way->w, 4);                         // never set
    }
    Ptr<ImpulseTask> task = to_ptr(new_task<ImpulseTask>());
    task->bone = bone;
    task->impulse = *way;
    add_task(e->tasks.get(), Task::Unknown29, task.get());
    release(task);
}
}
void show_ice(AIEntity* e, const Damage* damage) {
    if (!e->frozen_effect) {
        port::Temporary<addr> effect;
        original::frozen_effect(e->definition->effects, e->frozen_definition, e->model(), &*effect, 0);
        original::hold_effect(&e->frozen_effect, *effect);
        if (!e->frozen_effect) return;
    }
    if (!damage->push) return;
    const auto& push = guest::ref<PushOfDamage>(damage->push);
    Local<Vec> direction, middle;
    Local<Matrix> at;
    *direction = {-push.direction.x, -push.direction.y, -push.direction.z, 0};
    basis_with_up(&*at, &*direction);
    if (!e->definition->freezes_at_origin) {
        original::middle_of(e, &*middle);
        at->position.x = push.place.x - x87(middle->x);
        at->position.y = push.place.y - x87(middle->y);
        at->position.z = push.place.z - x87(middle->z);
    }
    set_effect_matrix(e->frozen_effect, &*at);
    e->frozen_time = 0;
}
int damage_entity(addr self, Damage* damage, uint32_t result) {
    AIEntity* const e = guest::ptr<AIEntity>(self - offsetof(AIEntity, damage_interface));
    const AIDefinition* const d = e->definition.get();
    const Impact* const impact = damage->impact.get();
    // A protected one is only hurt while it defends itself, by an attack that breaks through.
    if (!(e->flags_504 & (AIEntity::Untouchable | AIEntity::MayMove20)) && (!e->blocking || !impact || !impact->breaks_blocks)) return 0;
    if (dead(e)) return 0;
    if (++e->hits <= d->hits_to_counter) e->time_of_hit = original::milliseconds();
    ReactionSet* set = nullptr;
    float percent = 100;
    if (impact) {
        set = find_reactions(e, impact->attack_name);
        if (!set) set = find_reactions(e, impact->hit_name);
        if (set) {
            damage->amount = std::bit_cast<float>(set->damage_factor) * x87(damage->amount);
            percent = std::bit_cast<float>(reaction_at(set, 0)->serious_damage_percent);
        }
    }
    if (e->vulnerable == 2) damage->amount = d->vulnerable_factor * x87(damage->amount);
    const bool untouchable = e->flags_504 & AIEntity::Untouchable;
    if (HealthPools::is_used(health_pools(e), kArmor) && !untouchable) damage_armor(e, damage, percent);
    int hurt = 0;
    if (e->flags_504 & AIEntity::Untouchable) port::virtual_call<void>(&e->pools, 11, damage);
    else {
        const port::Deeper inner(port::AlignedFrame(32, 0xa0).depth(8));
        hurt = Target::hurt(self, static_cast<const Damage*>(damage), guest::ptr<HealthPools::Result>(result));
    }
    e->call<void>(91, set, damage, (e->flags_504 & AIEntity::Untouchable ? 1 : 0) | hurt);
    if (hurt && damage->type == kFrozenDamage && e->frozen_definition && guest::ref<addr>(e->frozen_definition + 0x10)) show_ice(e, damage);
    if (!dead(e)) return hurt;

    if (e->speech) xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(e->speech.value));
    if (!set) set = find_reactions(e, name_hash(0, "Default"));
    const Reaction* reaction = reaction_at(set, 0);
    if (!reaction->death_animation) reaction = reaction_at(find_reactions(e, name_hash(0, "Default")), 0);
    e->death_animation = guest::to_guest(e->animation(reaction->death_animation.get()));
    if (damage->from) tell_friend(e, damage->from.get());
    if (!d->has_ragdoll || (!damage->push && !damage->impact)) add_task(e->tasks.get(), Task::FlownToEnd, nullptr);
    else fall_as_ragdoll(e, damage);
    return hurt;
}
addr bone_at_height(AIEntity* e, const Vec* place) {
    const float height = place->y - x87(original::place_of_body(e->physics_proxy)->y);
    const float middle = e->call<x87>(95);
    const float part = absolute(height / (e->call<x87>(94) + middle));
    const addr skeleton = original::skeleton_of(e->model());
    const uint32_t name = part < 0.25f ? name_hash(0, "Spine1") : part < 0.5f ? name_hash(0, "Spine2") : part < 0.75f ? name_hash(0, "Spine3") : name_hash(0, "HEAD");
    return original::find_bone(skeleton, name);
}
int react_to_damage(AIEntity* e, ReactionSet* set, const Damage* damage, uint32_t shown) {
    int reacts = 0;
    if (set && !shown) return 0;
    if (set && !dead(e) && e->hits < uint32_t(e->definition->most_hits) && !(e->flags_504 & AIEntity::ReactsNoMore)) {
        const bool can_defend = e->vulnerable == 1 || e->flags_504 & AIEntity::Counters || e->definition->hits_to_counter <= e->hits;
        if (can_defend && !(e->flags_504 & AIEntity::AlwaysReacts)) {
            const float seconds = e->call<x87>(112);
            e->tasks->slow_down(seconds);
            e->flags_510 |= AIEntity::SlowMotion;
        } else {
            Ptr<BlockTask> task = to_ptr(new_task<BlockTask>());
            task->animation = 0;
            task->reactions = to_ptr(set);
            add_task(e->tasks.get(), Task::Unknown1c, task.get());
            release(task);
            reacts = 1;
        }
    }
    if (!shown || !e->death_sound) return reacts;
    if (const uint8_t* const speech = e->speech.get()) {
        const uint16_t slot = guest::ref<uint16_t>(e->speech.value);
        if (slot != 0xffff && speech[2] == 5 && xmn::sounds::stream_sounds(slot)) return reacts; // does not interrupt itself
    }
    float part = 1;
    if (port::virtual_call<x87>(&e->damage_interface, 2, 0) != 0) part = damage->amount / port::virtual_call<x87>(&e->damage_interface, 2, 0);
    original::play_death_sound(e->death_sound, part, world::voice_place(e, e->voice_bone), 0);
    return reacts;
}
} // namespace xmn::world
