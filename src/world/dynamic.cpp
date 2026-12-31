#include "bodies/counts.h"
#include "world/destructible.h"
#include "zge/physics_world.h"
#include "world/original.h"
#include "zge/frame.h"
#include "zge/original.h"
#include "zge/scene.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
addr body_of(Dynamic* d) { return guest::to_guest(zge::brain_of(d->entity())); }
addr object_of(Dynamic* d) { return guest::to_guest(d->entity()->object()); }
void enter_world(Dynamic* d, addr body) {
    old::add_body(zge::physics_world(), body, 1);
    d->state |= Dynamic::InWorld;
}
}
Dynamic* Dynamic::construct(Dynamic* d, const char* name, const void* source) {
    construct_anim_object(d, name, source);
    d->sound_time = -1;
    d->sounds = 0;
    d->table = old::kDynamicTable;
    d->touches = 0;
    d->state = (d->state & ~(WorldChanges | WantsReset)) | WantsWorld;
    d->resets_with_hero = 1;
    const addr from = guest::to_guest(d->entity()->unknown_12());
    guest::ref<uint32_t>(object_of(d) + 0x1c) |= 0x10000;
    const addr body = body_of(d);
    old::most_turn_of_motion(body) = std::bit_cast<float>(0x41278d36u); // 600 degrees
    old::unknown_cc_of_motion(body) = 0.330000013f;
    if (const int kind = old::kind_of_motion(body); kind != 7 && kind != old::kKeyframed) make_inertia_even(body, 4);
    if (const Vec* const place = d->call<const Vec*>(Place)) d->first_place.x = place->x, d->first_place.y = place->y, d->first_place.z = place->z;
    d->entity()->turn(reinterpret_cast<zge::Quaternion*>(&d->first_turn));
    BodyListener* const listener = guest::ptr<BodyListener>(old::allocate(sizeof(BodyListener)));
    *listener = {old::kBodyListenerTable, old::kBodyListenerInnerTable, to_ptr(d)};
    const addr same_body = body_of(d);
    old::add_contact_listener(same_body, listener);
    old::add_end_listener(same_body, &listener->inner_table);
    d->resets_with_hero = zge::has_property(from, 1, 0xa) ? 1 : 0;
    if (old::is_in_world(body)) d->state |= InWorld;
    else d->state &= ~InWorld;
    return d;
}
Dynamic* Dynamic::create(const char* name, const void* source) { return construct(guest::ptr<Dynamic>(old::allocate(sizeof(Dynamic))), name, source); }
void Dynamic::destruct(Dynamic* d) {
    d->table = old::kDynamicTable;
    zge::destroy_body_of(d->entity()->object());
    destruct_anim_object(d);
}
Dynamic* Dynamic::destroy(Dynamic* d, uint32_t with_memory) {
    destruct(d);
    if (with_memory & 1) zge::operator_delete(d);
    return d;
}
int Dynamic::is_in_world(const Dynamic* d) { return d->state >> 3 & 1; }
void Dynamic::set_in_world(Dynamic* d, uint32_t on) {
    const addr body = body_of(d);
    if (!body) return;
    if (on) {
        if (!(d->state & InWorld)) enter_world(d, body);
    } else if (const addr world = guest::ref<addr>(body + 8)) {
        port::Temporary<uint32_t> unused;
        old::remove_body(guest::ptr(world), &*unused, body);
        d->state &= ~InWorld;
    }
}
const char* Dynamic::kind_name(Dynamic* d) {
    constexpr uint32_t kRoom = 0x7f;
    const addr object = object_of(d);
    const char* text = nullptr;
    if (object) text = guest::ptr<const char>(guest::ref<addr>(object + 0xc) + 0x34);
    else if (d->call<int>(0)) {
        text = old::name_of_figure(d->model());
        if (text && !*text) text = nullptr;
    }
    char* const name = old::name_of_kind();
    if (!text) {                                           // neither an object nor a figure: the original reads through address 0
        *name = 0;
        return name;
    }
    if (const char* const line = std::strchr(text, '_'); line && line[1]) text = line + 1;
    std::strncpy(name, text, kRoom);
    name[kRoom] = 0;
    for (uint32_t end = uint32_t(std::strlen(name)); end > 1 && name[end - 1] >= '0' && name[end - 1] <= '9'; --end) name[end - 1] = 0;
    return name;
}
void Dynamic::reset(Dynamic* d) {
    d->call<int>(2, &d->first_place);
    d->call<int>(4, &d->first_turn);
    old::update_scene_figure(d->model());
    if (const addr owner = old::owner_of_bodies(object_of(d))) old::follow_figure(owner);
    if (old::is_in_world(body_of(d))) d->state |= InWorld;
    else d->state &= ~InWorld;
    if (d->state & InWorld) return;
    if (const addr body = body_of(d)) enter_world(d, body);
}
// It falls or flies against something: that is hurt when it is fast enough.
void Dynamic::hit_by(Dynamic* d, float strength, void* who) {
    constexpr uint32_t kOfThing = 8;                       // damage type
    if (!who) return;
    void* const victim = old::cast<void>(who, old::kDamageableType);
    if (!victim) return;
    if (strength < 0) strength = -strength;
    const addr from = d->call<addr>(12);
    const float least = zge::number_property(from, 5, 0xc);
    if (strength < least) return;
    port::Temporary<Damage> damage;
    damage->type = kOfThing;
    damage->from = {guest::to_guest(d)};
    damage->amount = zge::number_property(from, 5, 0x10);
    if (!(damage->amount > 0)) return;
    const Vec& v = old::velocity_of_motion(body_of(d));
    if (least * x87(least) > squared_zyx(v.x, v.y, v.z)) return;
    bodies::count_damage();
    port::virtual_call<void>(victim, 0, &*damage, 0);
}
x87 Dynamic::most_push(Dynamic* d) { return zge::number_property(d->call<addr>(12), 5, 8); }
void Dynamic::collided(Dynamic* d, const BodyTouch* touch) {
    const bodies::InContact in_contact;
    if (d->sounds) {
        bool is_heard = !d->touches;                       // the first touch, or a fast one
        if (!is_heard) {
            const addr place = old::shape_place_of(touch->other);
            if (old::is_body(place))
                if (const addr other = old::owner_of(place)) {
                    const Vec& v = old::velocity_of_motion(other);
                    is_heard = about_length(about_length(v.x, v.y), v.z) > 1;
                }
        }
        if (is_heard) bodies::count(bodies::Told::ImpactSound), old::play_collision_sound(guest::to_guest(&d->sound_time), d->sounds, touch->second, touch->surface, std::bit_cast<uint32_t>(touch->strength), 0, 1);
    }
    const addr object = old::material_owner(old::outer_place(touch->second));
    d->call<void>(HitBy, touch->strength, object ? static_cast<void*>(zge::owner(guest::ptr<zge::GraphicObject>(object))) : nullptr);
    ++d->touches;
}
void Dynamic::parted(Dynamic* d, uint32_t) { if (d->touches) --d->touches; }
void Dynamic::step(Dynamic* d, float dt) {
    if (d->state & WorldChanges) {
        d->call<void>(SetInWorld, d->state & WantsWorld);
        d->state &= ~WorldChanges;
    }
    if (d->state & WantsReset) {
        d->call<void>(Reset);
        d->state &= ~WantsReset;
    }
    if (d->sound_time >= 0) d->sound_time = dt + x87(d->sound_time);
    update_own_sound(d, dt);
}
int Dynamic::message(Dynamic* d, uint32_t name, void* data) {
    constexpr uint32_t kStep = 0, kStaysWithHero = 0x17b87a4, kHit = 0x17b87a5, kAsk = 0x17b87bc, kHeroDied = 0x7282044;
    struct Hit { float strength; addr who; };
    switch (name) {
    case kStep: d->call<void>(Step, *static_cast<const float*>(data)); return 1;
    case name_hash(0, "RESET"): d->state |= WantsReset; return 1;
    case kStaysWithHero: d->resets_with_hero = 0; return 1;
    case kHit: {
        const Hit hit = *static_cast<const Hit*>(data);
        if (d->state & InWorld) d->call<void>(HitBy, hit.strength, hit.who);
        return 1;
    }
    case kAsk:
        if (data) *static_cast<uint32_t*>(data) = 1;
        return 1;
    case name_hash(0, "setresetdata"):
        old::middle_of(d, &d->first_place);
        d->call<int>(15, &d->first_turn);
        return 1;
    case name_hash(0, "ENABLE_AUTO_RESET"): d->resets_with_hero = 1; return 1;
    case kHeroDied:
        if (d->resets_with_hero) d->call<void>(Reset);
        return 1;
    case name_hash(0, "DEACTIVATE"): d->state = (d->state & ~WantsWorld) | WorldChanges; return 1;
    case name_hash(0, "Activate"): d->state |= WantsWorld | WorldChanges; return 1;
    case name_hash(0, "ActivateSound"): {
        const Vec* const where = voice_place(d, d->voice_bone);
        if (d->sound.sound) old::start_sound(&d->sound, d->sound.sound, 1, where, 0, 0, 1, 0, 0, 0, 0, 1, 0);
        return 1;
    }
    case name_hash(0, "DeactivateSound"): start_own_sound(&d->sound, 0, voice_place(d, d->voice_bone), nullptr, 0, 1, 0, 1); return 1;
    default: return object_message(d, name, data);
    }
}

