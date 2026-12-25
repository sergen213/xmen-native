// Wolverine's blows: spheres on his hands and feet, and what they meet.
#include "heroes/hero_body.h"
#include "heroes/mission.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kOne = 1;
constexpr uint32_t kNoLimb = 9999, kHitList = 6;       // whom this blow has hit
constexpr uint32_t kHandR = "Hand_R"_id, kHandL = "Hand_L"_id;
struct FightTuning {
    static constexpr original::Tuning<uint8_t> along_arms{0x8d7f58}, aims_throws{0x8c65b4};
    static constexpr original::Tuning<float> length{0x8d7f40}, thing_distance{0x8c64d0}, wall_distance{0x8c64e8}, throw_in_fury{0x8c656c}, fury_per_hit{0x8c668c};
    static constexpr original::Tuning<float> throw_ahead[2] = {{0x8c650c}, {0x8c653c}}, throw_up[2] = {{0x8c6524}, {0x8c6554}}; // forwards, upwards
    static constexpr original::Tuning<uint8_t> cuts_by_damage{0x8c6608};
    static constexpr original::Tuning<float> cut_factor{0x8c6614};
};
// Tuning of light and heavy blows.
struct Shake { port::addr enabled, duration, period[3], magnitude[3], focus; };
constexpr Shake kShakes[2] = {{0x8c6710, 0x8c671c, {0x8c6734, 0x8c674c, 0x8c6764}, {0x8c677c, 0x8c6794, 0x8c67ac}, 0x8c67c4}, {0x8c67dc, 0x8c67e8, {0x8c6800, 0x8c6818, 0x8c6830}, {0x8c6848, 0x8c6860, 0x8c6878}, 0x8c6890}};
struct PadShake { port::addr enabled, left, right, milliseconds; };
constexpr PadShake kPadShakes[2] = {{0x8c6950, 0x8c695c, 0x8c6974, 0x8c698c}, {0x8c69a4, 0x8c69b0, 0x8c69c8, 0x8c69e0}};
float number(port::addr at) { return guest::ref<float>(at); }

// What the physics finds on the way of a sphere.
struct Contacts {
    uint32_t table;
    float nearest;
    uint8_t unknown_08[8];
    PhysicsArray<ContactPoint> found;
    uint8_t unknown_1c[4];
    ContactPoint room[8];
};
static_assert(offsetof(Contacts, found) == 0x10 && offsetof(Contacts, room) == 0x20);
struct Way { Vector to; float unknown_10[2]; };

Vector three(const Vector& v) { return {v.x, v.y, v.z, 0}; }
void set(Vector& v, x87 x, x87 y, x87 z) {
    v.x = float(x);
    v.y = float(y);
    v.z = float(z);
}
uint32_t attack_sound(const uint8_t* attack) { return attack ? guest::ref<uint32_t>(guest::to_guest(attack) + 0x40) : 0; }
uint8_t* attack_sounds(Wolverine* w) { return guest::ref<Ptr<uint8_t>>(guest::to_guest(w) + 0xd68).get(); }
struct FighterDefinition {
    uint8_t unknown_000[0x78], unknown_78, unknown_79[0x7e3];
    uint32_t shows_hits, light_hit, medium_hit, heavy_hit;
    float least_damage, medium_damage, heavy_damage;
};
static_assert(offsetof(FighterDefinition, shows_hits) == 0x85c);
}

struct Wolverine::Contact {
    uint32_t limb;                                 // 0 to 6
    const Vector* limb_place;
    const uint8_t* attack;                         // its definition; may be missing
    const ContactPoint* point;
    const Vector *place, *normal;                  // the same as in `point`, for sounds
    uint32_t body, group;                          // 0: a phantom
    bool shallow;                                  // made of something without a sound of its own
    float seconds;
    bool shakes = false;
};

