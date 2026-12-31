// An enemy in the physics world: the capsule that walks (a proxy), its phantom, the bodies of its bones and the ragdoll it becomes.
#include "bodies/counts.h"
#include "world/character_proxy.h"
#include "world/ai_task.h"
#include "zge/physics_world.h"
#include "world/aiming.h"
#include "world/definitions.h"
#include "world/entity_life.h"
#include "world/task_runner.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
constexpr uint32_t kMovedByOthers = AIEntity::Fixed | AIEntity::RagdollRuns;
constexpr float kSkin = 0.0399999991f;                     // the capsule stands this much higher than the figure
AIEntity* listening(addr listener, uint32_t offset) { return guest::ptr<AIEntity>(listener - offset); }
constexpr uint32_t kProxyListener = 0x4b0, kPhantomListener = 0x4b4;
bool is_dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
void tell_collision(AIEntity* e, const float* normal, addr other) {
    Local<CollisionEvent> event;
    event->table = original::kCollisionEvent;
    if (normal) event->normal[0] = normal[0], event->normal[1] = normal[1], event->normal[2] = normal[2];
    event->other = {other};
    runner_event(e->tasks.get(), e, &*event);
    event->table = original::kCollisionEvent;
    end_event(reinterpret_cast<Event*>(&*event));
}
void append(void* array, addr body) { static_cast<Array<addr>*>(array)->push_back(body); }
}

// ---- what it hears
void collides_with_ground(addr listener, const void* contact) {
    AIEntity* const e = listening(listener, kProxyListener);
    const auto c = *static_cast<const original::ProxyTouchesBody*>(contact);
    void* const other = zge::entity_behind(guest::ptr<void>(c.body));
    if (other && original::cast<void>(other, original::kCharacterType)) return;
    tell_collision(e, c.normal, guest::to_guest(other));
}
void collides_with_other(addr listener, addr mine, void* other, const void*) {
    AIEntity* const e = listening(listener, kProxyListener);
    if (mine != e->physics_proxy) return;
    const addr proxy = guest::to_guest(zge::dynamic_cast_to(other, original::kProxyType, original::kEntityProxyType));
    const addr entity = proxy ? original::entity_of_proxy(proxy) : 0;
    if (!entity) return;
    AIEntity* const enemy = original::cast<AIEntity>(guest::ptr(entity), original::kAIEntityType);
    if (e->flags_50c & (AIEntity::UnknownVelocity | AIEntity::Unknown400) && enemy) {
        Local<Damage> damage;
        damage->amount = x87(e->call<uint32_t>(82));
        damage->type = 1;
        damage->from = to_ptr(e);
        port::virtual_call<int>(&enemy->damage_interface, 0, &*damage, 0);
        const bool untouched = !(guest::ref<uint32_t>(guest::to_guest(enemy) + 0xac) & 0x200);
        if (enemy->definition->falls_as_ragdoll && untouched && !is_dead(enemy)) enemy->flags_50c |= AIEntity::Ragdoll;
    }
    tell_collision(e, nullptr, entity);
}
void velocity_for_ground(addr listener, addr, const void* contact, Vec* to) {
    const addr body = static_cast<const original::ProxyPushesBody*>(contact)->body;
    if (!body || zge::entity_behind_body(guest::ptr<zge::RigidBody>(body))) return;
    const Vec& v = listening(listener, kProxyListener)->velocity_wanted;
    *to = {v.x, v.y, v.z, 0};
}
void phantom_touches(addr listener, void* contact) {
    AIEntity* const e = listening(listener, kPhantomListener);
    auto* const c = static_cast<original::PhantomTouches*>(contact);
    if (e->flags_50c & AIEntity::IgnoresHeroes) return;
    void* const other = entity_of_place(c->shape_place);
    if (other && !(e->flags_50c & AIEntity::IgnoresHeroes) && original::cast<void>(other, original::kCharacterType)) c->refused = 1;
}

