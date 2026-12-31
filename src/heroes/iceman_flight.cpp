// Iceman: what happens in every step, the pictures of ice, and the pose in which he flies.
#include "movement/proxy.h"
#include "zge/library_math.h"
#include "zge/math.h"
#include "world/sound_slot.h"
#include "zge/animation.h"
#include "world/movement.h"
#include "port/frame.h"
#include "heroes/hero_body.h"
#include "heroes/iceman.h"
#include "heroes/mission.h"
#include "heroes/hero_parts.h"
#include "heroes/iceman_commands.h"
#include "heroes/original.h"
#include "world/sound_play.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kOne = 1, kFull = 100;
constexpr uint32_t kMainLayer = 0xcc2d324;
struct IceTuning {
    static constexpr original::Tuning<float> knockdown_speed{0x8c8014}, stumble_damage{0x8c802c}, fastest{0x8c853c};
};
x87 between_0_and_1(x87 v) { return !(v < kOne) ? x87(kOne) : v > 0 ? v : x87(0); }
x87 limited(x87 v, float most) {
    const float least = -most;
    const x87 lower = v < most ? v : x87(most);
    return lower > least ? lower : x87(least);
}
bool is_nothing(float v) { return zge::absolute(v) < kNothing; }
x87 square(x87 x, x87 y, x87 z) { return x * x + y * y + z * z; }
void set(Vector& v, x87 x, x87 y, x87 z) {
    v.x = float(x);
    v.y = float(y);
    v.z = float(z);
}
}

// ---- pictures of ice ------------------------------------------------------------------------------------------------------------
void Iceman::create_effects() {
    const Frame frame = Frame::aligned(0x200, 32);
    frame.next_call(1);
    const void* const definition = original::find_director("Iceman_CreateAllEffects"_id);
    frame.next_call(2);
    void* const place_for_scene = original::allocate_free_director(0xb0);
    frame.next_call(2);
    body_scene = keep(original::make_free_director(place_for_scene, definition, 1));
    frame.next_call(0);
    body_scene->model = model();
    body_scene->is_kept = 1;
    frame.next_call(1);
    body_scene->start();

    auto* const left = frame.local<PictureRequest>(0x160);
    auto* const right = frame.local<PictureRequest>(0xc0);
    auto* const breath = frame.local<PictureRequest>(0x20);
    const auto request = [&](PictureRequest* r, uint32_t name) {
        frame.next_call(0);
        const uint32_t me = model();
        frame.inside(2, [&] { request_picture(r, name, me); });
    };
    request(left, "RoosterTailL_Trans"_id);
    request(right, "RoosterTailR_Trans"_id);
    const auto make = [&](PictureRequest* r) {
        frame.next_call(1);
        return original::make_picture(r);
    };
    const auto keep_as = [&](Ptr<uint8_t>* to, uint8_t* picture) {
        frame.next_call(1);
        original::keep_picture(to, picture);
    };
    keep_as(&waves[0].picture, make(left));
    keep_as(&waves[1].picture, make(right));
    constexpr uint32_t kNumbers[2][4] = {{"RoosterTailL_SinX"_id, "RoosterTailL_SinY"_id, "RoosterTailL_SinZ"_id, "RoosterTailLAlpha_ADSR"_id},
                                         {"RoosterTailR_SinX"_id, "RoosterTailR_SinY"_id, "RoosterTailR_SinZ"_id, "RoosterTailRAlpha_ADSR"_id}};
    for (uint32_t i = 0; i < 2; ++i) {
        uint8_t* const picture = waves[i].picture.get();
        const auto number = [&](uint32_t k) {
            frame.next_call(1);
            return picture ? original::picture_number(picture, kNumbers[i][k]) : 0;
        };
        for (uint32_t k = 0; k < 3; ++k) waves[i].sine[k] = number(k);
        waves[i].strength = number(3);
    }
    auto* const room = static_cast<IceTrail*>(zge::operator_new(sizeof(IceTrail)));
    if (room) frame.inside(1, [&] { room->create(this); });
    trail = keep(room);
    trail_frame = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

    frame.next_call(2);
    original::request_free_picture(breath, original::kIceBreath, 0);
    uint8_t* const picture = make(breath);
    const auto forget = [&](PictureRequest* r) {
        r->table = original::kPictureRequestTable;
        frame.next_call(1);
        if (r->holder) port::virtual_call<void>(r->holder.get(), 0, 1u);
        r->holder = {};
    };
    forget(breath);
    keep_as(&frost[0], picture);
    *guest::ptr<uint8_t>(original::effects_made.at) = 0;
    forget(right);
    forget(left);
}