// ---- one step of a blow ------------------------------------------------------------------------------------------------------
void Wolverine::choose_sphere() {
    constexpr uint32_t kNone = ~0u;
    void* const world = original::physics();
    const uint32_t wanted = sphere_size;
    if (wanted == present_sphere) return;
    const auto sphere = [&](uint32_t i) { return guest::ptr<uint8_t>(guest::to_guest(hit_spheres[i].get())); };
    if (present_sphere != kNone) original::remove_phantom(world, sphere(present_sphere));
    if (wanted != kNone) original::add_phantom(world, sphere(wanted));
    present_sphere = wanted;
}
void Wolverine::fight(float seconds) {
    constexpr uint32_t kNone = ~0u;
    const uint8_t* const attack = controls()->attack.get();
    uint32_t limbs = unknown_538;
    const uint32_t skeleton = original::skeleton(model());
    renew_hit_spheres();
    for (uint32_t i = 0; i < 7; ++i)
        if (!(limbs >> i & 1)) swings[i].valid = 0;
    if (!limbs) {
        if (present_sphere != kNone) {
            original::remove_phantom(original::physics(), guest::ptr<uint8_t>(guest::to_guest(hit_spheres[present_sphere].get())));
            present_sphere = kNone;
        }
        uint32_t& swings_now = guest::ref<uint32_t>(guest::to_guest(this) + 0xf64);
        if (port::virtual_call<uint32_t>(this, 66) && swings_now) unknown_f68 = 0;
        swings_now = 0;
    }
    for (uint32_t limb = take_lowest_bit(&limbs); limb != kNoLimb; limb = take_lowest_bit(&limbs)) {
        choose_sphere();
        PhysicsObject* const sphere = present_sphere == kNone ? nullptr : hit_spheres[present_sphere].get();
        const uint32_t name = guest::ref<uint32_t>(original::kLimbs + limb * 4);
        const StackObject<Vector> place;
        original::bone_point(skeleton, original::find_bone(skeleton, name), original::kOrigin, place.get(), 0);
        struct Limb { uint32_t name; Ptr<const Vector> place; };
        const port::Temporary<Limb> moved;
        *moved = {name, {guest::to_guest(place.get())}};
        original::move_limb(guest::ptr<uint8_t>(guest::to_guest(this) + 0x30), &*moved);
        const StackObject<Way> way;
        way->unknown_10[0] = way->unknown_10[1] = 1.1920929e-07f;
        way->to = three(*place);
        const StackObject<Vector> from, front;
        *from = swings[limb].valid ? three(swings[limb].last) : way->to;
        read_front(front.get());

        // The spheres are at the ends of the claws.
        Vector direction = three(*front);
        if (FightTuning::along_arms && (name == kHandL || name == kHandR)) {
            const StackObject<Vector> elbow;
            original::bone_point(skeleton, original::find_bone(skeleton, name == kHandR ? "LowArm_R"_id : "LowArm_L"_id), original::kOrigin, elbow.get(), 0);
            set(direction, x87(place->x) - elbow->x, x87(place->y) - elbow->y, x87(place->z) - elbow->z);
            const x87 part = kOne / zge::square_root(x87(direction.x) * direction.x + x87(direction.z) * direction.z + x87(direction.y) * direction.y);
            set(direction, direction.x * part, direction.y * part, part * direction.z);
        }
        const float length = FightTuning::length;
        const Vector offset{length * direction.x, length * direction.y, length * direction.z, 0};
        for (Vector* const v : {from.get(), &way->to}) *v = {v->x + offset.x, v->y + offset.y, v->z + offset.z, v->w + offset.w};

        const StackObject<Contacts> contacts;
        contacts->table = original::kContactsTable;
        contacts->nearest = 3.40282347e+38f;
        contacts->found = {{guest::to_guest(&contacts->room[0])}, 0, 0x80000008};
        uint8_t* const world = guest::ptr<uint8_t>(guest::to_guest(original::physics()));
        const port::addr sphere_at = guest::to_guest(sphere);
        original::set_phantom_place(guest::ptr<uint8_t>(sphere_at), from.get(), 0);
        original::cast_shape(world, sphere_at + 0x14, way.get(), contacts.get(), 0);
        if (contacts->found.count <= 0) original::find_contacts(world, sphere_at + 0x14, guest::ref<uint32_t>(guest::to_guest(world) + 0x74), contacts.get());
        const int32_t count = contacts->found.count;
        if (count > 0) has_met |= 1;
        for (int32_t i = 0; i < count; ++i) {
            const StackObject<Vector> at, normal;
            const ContactPoint& p = contacts->found.data.get()[i];
            Contact c{limb, place.get(), attack, &p, at.get(), normal.get(), 0, 0, false, seconds};
            meet(c);
        }
        swings[limb].last.x = place->x;
        swings[limb].last.y = place->y;
        swings[limb].last.z = place->z;
        swings[limb].valid = 1;
        if (int32_t(contacts->found.room) >= 0) original::free_physics(guest::to_guest(contacts->found.data.get()), (contacts->found.room & 0x3fffffff) * sizeof(ContactPoint), 0x14);
    }
    uint32_t* const strike = unknown_4dc.get();
    if (strike[6] && !strike[4]) strike[6] = 0;
}

