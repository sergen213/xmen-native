#include "heroes/projectiles.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "port/frame.h"
#include "zge/runtime_types.h"
#include <xmmintrin.h>

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
using Scenes = ProjectileScenes;
const float kNothing = 9.99999975e-06f, kOne = 1, kZero = 0, kSteps = 182.044449f;
bool is_nothing(float v) { return zge::absolute(v) < kNothing; }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
x87 square_length(const Vector& v) { return x87(v.z) * v.z + x87(v.y) * v.y + x87(v.x) * v.x; }
struct Axes { Vector x, y, z; };
Axes axes_of(const Quaternion& q) {
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y, z2 = x87(q.z) + q.z;
    const float xx = float(x2 * q.x), xy = float(y2 * q.x), xz = float(z2 * q.x), yy = float(y2 * q.y), yz = float(z2 * q.y), zz = float(z2 * q.z), wx = float(x2 * q.w);
    const x87 wy = y2 * q.w, wz = z2 * q.w;
    return {{float(kOne - (x87(zz) + yy)), float(xy + wz), float(xz - wy), 0}, {float(xy - wz), float(kOne - (x87(zz) + xx)), float(x87(wx) + yz), 0},
        {float(wy + xz), float(x87(yz) - wx), float(kOne - (x87(yy) + xx)), 0}};
}
void read_contact_place(Vector* to, const Vector& from, const Vector& until, float part) { // of a ray
    const auto between = [&](float a, float b) { return (1.0f - part) * a + part * b; };
    put(to, {between(from.x, until.x), between(from.y, until.y), between(from.z, until.z), 0});
}
__m128 load(const Vector& v) { return _mm_loadu_ps(&v.x); }
Vector stored(__m128 v) {
    Vector to;
    _mm_storeu_ps(&to.x, v);
    return to;
}
// Longer than a thousandth in some direction: brought to the length 1, nearly.
__m128 direction_of(__m128 v) {
    const float longest = std::max({std::abs(stored(v).x), std::abs(stored(v).y), std::abs(stored(v).z)});
    if (!(0.00100000005f < longest)) return v;
    const Vector square = stored(_mm_mul_ps(v, v));
    const float sum = square.z + (square.y + square.x), guess = zge::inverse_root_estimate(sum);
    return _mm_mul_ps(_mm_set1_ps(0.5f * guess * (3.0f - sum * guess * guess)), v);
}
// Whom it may hit.
bool lets_pass(Entity* e, const ProjectileHit* hit) {
    if (zge::dynamic_cast_to(e, kEntityType, type_of(Kind::Trigger))) return true;
    void* const filter = zge::dynamic_cast_to(e, kEntityType, kProjectileFilterType);
    return filter && uint8_t(port::virtual_call<uint32_t>(filter, 0, hit));
}
bool is_excluded(const Projectile& p, const Entity* e) { return p.flags & Projectile::OnlyTarget && p.target && p.target.get() != e; }
}

// ---- what it hits -------------------------------------------------------------------------------------------------------------------
ProjectileHit* ProjectileHit::begin() {
    std::memset(static_cast<void*>(this), 0, sizeof *this);
    material = ~0u;
    return this;
}
void ProjectileHit::read_ray(const Ray* ray, const RayHits::Hit* h) {
    what = h->what;
    material = uint32_t(zge::part_of_key(0, int32_t(h->hit.part)));
    read_contact_place(&place, ray->from, ray->to, h->hit.distance);
    put(&normal, h->hit.normal);
}
void ProjectileHit::read_contact(const ContactPoint* c) {
    what = c->other;
    material = uint32_t(zge::part_of_key(0, int32_t(c->part)));
    put(&place, c->place);
    put(&normal, c->normal);
}
void read_ray_hit(HitPlace* to, const Ray* ray, const RayHits::Hit* h) {
    to->what = h->what;
    to->material = uint32_t(zge::part_of_key(0, int32_t(h->hit.part)));
    read_contact_place(&to->place, ray->from, ray->to, h->hit.distance);
    put(&to->normal, h->hit.normal);
}
void read_contact_hit(HitPlace* to, const ContactPoint* c) {
    to->what = c->other;
    to->material = uint32_t(zge::part_of_key(0, int32_t(c->part)));
    put(&to->place, c->place);
    put(&to->normal, c->normal);
}