// ---- the ragdoll makes a sound where a bone begins to touch something
namespace {
int number_of(const AIEntity::RagdollListener* l, void* ragdoll, addr body) {
    const int i = original::ragdoll_body_number(ragdoll, body);
    return i >= 0 && i < int(std::size(l->touches)) ? i : -1;
}
}
void ragdoll_touches(AIEntity::RagdollListener* l, const void* contact) {
    bodies::count(bodies::Told::RagdollContact);
    AIEntity* const e = l->entity.get();
    void* const ragdoll = e->ragdoll.get();
    if (!ragdoll) return;
    const auto& c = *static_cast<const original::BodyTouches*>(contact);
    const original::BodyPlace* root = c.first.get();
    while (root->parent) root = root->parent.get();
    const addr body = root->body();
    if (!body) return;
    const int i = number_of(l, ragdoll, body);
    if (i < 0) return;
    if (!l->touches[i]) {
        const addr bone = original::ragdoll_bone_of(ragdoll, body);
        const uint32_t name = original::name_of_bone(original::skeleton_of(e->model()), bone);
        const AIDefinition* const d = e->definition.get();
        for (uint32_t k = 0; k < d->sound_bone_count; ++k) {
            if (name != d->sound_bones[k]) continue;
            if (e->collision_sounds) bodies::count(bodies::Told::ImpactSound), original::play_collision_sound(guest::to_guest(&e->since_collision_sound), e->collision_sounds, c.place, c.speed, c.unknown_18, 0, 1);
            break;
        }
    }
    ++l->touches[i];
}
void ragdoll_leaves(AIEntity::RagdollListener* l, const void* contact) {
    void* const ragdoll = l->entity->ragdoll.get();
    if (!ragdoll) return;
    const addr body = guest::ref<original::BodyPlace>(original::shape_place_of(static_cast<const original::BodyLeaves*>(contact)->body)).body();
    const int i = body ? number_of(l, ragdoll, body) : -1;
    if (i >= 0 && l->touches[i]) --l->touches[i];
}

// ---- place and velocity
void set_body_place(AIEntity* e, const Vec* place) {
    if (e->flags_50c & kMovedByOthers) return;
    const float x = place->x, y = place->y, z = place->z;
    Local<Vec> to;
    *to = {x, float(y - (e->call<x87>(96) + kSkin)), z, 0};
    original::set_place_of_body(e->physics_proxy, &*to);
}
void after_spawn(AIEntity* e) {
    if (e->physics_proxy && !(e->flags_50c & kMovedByOthers)) set_body_place(e, &e->position());
    e->velocity_wanted = {};
    e->flags_50c |= 1;
}
void set_entity_velocity(AIEntity* e, const Vec* v, uint8_t at_once, uint8_t keeps_height) {
    const float falls = e->velocity_wanted.y;
    e->velocity_wanted.x = v->x, e->velocity_wanted.y = v->y, e->velocity_wanted.z = v->z;
    if (at_once) {
        if (!e->physics_proxy) return;
        Local<Vec> to;
        *to = {v->x, v->y, v->z, 0};
        original::set_velocity_of_body(e->physics_proxy, &*to);
    } else if (e->physics_state && is_in_air(e) && e->flags_50c & AIEntity::Gravity && !keeps_height) e->velocity_wanted.y = falls;
}
void set_fixed(AIEntity* e, uint32_t moves) {
    const uint32_t is_fixed = e->flags_50c & AIEntity::Fixed ? 1 : 0;
    if (is_fixed != moves) return;
    const addr world = guest::to_guest(zge::physics_world());
    if (moves) {
        original::add_phantom(world, e->physics_body);
        e->flags_50c &= ~AIEntity::Fixed;
    } else {
        original::remove_phantom(world, e->physics_body);
        e->flags_50c |= AIEntity::Fixed;
    }
}
// Without physics.
void move_by_hand(AIEntity* e, float dt) {
    const Vec here = e->position();
    const Vec& v = e->velocity_wanted;
    const x87 x = dt * x87(v.x), y = dt * x87(v.y);
    const float z = dt * x87(v.z);
    Local<Vec> to;
    to->x = here.x + x, to->y = here.y + y, to->z = z + x87(here.z);
    e->set_position(&*to);
    if (e->physics_proxy) set_body_place(e, &*to);
}