// ---- what it has met -------------------------------------------------------------------------------------------------------------
void Wolverine::meet(Contact& c) {
    const ContactPoint& p = *c.point;
    if (c.attack) {
        const float reach_now = reach;
        const Vector d{p.place.x - c.limb_place->x, p.place.y - c.limb_place->y, p.place.z - c.limb_place->z, p.place.w};
        if (x87(d.x * d.x + d.y * d.y + d.z * d.z) > x87(reach_now) * reach_now) return;
    }
    Collidable* const other = p.other.get();
    Entity* who = other->kind == Collidable::Phantom ? guest::ptr<Entity>(original::entity_of(other)) : nullptr;
    const bool found = who && who != this;
    if (!found) {
        if (other->kind != Collidable::Body || !other->owner()) return;
        c.body = other->owner();
        c.group = original::group_of_body(c.body);
        const port::Temporary<uint32_t> sound;
        original::read_material(guest::ref<uint32_t>(guest::to_guest(other)), guest::ref<uint32_t>(guest::to_guest(&p) + 0x2c), &*sound);
        c.shallow = !*sound;
        who = original::entity_of_group(c.group);
    }
    auto* const fighter = static_cast<Fighter*>(original::dynamic_cast_(who, 0, original::kEntityType, original::type_of(Kind::Fighter), 0));
    const auto copy = [](const Vector* to, const Vector& v) { set(const_cast<Vector&>(*to), v.x, v.y, v.z); };
    copy(c.place, p.place);
    copy(c.normal, p.normal);
    constexpr uint32_t kLies = 1, kFalls = 2;
    const auto state = [&] { return guest::ref<uint32_t>(guest::to_guest(fighter) + 0x544); };
    const uint32_t object = guest::to_guest(who);
    if (fighter && found && state() != kFalls) {
        original::show_hit(1, c.body, fighter, guest::ref<uint32_t>(guest::to_guest(&p) + 0x2c), c.place, c.normal, 0);
        if ((only_victim && only_victim != object) || was_hit(kHitList, object)) return;
        unknown_534 &= ~(1u << (c.limb & 31));
    } else if (c.group && was_hit(kHitList, c.group)) return;

    if (!fighter) {
        const x87 x = x87(p.place.x) - c.limb_place->x, y = x87(p.place.y) - c.limb_place->y, z = x87(p.place.z) - c.limb_place->z;
        const x87 distance = zge::square_root(x * x + z * z + y * y);
        if (void* const damageable = original::dynamic_cast_(who, 0, original::kEntityType, original::kDamageableType, 0)) {
            if (distance < FightTuning::thing_distance && !was_hit(kHitList, object)) hit_thing(c, object, static_cast<Health*>(damageable));
        } else if (c.group && distance < FightTuning::wall_distance) hit_wall(c);
        return;
    }
    if (fighter->health.dead() || !found) return;
    in_combat = 1;
    if (state() == kFalls) return;
    add_hit(kHitList, object);
    if (!original::evades(fighter)) c.shakes = true;
    ++unknown_10b0;
    if (original::unknown_51f5d0(fighter)) guest::ref<Ptr<Fighter>>(guest::to_guest(this) + 0xf44) = keep(fighter);
    const bool lies = state() == kLies;
    if (lies) {
        lying_victim = guest::to_guest(fighter);
        port::virtual_call<void>(fighter, 81);
        add_fury(FightTuning::fury_per_hit);
        if (attack_sound(c.attack) && !original::evades(fighter)) play_hit(c, fighter, attack_sound(c.attack), 1, 1);
    }
    if (!lies && !blocks(fighter)) hit_fighter(c, fighter, object);
    if (c.shakes) shake_pad();
}
// Some enemies hold something in front of them, and it must be in the way.
bool Wolverine::blocks(Fighter* fighter) {
    const uint32_t sides = original::blocked_sides(&fighter->damage_filter, 0);
    if (!sides) return false;
    const StackObject<Vector> his, mine;
    read_position(fighter, his.get());
    read_position(this, mine.get());
    const StackMatrix axes;
    fighter->read_orientation(axes.get());
    if (!(sides & original::side_between(his.get(), axes.get(), mine.get()))) return false;
    port::virtual_call<void>(fighter, 81);
    return true;
}
void Wolverine::play_hit(const Contact& c, Fighter* fighter, uint32_t sounds_of_hit, uint32_t which, uint32_t shows) {
    const StackObject<original::SoundRequest> r;
    r->sounds = sounds_of_hit;
    r->place = {guest::to_guest(c.place)};
    r->velocity = {guest::to_guest(&mover->velocity)};
    r->normal = {guest::to_guest(c.normal)};
    r->surface = port::virtual_call<uint32_t>(fighter, 5);
    r->model = model();
    r->other_model = fighter->model();
    r->which = which;
    original::play_attack_sound(attack_sounds(this), r.get(), shows);
}
void Wolverine::hit_fighter(Contact& c, Fighter* fighter, uint32_t object) {
    // Missions ask which blows the player has used.
    switch (c.attack ? guest::ref<uint32_t>(guest::to_guest(c.attack)) : 0) {
    case 0x4c96bc1:                                // HEAVY1
    case 0x4c96bc2: set_used(Power::RelocatingAttack, true); break;
    case 0x4e555: set_used(Power::RelocatingAttack, true); [[fallthrough]];
    case 0x4e551: case 0x4e552: case 0x4e553: case 0x4e554: set_used(Power::Heal, true); break;
    case "JABHEAVY2"_id: set_used(Power(1), true); break;
    }
    const StackObject<AttackInfo> attack;
    attack->unknown_40 = 1;
    attack->reaction = unknown_500;
    attack->unknown_4c = unknown_4fc;
    set(attack->place, c.point->place.x, c.point->place.y, c.point->place.z);
    set(attack->normal, c.point->normal.x, c.point->normal.y, c.point->normal.z);
    const StackObject<Damage> blow;
    blow->amount = blow_damage;
    blow->kind = 3;
    blow->attacker = {guest::to_guest(this)};
    blow->attack = {guest::to_guest(attack.get())};
    port::virtual_call<uint32_t>(&fighter->health, 0, blow.get(), 0u);
    port::virtual_call<void>(this, 91, object, blow.get());

    const auto& definition = *guest::ptr<FighterDefinition>(guest::to_guest(fighter->unknown_4d0.get()));
    const auto cry_of_fury = [&] {
        if (in_fury) original::play_voice(guest::ptr<Voice>(guest::to_guest(this) + 0xe70), guest::to_guest(c.place), 0, 0, 1);
    };
    if (c.attack && definition.shows_hits) {
        if (blow->amount >= definition.least_damage) {
            const StackObject<original::SoundRequest> r;
            r->sounds = attack_sound(c.attack);
            r->place = {guest::to_guest(c.place)};
            r->velocity = {guest::to_guest(&mover->velocity)};
            r->normal = {guest::to_guest(c.normal)};
            r->surface = port::virtual_call<uint32_t>(fighter, 5);
            r->model = model();
            r->other_model = fighter->model();
            const uint32_t effect = blow->amount < definition.medium_damage ? definition.light_hit : blow->amount < definition.heavy_damage ? definition.medium_hit : definition.heavy_hit;
            original::play_effect(attack_sounds(this), effect, r.get());
            original::play_attack_sound(attack_sounds(this), r.get(), 0);
            cry_of_fury();
        }
    } else if (attack_sound(c.attack) && !original::evades(fighter)) {
        play_hit(c, fighter, attack_sound(c.attack), 0, 1);
        cry_of_fury();
    }
    original::turn_towards(guest::ptr<Entity>(object), &mover->place, 1);
    guest::ref<Ptr<Fighter>>(guest::to_guest(this) + 0xf48) = keep(fighter);
    uint32_t points = points_of_class(rank_of(blow_damage));
    if (fighter->health.current() <= 0) points += points_of(fighter->unknown_4d0->name);
    original::add_points(original::kScore, points);
    if (int32_t(unknown_528) > 0) {
        original::count_victim(original::kScore);
        unknown_528 = 0;
    }
    if (throws) {
        bool thrown_before = false;
        for (uint32_t i = 0; i < thrown.count; ++i) thrown_before |= thrown.victims[i] == guest::to_guest(fighter);
        if (!thrown_before) {
            if (!throw_behaviour) {
                c.shakes = false;
                return;
            }
            throw_away(fighter);
        }
    }
    shake_camera();
}