// ---- walls -----------------------------------------------------------------------------------------------------------------------
// The mean direction of everything that he touches, and how fast he came.
void Iceman::feel_walls() {
    const auto* const capsule = port::virtual_call<const Capsule*>(this, 59);
    touched = touches;
    wall = velocity_at_wall = {};
    speed_at_wall = 0;
    touches_hard = touches = 0;
    for (int32_t i = 0; i < capsule->contacts.count; ++i) {
        const ContactPoint& c = capsule->contacts.data.get()[i];
        const Vector normal = c.normal;
        if (c.other->kind != Collidable::Body || !c.other->owner()) continue;
        const port::addr body = c.other->owner();
        if (!zge::dynamic_cast_to(guest::ptr<void>(original::entity_of(c.other.get())), original::kEntityType, original::type_of(Kind::Destructible))) {
            touches_hard |= original::fixed_flag_of(body) != 0;
            touches_hard |= original::kind_of_motion(body) == original::kFixedMotion;
        }
        set(wall, x87(normal.x) + wall.x, x87(normal.y) + wall.y, x87(normal.z) + wall.z);
        touches = 1;
    }
    if (is_nothing(float(square(wall.x, wall.y, wall.z)))) {
        wall = {};
        touches_hard = touches = 0;
        return;
    }
    const x87 part = kOne / zge::square_root(square(wall.x, wall.y, wall.z));
    set(wall, part * wall.x, part * wall.y, part * wall.z);
    const x87 speed = -(x87(wall.z) * last_velocity.z + x87(wall.y) * last_velocity.y + x87(last_velocity.x) * wall.x);
    speed_at_wall = float(speed);
    if (speed < 0) {
        wall = {};
        speed_at_wall = 0;
        touches_hard = touches = 0;
        return;
    }
    set(velocity_at_wall, speed * wall.x, speed * wall.y, speed * wall.z);
}

