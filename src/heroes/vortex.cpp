#include "heroes/vortex.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
constexpr uint32_t kInWind = 0x17b87c5;            // message with a pointer to a flag
const float kNothing = 9.99999975e-06f, kHalf = 0.5f, kOne = 1, kZero = 0, kNarrow = 0.200000003f;
// Numbers of single precision, all four at once.
Vector operator+(const Vector& a, const Vector& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
Vector operator-(const Vector& a, const Vector& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
Vector operator*(const Vector& a, float b) { return {a.x * b, a.y * b, a.z * b, a.w * b}; }
float dot(const Vector& a, const Vector& b) { return a.z * b.z + (a.y * b.y + a.x * b.x); }
float length(const Vector& v) { return zge::square_root_sse(dot(v, v)); }
Vector around(const Vector& v) {                   // the way on a circle around the vertical axis: up x v
    constexpr Vector up{0, -1, 0, 0};
    return {up.y * v.z - up.z * v.y, up.z * v.x - up.x * v.z, up.x * v.y - up.y * v.x, up.w * v.w - up.w * v.w};
}
Vector level(const Vector& from, const Vector& to) {
    Vector v = to - from;
    v.y = 0;
    return v;
}
float inverse_root(float square) {                 // an estimate and one step of Newton's
    const float r = zge::inverse_root_estimate(square);
    return 0.5f * r * (3.0f - square * r * r);
}
bool is_none(float v) { return zge::absolute(v) < kNothing; }
void tell(Entity* e, bool caught) {
    const StackObject<uint8_t> flag;
    *flag = caught;
    e->receive(kInWind, guest::to_guest(flag.get()));
}
const Vector& place_of_body(addr body) { return guest::ref<Vector>(guest::to_guest(motion_of(body).get()) + 0x40); }
// The table of the one that is written over stays as it is; memory for a new one has none.
void copy(Vortex::Victim* to, const Vortex::Victim& from) {
    to->entity = from.entity;
    to->body = from.body;
    to->other = from.other;
    to->hero = from.hero;
    to->fighter = from.fighter;
    to->time = from.time;
    to->is_character = from.is_character;
}
void set_velocity_of_body(addr body, const Vector* v) {
    wake_body(body);
    port::virtual_call<void>(motion_of(body).get(), 23, v);
}
}
// ---- victims ----------------------------------------------------------------------------------------------------------------------------
Vortex::Victim* Vortex::Victim::construct(Entity* e, addr body_) {
    constexpr addr kDynamicType = 0x823020;
    table = kVictimTable;
    entity = keep(e);
    body = body_;
    other = {};
    fighter = {};
    time = 0;
    hero = keep(static_cast<Hero*>(zge::dynamic_cast_to(e, kEntityType, type_of(Kind::Character))));
    if (!hero) fighter = keep(static_cast<Fighter*>(zge::dynamic_cast_to(e, kEntityType, type_of(Kind::Fighter))));
    if (!hero && !fighter) other = keep(static_cast<void**>(zge::dynamic_cast_to(e, kEntityType, kDynamicType)));
    is_character = hero || fighter;
    return this;
}
void Vortex::Victim::push(const Vector* velocity) {
    if (body) return set_velocity_of_body(body, velocity);
    if (!hero) return;
    const StackObject<Vector> v;
    geometry::put(v.get(), *velocity);
    push_hero(hero.get(), v.get());
}
void Vortex::Victim::read_velocity(Vector* to) const {
    if (body) *to = velocity_of_body(body);
    else if (hero) {
        geometry::put(to, hero->mover->velocity);
        to->w = 0;
    } else if (!fighter) *to = {};
}
void Vortex::Victim::read_place(Vector* to) const {
    if (body) *to = place_of_body(body);
    else if (hero) {
        geometry::put(to, hero->mover->place);
        to->w = 0;
    } else if (!fighter) *to = {};
}
x87 Vortex::Victim::mass() const {
    if (body) return mass_of_motion(motion_of(body).get());
    return hero ? port::virtual_call<x87>(hero.get(), 22) : kZero;
}

// ---- life -------------------------------------------------------------------------------------------------------------------------------
Vortex* Vortex::construct(const Vector* centre_, float radius_, float half_height_, float seconds_, float width_, float set_only_40_, float set_only_44_, float speed_) {
    table = kVortexTable;
    victims = {{}, 0, PhysicsArray<Victim>::kBorrowed};
    centre = *centre_;
    radius = radius_;
    half_height = half_height_;
    seconds = seconds_;
    width = width_;
    set_only_40 = set_only_40_;
    set_only_44 = set_only_44_;
    speed = speed_;
    return this;
}
Vortex* Vortex::release(uint32_t how) {
    table = kVortexTable;
    free_array(victims);
    if (how & 1) zge::operator_delete(this);
    return this;
}
Entity* Vortex::has(const Entity* e) const {
    for (int32_t i = victims.count; --i >= 0;)
        if (const Victim& v = victims.data.get()[i]; v.entity.get() == e) return v.entity.get();
    return nullptr;
}
void Vortex::add(const Victim* v) {
    turn_into_wind(v);
    if (uint32_t(victims.count) == victims.most()) grow_array(&victims, sizeof(Victim));
    copy(&victims.data.get()[victims.count++], *v);
}
void Vortex::remove(int32_t index) {
    Victim* const all = victims.data.get();
    copy(&all[index], all[--victims.count]);
}
void Vortex::update(float seconds_) {
    catch_things(seconds_);
    carry(seconds_);
}

// ---- wind -------------------------------------------------------------------------------------------------------------------------------
void Vortex::turn_into_wind(const Victim* v) {
    Vector place{};
    if (Hero* const h = v->hero.get()) geometry::put(&place, h->mover->place);
    else if (Fighter* const f = v->fighter.get()) {
        const float unset = port::undefined_number();
        place = {unset, unset, unset, 0};
        if (const Vector* const p = f->position()) geometry::put(&place, *p);
    } else return;
    const Vector out = level(centre, place);
    const float distance = length(out);
    if (is_none(distance)) return;
    const Vector away = out * float(kOne / x87(distance));
    const StackObject<Vector> way;
    if (Hero* const h = v->hero.get()) {
        const Vector side = around(away);
        *way = {side.x, side.y, side.z, 0};
        face(h->mover.get(), way.get());
        return;
    }
    Fighter* const f = v->fighter.get();
    *way = {away.x, away.y, away.z, 0};
    const StackMatrix axes;
    look_along(axes.get(), way.get());
    turn_fighter(f, axes.get(), 1);
    stop_action(f->actions.get());
}
// The force on something that nobody controls: up on the outside of a funnel, around, and towards the ring.
void Vortex::blow(const Vector* place, const Vector* velocity, float mass, Vector* force, float) {
    static const float kFunnel = 0.850000024f, kSink = -1.20000005f, kLift = 0.899999976f, kFastest = 2, kQuarter = 16384, kPerUnit = 9.58738019e-05f, kStrength = 10;
    const x87 height = -((x87(place->y) - centre.y) / half_height);
    const float high = float(height);
    if (!(height < kOne)) *force = {0, 10, 0, 0};
    else {
        const float ring = float(radius - x87(radius) * kFunnel * high);
        *force = {};
        const Vector out = level(centre, *place);
        const float distance = length(out);
        if (!is_none(distance)) {
            const x87 half = x87(width) * kHalf, off = x87(ring) - distance;
            const float inwards = float(off);
            const Vector away = out * float(kOne / x87(distance));
            const bool in_eye = x87(radius) * kHalf > distance && velocity->y > kFastest;
            if (off > -half && off < half && !in_eye) {
                const Vector side = around(away);
                *force = {0, float((x87(kSink) - velocity->y) * kLift), 0, 0};
                *force = *force + away * float(x87(inwards) - dot(away, *velocity));
                const float angle = float(x87(int32_t(int16_t(int32_t(float(x87(high) * kQuarter))))) * kPerUnit);
                const Vector wanted = side * float(zge::cosine(angle) * kHalf * kStrength);
                const Vector now{velocity->x, 0, velocity->z, velocity->w};
                *force = *force + (wanted - now) * 0.800000012f;
            }
        }
    }
    *force = *force * mass;
}
void Vortex::catch_things(float seconds_) {
    const float reach = float(x87(width) * kHalf + radius);
    const StackObject<zge::Box> box;
    box->low = Vector{-reach, -half_height, -reach, 0} + centre;
    box->high = Vector{reach, 1, reach, 0} + centre;
    const port::Temporary<PhysicsArray<Pair>> pairs;
    pairs->room = PhysicsArray<Pair>::kBorrowed;
    find_in_box(physics(), box.get(), &*pairs);
    const int32_t count = pairs->count;
    for (int32_t i = 0; i < count; ++i) {
        auto* const c = guest::ptr<Collidable>(zge::owner_of_collidable(pairs->data.get()[i].collidable));
        if (!c || !c->shape) continue;
        Entity* e = nullptr;
        if (c->kind == Collidable::Phantom) {
            e = guest::ptr<Entity>(entity_of(c));
            if (!e) continue;
        } else if (c->kind == Collidable::Body) {
            const addr body = c->owner();
            if (!body) continue;
            e = static_cast<Entity*>(zge::dynamic_cast_to(entity_of_body(c), kEntityType, type_of(Kind::Fighter)));
            if (!e) {
                if (tells_touch(body)) continue;
                wake_body(body);
                const StackObject<Vector> force;
                uint8_t* const motion = motion_of(body).get();
                const float mass = float(mass_of_motion(motion));
                blow(&place_of_body(body), &velocity_of_body(body), mass, force.get(), seconds_);
                set_velocity_of_body(body, force.get());
                continue;
            }
        } else continue;

        const Vector out = place_of(guest::to_guest(c)) - centre;
        const float square = dot(out, out), distance = square * inverse_root(square);
        const x87 half = x87(width) * kHalf;
        if (!(half + radius > distance) || !(distance > x87(radius) - half) || has(e)) continue;
        const StackObject<Victim> v;
        v->construct(e, 0);
        if (!v->is_valid()) continue;
        add(v.get());
        tell(e, true);
    }
    free_array(*pairs);
}
void Vortex::carry(float seconds_) {
    static const float kRise = 2.0999999f, kFunnel = 0.800000012f, kThrown = 30, kSlow = 0.100000001f, kBefore = -3;
    const auto drop = [&](int32_t i) {
        tell(victims.data.get()[i].entity.get(), false);
        remove(i);
    };
    for (int32_t i = victims.count; --i >= 0;) {
        Victim& v = victims.data.get()[i];
        const float time = v.time;
        v.time = float(x87(seconds_) + v.time);
        if (v.is_character) {
            const StackObject<Vector> to, way;
            if (Fighter* const f = v.fighter.get(); time > kHalf && f && animation_finished(f->model())) {
                // He falls out, behind the place where his skeleton is.
                Entity* const body = fallen_body(f);
                const Vector* p = body->position();
                *to = {centre.x, centre.y, centre.z, 0};
                *way = {float(x87(p->x) - to->x), 0, float(x87(p->z) - to->z), 0};
                geometry::make_unit(way.get(), x87(way->z) * way->z + x87(way->x) * way->x);
                zge::add_scaled(to.get(), to.get(), way.get(), kBefore);
                to->y = body->position()->y;
                port::virtual_call<void>(f, 102, 1u);
                f->teleport(to.get());
                f->set_position(to.get());
                const StackMatrix axes;
                look_along(axes.get(), way.get());
                turn_fighter(f, axes.get(), 1);
                drop(i);
                continue;
            }
            const float unset = port::undefined_number();
            Vector place{unset, unset, unset, 0};
            if (const Vector* const p = v.entity->position()) geometry::put(&place, *p);
            const float off = float(x87(length(level(centre, place))) - radius);
            if (zge::absolute(off) > width) drop(i);
            continue;
        }
        const StackObject<Vector> force;
        if (time > seconds) {
            tell(v.entity.get(), false);
            *force = {0, kThrown, 0, 0};
            victims.data.get()[i].push(force.get());
            remove(i);
            continue;
        }
        const x87 part = x87(time) / seconds, rise = kRise * part - kOne;
        const float height = float(rise * rise * half_height + centre.y - half_height);
        const float ring = float(radius - x87(radius) * kFunnel * part), mass = float(v.mass());
        const StackObject<Vector> place, velocity;
        v.read_place(place.get());
        v.read_velocity(velocity.get());
        const x87 above = x87(place->y) - height;
        Vector sum{};
        if (zge::absolute(above) > kNarrow) sum.y = float(-above - velocity->y);
        const Vector out = level(centre, *place);
        const float distance = length(out);
        if (!is_none(distance)) {
            const Vector away = out * float(kOne / x87(distance));
            const x87 off = x87(distance) - ring;
            const float outwards = dot(away, *velocity);
            if (zge::absolute(off) > kNarrow) sum = sum + away * float(-off - outwards);
            const Vector side = around(out);
            v.read_velocity(velocity.get());
            const Vector now{velocity->x, 0, velocity->z, velocity->w};
            Vector along = is_none(length(now)) ? side * kSlow : now;
            const x87 sign = dot(side, *velocity) < 0 ? -kOne : kOne;
            along = along - away * dot(along, away);
            const float square = dot(along, along), per_length = inverse_root(square);
            sum = sum + along * per_length * float(-((x87(square * per_length) - (x87(speed) + speed)) * sign));
        }
        *force = sum * mass;
        v.push(force.get());
    }
}
} // namespace xmn::heroes