// ---- throwing ----------------------------------------------------------------------------------------------------------------------
void Wolverine::throw_away(Fighter* fighter) {
    constexpr uint32_t kForwards = 1, kUpwards = 2, kThrown = 0x1b;
    if (thrown.count < HitList::kMost) thrown.victims[thrown.count++] = guest::to_guest(fighter);
    const StackObject<Vector> from, his, way, start, speed;
    read_position(fighter, from.get());
    const bool known = throws == kForwards || throws == kUpwards;
    const uint32_t kind = throws == kUpwards;
    if (known) {
        start->z = FightTuning::throw_ahead[kind];
        start->y = -FightTuning::throw_up[kind];
    }
    read_position(fighter, his.get());
    way->x = float(x87(his->x) - mover->place.x);
    way->z = float(x87(his->z) - mover->place.z);
    if (zge::absolute(float(x87(way->x) * way->x + x87(way->z) * way->z)) < kNothing) {
        const Vector& ahead = mover->axes.row[2];
        set(*way, ahead.x, ahead.y, ahead.z);
    } else {
        const x87 part = kOne / zge::square_root(x87(way->x) * way->x + x87(way->y) * way->y + x87(way->z) * way->z);
        set(*way, part * way->x, part * way->y, part * way->z);
    }
    if (!(FightTuning::aims_throws && aim_throw(from.get(), way.get(), start.get(), speed.get())) && known) {
        const float ahead = FightTuning::throw_ahead[kind], rise = FightTuning::throw_up[kind];
        const Vector& up = guest::ref<Vector>(original::kUp);
        const float z = float(x87(ahead) * way->z), up_y = float(x87(up.y) * rise), up_z = float(x87(up.z) * rise);
        set(*speed, x87(up.x) * rise + x87(way->x) * ahead, up_y + x87(way->y) * ahead, x87(up_z) + z);
        if (in_fury) {
            const x87 more = float(FightTuning::throw_in_fury);
            set(*speed, speed->x * more, more * speed->y, more * speed->z);
        }
    }
    struct Throw {
        Vector from, speed;
        uint32_t behaviour;
        uint8_t unknown_24[0x18];
        Ptr<Wolverine> thrower;
    };
    static_assert(offsetof(Throw, thrower) == 0x3c);
    const StackObject<Throw> t;
    set(t->speed, speed->x, speed->y, speed->z);
    read_position(fighter, &t->from);
    t->thrower = keep(this);
    t->behaviour = throw_behaviour;
    void* const room = original::allocate_behaviour(0x50);
    const auto& definition = *guest::ptr<FighterDefinition>(guest::to_guest(fighter->unknown_4d0.get()));
    void* const behaviour = room ? original::make_throw(room, t.get(), definition.unknown_78) : nullptr;
    original::start_behaviour(fighter->actions.get(), kThrown, behaviour);
    original::release_behaviour(behaviour);
}

