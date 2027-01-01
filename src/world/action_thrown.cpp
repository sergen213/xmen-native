// The tasks of an enemy that was thrown or knocked down: flying through the air, and getting up again.
#include "world/actions.h"
#include "world/ai_task.h"
#include "world/aiming.h"
#include "world/definitions.h"
#include "world/entity.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/physics_original.h"
#include "zge/components.h"
#include "zge/physics_original.h"
#include "zge/physics_world.h"
#include "zge/runtime_types.h"

#include <bit>
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kHit = name_hash(0, "Collision"), kStandUp = 0x7a37505; // events
// What a task hears from: the parts of the entity, itself one of them.
struct Parts {
    uint8_t unknown_00[0x0c];
    zge::List list;                                        // of ComponentLink
    uint8_t unknown_18[0x28 - 0x18];
    Ptr<uint8_t> entity;                                   // as the base type of all things
};
struct FlightHit : Event { uint8_t unknown_08[8]; float point[3]; }; // unknown_4: set when it was taken
AIEntity* entity_of_parts(Parts* parts) { return original::cast<AIEntity>(parts->entity.get(), original::kAIEntityType); }
uint32_t health_flags(AIEntity* entity) { return health_pools(entity)->pools[0].flags; }
// An animation by its name, and how long it takes.
void start_flight(FlyThroughAirAction* self, AIEntity* entity, void* animation) {
    self->time = original::animation_length(animation);
    entity->call<void>(18, animation, 0.0f, 1, 0, 0);
}
}

