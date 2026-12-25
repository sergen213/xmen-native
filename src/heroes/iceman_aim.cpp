// Iceman: things that he breaks while he ploughs through them, the walls around his way, and his hail.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/targets.h"

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
const float kNothing = 9.99999975e-06f, kOne = 1;
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void set(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
struct Way { Vector to; float unknown_10[4]; };
struct Contacts {
    uint32_t table;
    float nearest;
    uint8_t unknown_08[8];
    PhysicsArray<ContactPoint> found;
    uint8_t unknown_1c[4];
    ContactPoint room[8];
};
using Entities = PhysicsArray<Ptr<Entity>>;
bool contains(const Entities& a, const Entity* e) {
    for (int32_t i = 0; i < a.count; ++i)
        if (a.data.get()[i].get() == e) return true;
    return false;
}
void* cast(Entity* e, addr type) { return dynamic_cast_(e, 0, kEntityType, type, 0); }

struct Ray {
    Vector from, to;
    uint8_t unknown_20[4];
    uint32_t filter;
    uint8_t unknown_28[8];
};
struct IceHit {                                    // the nearest wall that ice can be on
    uint32_t table;
    float unknown_04;
    uint8_t unknown_08[8];
    Vector normal;                                 // 10
    uint32_t unknown_20;
    float distance;                                // 24: part of the ray
    uint8_t unknown_28[8];
    uint32_t what;
    uint8_t unknown_34[0xc];
    void clear() {
        table = kIceHitTable;
        unknown_04 = distance = 1;
        what = 0;
    }
};
static_assert(offsetof(IceHit, what) == 0x30);
// A direction gets the length 1; without a length it points down.
void make_unit(Vector* v, float length) {
    if (zge::absolute(length) < kNothing) {
        set(v, guest::ref<Vector>(kArmDown));
        return;
    }
    const x87 part = kOne / x87(length);
    v->x = float(part * v->x);
    v->y = float(part * v->y);
    v->z = float(part * v->z);
}
}

// ---- ploughing ---------------------------------------------------------------------------------------------------------------------
// Everything that can break and lies within the next two steps does so once, when he is fast enough for it.
void Iceman::plough(float seconds) {
    constexpr uint32_t kPloughs = 4, kSpeed = 0x1c, kHealth = 0x18;
    if (commands->current != kPloughs) return;
    const Frame frame = Frame::aligned(0x320);
    const Mover& m = *mover;
    const x87 steps = x87(seconds) + seconds;
    const Vector way{float(steps * m.velocity.x), float(steps * m.velocity.y), float(steps * m.velocity.z), 0};
    frame.next_call(0);
    const Vector* const now = position();
    const Vector place = now ? *now : Vector{};
    Way* const to = frame.local<Way>(0x60);
    *to = {};                                      // the tolerances, too, although the original has set them before
    to->to = {float(x87(place.x) + way.x), float(x87(place.y) + way.y), float(x87(place.z) + way.z), 0};
    auto* const contacts = frame.local<Contacts>(0x180);
    frame.next_call(0);
    const addr phantom = guest::to_guest(port::virtual_call<Capsule*>(this, 59)->phantom.get());
    contacts->table = kContactsTable;
    contacts->nearest = 3.40282347e+38f;
    contacts->found = {{guest::to_guest(&contacts->room[0])}, 0, 0x80000008};
    frame.next_call(4);
    cast_shape(physics(), phantom + 0x14, to, contacts, 0);

    Entities* const met = frame.local<Entities>(0x14);
    *met = {{}, 0, 0x80000000};
    for (int32_t i = 0; i < contacts->found.count; ++i) {
        const ContactPoint& p = contacts->found.data.get()[i];
        frame.next_call(1);
        auto* const e = guest::ptr<Entity>(entity_of(p.other.get()));
        if (!e) continue;
        frame.next_call(5);
        auto* const damageable = static_cast<Health*>(cast(e, kDamageableType));
        if (!damageable || contains(*met, e)) continue;
        if (met->count == int32_t(met->room & 0x3fffffff)) {
            frame.next_call(2);
            grow_array(met, 4);
        }
        met->data.get()[met->count++] = keep(e);
        if (contains(ploughed(), e)) continue;     // still from the last step
        frame.next_call(5);
        const bool breaks = cast(e, type_of(Kind::Destructible)) != nullptr;
        frame.next_call(0);
        const uint32_t properties = port::virtual_call<uint32_t>(e, 12);
        if (!breaks) continue;
        const auto property_of = [&](uint32_t which) {
            frame.next_call(3);
            return number_property(properties, 5, which);
        };
        if (properties && property_of(kSpeed) > at<float>(mover.get(), 0x440)) continue;

        auto* const hit = frame.local<HitPlace>(0x80);
        frame.next_call(0);
        make_hit_place(hit);
        at(hit, 0x20) = guest::to_guest(p.other.get());
        set(&hit->place, p.place);
        set(&hit->unknown_30, p.normal);
        frame.next_call(0);
        const x87 weight = port::virtual_call<x87>(this, 22);
        hit->direction.x = float(weight * m.velocity.x);
        hit->direction.y = float(weight * m.velocity.y);
        hit->direction.z = float(weight * m.velocity.z);
        auto* const attack = frame.local<AttackInfo>(0x100);
        frame.next_call(0);
        make_attack_info(attack);
        frame.next_call(2);
        attack->unknown_4c = type_of_text(0, reinterpret_cast<const char*>(guest::ptr<uint8_t>(kPlowText)));
        set(&attack->place, hit->place);
        set(&attack->normal, hit->unknown_30);
        attack->reaction = "HeavyFinish"_id;
        auto* const blow = frame.local<Damage>(0xdc);
        frame.next_call(3);
        make_damage(blow, 50, 8, guest::to_guest(this));
        blow->hit = keep<const HitPlace>(hit);
        blow->attack = keep<const AttackInfo>(attack);
        if (properties && property_of(kHealth) < blow->amount) blow->amount = float(property_of(kHealth));
        frame.next_call(2);
        port::virtual_call<uint32_t>(damageable, 0, blow, 0u);
        frame.next_call(3);
        port::virtual_call<void>(own_commands.get(), 46, 0.75f, 0.75f, 500);
    }

    Entities& last = ploughed();
    if (int32_t(last.room & 0x3fffffff) < met->count) {
        if (int32_t(last.room) >= 0) {
            frame.next_call(3);
            free_physics(guest::to_guest(last.data.get()), (last.room & 0x3fffffff) * 4, 0x14);
        }
        frame.next_call(2);
        last.data = {guest::to_guest(allocate_physics(uint32_t(met->count) * 4, 0x14))};
        last.room = (last.room & 0x40000000) | uint32_t(met->count);
    }
    last.count = met->count;
    for (int32_t i = 0; i < met->count; ++i) last.data.get()[i] = met->data.get()[i];
    if (int32_t(contacts->found.room) >= 0) {
        frame.next_call(3);
        free_physics(guest::to_guest(contacts->found.data.get()), (contacts->found.room & 0x3fffffff) * sizeof(ContactPoint), 0x14);
    }
    if (int32_t(met->room) >= 0) {
        frame.next_call(3);
        free_physics(guest::to_guest(met->data.get()), (met->room & 0x3fffffff) * 4, 0x14);
    }
}