// ---- things and walls ---------------------------------------------------------------------------------------------------------------
void Wolverine::hit_thing(Contact& c, uint32_t object, Health* damageable) {
    static const float kSpeed = 10;                // when the limb has just begun to move
    add_hit(kHitList, object);
    const StackObject<HitPlace> hit;
    set(hit->place, c.point->place.x, c.point->place.y, c.point->place.z);
    const Swing& s = swings[c.limb];
    if (s.valid) {
        const float part = float(x87(kOne) / c.seconds), z = float(x87(c.limb_place->z) - s.last.z);
        set(hit->direction, (x87(c.limb_place->x) - s.last.x) * part, x87(part) * (x87(c.limb_place->y) - s.last.y), x87(part) * z);
    } else {
        const Vector& ahead = mover->axes.row[2];
        set(hit->direction, x87(ahead.x) * kSpeed, x87(ahead.y) * kSpeed, x87(ahead.z) * kSpeed);
    }
    hit->unknown_40 = ~0u;
    const StackObject<Damage> blow;
    blow->amount = blow_damage;
    blow->kind = 3;
    blow->attacker = {guest::to_guest(this)};
    blow->hit = {guest::to_guest(hit.get())};
    port::virtual_call<uint32_t>(damageable, 0, blow.get(), 0u);
    if (const uint32_t sound = attack_sound(c.attack)) {
        const StackObject<original::SoundRequest> r;
        r->surface = ground_sound();
        r->sounds = sound;
        r->place = {guest::to_guest(c.place)};
        r->velocity = {guest::to_guest(&mover->velocity)};
        r->normal = {guest::to_guest(c.normal)};
        original::play_attack_sound(attack_sounds(this), r.get(), 1);
    }
    shake_pad();
}
uint32_t Wolverine::ground_sound() {
    const port::addr ground = guest::to_guest(mover.get()) + 0x280;
    return original::sound_of_ground(guest::ref<uint32_t>(ground + 0x7c), guest::ref<uint32_t>(ground + 0x78));
}
// Walls sound and spark; the floor only when it has a sound of its own.
void Wolverine::hit_wall(Contact& c) {
    static const float kUpright = 0.707f;
    add_hit(kHitList, c.group);
    bool sparks = !c.shallow;
    if (unknown_530) c.shakes = true;
    else {
        const Vector& n = c.point->normal;
        const float level = n.x * 0.0f + n.y * -1.0f + n.z * 0.0f;
        if (zge::absolute(level) < kUpright) {
            if (c.shallow) return;
            c.shakes = true;
            sparks = true;
        }
    }
    if (sparks) {
        if (const uint32_t sound = attack_sound(c.attack)) original::play_whistle(attack_sounds(this), sound, c.place, guest::to_guest(&mover->velocity), guest::to_guest(c.normal), ground_sound(), 0);
        const uint32_t name = guest::ref<uint32_t>(original::kLimbs + c.limb * 4);
        const uint32_t scene = name == kHandR ? "Wolverine_Slash_Concrete_Hand_R"_id : name == kHandL ? "Wolverine_Slash_Concrete_Hand_L"_id : 0;
        if (const void* const definition = original::find_director(scene)) {
            Director* const d = new_free_director(definition);
            d->model = model();
            d->unknown_3c = 0;
            d->start();
        }
    }
    if (c.shakes) shake_pad();
}

