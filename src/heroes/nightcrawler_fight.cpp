// Nightcrawler's blows: one sphere that follows his hands and feet.
#include "heroes/hero_parts.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
using port::addr;
const float kOne = 1, kNothing = 9.99999975e-06f;
struct Contacts {                                  // what the physics finds on the way of a sphere
    uint32_t table;
    float nearest;
    uint8_t unknown_08[8];
    PhysicsArray<ContactPoint> found;
    uint8_t unknown_1c[4];
    ContactPoint room[8];
};
struct Way { Vector to; float unknown_10[2]; };
constexpr uint32_t kLimbPlace = 0x50, kFrom = 0x80, kWay = 0xd0; // in the frame of fight()
}

void Nightcrawler::fight(float seconds) {
    constexpr uint32_t kNoLimb = 9999;
    const Frame frame = Frame::aligned(0x350);
    uint32_t limbs = unknown_538;
    frame.next_call(0);
    const uint32_t my_model = model();
    frame.next_call(1);
    const uint32_t bones = original::skeleton(my_model);
    for (uint32_t i = 0; i < 7; ++i)
        if (!(limbs >> i & 1)) swings[i].valid = 0;
    uint8_t* const sphere = unknown_f6c.get();
    void* const world = original::physics();
    frame.next_call(1);
    original::add_phantom(world, sphere);
    Vector *const place = frame.local<Vector>(kLimbPlace), *const from = frame.local<Vector>(kFrom), *const front = frame.local<Vector>(0x100);
    Way* const way = frame.local<Way>(kWay);
    auto* const contacts = frame.local<Contacts>(0x1b0);
    for (uint32_t limb = take_lowest_bit(&limbs); limb != kNoLimb; limb = take_lowest_bit(&limbs)) {
        const uint32_t name = guest::ref<uint32_t>(original::kHandBones + limb * 4);
        frame.next_call(2);
        const uint32_t bone = original::find_bone(bones, name);
        frame.next_call(7);
        original::bone_point(bones, bone, original::kOrigin, place, 0);
        struct Limb { uint32_t name; Ptr<const Vector> place; };
        Limb* const moved = frame.local<Limb>(0xc8);
        *moved = {name, keep<const Vector>(place)};
        frame.next_call(1);
        original::move_limb(guest::ptr<uint8_t>(guest::to_guest(this) + 0x30), moved);
        way->unknown_10[0] = way->unknown_10[1] = 1.1920929e-07f;
        way->to = {place->x, place->y, place->z, 0};
        frame.inside(1, [&] { read_front(front); });
        Swing& swing = swings[limb];
        *from = swing.valid ? Vector{swing.last.x, swing.last.y, swing.last.z, 0} : way->to;
        for (Vector* const v : {from, &way->to}) *v = {v->x + 0.1f * front->x, v->y + 0.1f * front->y, v->z + 0.1f * front->z, 0};

        contacts->table = original::kContactsTable;
        contacts->nearest = 3.40282347e+38f;
        contacts->found = {{guest::to_guest(&contacts->room[0])}, 0, 0x80000008};
        frame.next_call(2);
        original::set_phantom_place(sphere, from, 0);
        frame.next_call(4);
        original::cast_shape(world, guest::to_guest(sphere) + 0x14, way, contacts, 0);
        for (int32_t i = 0; i < contacts->found.count; ++i) meet(frame, limb, &contacts->found.data.get()[i], seconds);
        swing.last.x = place->x;
        swing.last.y = place->y;
        swing.last.z = place->z;
        swing.valid = 1;
        frame.next_call(3);
        if (int32_t(contacts->found.room) >= 0) original::free_physics(guest::to_guest(contacts->found.data.get()), (contacts->found.room & 0x3fffffff) * sizeof(ContactPoint), 0x14);
    }
    frame.next_call(1);
    original::remove_phantom(world, sphere);
}
void Nightcrawler::meet(const Frame& frame, uint32_t limb, const ContactPoint* point, float seconds) {
    static const float kReach = 0.600000024f, kSpeed = 10; // the speed of a limb that has just begun to move
    constexpr uint32_t kLies = 1, kBlocks = 0x17b87be;
    const Vector *const limb_place = frame.local<Vector>(kLimbPlace), *const from = frame.local<Vector>(kFrom), *const to = &frame.local<Way>(kWay)->to;
    const auto cast = [&](Entity* e, addr type) {
        frame.next_call(5);
        return original::dynamic_cast_(e, 0, original::kEntityType, type, 0);
    };
    frame.next_call(1);
    auto* const who = guest::ptr<Entity>(original::entity_of(point->other.get()));
    if (!who || was_hit(limb, guest::to_guest(who))) return;
    const uint32_t bit = ~(1u << (limb & 31));
    const Vector p = point->place;
    const auto add_everywhere = [&] {
        for (uint32_t i = 0; i < std::size(hits); ++i) add_hit(i, guest::to_guest(who));
    };
    if (auto* const thing = static_cast<Destructible*>(cast(who, original::type_of(Kind::Destructible)))) {
        unknown_534 &= bit;
        const x87 x = x87(p.x) - limb_place->x, y = x87(p.y) - limb_place->y, z = x87(p.z) - limb_place->z;
        if (!(zge::square_root(x * x + z * z + y * y) < kReach)) return;
        add_everywhere();
        HitPlace* const hit = frame.local<HitPlace>(0x160);
        std::memset(static_cast<void*>(hit), 0, sizeof *hit);
        const Swing& s = swings[limb];
        hit->place.x = p.x;
        hit->place.y = p.y;
        hit->place.z = p.z;
        if (s.valid) {
            const float dz = float(x87(limb_place->z) - s.last.z), part = float(x87(kOne) / seconds);
            hit->direction.x = float((x87(limb_place->x) - s.last.x) * part);
            hit->direction.y = float((x87(limb_place->y) - s.last.y) * part);
            hit->direction.z = float(x87(dz) * part);
        } else {
            const Vector& ahead = mover->axes.row[2];
            hit->direction.x = float(x87(ahead.x) * kSpeed);
            hit->direction.y = float(x87(ahead.y) * kSpeed);
            hit->direction.z = float(x87(ahead.z) * kSpeed);
        }
        hit->unknown_40 = ~0u;
        Damage* const blow = frame.local<Damage>(0x12c);
        std::memset(static_cast<void*>(blow), 0, sizeof *blow);
        blow->amount = 10;
        blow->kind = 1;
        blow->attacker = keep<Hero>(this);
        blow->hit = keep<const HitPlace>(hit);
        frame.next_call(2);
        port::virtual_call<uint32_t>(&thing->health, 0, blow, 0u);
        return;
    }
    auto* const target = static_cast<Targetable*>(cast(who, original::kTargetableType));
    auto* const fighter = static_cast<Fighter*>(cast(who, original::type_of(Kind::Fighter)));
    frame.next_call(0);
    if (!target || !target->active()) return;
    if (fighter && guest::ref<uint32_t>(guest::to_guest(fighter) + 0x514)) return;
    unknown_534 &= bit;
    add_everywhere();
    Vector* const place = frame.local<Vector>(0xb0);
    *place = {p.x, p.y, p.z, 0};
    const auto sound = [&](uint32_t which) {
        frame.next_call(3);
        const uint32_t series = combo->now, surface = port::virtual_call<uint32_t>(who, 5);
        frame.inside(7, [&] { play_sound(series, place, &mover->velocity, surface, guest::to_guest(fighter), who, which); });
    };
    if (fighter && guest::ref<uint32_t>(guest::to_guest(fighter) + 0x544) == kLies) {
        sound(1);
        shadow_flags |= HitSomething;
        frame.next_call(0);
        original::unknown_589710(commands.get());
        frame.next_call(2);
        fighter->receive(kBlocks, original::kBlockText);
        return;
    }
    if (!cast(who, original::kDamageableType)) return;
    Vector* const push = frame.local<Vector>(0x30);
    const Vector way{float(x87(to->x) - from->x), float(x87(to->y) - from->y), float(x87(to->z) - from->z), 0};
    const float length = float(zge::square_root(x87(way.x) * way.x + x87(way.z) * way.z + x87(way.y) * way.y));
    x87 x, y;
    float z;
    if (zge::absolute(length) < kNothing) {
        const Vector& ahead = mover->axes.row[2];
        x = ahead.x;
        y = ahead.y;
        z = ahead.z;
    } else {
        const float part = float(x87(kOne) / length);
        x = x87(part) * way.x;
        y = x87(part) * way.y;
        z = float(x87(part) * way.z);
    }
    const float strength = original::blow_push;
    push->x = float(x * strength);
    push->y = float(y * strength);
    push->z = float(x87(z) * strength);
    shadow_flags |= HitSomething;
    if (!fighter) frame.inside(3, [&] { combo->hurt_thing(who, place, push); });
    else {
        frame.inside(3, [&] { combo->hurt_fighter(fighter, place, push); });
        if (!guest::ref<uint32_t>(guest::to_guest(fighter->unknown_4d0.get()) + 0x85c)) sound(0);
    }
    combo->flags |= MeleeCombo::Unknown8;
}
} // namespace xmn::heroes