// ---- its body
void BodyListener::touched(BodyListener* l, uint32_t touch) {
    bodies::count(bodies::Told::BodyContact);
    l->owner->call<void>(Dynamic::Collided, touch);
}
void BodyListener::parted(BodyListener* l, uint32_t touch) { l->owner->call<void>(Dynamic::Parted, touch); }
void BodyListener::body_gone(addr inner, addr body) {
    BodyListener* const l = guest::ptr<BodyListener>(inner - offsetof(BodyListener, inner_table));
    old::remove_contact_listener(body, l);
    port::virtual_call<void>(l, 4, 1);
}
BodyListener* BodyListener::destroy(BodyListener* l, uint32_t with_memory) {
    l->inner_table = old::kNoBodyListenerInnerTable;
    l->table = old::kNoBodyListenerTable;
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
void make_inertia_even(addr body, float most) {
    struct Inertia { Vec rows[3]; };
    Local<Inertia> inertia;
    port::virtual_call<void>(old::motion_of(body), 14, &*inertia);
    float &x = inertia->rows[0].x, &y = inertia->rows[1].y, &z = inertia->rows[2].z;
    const float least_xy = x < y ? x : y;
    const x87 limit = (least_xy < z ? least_xy : z) * x87(most);
    for (float* const v : {&x, &y, &z}) if (*v > limit) *v = limit;
    port::virtual_call<void>(old::motion_of(body), 13, &*inertia);
}
void push_body(addr body, const Vec* force, const Vec* place, float most) {
    const auto push = [&](const Vec* v) { port::virtual_call<void>(old::motion_of(body), 24, v, place); };
    const float mass = old::mass_of_motion(guest::to_guest(old::motion_of(body)));
    if (near_zero(mass) || old::body_is_fixed(body)) return;
    old::wake_body(body);
    Local<Vec> all;
    *all = *force;
    const auto times = [](const Vec& v, float by) { return Vec{by * v.x, by * v.y, by * v.z, by * v.w}; };
    if (!near_zero(most)) {
        const x87 limit = mass * x87(most);
        const float xx = all->x * all->x, yy = all->y * all->y, zz = all->z * all->z;
        const float squared = zz + (yy + xx);
        if (limit * limit < squared) *all = times(*all, float(limit / root(absolute(squared))));
    }
    const float turnless = old::part_without_turn();       // of the push goes through the middle
    if (near_zero(turnless)) return push(&*all);
    if (turnless > 0.99000001f) return old::apply_impulse(body, &*all);
    Local<Vec> turning, straight;
    *turning = times(*all, float(1 - x87(turnless)));
    *straight = times(*all, turnless);
    old::wake_body(body);
    push(&*turning);
    old::wake_body(body);
    old::apply_impulse(body, &*straight);
}
} // namespace xmn::world