// ---- what the player feels --------------------------------------------------------------------------------------------------------------
void Wolverine::shake_pad() {
    const PadShake& s = kPadShakes[blow_is_heavy == 1];
    if (guest::ref<uint8_t>(s.enabled)) port::virtual_call<void>(controls(), 46, number(s.left), number(s.right), int32_t(x87(number(s.milliseconds))));
}
void Wolverine::shake_camera() {
    if (blow_is_heavy > 1 || !shakes_camera) return;
    const Shake& s = kShakes[blow_is_heavy];
    if (!guest::ref<uint8_t>(s.enabled)) return;
    shakes_camera = 0;
    void* const view = original::view_of(guest::ref<uint32_t>(guest::to_guest(camera.get()) + 0xd8));
    void* const room = zge::operator_new(0x40);
    void* const shake = room ? original::make_shake(room, number(s.duration), number(s.period[0]), number(s.period[1]), number(s.period[2]), number(s.magnitude[0]), number(s.magnitude[1]), number(s.magnitude[2]), number(s.focus)) : nullptr;
    add_shake(view, shake);
}

// ---- wounds ---------------------------------------------------------------------------------------------------------------------------
// They open one after the other, at the front or at the back.
void Wolverine::open_wound(Damage* damage) {
    constexpr uint8_t kFront[] = {0, 3, 1, 6, 2, 4, 5, 7}, kBack[] = {8, 9, 10};
    auto* const fighter = static_cast<Fighter*>(original::dynamic_cast_(damage->attacker.get(), 0, original::kEntityType, original::type_of(Kind::Fighter), 0));
    if (!fighter) return;
    const StackObject<Vector> his;
    read_position(fighter, his.get());
    const Vector &at = mover->place, &ahead = mover->axes.row[2];
    const x87 in_front = (x87(his->z) - at.z) * ahead.z + (x87(his->y) - at.y) * ahead.y + (x87(his->x) - at.x) * ahead.x;
    uint32_t wound;
    if (in_front > 0) {
        wound = kFront[next_front_wound++];
        if (next_front_wound > 7) next_front_wound = 0;
    } else {
        wound = kBack[next_back_wound++];
        if (next_back_wound > 2) next_back_wound = 0;
    }
    const float by = FightTuning::cuts_by_damage ? float(damage->amount / health.maximum() * float(FightTuning::cut_factor)) : 1.0f;
    wounds[wound]->change(by);
}
} // namespace xmn::heroes
