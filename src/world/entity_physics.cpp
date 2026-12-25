// An enemy in the physics world: the capsule that walks (a proxy), its phantom, the bodies of its bones and the ragdoll it becomes.
#include "world/definitions.h"
#include "world/entity_life.h"
#include "world/task_runner.h"

namespace xmn::world {
using zge::name_hash;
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
    original::destruct_event(&*event);
}
void append(void* array, addr body) { static_cast<Array<addr>*>(array)->push_back(body); }
}

// ---- what it hears
void collides_with_ground(addr listener, const void* contact) {
    struct Contact { uint32_t unknown_00[4]; float normal[3]; uint32_t unknown_1c[3]; addr body; };
    static_assert(offsetof(Contact, body) == 0x28);
    AIEntity* const e = listening(listener, kProxyListener);
    const Contact c = *static_cast<const Contact*>(contact);
    void* const other = original::entity_of_ground(c.body);
    if (other && original::cast<void>(other, original::kCharacterType)) return;
    tell_collision(e, c.normal, guest::to_guest(other));
}
void collides_with_other(addr listener, addr mine, void* other, const void*) {
    AIEntity* const e = listening(listener, kProxyListener);
    if (mine != e->physics_proxy) return;
    const addr proxy = guest::to_guest(original::dynamic_cast_to(other, 0, original::kProxyType, original::kEntityProxyType, 0));
    const addr entity = proxy ? guest::ref<addr>(proxy + 0xb0) : 0;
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
    const addr body = guest::ref<addr>(guest::to_guest(contact) + 0x30);
    if (!body || original::ignores_ground(body)) return;
    const Vec& v = listening(listener, kProxyListener)->velocity_wanted;
    *to = {v.x, v.y, v.z, 0};
}
void phantom_touches(addr listener, void* contact) {
    struct Contact { uint32_t unknown_00; addr body; uint32_t refused; };
    AIEntity* const e = listening(listener, kPhantomListener);
    auto* const c = static_cast<Contact*>(contact);
    if (e->flags_50c & AIEntity::IgnoresHeroes) return;
    void* const other = original::entity_of_body(c->body);
    if (other && !(e->flags_50c & AIEntity::IgnoresHeroes) && original::cast<void>(other, original::kCharacterType)) c->refused = 1;
}

// ---- the ragdoll makes a sound where a bone begins to touch something
namespace {
struct Collidable { uint32_t unknown_00[3]; Ptr<Collidable> parent; int32_t owner_offset; uint32_t unknown_14; uint8_t kind; };
static_assert(offsetof(Collidable, kind) == 0x18);
int number_of(const AIEntity::RagdollListener* l, void* ragdoll, addr body) {
    const int i = original::ragdoll_body_number(ragdoll, body);
    return i >= 0 && i < int(std::size(l->touches)) ? i : -1;
}
}
void ragdoll_touches(AIEntity::RagdollListener* l, const void* contact) {
    struct Contact { Ptr<Collidable> first; uint32_t place, unknown_08[2], speed, unknown_14, unknown_18; };
    AIEntity* const e = l->entity.get();
    void* const ragdoll = e->ragdoll.get();
    if (!ragdoll) return;
    const auto& c = *static_cast<const Contact*>(contact);
    const Collidable* root = c.first.get();
    while (root->parent) root = root->parent.get();
    if (root->kind != 1) return;
    const addr body = guest::to_guest(root) + root->owner_offset;
    if (!body) return;
    const int i = number_of(l, ragdoll, body);
    if (i < 0) return;
    if (!l->touches[i]) {
        const addr bone = original::ragdoll_bone_of(ragdoll, body);
        const uint32_t name = original::name_of_bone(original::skeleton_of(e->model()), bone);
        const AIDefinition* const d = e->definition.get();
        for (uint32_t k = 0; k < d->sound_bone_count; ++k) {
            if (name != d->sound_bones[k]) continue;
            if (e->unknown_4c8) original::play_collision_sound(guest::to_guest(&e->unknown_4c4), e->unknown_4c8, c.place, c.speed, c.unknown_18, 0, 1);
            break;
        }
    }
    ++l->touches[i];
}
void ragdoll_leaves(AIEntity::RagdollListener* l, const void* contact) {
    void* const ragdoll = l->entity->ragdoll.get();
    if (!ragdoll) return;
    const addr pair = guest::ref<addr>(guest::to_guest(contact) + 8);
    const auto& mine = guest::ref<Collidable>(original::shape_place_of(pair));
    if (mine.kind != 1) return;
    const addr body = guest::to_guest(&mine) + mine.owner_offset;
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
    const addr world = guest::to_guest(original::physics_world());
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
    auto& ignored = guest::ref<Array<addr>>(proxy + 0xd0);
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
            original::ignore_body(proxy, hero);
            original::leave_body(e->physics_proxy, hero);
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
    if (!by_shape) return original::room_in_physics(&*box, kFilter, 0, nullptr, without);
    Local<Matrix> at;
    at->right.x = at->up.y = at->forward.z = 1;
    at->position = {place->x, float(place->y - e->call<x87>(96)), place->z, 0};
    port::Temporary<Query> query;
    *query = {e->definition->body_shape, -1, guest::to_guest(&*at), 0, 0, 0, 0, -0x14, kFilter};
    return original::room_in_physics(&*box, kFilter, by_shape, &*query, without);
}
} // namespace xmn::world
