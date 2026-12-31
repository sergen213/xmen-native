#include "world/sound_slot.h"
#include "zge/bodies.h"
#include "zge/animation_player.h"
#include "zge/scene.h"
#include "world/anim_object.h"
#include "world/aiming.h"
#include "world/weapons.h"
#include "world/definitions.h"
#include "world/entity.h"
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
void construct_sound(SoundSource* s) {
    const addr sound = guest::to_guest(s);
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(sound));
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(sound + 8));
    s->since = -1;
    s->flags &= ~1;
    guest::ref<uint8_t>(sound + 0x10) &= ~1;
}
void destruct_sound(SoundSource* s) {
    const addr sound = guest::to_guest(s);
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(sound + 8));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(sound));
}
void switch_sound(SoundSource* s, const WeaponSounds* sounds, AIEntity* owner, uint32_t on) {
    if (!sounds->shot) return;
    switch_sound_at(s, sounds->shot + 4, world::voice_place(owner, owner->voice_bone), on);
}
void switch_sound_at(SoundSource* s, addr sound, const Vec* where, uint32_t on) {
    if (!sound) return;
    if (s->since != -1 && s->since < guest::ref<float>(sound + 0x34)) return; // too soon
    if (!uint8_t(on) && !(s->flags & 1)) return;
    original::start_sound(s, sound, on, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    s->flags = (s->flags & ~1) | (on & 1);
    s->since = 0;
}
// ---- the component
ProjectileWeapon* construct_gun(ProjectileWeapon* w, uint32_t figure, uint32_t second_name, uint32_t bone, WeaponSounds* sounds) {
    w->always_1 = w->shown = 1;
    w->cleared_0c = 0;
    w->owner = {};
    w->begin_time = w->end_time = 0;
    w->table = original::kProjectileWeaponTable;
    w->sounds = to_ptr(sounds);
    construct_sound(&w->sound);
    w->figure_name = figure;
    w->second_name = second_name;
    w->bone_name = bone;
    w->clip = w->loaded = 20;
    w->figure = 0;
    w->sound_is_flat &= ~1;
    w->cleared_48[0] = 0;
    w->target = {};
    w->cleared_40[0] = w->cleared_40[1] = 0;
    w->most_ammunition = 100;
    w->fire_time = w->burst_delay = 0.5f;
    w->reload_time = 1.5f;
    w->burst = 3;
    w->fired = 0;
    w->wait = 0;
    w->stops = 0;
    w->aims_ahead = 1;
    w->next_hits = 0;
    original::identity_rotation(&w->aim_turn);
    w->state = ProjectileWeapon::Ready;
    w->target_velocity = {};
    w->projectile = 14;                                    // none
    w->random_clip = w->attached = 0;
    w->hit_chance = 0;
    w->muzzle_flash = w->muzzle = 0;
    w->instance = w->bone = w->muzzle_figure = 0;
    w->shoots_level = w->does_not_lead = 0;
    return w;
}
ProjectileWeapon* destroy_gun(ProjectileWeapon* w, uint32_t free) {
    w->table = original::kProjectileWeaponTable;
    destruct_sound(&w->sound);
    if (free & 1) zge::operator_delete(w);
    return w;
}
void attach_gun(ProjectileWeapon* w, AIEntity* owner) {
    w->owner = to_ptr(owner);
    w->skeleton = original::skeleton_of(owner->model());
    if (w->figure_name) {
        w->bone = original::find_bone(w->skeleton, w->bone_name);
        w->figure = original::copy_figure(original::find_figure(w->figure_name, 0, 0), 1);
        w->instance = mesh_of_model(guest::ptr<zge::SceneObject>(w->figure));
        xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), 1);
        if (w->instance) xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(w->instance), 0, 1);
        original::attach_figure(w->figure, owner->model(), w->bone);
        original::move_figure(w->figure, &original::nowhere());
        Local<Vec> turn;
        original::rotation_of(&*turn, original::figure_rotation());
        original::turn_figure(w->figure, &*turn);
    } else w->muzzle_figure = original::find_child(owner->model(), w->bone_name);
    w->attached = 1;
    w->speed = port::virtual_call<float>(original::projectile_kind(w->projectile), 1);
    w->fired = 0;
    w->wait = 0;
    if (w->random_clip) {
        const x87 part = random_part();
        const uint32_t half = w->clip / 2;
        w->loaded = uint32_t(int32_t(float(part * half))) + half;
    } else w->loaded = w->clip;
    w->stops = 0;
    w->aims_ahead = 1;
    w->next_hits = 0;
    original::identity_rotation(&w->aim_turn);
    w->state = ProjectileWeapon::Ready;
    w->target_velocity = {};
}
void detach_gun(ProjectileWeapon* w) {
    if (!w->figure) return;
    xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(w->figure));
    xmn::zge::destroy_tree(guest::ptr<zge::SceneObject>(w->figure), 0xffff);
    w->figure = 0;
}
void show_gun_figure(ProjectileWeapon* w, uint32_t on) {
    if (w->shown == on) return;
    w->shown = on;
    if (w->figure) xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), on);
    if (w->instance) original::show_instance(w->instance, on, 1);
    if (!on) w->state = ProjectileWeapon::Hidden;
    else if (w->state == ProjectileWeapon::Hidden) w->state = ProjectileWeapon::Ready;
}
void aim_axes(addr component, Matrix* to) { set_axes(to, guest::ref<Vec>(component + offsetof(ProjectileWeapon, aim_turn))); }
void set_gun_hidden(ProjectileWeapon* w, uint32_t hidden) {
    if (w->figure) xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), hidden);
}
int fire_on(ProjectileWeapon* w, AIEntity* target) {
    if (w->state != ProjectileWeapon::Ready) return 0;
    guest::ref<uint32_t>(guest::to_guest(&w->sound_is_flat)) |= 1;
    w->target = to_ptr(target);
    const int fired = w->call<int>(10, target);
    if (fired) w->wait = w->fire_time, w->state = ProjectileWeapon::FiresOn;
    return fired;
}
void animate_gun(ProjectileWeapon* w, uint32_t name, uint32_t blend, uint32_t flags, uint32_t, uint32_t) {
    if (w->figure) original::play_animation(w->figure, name, blend, flags, 0, 0);
}
int shoot_once(ProjectileWeapon* w, AIEntity* target) {
    if (w->state != ProjectileWeapon::Ready) return 0;
    w->sound_is_flat &= ~1;
    w->target = to_ptr(target);
    const int flies = w->call<int>(10, target);
    if (flies) {
        w->wait = w->fire_time;
        w->state = ProjectileWeapon::FiresOnce;
    }
    return flies;
}
int shoot_burst(ProjectileWeapon* w, AIEntity* target) {
    if (w->state != ProjectileWeapon::Ready) return 0;
    w->sound_is_flat |= 1;
    w->target = to_ptr(target);
    const int flies = w->call<int>(10, target);
    if (flies) {
        w->wait = w->fire_time;
        w->left_in_burst = w->burst - 1;
        w->state = ProjectileWeapon::FiresBurst;
    }
    return flies;
}
namespace {
struct Lead {                                              // what the original's search for the meeting place takes
    Vec target, velocity, from;
    float speed;
    uint32_t unknown_34[3];
};
static_assert(sizeof(Lead) == 0x40);
// Turns the gun to where the target will be when the shot arrives.
void aim_ahead(ProjectileWeapon* w, const Matrix& at, const Vec& turn) {
    void* const target = original::cast<void>(w->target.get(), original::kCharacterType);
    if (!target) return;
    Local<Vec> own, there, meeting, way;
    original::middle_of(w->owner.get(), &*own);
    original::middle_of(target, &*there);
    if (direction_from(&*own, &at, &*there) != 1) {
        w->aim_turn = turn;
        return;
    }
    const Vec& moves = original::character_velocity(target);
    w->target_velocity.x = moves.x;
    w->target_velocity.y = moves.y;
    w->target_velocity.z = moves.z;
    Local<Shot> lead;
    lead->target = {float(there->x + x87(0)), float(there->y + x87(0)), float(there->z + x87(0)), 0};
    lead->velocity = w->target_velocity;
    lead->from = {float(own->x + x87(0)), float(own->y + x87(0)), float(own->z + x87(0)), 0};
    lead->speed = w->speed;
    lead_target(&*lead, &*meeting);
    *way = difference(*meeting, lead->from);
    const float length = length_xzy(*way);
    if (near_zero(length)) *way = original::straight_ahead();
    else {
        const x87 part = 1 / x87(length);
        *way = scaled(*way, part);
    }
    Local<Matrix> turned;
    basis_along(&*turned, &*way);
    original::rotation_of(&w->aim_turn, &*turned);
}
}
void update_gun(ProjectileWeapon* w, float dt) {
    if (!w->attached) return;
    Local<Matrix> at;
    if (w->instance) *at = guest::ref<Matrix>(w->instance + 0x60);
    else *at = *original::matrix_of_child(w->muzzle_figure ? w->muzzle_figure : w->owner->model());
    Local<Vec> turn;
    original::rotation_of(&*turn, &*at);
    if (w->sounds->shot) {
        const Vec* const where = world::voice_place(w->owner.get(), w->owner->voice_bone);
        if (w->sound.flags & 1) world::update_sound(&w->sound, w->sounds->shot + 4, dt, where, 0);
        w->sound.since = dt + x87(w->sound.since);
    }
    if (w->aims_ahead == 0) aim_ahead(w, *at, *turn);      // 1, the usual way: only shoot() leads its target
    else if (w->aims_ahead == 1) w->aim_turn = *turn;

    const auto silence = [w] { switch_sound(&w->sound, w->sounds.get(), w->owner.get(), 0); };
    const auto waits = [w, dt] {
        const x87 left = w->wait - x87(dt);
        w->wait = left;
        return !(left <= 0);
    };
    if (w->stops) {
        w->state = ProjectileWeapon::Ready;
        w->stops = 0;
        return silence();
    }
    switch (w->state) {
    case ProjectileWeapon::FiresOnce:
        if (waits()) return;
        silence();
        w->state = ProjectileWeapon::Ready;
        break;
    case ProjectileWeapon::FiresBurst:
        if (waits()) return;
        if (!w->left_in_burst) {
            w->wait = w->burst_delay;
            w->state = ProjectileWeapon::Pauses;
            silence();
        } else if (w->call<int>(10, w->target.get())) {
            --w->left_in_burst;
            w->wait = w->fire_time;
        } else w->state = ProjectileWeapon::Ready;
        break;
    case ProjectileWeapon::FiresOn:
        if (waits()) return;
        if (w->call<int>(10, w->target.get())) w->wait = w->fire_time;
        else {
            w->state = ProjectileWeapon::Ready;
            silence();
        }
        break;
    case ProjectileWeapon::Reloads:
        if (waits()) return;
        if (w->fired < w->most_ammunition) w->loaded = w->clip;
        w->state = ProjectileWeapon::Ready;
        break;
    case ProjectileWeapon::Pauses:
        if (waits()) return;
        w->state = ProjectileWeapon::Ready;
        break;
    }
}
int stop_burst(ProjectileWeapon* w) { return w->stops = 1; }
int reload_gun(ProjectileWeapon* w) {
    switch_sound(&w->sound, w->sounds.get(), w->owner.get(), 0);
    w->wait = w->reload_time;
    w->state = ProjectileWeapon::Reloads;
    return 1;
}
void forget_gun(ProjectileWeapon* w) { w->attached = 0; }
void set_muzzle(ProjectileWeapon* w, uint32_t bone) { w->muzzle = bone; }
void collect_gun_body(ProjectileWeapon* w, void* array) {
    const addr body = w->instance ? original::body_of_instance(w->instance) : 0;
    if (body) static_cast<Array<addr>*>(array)->push_back(original::shape_place_of(body));
}

int shoot(ProjectileWeapon* w, AIEntity* target) {
    AIEntity* const owner = w->owner.get();
    if (!w->loaded) {
        if (!w->sounds->shot) return 0;
        const addr sound = w->sounds->shot + 4;
        const Vec* const where = world::voice_place(owner, guest::ref<addr>(guest::to_guest(owner) + 0x64));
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