// ---- the way ------------------------------------------------------------------------------------------------------------------------
uint32_t ProjectileFlight::launch(Projectile* p, const Vector* from, const Quaternion* turn, const Vector* velocity) {
    const port::Frame frame = port::Frame::aligned(0x80, 32);
    frame.inside(1, [&] { p->make_phantom(); });
    frame.inside(2, [&] { p->take_scenes(); });
    frame.inside(4, [&] { p->start_scene(Scenes::Muzzle); });
    const StackObject<Vector> ahead;
    const StackObject<Quaternion> roll;
    ahead->z = 1;
    quaternion_around(roll.get(), ahead.get(), int32_t(next_random()));
    combine_turns(&p->turn, turn, roll.get());
    const Vector forward = axes_of(p->turn).z;
    const x87 speed = p->kind->speed();
    put(&p->direction, {float(forward.x * speed), float(forward.y * speed), float(forward.z * speed), 0});
    if (velocity) put(&p->direction, {float(x87(p->direction.x) + velocity->x), float(x87(p->direction.y) + velocity->y), float(x87(p->direction.z) + velocity->z), 0});
    const x87 length = zge::square_root(square_length(p->direction)), one_part = kOne / length;
    p->speed = float(length);
    put(&p->direction, {float(one_part * p->direction.x), float(one_part * p->direction.y), float(one_part * p->direction.z), 0});
    put(&p->place, *from);
    const float range = float(p->kind->range());
    const x87 seconds = range / p->kind->speed();
    p->whole = p->left = float(seconds);
    if (p->figure) {
        frame.next_call(1);
        reset_figure(p->figure);
        frame.next_call(3);
        move_model(p->figure, &p->place);
        frame.next_call(5);
        set_model_turn(p->figure, &p->turn);
    }
    frame.next_call(2);
    uint8_t* const trail = trail_of_projectile(p->effect->trail, p->figure);
    keep_picture(&p->trail, trail);
    frame.inside(2, [&] { p->start_scene(Scenes::Flight); });
    if (p->sounds) {
        frame.next_call(3);
        start_flying_sound(p->playing, p->sounds.get(), from, velocity);
    }
    return 1;
}
uint32_t ProjectileFlight::hit(Projectile* p, uint32_t, const Vector* place, uint32_t material) {
    const port::Frame frame = port::Frame::plain(0x28); // the places in the sound get padding from the stack
    SceneInstance* impact = nullptr;
    frame.inside(2, [&] { impact = p->start_scene(Scenes::Impact); });
    if (impact) impact->place = 0;
    if (p->trail) stop_effect(guest::to_guest(p->trail.get()));
    p->hide_scene(Scenes::Muzzle);
    p->hide_scene(Scenes::Flight);
    if (p->sounds) {
        frame.next_call(6);
        end_flying_sound(p->playing, p->sounds.get(), place, 0, material, 1, 0);
    }
    if (p->flags & Projectile::Explodes) {
        const StackObject<BlastDamage> d;
        d->amount = float(p->kind->blast_damage());
        d->kind = p->damage_kind;
        d->attacker = p->owner;
        d->source = guest::to_guest(p);
        const float impulse = float(p->kind->blast_impulse()), radius = float(p->kind->blast_radius());
        blast(&p->place, radius, d.get(), impulse, 0, 1, 1);
    }
    return 1;
}
void ProjectileFlight::steer(Projectile* p, float seconds) {
    if (p->flags & Projectile::Falls) port::virtual_call<void>(this, 4, p, seconds);
    if (p->flags & Projectile::Turns) port::virtual_call<void>(this, 5, p);
}
void ProjectileFlight::fall(Projectile* p, float seconds) {
    const x87 gravity = p->kind->gravity();
    const float aside = float(x87(kZero) * seconds), down = float(gravity * seconds);
    const x87 speed = p->speed;
    const float y = float(speed * p->direction.y), z = float(speed * p->direction.z);
    const Vector v{float(speed * p->direction.x + aside), float(x87(y) + down), float(x87(z) + x87(kZero) * seconds), 0};
    p->speed = float(zge::square_root(square_length(v)));
    if (is_nothing(p->speed)) {
        p->direction = {};
        return;
    }
    const x87 part = kOne / x87(p->speed);
    put(&p->direction, {float(v.x * part), float(v.y * part), float(v.z * part), 0});
}
void ProjectileFlight::point_ahead(Projectile* p) {
    if (is_nothing(p->speed)) return;
    const StackMatrix axes;
    look_along(axes.get(), &p->direction);
    turn_of_matrix(&p->turn, axes.get());
}
void ProjectileFlight::steer_to_target(Projectile* p, float seconds) {
    static const float kMinusOne = -1, kUpright = 0.899999976f, kRadians = 9.58738019e-05f;
    Entity* const target = p->target.get();
    if (!target) {
        ProjectileFlight::steer(p, seconds);
        return;
    }
    const StackObject<Vector> to;
    if (auto* const hero = static_cast<Hero*>(zge::dynamic_cast_to(target, kEntityType, type_of(Kind::Character)))) {
        const StackObject<Vector> body;
        reinterpret_cast<Targetable*>(reinterpret_cast<uint8_t*>(hero) + 0x44)->read_place(body.get());
        if (!meeting_place(to.get(), &p->place, p->speed, body.get(), &hero->mover->velocity)) put(to.get(), *body);
    } else if (const Vector* const place = target->position()) put(to.get(), *place);
    const StackObject<Vector> way;
    const x87 z = x87(to->z) - p->place.z;
    put(way.get(), {float(x87(to->x) - p->place.x), float(x87(to->y) - p->place.y), float(z), 0});
    const float square = float(z * way->z + x87(way->y) * way->y + x87(way->x) * way->x);
    float cosine = -2;                             // it is there: straight on
    const Vector& ahead = p->direction;
    if (!is_nothing(square)) {
        const x87 part = kOne / zge::square_root(zge::absolute(square));
        put(way.get(), {float(part * way->x), float(part * way->y), float(part * way->z), 0});
        cosine = float(x87(way->z) * ahead.z + x87(way->y) * ahead.y + x87(way->x) * ahead.x);
    }
    if (cosine < p->least_cosine) put(way.get(), ahead); // it does not see him any more
    else if (!is_nothing(float(x87(cosine) - kOne))) {
        const x87 most = p->kind->turn_rate() * seconds;
        const float degrees = float(most);
        const x87 least = zge::cosine(float(x87(int16_t(int32_t(float(most * kSteps)))) * kRadians));
        if (least > cosine) {
            const StackObject<Vector> axis;
            if (is_nothing(float(x87(cosine) - kMinusOne))) { // he is behind it: any axis at a right angle to the way
                const Axes own = axes_of(p->turn);
                put(axis.get(), zge::absolute(ahead.y) > kUpright ? own.x : own.y);
            } else
                put(axis.get(), {float(x87(way->z) * ahead.y - x87(way->y) * ahead.z), float(x87(way->x) * ahead.z - x87(way->z) * ahead.x), float(x87(way->y) * ahead.x - x87(way->x) * ahead.y), 0});
            turn_about(way.get(), &ahead, axis.get(), degrees);
        }
        const StackMatrix axes;
        matrix_along(axes.get(), way.get());
        turn_of_matrix(&p->turn, axes.get());
    }
    put(&p->direction, *way);
    port::virtual_call<void>(this, 5, p);
}