// ---- the pose of flying ------------------------------------------------------------------------------------------------------------
namespace {
// Turns are packed into 32 bits, places into 16 for each number, as in the animation files.
uint32_t packed(const Quaternion& q) {
    static const float kMost = 0.99999f, kLeast = -0.99999f, kSteps10 = 512, kSteps11 = 1024;
    const auto number = [](float v, float steps) { return int32_t((!(v < kMost) ? x87(kMost) : v > kLeast ? x87(v) : x87(kLeast)) * steps); };
    int32_t x = number(q.x, kSteps10), y = number(q.y, kSteps11), z = number(q.z, kSteps11);
    if (q.w < 0) {
        x = -x;
        y = -y;
        z = -z;
    }
    return (uint32_t(x) & 0x3ff) | (uint32_t(y) & 0x7ff) << 10 | uint32_t(z) << 21;
}
}
// The animation "frozen" becomes the pose that he has now; the poses of flying blend out of it.
void Iceman::freeze_pose() {
    static const float kSteps = 1024;
    struct PackedTurn { uint32_t unknown_00, start, unknown_08, end; };
    struct PackedPlace { int16_t unknown_00, start[3], unknown_08, end[3]; };
    struct Track { uint32_t unknown_00, bone, unknown_08[2]; };
    if (const uint32_t* const running = original::running_animation(model())) *frozen.animation = *running;
    const uint32_t layer = original::find_layer(model(), kMainLayer), count = pose_track_count;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t bone = original::bone_of_layer(layer, guest::ref<Track>(guest::to_guest(pose_tracks.get()) + i * sizeof(Track)).bone);
        PackedTurn& turn = guest::ref<PackedTurn>(guest::to_guest(pose_turns.get()) + i * sizeof(PackedTurn));
        turn.start = turn.end = packed(*original::turn_of(bone));
        PackedPlace& place = guest::ref<PackedPlace>(guest::to_guest(pose_places.get()) + i * sizeof(PackedPlace));
        const Vector& at = *original::place_of_bone(bone);
        const float numbers[3] = {at.x, at.y, at.z};
        for (uint32_t k = 0; k < 3; ++k) place.start[k] = place.end[k] = int16_t(int32_t(x87(numbers[k]) * kSteps));
    }
    stop_animation(this);
    for (const WeightPlace& w : weight_places) port::virtual_call<uint32_t>(this, 27, frozen.animation.get(), 0.0f, 1u, 0u, 0u, w.layer, 0u);
}
// The weights of six poses: ahead, left, right, and the same upwards.
void Iceman::set_direction_weights(float across, float up, uint32_t at_once) {
    if (!(across < kOne)) across = 1;
    else if (!(across > -1)) across = -1;
    if (!(up < kOne)) up = 1;
    else if (!(up > 0)) up = 0;
    const x87 ahead = kOne - zge::absolute(x87(across)), level = x87(kOne) - up;
    const x87 side = level * across, side_up = x87(across) * up;
    const float side_short = float(side), side_up_short = float(side_up);
    const auto set = [&](uint32_t i, x87 v) {
        const x87 weight = between_0_and_1(v);
        weights[i] = float(weight);
        if (at_once) weight_places[i].weight->value = float(weight);
    };
    set(1, -side);
    set(0, level * ahead);
    set(2, side_short);
    set(3, -side_up);
    set(4, ahead * up);
    set(5, side_up_short);
}
void Iceman::blend(float seconds) {
    const Frame frame = Frame::aligned(0x180, 32);
    static const float kArmsPerSecond = 5;
    for (uint32_t i = 0; i < 6; ++i) {
        const float missing = float(x87(weights[i]) - weight_places[i].weight->value);
        if (is_nothing(missing)) continue;
        const float most = float(x87(seconds) * weight_places[i].speed);
        float& now = weight_places[i].weight->value;
        now = float(limited(missing, most) + now);
        now = float(between_0_and_1(now));
    }
    const x87 left = x87(straightened == LeftArm ? kOne : 0.0f) - arms[0];
    const float right = float(x87(straightened == RightArm ? kOne : 0.0f) - arms[1]);
    const float most = float(x87(seconds) * kArmsPerSecond);
    arms[0] = float(between_0_and_1(limited(left, most) + arms[0]));
    arms[1] = float(between_0_and_1(x87(float(limited(right, most))) + arms[1]));
    if (!is_nothing(arms[0]) || !is_nothing(arms[1])) stretch_arms(frame);
}
// Turns the upper arms so that shoulder and hand point to the aim.
void Iceman::stretch_arms(const Frame& frame) {
    struct Locals {
        Vector direction;
        uint8_t unknown_10[0x20];
        Vector shoulder, hand;
        Quaternion out_of_shoulder, wanted, to_aim, arm, in_world;
        Matrix aim, axes_of_shoulder, axes_of_arm;
    };
    Locals& l = *frame.local<Locals>(0x20);
    const auto at = [&](uint32_t depth) -> const Frame& { // counts also arguments of earlier calls that the original leaves on its stack
        frame.next_call(depth);
        return frame;
    };
    const auto my_model = [&](uint32_t depth) { at(depth); return model(); };
    const auto update_pose = [&] {
        const uint32_t me = my_model(0);
        at(1), xmn::zge::mark_changed(guest::ptr<zge::SceneObject>(me));
        my_model(0);
        at(1), original::refresh_pose(me);
    };
    at(1), static_cast<IcemanCommands*>(own_commands.get())->aim_in_world(&l.aim);
    update_pose();
    constexpr uint32_t kShoulders[] = {"Clavicle_L"_id, "Clavicle_R"_id}, kArms[] = {"UpArm_L"_id, "UpArm_R"_id};
    const float strengths[] = {arms[0], arms[1]};
    for (uint32_t i = 0; i < 2; ++i) {
        if (is_nothing(strengths[i])) continue;
        at(1), port::virtual_call<void>(this, 35 + i, &l.shoulder);
        at(1), port::virtual_call<void>(this, 33 + i, &l.hand);
        const float x = float(x87(l.hand.x) - l.shoulder.x), y = float(x87(l.hand.y) - l.shoulder.y);
        const x87 z_long = x87(l.hand.z) - l.shoulder.z;
        const float z = float(z_long);
        const float length = float(zge::square_root(z_long * z + x87(y) * y + x87(x) * x));
        if (is_nothing(length)) {
            const Vector& down = guest::ref<Vector>(original::kArmDown);
            l.direction.x = down.x;
            l.direction.y = down.y;
            l.direction.z = down.z;
        } else {
            const x87 part = x87(kOne) / length;
            set(l.direction, x * part, y * part, z * part);
        }
        at(3), xmn::zge::turn_between(&l.to_aim, &l.direction, &l.aim.row[2]);
        const uint32_t me = my_model(0);
        at(1);
        const uint32_t skeleton = original::skeleton(me);
        at(3);
        const uint32_t clavicle = original::find_bone(skeleton, kShoulders[i]);
        at(5);
        const uint32_t arm = original::find_bone(skeleton, kArms[i]);
        at(9), original::bone_matrix(skeleton, clavicle, &l.axes_of_shoulder, 0);
        at(13), original::bone_matrix(skeleton, arm, &l.axes_of_arm, 0);
        at(15), original::turn_of_matrix(&l.out_of_shoulder, &l.axes_of_shoulder);
        at(17), xmn::zge::invert(&l.out_of_shoulder, &l.out_of_shoulder);
        at(2), original::turn_of_matrix(&l.arm, &l.axes_of_arm);
        at(5), original::combine_turns(&l.in_world, &l.to_aim, &l.arm);
        at(8), original::combine_turns(&l.wanted, &l.out_of_shoulder, &l.in_world);
        my_model(1);
        at(2);
        const uint32_t layer = original::find_layer(me, kMainLayer);
        at(4);
        const uint32_t bone = original::bone_of_layer(layer, kArms[i]);
        at(5);
        const Quaternion* const now = original::turn_of(bone);
        at(9), xmn::zge::turn_part(&l.wanted, now, &l.wanted, strengths[i]);
        at(11), xmn::zge::set_turn(guest::ptr<zge::BonePose>(bone), &l.wanted);
    }
    update_pose();
}