// ---- FlyThroughAir
void knock_over_others(AIEntity* entity) {
    struct Pair { addr first, second; };
    struct Box { Vec low, high; };
    const float size = original::thrown_width();
    Local<Box> box;
    Local<Array<Pair>> near;
    const Vec here = entity->position();
    box->low = {float(-x87(size)) + here.x, float(x87(size) * -2.0f) + here.y, float(-x87(size)) + here.z, 0};
    box->high = {size + here.x, 0.0f + here.y, size + here.z, 0};
    near->room = kForeignMemory;
    original::find_in_box(guest::to_guest(zge::physics_world()), &*box, &*near);
    const uint32_t count = near->count;
    for (uint32_t i = 0; i < count; ++i) {
        const addr object = zge::owner_of_collidable(near->items.get()[i].second);
        void* const other = object ? entity_of_place(object) : nullptr;
        if (!other) continue;
        if (original::cast<void>(other, original::kCharacterType) || original::cast<AIEntity>(other, original::kAIEntityType)) continue;
        void* const victim = original::cast<void>(other, original::kDamageableType);
        if (!victim) continue;
        const float amount = float(entity->call<uint32_t>(82));
        Local<Damage> damage;
        std::memset(static_cast<void*>(&*damage), 0, sizeof(Damage));
        damage->amount = amount;
        damage->type = 8;
        damage->from = to_ptr(entity);
        port::virtual_call<void>(victim, 0, &*damage, 0);
    }
    if (!(near->room & kForeignMemory)) original::release_physics(near->items.value, (near->room & 0x3fffffff) * sizeof(Pair));
}
// The task goes before it ran.
void FlyThroughAirAction::dropped(FlyThroughAirAction*, void* parts) {
    AIEntity* const entity = entity_of_parts(static_cast<Parts*>(parts));
    entity->flags_50c &= ~uint32_t(AIEntity::Unknown400);
    set_ignores_heroes(entity, 1);
    entity->flags_50c |= AIEntity::Unknown200;
}
// The enemy hit something while this task waited.
int FlyThroughAirAction::heard(FlyThroughAirAction* self, void* parts_, Event* e) {
    Parts* const parts = static_cast<Parts*>(parts_);
    AIEntity* const entity = entity_of_parts(parts);
    if (e->name() != kHit || !(entity->flags_50c & AIEntity::Thrown) || !(self->delay <= 0)) return 0;
    const bool dying = health_flags(entity) & HealthPools::Pool::Unknown200;
    bool has_ragdoll = false;
    if (dying)
        for (zge::Link* l = parts->list.first.get(); l && !has_ragdoll; l = l->next.get())
            has_ragdoll = zge::dynamic_cast_to(static_cast<zge::ComponentLink*>(l)->component.get(), original::kComponentType, original::kRagdollDeathType) != nullptr;
    if (!has_ragdoll) {
        knock_over_others(entity);
        const FlightHit* const hit = static_cast<FlightHit*>(e);
        entity->cleared_6b0.x = hit->point[0], entity->cleared_6b0.y = hit->point[1], entity->cleared_6b0.z = hit->point[2];
        entity->call<void>(101, e);
        if (health_flags(entity) & HealthPools::Pool::Unknown200) {
            Action* const death = original::new_ragdoll_death();
            auto* const link = static_cast<zge::ComponentLink*>(original::take_link(original::link_pool()));
            std::memset(static_cast<void*>(link), 0, 0x10);
            link->component = to_ptr(reinterpret_cast<zge::Component*>(death));
            zge::push_back(&parts->list, link);
            death->call<void>(3, parts);
        } else if (self->touches) entity->flags_50c |= AIEntity::Ragdoll;
    }
    e->unknown_4 = 1;
    return 1;
}
int FlyThroughAirAction::start(FlyThroughAirAction* self, AIEntity* entity, ThrownTask* data) {
    const bool keeps = original::ragdoll_keeps_velocity(), falls = keeps && data->touches;
    self->animation = name_hash(entity->definition->animation_set, guest::ptr<const char>(data->behaviour));
    self->velocity.x = data->velocity.x, self->velocity.y = data->velocity.y, self->velocity.z = data->velocity.z;
    self->touches = keeps ? 0 : data->touches;
    if (!falls) self->kind = data->unknown_14;
    else {
        entity->ragdoll_push.x = self->velocity.x, entity->ragdoll_push.y = self->velocity.y, entity->ragdoll_push.z = self->velocity.z;
        entity->flags_50c |= AIEntity::Ragdoll;
        self->extra = std::bit_cast<float>(data->unknown_40);
    }
    self->started = 0;
    entity->flags_50c |= AIEntity::Unknown400;
    set_ignores_heroes(entity, 0);
    entity->flags_50c &= ~(uint32_t(AIEntity::Unknown200) | AIEntity::TurnsToWanted | AIEntity::Moves);
    entity->call<void>(99, &data->from);
    entity->flags_50c |= AIEntity::Thrown;
    const x87 left = entity->call<x87>(89);
    self->left = float(left);
    if (left > 0) self->timed = 1;
    if (!self->started && !falls) {                        // the ragdoll flies by itself
        if (!self->animation) self->animation = name_hash(entity->definition->animation_set, ".flying.flail");
        start_flight(self, entity, original::find_animation(self->animation));
        original::nudge_model(entity->model());
        self->started = 1;
        entity->set_velocity(&self->velocity, 0, 1);
        self->delay = 0;
    }
    return 1;
}
int FlyThroughAirAction::update(FlyThroughAirAction* self, AIEntity* entity, float dt) {
    if (self->timed && !self->ended) {
        if (self->left < 0) {                              // it was in the air too long
            Local<Damage> damage;
            std::memset(static_cast<void*>(&*damage), 0, sizeof(Damage));
            damage->amount = float(x87(original::thrown_damage()) + x87(self->extra));
            damage->type = 10;
            port::virtual_call<void>(&entity->damage_interface, 0, &*damage, 0);
            self->ended = 1;
            return 1;
        }
        self->left = self->left - x87(dt);
    }
    if (!self->started && !(original::ragdoll_keeps_velocity() && (entity->flags_50c & AIEntity::RagdollRuns))) {
        if (!self->animation) self->animation = name_hash(entity->definition->animation_set, ".flying.flail");
        void* animation = original::find_animation(self->animation);
        if (!animation)
            if (Reaction* const reaction = reaction_at(find_reactions(entity, name_hash(0, "Knockdown")), 0); reaction && reaction->animation)
                animation = entity->call<void*>(110, reaction->animation.get());
        start_flight(self, entity, animation);
        entity->set_velocity(&self->velocity, 0, 1);
        self->started = 1;
        self->delay = 0;
        return 0;
    }
    if (self->delay > 0) self->delay = self->delay - x87(dt);
    return 0;
}
int FlyThroughAirAction::event(FlyThroughAirAction* self, AIEntity* entity, Event* e) {
    if (e->name() != kHit || !(entity->flags_50c & AIEntity::Thrown) || !(self->delay <= 0)) return 0;
    if (entity->tasks->current == uint32_t(Task::Unknown29)) return 1;
    knock_over_others(entity);
    FlightHit* const hit = static_cast<FlightHit*>(e);
    entity->cleared_6b0.x = hit->point[0], entity->cleared_6b0.y = hit->point[1], entity->cleared_6b0.z = hit->point[2];
    entity->call<void>(101, e);
    if (health_flags(entity) & HealthPools::Pool::Unknown200) add_task(entity->tasks.get(), Task::Unknown29, nullptr);
    else if (self->touches) entity->flags_50c |= AIEntity::Ragdoll;
    e->unknown_4 = 1;
    return 1;
}

// ---- GetUp
int GetUpAction::start(GetUpAction* self, AIEntity*, TaskData*) {
    self->started = 0;
    return 1;
}
int GetUpAction::update(GetUpAction* self, AIEntity* entity, float dt) {
    if (!self->started) {
        const uint32_t name = entity->thrown_animations[1] ? entity->thrown_animations[1] : name_hash(entity->definition->animation_set, ".getup");
        void* const animation = original::find_animation(name);
        entity->play(animation, 0.1f, 0x10);
        self->started = 1;
        self->time = original::animation_length(animation);
        return 0;
    }
    const x87 left = self->time - x87(dt);
    self->time = float(left);
    return left <= 0;
}
int GetUpAction::heard(GetUpAction* self, void*, Event* e) {
    if (e->name() != kStandUp || !self->waits) return 0;
    self->waits = 0;
    return 1;
}
int GetUpAction::event(GetUpAction*, AIEntity*, Event*) { return 0; }
}