// ---- bodies
void collect_bodies(AIEntity* e, void* array) {
    if (e->physics_body) append(array, original::shape_place_of(e->physics_body));
    if (e->ragdoll) {
        const auto& bodies = guest::ref<Array<addr>>(original::ragdoll_bodies(e->ragdoll.get()));
        for (int32_t i = 0, count = bodies.count; i < count; ++i)
            if (const addr body = bodies.items.get()[i]) append(array, original::shape_place_of(body));
    }
    if (const addr body = original::body_of_figure(e->model())) append(array, original::shape_place_of(body));
    for (int32_t i = 0; i < e->weapon_count; ++i) {
        const WeaponSlot* const w = e->weapons.get()[i].get();
        const uint32_t slot = w->kind == kMelee ? 11 : w->kind == kRanged ? 18 : w->kind == kPhantomMelee ? 10 : 0;
        if (slot) port::virtual_call<void>(guest::ptr(w->component), slot, array);
    }
}
void forget_ignored(addr proxy, addr collidable) {
    original::PhysicsArray& ignored = original::ignored_by_proxy(proxy);
    addr* const all = ignored.items.get();
    for (int32_t i = 0; i < ignored.count; ++i) {
        if (all[i] != collidable) continue;
        all[i] = all[--ignored.count];
        return;
    }
}
void set_ignores_heroes(AIEntity* e, uint8_t on) {
    if (on) e->flags_50c |= AIEntity::IgnoresHeroes;
    else e->flags_50c &= ~AIEntity::IgnoresHeroes;
    const addr hero = original::shape_place_of(guest::ref<addr>(port::virtual_call<addr>(original::player_character(0), 59) + 0x30));
    if (const addr proxy = e->physics_proxy) {
        if (on) forget_ignored(proxy, hero);
        else {
            CharacterProxy::ignore(guest::ptr<CharacterProxy>(proxy), guest::ptr<original::BodyPlace>(hero));
            CharacterProxy::forget(guest::ptr<CharacterProxy>(e->physics_proxy), guest::ptr<original::BodyPlace>(hero));
        }
    }
    port::Temporary<News> news;
    news->kind = News::Collides;
    news->entity = guest::to_guest(e);
    news->collides = on;
    zge::for_each(e->components->array(), {original::kTellComponent}, &*news);
}
// Would it fit there? 0: something is in the way. By its capsule, or roughly by a box.
addr has_place(AIEntity* e, const Vec* place, uint32_t by_shape, void* without) {
    constexpr uint32_t kFilter = 5;
    struct Box { Vec low, high; };
    struct Query { addr shape; int32_t part; addr transform; uint32_t unknown_0c, unknown_10, unknown_14; uint8_t kind; int8_t owner_offset; uint32_t filter; };
    const float radius = e->call<x87>(94);
    const float height = e->call<x87>(95) + radius;
    Local<Box> box;
    box->low = {float(-x87(radius) + place->x), float(-x87(height) + place->y), float(-x87(radius) + place->z), 0};
    box->high = {float(radius + x87(place->x)), float(0 + x87(place->y)), float(radius + x87(place->z)), 0};
    if (!by_shape) return room_in_physics(&*box, kFilter, 0, nullptr, without);
    Local<Matrix> at;
    at->right.x = at->up.y = at->forward.z = 1;
    at->position = {place->x, float(place->y - e->call<x87>(96)), place->z, 0};
    port::Temporary<Query> query;
    *query = {e->definition->body_shape, -1, guest::to_guest(&*at), 0, 0, 0, 0, -0x14, kFilter};
    return room_in_physics(&*box, kFilter, by_shape, &*query, without);
}
} // namespace xmn::world