// ---- damage, a new attempt -----------------------------------------------------------------------------------------------------------
void Iceman::respawn(const Vector* place, const Matrix* axes, uint32_t) {
    constexpr uint32_t kReset = 0x8fc405b, kStarts = 0x1f, kOnRails = 0x21;
    original::send_to_all(original::scene_objects(), kReset, this);
    if (trail) original::clear_trail(trail.get());
    stop_animation(this);
    Hero::put(place);
    Hero::turn(axes);
    xmn::world::Movement::place_at(reinterpret_cast<world::Movement*>(mover.get()), reinterpret_cast<const world::Vec*>(place), reinterpret_cast<const world::Matrix*>(axes));
    original::set_mover_state(this, kStarts);
    if (guest::ref<uint32_t>(guest::to_guest(this) + 0x1280)) {
        original::set_mover_state(this, kOnRails);
        guest::ref<uint32_t>(guest::to_guest(mover.get()) + 0x1b0) = kept_flight_speed;
    }
    port::virtual_call<void>(own_commands.get(), 45, 0u, 4u, 0u, 0u, 0u, 0u, 0u);
    blow_state.get()[4] = 0;
    if (GameCamera* const view = player->view.get()) view->jump();
    const StackObject<CapsuleSettings> settings;
    movement::set_defaults(reinterpret_cast<movement::ProxyInfo*>(settings.get()));
    if (body) {
        original::read_capsule_settings(body.get(), settings.get());
        original::set_capsule_settings(body.get(), settings.get());
    }
    set_shield(0);
    *original::set_only_8dde7c = 0;
    guest::ref<uint8_t>(original::set_only_8dde7c.at + 4) = 1;
    speed_clock = unscored = since_hurt = 0;
    healing_shown = 0;
    shown_speed = 0;
    const Vector* const at = position();
    const port::addr steps = guest::to_guest(this) + 0x80;
    xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x14));
    original::update_steps(steps, guest::to_guest(this) + 0x4c, 1, at, 0, 0, 1, steps + 0x14, steps + 0x1c, steps + 0x24, 0, 1, 0);
}
uint32_t Iceman::take_damage(Damage* damage, float* taken) {
    constexpr uint8_t kStumbles = 4, kFlying = 4, kStanding = 7; // commands and actions
    constexpr uint32_t kFire = 0xa;
    port::virtual_call<void>(&health, 8, damage);
    Commands* const c = own_commands.get();
    const auto command = [&](uint32_t a, uint32_t b, uint32_t d) { port::virtual_call<void>(c, 45, a, b, d, 0u, 0u, 0u, 0u); };
    const auto shake = [&] { port::virtual_call<void>(c, 46, 0.75f, 0.75f, 400u); };
    const bool blocks = c->current == kFlying && c->action == 4;
    if (c->current == Commands::kDying || blocks) {
        if (taken) taken[0] = taken[1] = taken[2] = 0;
        if (blocks && shield) {                    // takes one hit
            shake();
            shield = 0;
        }
        return 0;
    }
    if (port::virtual_call<uint32_t>(&health, 3, 0u) == 7 && port::virtual_call<uint32_t>(&health, 3, 1u) == 0 && kOne < damage->amount) damage->amount = 1;
    const float before = float(health.current());
    last_damage = damage->amount;
    port::virtual_call<void>(this, 54, damage->amount);
    if (taken) *taken = last_damage < before ? last_damage : before;
    const Vector* const at = position();
    original::cry(guest::ptr<uint8_t>(guest::to_guest(this) + 0xda4), float(before - health.current()), at, 0);
    if (const HitPlace* const hit = damage->hit.get()) {
        const x87 part = kOne / mass();
        set(last_push, part * hit->direction.x, part * hit->direction.y, part * hit->direction.z);
    } else last_push = {};
    Director* const scene = new_free_director(original::find_director("Iceman_LoseHealth"_id));
    scene->model = model();
    scene->is_kept = 0;
    scene->start();
    if (health.current() <= 0) {
        command(0, Commands::kDying, damage->kind == kFire ? 0 : 1);
        return 1;
    }
    since_hurt = 0;
    if (!(unscored < kOne)) {
        original::end_series(original::kScore);
        unscored = 0;
    }
    const float threshold = IceTuning::knockdown_speed, steady = original::tuning_array<float>(original::kStabilityUpgrades, upgrade_of(who, 4));
    const x87 push = square(last_push.x, last_push.y, last_push.z);
    const auto stands = [&] { return c->current == kStanding && c->action == 0; };
    if (x87(steady) * threshold * (x87(threshold) * steady) <= push) {
        if (!stands()) command(0, kStanding, 0);
    } else if (const float least = IceTuning::stumble_damage; stability() * least <= damage->amount) {
        if (!stands() && !(c->current == kStumbles && c->action == 5)) command(0, kStumbles, 5);
    } else shake();
    return 1;
}

