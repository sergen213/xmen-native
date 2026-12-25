#include "world/weapons.h"
#include "world/geometry.h"

namespace xmn::world {
namespace {
x87 length_xzy(const Vec& v) { return root((v.x * x87(v.x) + v.z * x87(v.z)) + v.y * x87(v.y)); }

Vec muzzle_place(const ProjectileWeapon* w, const Vec& own) {
    if (w->muzzle)
        if (const addr bone = original::find_child(w->owner->call<addr>(6), w->muzzle)) return original::matrix_of_child(bone)->position;
    return {float(own.x + x87(0)), float(own.y + x87(-0.5f)), float(own.z + x87(0)), 0};
}
// A turn around the line of fire moves the point 19 metres ahead aside: less than half a metre when the shot shall hit, up to one otherwise.
Vec spread(const Vec& from, const Vec& toward, bool hits) {
    Vec ahead = difference(toward, from), side;
    x87 z;
    if (const x87 length = length_xzy(ahead); length > 0) {
        const x87 part = 1 / length;
        ahead.x = ahead.x * part;
        ahead.y = ahead.y * part;
        z = ahead.z * part;
    } else {
        normalize(ahead, length);
        z = ahead.z;
    }
    ahead = {float(ahead.x * x87(19)), float(ahead.y * x87(19)), float(z * 19), 0};
    const x87 none = ahead.y * x87(0);
    side = {float(none - ahead.z * x87(-1)), float(ahead.z * x87(0) - ahead.x * x87(0)), float(ahead.x * x87(-1) - none), 0};
    normalize(side, root((side.z * x87(side.z) + side.y * x87(side.y)) + side.x * x87(side.x)));
    const float angle = int16_t(next_random()) * x87(kRadiansPerStep);
    const x87 part = random_part();
    const float radius = (hits ? part : part + 1) * 0.5f;
    const float aside = zge::cosine(angle) * radius, up = zge::sine(angle) * radius;
    side = scaled(side, aside);
    const x87 flat = up * x87(0);
    const float down = -up, flat_z = flat;
    const float ahead_z = ahead.z + x87(from.z);
    Vec to{float(side.x + (ahead.x + x87(from.x))), float(side.y + (ahead.y + x87(from.y))), float(side.z + x87(ahead_z)), 0};
    return {float(flat + to.x), float(down + x87(to.y)), float(flat_z + x87(to.z)), 0};
}
}

int will_hit(ProjectileWeapon* w) {
    return !w->sure_misses && !(random_part() > w->hit_chance);
}
int meeting_place(Vec* to, const Vec* from, float speed, const Vec* target, const Vec* velocity) {
    const Vec& v = *velocity;
    const float a = v.x * x87(v.x) + v.y * x87(v.y) + v.z * x87(v.z) - speed * x87(speed);
    if (near_zero(a)) return 0;
    const x87 x = target->x - x87(from->x), y = target->y - x87(from->y), z = target->z - x87(from->z);
    const x87 twice = x * v.x + z * v.z + y * v.y;
    const x87 b_exact = twice + twice;
    const float b = b_exact;
    const float inside = b_exact * b - (z * z + y * y + x * x) * a * 4;
    x87 root = 0;
    if (!near_zero(inside)) {
        if (inside < 0) return 0;
        root = world::root(absolute(inside));
    }
    const x87 below = x87(a) + a;
    const float first = (root - b) / below;
    x87 time = (-x87(b) - root) / below;
    if (!(time > 0)) {
        if (!(first > 0)) return 0;
        time = first;
    } else if (first > 0 && first < time) time = first;
    to->x = time * v.x + target->x;
    to->y = time * v.y + target->y;
    to->z = time * v.z + target->z;
    return 1;
}
int shoot(ProjectileWeapon* w, AIEntity* target) {
    AIEntity* const owner = w->owner.get();
    if (!w->loaded) {
        if (!w->sounds->shot) return 0;
        const addr sound = w->sounds->shot + 4;
        const Vec* const where = original::voice_place(owner, guest::ref<addr>(guest::to_guest(owner) + 0x64));
        if (w->sound.since != -1 && w->sound.since < guest::ref<float>(sound + 0x34)) return 0; // too soon
        original::start_sound(&w->sound, sound, 0, where, 0, 0, 0, 0, 0, 0, 0, 1, 0);
        original::play_sound(guest::ptr(sound + 0x2c), where, 0, 0, 1.0f);
        w->sound.flags |= 1;
        w->sound.since = 0;
        return 0;
    }
    Local<Vec> goal, own, muzzle, aim, direction, rotation;
    *goal = {};
    *own = {};
    if (const Vec* const p = target->call<const Vec*>(13)) goal->x = p->x, goal->y = p->y, goal->z = p->z;
    if (const Vec* const p = owner->call<const Vec*>(13)) own->x = p->x, own->y = p->y, own->z = p->z;
    // The fourth word of the muzzle's place is garbage in the original; it travels through the sound into the picture of the shot.
    *muzzle = muzzle_place(w, *own);
    muzzle->w = 0;
    if (auto* const character = original::cast<AIEntity>(target, original::kCharacterType)) {
        const Vec& moves = original::character_velocity(character);
        w->target_velocity.x = moves.x;
        w->target_velocity.y = moves.y;
        w->target_velocity.z = moves.z;
        character->call<void>(32, &*goal);
    } else {
        w->target_velocity = {};
        goal->y = goal->y + x87(-1);
    }
    *aim = {};
    if (w->does_not_lead || !meeting_place(&*aim, &*muzzle, w->speed, &*goal, &w->target_velocity)) *aim = *goal;
    if (w->shoots_level) aim->y = muzzle->y;
    *aim = spread(*muzzle, *aim, w->next_hits != 0);
    *direction = difference(*aim, *muzzle);
    normalize(*direction, length_xzy(*direction));
    Local<Matrix> turned;
    basis_along(&*turned, &*direction);
    original::rotation_of(&*rotation, &*turned);
    original::throw_projectile(w->projectile, &*muzzle, &*rotation, 0, owner, target, w->damage, 0);
    port::garbage(guest::ptr(original::newest_projectile() + 0xdc), 4);
    --w->loaded;
    ++w->fired;
    if (w->sure_misses) --w->sure_misses;
    w->next_hits = will_hit(w);
    if (w->sounds->shot) {
        const addr sound = w->sounds->shot + 4;
        if (w->sound.since == -1 || !(w->sound.since < guest::ref<float>(sound + 0x34))) {
            original::start_sound(&w->sound, sound, 1, &*own, 0, !(w->sound_is_flat & 1), 1, 0, 0, 0, 0, 1, 0);
            w->sound.flags |= 1;
            w->sound.since = 0;
        }
    }
    return 1;
}
} // namespace xmn::world