// ---- walls around his way ---------------------------------------------------------------------------------------------------------------
// For each of four sides one ray straight ahead and two beside it. Two hits give the direction of the wall, one only a guess.
void Iceman::find_walls() {
    static const float kUp = -0.800000012f, kAhead = 20, kAside = 10, kAsideBack = -10, kAcross = 6, kAcrossBack = -6;
    static const volatile float kMinus = -1;
    const Mover& m = *mover;
    const Frame frame = Frame::aligned(0x2d0);
    std::memset(static_cast<void*>(aims), 0, sizeof aims);
    const Vector &across = m.axes.row[0], &down = m.axes.row[1];
    const auto scaled = [](const Vector& v, float by) { return Vector{float(x87(v.x) * by), float(x87(v.y) * by), float(x87(v.z) * by), 0}; };
    const auto sum = [](const Vector& a, const Vector& b) { return Vector{float(x87(a.x) + b.x), float(x87(a.y) + b.y), float(x87(a.z) + b.z), 0}; };
    const Vector lifted = scaled(down, kUp);
    const Vector start = sum(lifted, m.place), ahead = scaled(m.axes.row[2], kAhead), tip = sum(ahead, start);
    Ray* const ray = frame.local<Ray>(0xd0);
    ray->unknown_20[0] = 0;
    ray->filter = 4;
    ray->from = start;
    auto* const box = frame.local<zge::Box>(0x80);
    const auto smaller = [](float a, float b) { return a < b ? a : b; };
    const auto larger = [](float a, float b) { return a > b ? a : b; };
    box->low = {smaller(start.x, tip.x), smaller(start.y, tip.y), smaller(start.z, tip.z), 0};
    box->high = {larger(start.x, tip.x), larger(start.y, tip.y), larger(start.z, tip.z), 0};
    Vector ends[4][2];
    const Vector asides[4] = {scaled(down, kAside), scaled(across, kAcrossBack), scaled(across, kAcross), scaled(down, kAsideBack)};
    for (uint32_t k = 0; k < 4; ++k) {
        ends[k][0] = sum(sum(asides[k], ahead), start);
        ends[k][1] = sum(asides[k], start);
        for (const Vector& v : ends[k]) {
            box->low = {smaller(box->low.x, v.x), smaller(box->low.y, v.y), smaller(box->low.z, v.z), 0};
            box->high = {larger(box->high.x, v.x), larger(box->high.y, v.y), larger(box->high.z, v.z), 0};
        }
    }
    uint8_t* const phantom = phantom_1430.get();
    frame.next_call(1);
    set_box_of_phantom(phantom, box);
    const Vector against[4] = {scaled(down, kMinus), across, scaled(across, kMinus), down}, along[4] = {across, down, down, across};
    constexpr float kLeast[4] = {0.569999993f, 0.5f, 0.5f, 0.569999993f};
    auto* const straight = frame.local<IceHit>(0x290);
    straight->clear();
    ray->to = tip;
    frame.next_call(2);
    cast_ray_in_phantom(phantom, ray, straight);

    for (uint32_t k = 0; k < 4; ++k) {
        Aim& aim = aims[k];
        Vector found[2]{};
        uint32_t count = 0;
        for (uint32_t i = 0; i < 3; ++i) {
            const IceHit* hit = straight;
            const Vector& end = i ? ends[k][i - 1] : tip;
            if (i) {
                auto* const beside = frame.local<IceHit>(0x250);
                beside->clear();
                ray->to = end;
                frame.next_call(2);
                cast_ray_in_phantom(phantom, ray, beside);
                hit = beside;
            }
            if (!hit->what) continue;
            const Vector& n = hit->normal;
            if (x87(n.x) * against[k].x + x87(n.z) * against[k].z + x87(n.y) * against[k].y < kLeast[k]) continue;
            const x87 part = hit->distance;
            const auto on_way = [&](float a, float b) { return float((x87(b) - a) * part + a); };
            found[count ? 1 : 0] = {on_way(start.x, end.x), on_way(start.y, end.y), on_way(start.z, end.z), 0};
            if (!count) {
                set(&aim.place, found[0]);
                set(&aim.direction, n);
                Vector& d = aim.direction;
                const Vector& b = along[k];
                const x87 share = x87(d.y) * b.y + x87(d.x) * b.x + x87(d.z) * b.z;
                const float by = float(share * b.y), bz = float(share * b.z);
                d.x = float(d.x - share * b.x);
                d.y = float(x87(d.y) - by);
                d.z = float(x87(d.z) - bz);
                make_unit(&d, float(zge::square_root(x87(d.z) * d.z + x87(d.x) * d.x + x87(d.y) * d.y)));
            }
            ++count;
        }
        aim.shown = count != 0;
        if (count < 2) continue;
        const x87 x = x87(found[0].x) - start.x, y = x87(found[0].y) - start.y, z = x87(found[0].z) - start.z;
        const Vector e{float(x87(found[1].x) - found[0].x), float(x87(found[1].y) - found[0].y), float(x87(found[1].z) - found[0].z), 0};
        const Vector c{float(e.z * y - e.y * z), float(z * e.x - e.z * x), float(e.y * x - y * e.x), 0};
        Vector& d = aim.direction;
        d = {float(x87(c.y) * e.z - x87(c.z) * e.y), float(x87(c.z) * e.x - x87(e.z) * c.x), float(x87(e.y) * c.x - x87(c.y) * e.x), 0};
        make_unit(&d, float(zge::square_root(x87(d.x) * d.x + x87(d.y) * d.y + x87(d.z) * d.z)));
        // The place on the wall that is nearest to him.
        const x87 ax = x87(m.place.x) - found[0].x, ay = x87(m.place.y) - found[0].y;
        const float az = float(x87(m.place.z) - found[0].z);
        const x87 off = ax * d.x + x87(az) * d.z + ay * d.y;
        const float dy = float(off * d.y), dz = float(off * d.z), px = float(ax - off * d.x);
        aim.place.x = float(x87(px) + found[0].x);
        aim.place.y = float(ay - dy + found[0].y);
        aim.place.z = float(x87(az) - dz + found[0].z);
    }
}

