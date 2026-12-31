#include "world/sound_play.h"
#include "world/destructible.h"
#include "zge/physics_world.h"
#include "world/original.h"
#include "zge/bodies.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cfloat>

namespace xmn::world {
namespace {
namespace old = original;
constexpr uint32_t kOwner = 1;                             // property of the bodies: they belong to the curtain
void set_tables(Curtain* c) {
    c->table = old::kCurtainTable;
    c->damage_interface = old::kCurtainDamageTable;
}
void switch_sound(Curtain* c, int on) {
    const Vec* const where = voice_place(c, c->voice_bone);
    if (c->sound.sound) old::start_sound(&c->sound, c->sound.sound, on, where, 0, 0, 1, 0, 0, 0, 0, 1, 0);
}
// `filter` 0: the body keeps the one that a new body description has.
addr create_body(zge::ClothPoint* p, uint32_t filter) {
    const float radius = p->radius;
    const addr shape = old::construct_sphere(old::allocate_counted(0x10, 0x24), radius);
    Local<old::BodyInfo> info;
    old::construct_body_info(&*info);
    info->place = {p->place.x, p->place.y, p->place.z, 0};
    info->shape = shape;
    info->unknown_98 = info->unknown_94 = 0;
    if (filter) info->filter = filter;
    info->motion = 2;
    Local<old::MassOfShape> mass;
    old::mass_of_sphere(radius, p->mass, &*mass);
    for (uint32_t i = 0; i < 3; ++i) info->inertia[i] = mass->inertia[i];
    info->middle = mass->middle;
    info->mass = mass->mass;
    return old::construct_body(old::allocate_counted(0xc4, 0x2a), &*info);
}
// Gives a point that moves its body. The object's body, which all of them belong to, is made with the first one; `place_it` puts that one
// where the point is.
void attach_body(Curtain* c, zge::ClothPoint* p, addr body, addr& owner, bool place_it) {
    if (!owner) {
        zge::destroy_body_of(c->entity()->object());
        old::add_user(body);
        const addr memory = old::allocate(0xc0);
        owner = guest::to_guest(guest::ptr<zge::SingleBody>(memory)->create(c->entity()->object(), guest::ptr<zge::RigidBody>(body), guest::ptr<const zge::Matrix>(old::kBodyOwnerPlace)));
        if (place_it) {
            Local<Vec> place;
            *place = {p->place.x, p->place.y, p->place.z, 0};
            old::set_place_of_free_body(body, &*place);
        }
        guest::ptr<zge::SingleBody>(owner)->leads = 0; // the object does not go with its bodies
    } else old::set_body_property(body, kOwner, owner, 0);
    old::mark_property_padding(body);
    old::remove_user(old::shape_of(body));
    old::add_body(zge::physics_world(), body, 1);
    p->body = body;
}
}
Curtain* Curtain::construct(Curtain* c, const char* name, const void* source) {
    construct_anim_object(c, name, source);
    c->sounds = c->sounds_of_damage = 0;
    set_tables(c);
    c->sound_time = -1;
    c->moves = c->was_moved = 0;
    c->has_bodies = 1;
    const addr description = guest::ref<addr>(guest::ref<addr>(guest::to_guest(c->entity()->object()) + 0xc) + 0x54);
    c->figure = to_ptr(zge::create_cloth(c->entity()->get_scene_object(), description));
    if (zge::Cloth* const figure = c->figure.get()) {
        zge::prepare_cloth(figure);
        zge::settle_cloth(figure);
        zge::set_cloth_iterations(figure, 2);
        zge::ClothPoint* p = figure->points.get();
        if (p) c->lowest = p->place.y;
        addr owner = 0;                                    // of all bodies
        for (; p; p = p->next.get()) {
            if (p->fixed == 1) {
                if (p->place.y < c->lowest) c->lowest = p->place.y;
                continue;
            }
            constexpr uint32_t kLayer = 10;
            attach_body(c, p, create_body(p, kLayer), owner, true);
        }
    }
    c->hits = 0;
    c->effect = 0;
    switch_sound(c, 1);
    return c;
}
// A cloth whose bodies were not made with it gets them here; unlike those of the constructor they have no layer and are not put anywhere.
void Curtain::give_bodies(Curtain* c) {
    zge::Cloth* const figure = c->figure.get();
    if (!figure || c->has_bodies) return;
    addr owner = 0;
    for (zge::ClothPoint* p = figure->points.get(); p; p = p->next.get()) {
        if (p->fixed != 1) attach_body(c, p, create_body(p, 0), owner, false);
        else if (p->place.y < c->lowest) c->lowest = p->place.y;
    }
    c->has_bodies = 1;
}
Curtain* Curtain::create(const char* name, const void* source) { return construct(guest::ptr<Curtain>(old::allocate(sizeof(Curtain))), name, source); }
void Curtain::destruct(Curtain* c) {
    set_tables(c);
    if (zge::Cloth* const figure = c->figure.get()) {
        for (zge::ClothPoint* p = figure->points.get(); p; p = p->next.get()) {
            const addr body = p->body;
            if (!body) continue;
            if (const addr world = guest::ref<addr>(body + 8)) {
                port::Temporary<uint32_t> unused;
                old::remove_body(guest::ptr(world), &*unused, body);
            }
            const auto& all = guest::ref<old::BodyProperties>(body + 0x44);
            for (int32_t i = 0; i < all.count; ++i)
                if (all.items.get()[i].key == kOwner) {
                    struct Value { uint32_t words[2]; };
                    port::Temporary<Value> unused;
                    old::take_body_property(body, &*unused, kOwner);
                    break;
                }
            old::remove_user(body);
            p->body = 0;
        }
        zge::destroy_body_of(c->entity()->object());
        zge::destroy_cloth(figure);
        c->figure = {};
    }
    switch_sound(c, 0);
    destruct_anim_object(c);
}
Curtain* Curtain::destroy(Curtain* c, uint32_t with_memory) {
    destruct(c);
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}
namespace {
// The bodies move the points, then the cloth moves the bodies.
void move_points(Curtain* c) {
    constexpr float kMostSpeed = 10;
    float sum = 0;
    int32_t count = 0;
    for (zge::ClothPoint* p = c->figure->points.get(); p; p = p->next.get()) {
        if (!p->body) continue;
        port::virtual_call<void>(old::motion_of(p->body), 8, p->mass);
        const Vec place = old::place_of_motion(p->body);
        const Vec v = old::velocity_of_motion(p->body);
        Vec now = v;
        const float speed = root(v.x * x87(v.x) + v.y * x87(v.y) + v.z * x87(v.z));
        if (speed > kMostSpeed) {
            const x87 part = 1 / root(v.x * x87(v.x) + v.y * x87(v.y) + v.z * x87(v.z));
            now.x = float(v.x * part) * x87(kMostSpeed);
            now.y = float(v.y * part) * x87(kMostSpeed);
            now.z = v.z * part * kMostSpeed;
        }
        p->place.z = place.z;
        sum = speed + x87(sum);
        p->place.x = place.x, p->place.y = place.y;
        p->velocity.z = now.z, p->velocity.x = now.x, p->velocity.y = now.y;
        ++count;
    }
    const float average = sum != 0 ? float(sum / x87(count)) : 0.0f;
    if (c->sounds) xmn::world::play_collision(&c->sound_time, guest::ptr<const world::CollisionSounds>(c->sounds), voice_place(c, c->voice_bone), 0, average, 0);
    zge::simulate_cloth(c->figure.get(), 0.0333333351f, 1, 0);
    for (zge::ClothPoint* p = c->figure->points.get(); p; p = p->next.get()) {
        if (!p->body) continue;
        Local<zge::Vector> target;
        Local<zge::Quaternion> turn;
        *target = {p->place.x, p->place.y, p->place.z, 0};
        turn->w = 1;
        if (const x87 least = c->lowest + x87(p->radius); least > p->place.y) p->place.y = least;
        zge::drive_body(&*turn, guest::ptr<zge::RigidBody>(p->body), &*target, 30, 1, 1, 10, FLT_MAX);
    }
}
}
int Curtain::message(Curtain* c, uint32_t name, void* data) {
    constexpr uint32_t kStep = 0, kIsIt = 0x59c6ea4, kStepToo = 0xdec9205;
    if (name == kIsIt) {
        *static_cast<uint32_t*>(data) = 1;
        return 1;
    }
    if (name != kStep && name != kStepToo) return object_message(c, name, data);
    const float dt = *static_cast<const float*>(data);
    update_own_sound(c, dt);
    if (c->sound_time >= 0) c->sound_time = c->sound_time + x87(dt);
    if (c->effect && port::virtual_call<bool>(guest::ptr(c->effect), 18)) old::release_object(c->effect), c->effect = 0;
    if (!c->moves && c->was_moved == 1) {
        old::let_move(c->model());
        c->was_moved = 0;
        return 1;
    }
    if (!c->figure) return 1;
    if (!c->has_bodies) Curtain::give_bodies(c);
    move_points(c);
    return 1;
}
// Four hits have an effect, unless one is still seen.
int Curtain::hurt(addr inner, const Damage*, HealthPools::Result*) {
    constexpr uint32_t kMostHits = 4;
    constexpr uint32_t kEffects[kMostHits] = {4, 8, 0xc, 0x10}; // properties
    Curtain* const c = guest::ptr<Curtain>(inner - offsetof(Curtain, damage_interface));
    if (c->hits >= kMostHits) return 0;
    if (c->effect) return 1;
    const addr from = c->call<addr>(12);
    if (const addr sounds = c->sounds_of_damage) {
        const auto points = [c](uint32_t slot) { return port::virtual_call<x87>(&c->damage_interface, slot, 0); };
        float part = 1;
        if (points(2) != 0) {
            const float now = points(1);
            part = now / points(2);
        }
        old::play_death_sound(sounds, part, voice_place(c, c->voice_bone), 0);
    }
    const uint32_t name = zge::whole_property(from, 4, kEffects[c->hits]);
    ++c->hits;
    const addr definition = name ? old::find_effect(name) : 0;
    if (!definition) return 1;
    const addr memory = old::effect_memory(0xb0);
    c->effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    if (!c->effect) return 1;
    guest::ref<addr>(c->effect + 0x94) = c->model();
    guest::ref<uint32_t>(c->effect + 0x3c) = 1;
    port::virtual_call<void>(guest::ptr(c->effect), 3, 0);
    return 1;
}
} // namespace xmn::world