// ---- every step -------------------------------------------------------------------------------------------------------------------------
void Iceman::update(float seconds) {
    const Frame frame = Frame::aligned(0x80, 32);
    frame.inside(1, [&] { feel_walls(); });
    obey(frame, seconds);
    look(frame, 0x40, seconds);
    frame.inside(1, [&] { blend(seconds); });
    const Mover& m = *mover;
    last_velocity.x = m.velocity.x;
    last_velocity.y = m.velocity.y;
    last_velocity.z = m.velocity.z;
    move(frame, 0x20, seconds);
    frame.inside(1, [&] { heal(seconds); });
    constexpr uint32_t kPoseChanged = 0x100;
    if (const uint32_t me = model(); guest::ref<uint32_t>(me) & kPoseChanged) {
        frame.next_call(1);
        original::refresh_pose(me);
    }
    frame.inside(1, [&] { throw_hail(seconds); });
    frame.inside(1, [&] { continue_trail(seconds); });
    frame.next_call(1);
    port::virtual_call<void>(this, 88, seconds);
    frame.inside(1, [&] { score_speed(seconds); });

    // ---- the bar of speed: without rising and falling
    const Vector &up = m.axes.row[1], &v = m.velocity;
    const float before = shown_speed;
    const x87 rising = x87(up.z) * v.z + x87(up.y) * v.y + x87(up.x) * v.x;
    const float y = float(rising * up.y), z = float(rising * up.z);
    const x87 lx = v.x - rising * up.x, ly = x87(v.y) - y, lz = x87(v.z) - z;
    const x87 speed = (zge::square_root(lz * lz + ly * ly + lx * lx) - before) * seconds;
    const x87 shown = speed + speed + before;
    shown_speed = float(shown);
    const float most = IceTuning::fastest;
    frame.next_call(5);
    original::show_health(1, float(shown / (most > kOne ? most : kOne) * kFull), 0, 1, 0);

    // ---- sounds
    frame.next_call(0);
    const Vector* const place = position();
    Matrix* const aim = frame.local<Matrix>(0x40); // its padding is that of `view`
    frame.next_call(1);
    static_cast<IcemanCommands*>(own_commands.get())->aim_in_world(aim);
    const port::addr at = guest::to_guest(this), mover_at = guest::to_guest(&m), sounds = at + 0xda4;
    guest::ref<uint32_t>(at + 0x1270) = guest::ref<uint32_t>(mover_at + 0x210);
    constexpr uint32_t kFlies = 6;
    frame.inside(4, [&] { heroes::update_flight_sound(at + 0x1080, sounds, m.state == kFlies, place, 0); });
    frame.next_call(4);
    world::LoopPlayer::move(guest::ptr<world::LoopPlayer>(at + 0x80), guest::ptr<world::SoundSet>(at + 0x4c), seconds, reinterpret_cast<const world::Vec*>(place), nullptr);
    frame.next_call(6);
    original::update_ice_sound(at + 0x1080, guest::ptr<uint8_t>(sounds), seconds, place, aim, 0, guest::ref<uint32_t>(mover_at + 0x1b0));
}
} // namespace xmn::heroes