// ---- hail -------------------------------------------------------------------------------------------------------------------------------
// The direction of his hand comes from the commands; with a target it leads and lifts the shot.
void Iceman::throw_hail(float) {
    static const float kHalf = 0.5f, kDegrees = 0.00549316406f, kPerRadian = 10430.3779f, kZero = 0;
    static const volatile float kMinus = -1;
    constexpr uint32_t kHail = 10;
    const Mover& m = *mover;
    const StackObject<Vector> hand;
    port::virtual_call<void>(this, 29, hand.get());
    Matrix& aim = at<Matrix>(this, 0x1560);
    const addr c = guest::to_guest(own_commands.get());
    aim = guest::ref<Matrix>(c + 0x8e0);
    float &pitch = at<float>(this, 0x15a4), &yaw = at<float>(this, 0x15a0);
    yaw = guest::ref<float>(c + 0x920);
    pitch = guest::ref<float>(c + 0x924);
    void* const targets = guest::ptr<uint8_t>(c + 0x980);
    const auto aim_at = [&](Targetable* target) {
        const uint32_t entity = port::virtual_call<uint32_t>(targets, 21);
        struct Lead { Vector place, velocity, from; float speed, unknown_34[3]; };
        const StackObject<Lead> lead;
        set(&lead->from, *hand);
        void* const hail = projectile_kind(kHail);
        lead->speed = float(port::virtual_call<x87>(hail, 1));
        target->read_place(&lead->place);
        read_velocity_of_target(own_commands.get(), entity, &lead->velocity);
        const StackObject<Vector> meeting, way;
        lead_target(lead.get(), meeting.get());
        way->x = float(x87(meeting->x) - hand->x);
        way->y = float(x87(meeting->y) - hand->y);
        way->z = float(x87(meeting->z) - hand->z);
        const auto square = [&] { return x87(way->x) * way->x + x87(way->z) * way->z + x87(way->y) * way->y; };
        const float distance = float(zge::square_root(square()));
        const float seconds = float(distance / port::virtual_call<x87>(hail, 1));
        const x87 fall = port::virtual_call<x87>(hail, 10) * (x87(seconds) * seconds) * kHalf;
        way->y = float(way->y - fall);
        if (zge::absolute(float(square())) < kNothing) return;
        limit_direction(way.get(), &m.axes.row[2], way.get(), hail_angle);
        // Into his own directions.
        const StackMatrix axes;
        Matrix& own = *axes.get();
        own.row[0] = m.axes.row[0];
        own.row[1] = m.axes.row[1];
        own.row[2] = m.axes.row[2];
        own.row[3] = {};
        invert_matrix(&own, &own);
        const Vector v = *way;
        const auto part = [&](float Vector::* a) { return (own.row[0].*a * v.x + own.row[1].*a * v.y) + (own.row[2].*a * v.z + own.row[3].*a); };
        *way = {part(&Vector::x), part(&Vector::y), part(&Vector::z), part(&Vector::w)};
        look_along(&aim, way.get());
        const int32_t up = int16_t(int32_t(float(arc_sine(-x87(way->y)) * kPerRadian)));
        yaw = 0;
        way->y = 0;
        pitch = float(x87(up) * kDegrees);
        if (zge::absolute(float(x87(way->x) * way->x + x87(way->z) * way->z)) < kNothing) return;
        const x87 length = zge::square_root(square());
        if (length <= kZero) {
            const Vector ones{1, 1, 1, 1};
            zge::normalize(way.get(), &ones);
        } else {
            const x87 one = kOne / length;
            way->x = float(one * way->x);
            way->y = float(one * way->y);
            way->z = float(one * way->z);
        }
        const x87 side = x87(int32_t(int16_t(angle_of_cosine(way->z)))) * kDegrees;
        yaw = float(side);
        if (way->x < kZero) yaw = float(side * kMinus);
    };
    if (auto* const target = port::virtual_call<Targetable*>(targets, 23)) aim_at(target);

    if (!unknown_1544) return;
    unknown_1544 = 0;
    at(this, 0x1548) = 1;
    const StackMatrix world;
    const Matrix& a = m.axes;
    const auto turned = [&](const Vector& v, float Vector::* k) { return (a.row[0].*k * v.x + a.row[1].*k * v.y) + a.row[2].*k * v.z; };
    for (uint32_t i = 0; i < 3; ++i) {
        const Vector v = aim.row[i];
        set(&world.get()->row[i], {turned(v, &Vector::x), turned(v, &Vector::y), turned(v, &Vector::z), 0});
    }
    const Vector v = aim.row[3];
    const auto placed = [&](float Vector::* k) { return ((a.row[3].*k + a.row[0].*k * v.x) + a.row[1].*k * v.y) + a.row[2].*k * v.z; };
    set(&world.get()->row[3], {placed(&Vector::x), placed(&Vector::y), placed(&Vector::z), 0});
    const StackObject<Quaternion> turn;
    turn_of_matrix(turn.get(), world.get());
    const float damage = tuning_array<float>(kHailUpgrades, upgrade_of(who, 2));
    throw_projectile(kHail, hand.get(), turn.get(), 0, this, 0, damage, guest::to_guest(this) + 0x1030);
    play_voice(&at<Voice>(this, 0xdb8), guest::to_guest(position()), 0, 0, 1);
}

// Three random numbers are used up although nothing needs them any more; the game would go on differently without.
const Vector* place_of_wound(Entity* e) {
    for (uint32_t i = 0; i < 3; ++i) next_random();
    return e->position();
}
} // namespace xmn::heroes