// ---- one step ------------------------------------------------------------------------------------------------------------------------
namespace {
struct Struck {                                    // the first thing on the way that it may hit
    Entity* entity = nullptr;
    addr body = 0;                                 // without an entity: a part of the level
    uint32_t figure = 0, part = 0;
    __m128 push = _mm_setzero_ps();                // the direction in which it pushes
    bool found = false;
};
struct Flight {
    Projectile& p;
    ProjectileHit* hit;
    HitPlace* place;
    const Ray* ray;
    const RayHits* on_ray;
    Struck struck;

    void take(const RayHits::Hit& h) {
        struck.found = true;
        struck.part = h.hit.part;
        hit->read_ray(ray, &h);
        read_ray_hit(place, ray, &h);
        struck.push = _mm_sub_ps(load(ray->to), load(ray->from));
    }
    // A thin one hits what is on the ray.
    void find_on_ray() {
        for (int32_t i = 0; i < on_ray->found.count; ++i) {
            const RayHits::Hit& h = on_ray->found.data.get()[i];
            auto* const e = guest::ptr<Entity>(entity_of(h.what.get()));
            if (is_excluded(p, e)) continue;
            if (e) {
                if (e == p.owner.get() || lets_pass(e, hit)) continue;
                struck.entity = e;
                struck.figure = model_of(e);
            } else {
                struck.body = body_behind(h.what.get());
                if (!struck.body) continue;
                struck.figure = object_behind(struck.body);
            }
            take(h);
            return;
        }
    }
    // Of a wide one the ray finds the level, and its sphere the objects.
    void find_with_sphere() {
        float part = 1;
        for (int32_t i = 0; i < on_ray->found.count; ++i) {
            const RayHits::Hit& h = on_ray->found.data.get()[i];
            if (h.what->kind == Collidable::Phantom || entity_of(h.what.get())) continue;
            const addr body = body_behind(h.what.get());
            if (!body) continue;
            part = h.hit.distance;
            take(h);
            struck.body = body;
            struck.figure = object_behind(body);
            break;
        }
        // The part of the ray should count for the way of this step, but the original takes it for metres.
        const StackObject<Vector> from;
        const StackObject<Way> way;
        const StackObject<Contacts> contacts;
        put(from.get(), p.place);
        const float y = float(x87(part) * p.direction.y), z = float(x87(part) * p.direction.z);
        way->to = {float(x87(part) * p.direction.x + p.place.x), float(x87(y) + p.place.y), float(x87(z) + p.place.z), 0};
        way->most_overlap = way->start_distance = 1.1920929e-07f;
        contacts->begin();
        port::virtual_call<void>(p.phantom.get(), 12, from.get(), way.get(), contacts.get(), 0u);
        if (contacts->found.count > 0) {
            sort_contacts(contacts.get());
            for (int32_t i = 0; i < contacts->found.count; ++i) {
                const ContactPoint& c = contacts->found.data.get()[i];
                auto* const e = guest::ptr<Entity>(entity_of(c.other.get()));
                if (is_excluded(p, e) || !e || e == p.owner.get() || lets_pass(e, hit)) continue;
                struck.figure = model_of(e);
                struck.entity = e;
                struck.found = true;
                hit->read_contact(&c);
                read_contact_hit(place, &c);
                struck.push = _mm_xor_ps(load(c.normal), _mm_set1_ps(-0.0f));
                struck.body = body_behind(c.other.get());
                struck.part = c.part;
                break;
            }
        }
        contacts->end();
    }
    // Returns what it has hit: material for sounds and pictures, 0: unknown.
    uint32_t hurt() {
        static const float kSevere = 0.150000006f;
        constexpr uint32_t kPierces = 3;
        void* const victim = zge::dynamic_cast_to(struck.entity, kEntityType, kDamageableType);
        if (!victim) return 0;
        const StackObject<Damage> d;
        const StackObject<AttackInfo> attack;
        make_damage(d.get(), float(p.kind->damage() * p.factor), p.damage_kind, guest::to_guest(p.owner.get()));
        d->source = {guest::to_guest(&p)};
        make_attack_info(attack.get());
        attack->severe = float(x87(d->amount) * kSevere);
        d->attack = {guest::to_guest(attack.get())};
        attack->set_only_0c = 0;
        attack->impact_sound = {kImpactLight};
        attack->death_sound = {kDeathLight};
        attack->set_only_10 = kPierces;
        attack->attack_name = p.reaction;
        attack->reaction = "Projectile"_id;
        attack->unavoidable = 0;
        const __m128 push = direction_of(struck.push);
        put(&place->direction, stored(_mm_mul_ps(_mm_set1_ps(float(p.kind->push())), push)));
        d->hit = {guest::to_guest(place)};
        port::virtual_call<void>(victim, 0, d.get(), 0u);
        return port::virtual_call<uint32_t>(struck.entity, 5);
    }
    uint32_t material_of_body() {
        const port::Temporary<uint32_t> found;
        return struck.body && read_material(guest::ref<addr>(struck.body + 0x14), struck.part, &*found) ? material_of_kind(*found) : 0;
    }
};
}
uint32_t ProjectileFlight::fly(Projectile* p, float seconds) {
    constexpr uint32_t kUsualLayer = 0x14, kOtherLayer = 0xe;
    static const float kTurn = 65536;
    const port::Frame frame = port::Frame::aligned(0x540); // as in hit()
    if (is_nothing(seconds)) return 1;
    if (p->flags & Projectile::Orphan) {
        p->flags = (p->flags & ~(Projectile::Orphan | Projectile::Explodes)) | Projectile::Done;
        const uint32_t material = material_of_kind(0);
        frame.next_call(4);
        return port::virtual_call<uint32_t>(this, 2, p, 0u, &p->place, material);
    }
    if (p->flags & Projectile::Done) return !uint8_t(port::virtual_call<uint32_t>(p->scenes->scenes[Scenes::Impact].get(), 18));
    if (seconds > p->left) seconds = p->left;
    if (is_nothing(seconds)) {
        if (p->sounds) {
            frame.next_call(6);
            end_flying_sound(p->playing, p->sounds.get(), &p->place, 0, 0, 1, 0);
        }
        return 0;
    }
    port::virtual_call<void>(this, 3, p, seconds);
    const float way = float(x87(seconds) * p->speed);
    if (is_nothing(way)) return 1;
    const float z = float(x87(way) * p->direction.z);
    const Vector end{float(x87(way) * p->direction.x + p->place.x), float(x87(way) * p->direction.y + p->place.y), float(x87(z) + p->place.z), 0};

    const StackObject<ProjectileHit> hit;
    const StackObject<HitPlace> place;
    const StackObject<Ray> ray;
    const StackObject<RayHits> on_ray;
    hit->begin()->projectile = keep(p);
    make_hit_place(place.get());
    put(&ray->from, p->place);
    ray->to = end;
    ray->filter = p->flags & Projectile::OtherLayer ? kOtherLayer : kUsualLayer;
    make_ray_hits(on_ray.get());
    cast_ray(physics(), ray.get(), on_ray.get());
    sort_ray_hits(on_ray.get());
    Flight flight{*p, hit.get(), place.get(), ray.get(), on_ray.get(), {}};
    p->flags & Projectile::IsWide ? flight.find_with_sphere() : flight.find_on_ray();
    uint32_t result = 1;
    if (flight.struck.found) {
        uint32_t material = flight.struck.entity ? flight.hurt() : 0;
        if (!material) material = flight.material_of_body();
        put(&p->place, hit->place);
        p->flags |= Projectile::Done;
        if (!material) material = material_of_kind(0);
        frame.next_call(4);
        result = port::virtual_call<uint32_t>(this, 2, p, flight.struck.figure, &hit->place, material);
    } else {
        put(&p->place, ray->to);
        p->left = float(x87(p->left) - seconds);
        const StackObject<Vector> ahead;
        const StackObject<Quaternion> roll;
        ahead->z = 1;
        quaternion_around(roll.get(), ahead.get(), int32_t(float(x87(seconds) * p->spin * kTurn)));
        combine_turns(&p->turn, &p->turn, roll.get());
        if (p->figure) {
            set_model_turn(p->figure, &p->turn);
            move_model(p->figure, &p->place);
        }
        if (p->sounds) {
            set_sound_strength(p->playing, p->sounds.get(), float(kOne - x87(p->left) / p->whole));
            frame.next_call(4);
            move_flying_sound(p->playing, p->sounds.get(), seconds, &p->place, 0);
            for (const uint32_t w : {0x4cu, 0x6cu}) port::garbage(p->playing + w, 4); // of places that it computes on its stack
        }
    }
    on_ray->end();
    return result;
}
} // namespace xmn::heroes
