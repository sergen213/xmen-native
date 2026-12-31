#include "heroes/iceman_commands.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "core/c_library.h"
#include "world/aiming.h"
#include "world/destructible.h"
#include "world/health_pools.h"
#include "world/movement.h"
#include "world/objectives.h"
#include "world/original.h"
#include "world/program.h"
#include "world/sound_play.h"
#include "zge/components.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kMainLayer = 0xcc2d324, kAccelerates = 1, kBrakes = 2;
const float kZero = 0, kOne = 1, kHalf = 0.5f, kNothing = 9.99999975e-06f, kDegreesPerStep = 0.00549316406f, kStepsPerDegree = 182.044449f, kStepsPerRadian = 10430.3779f;
const volatile float kMinus = -1;
constexpr uint32_t kFliesSlowly[] = {0x41d0144, 0x191c654, 0x1d65494, 0x90d1334, 0x3ecd644, 0xd77344}; // one for each part of his body
constexpr uint32_t kFliesFast[] = {0xa8f1884, 0x85f5444, 0x8f7c874, 0x69f04f4, 0x4234454, 0x9f60fb4};
constexpr uint32_t kFliesBraking[] = {0x1d309f4, 0x9240854, 0xd36dfc4, 0xd3eebe4, 0xb38e7b4, 0x3c8fe04};
struct Reaction {
    static constexpr Tuning<float> knockdown_damage{0x8c7ffc}, knockdown_speed{0x8c8014}, stumble_speed{0x8c8044}, most_recovery{0x8c805c}, recovery_loss{0x8c8074}, recovery_gain{0x8c808c}, recovery_speed{0x8c80a4},
        block_time{0x8c80bc}, block_speed{0x8c80d4}, block_pause{0x8c80ec}, collision_speed{0x8c8104};
};
struct Aiming {
    static constexpr Tuning<float> most_up{0x8c7f00}, most_down{0x8c7ee8}, most_yaw{0x8c7f18}, lock_smoothing{0x8c7f30}, switch_time{0x8c7f48};
};
struct Reticle {
    static constexpr Tuning<uint8_t> visible{0x8c7f60};
    static constexpr Tuning<float> most_down{0x8c7f6c}, most_up{0x8c7f84}, most_yaw{0x8c7f9c}, fastest{0x8c7fb4}, sensitivity{0x8c7fcc}, exponent{0x8c7fe4};
};
struct Attacks {
    static constexpr Tuning<float> least_beam{0x8cfd08}, most_beam{0x8cfd20}, hail_begin{0x8c7ea0}, hail_end{0x8c7eb8};
    static constexpr Tuning<uint32_t> most_hail{0x8c7e88};
};
struct Flight {
    static constexpr Tuning<float> least_speed{0x8c8524}, brake_speed{0x8c85fc}, stall_time{0x8c8bb0}, stall_pitch{0x8c8bc8}, stall_exit{0x8c8c58};
};
GameCamera* view() { return the_camera(); }
// The camera that follows him, when it is the one that is used.
FlightCamera* following_camera(GameCamera* v) {
    CameraBehaviour* const last = v->behaviour_count ? v->top() : nullptr;
    return static_cast<FlightCamera*>(zge::dynamic_cast_to(last, kCameraType, kFollowingCameraType));
}
float within(const float& v, float low, const float& high) { return (v < high ? v : high) > low ? (v < high ? v : high) : low; }
float length(const Vector& v) { return float(zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z)); }
int32_t steps(x87 degrees) { return int32_t(float(degrees * kStepsPerDegree)); }
constexpr Matrix kStraight{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
uint32_t flying_style(IcemanCommands* c) { return c->is_held(IcemanCommands::Accelerate) ? kAccelerates : c->flying().brakes ? kBrakes : 0; }
uint32_t model_finished(Iceman* i) { return animation_finished(i->model()); }
}

void compose(Matrix* to, const Matrix& a, const Matrix& b) {
    const auto turned = [&](const Vector& v, float Vector::* k) { return (v.x * b.row[0].*k + v.y * b.row[1].*k) + v.z * b.row[2].*k; };
    const auto moved = [&](const Vector& v, float Vector::* k) { return ((b.row[3].*k + v.x * b.row[0].*k) + v.y * b.row[1].*k) + v.z * b.row[2].*k; };
    Vector rows[4];
    for (uint32_t i = 0; i < 3; ++i) rows[i] = {turned(a.row[i], &Vector::x), turned(a.row[i], &Vector::y), turned(a.row[i], &Vector::z), 0};
    rows[3] = {moved(a.row[3], &Vector::x), moved(a.row[3], &Vector::y), moved(a.row[3], &Vector::z), 0};
    for (uint32_t i = 0; i < 4; ++i) put(&to->row[i], rows[i]);
}
void angles_of(Vector* d, float* yaw, float* pitch) {
    const int32_t up = int16_t(int32_t(float(c_library::arc_sine(-x87(d->y)) * kStepsPerRadian)));
    *yaw = 0;
    d->y = 0;
    *pitch = float(x87(up) * kDegreesPerStep);
    if (zge::absolute(float(x87(d->x) * d->x + x87(d->z) * d->z)) < kNothing) return;
    const x87 size = zge::square_root(x87(d->x) * d->x + x87(d->z) * d->z + x87(d->y) * d->y);
    if (size <= kZero) {
        const Vector ones{1, 1, 1, 1};
        zge::normalize(d, &ones);
    } else {
        const x87 part = kOne / size;
        d->x = float(part * d->x);
        d->y = float(part * d->y);
        d->z = float(part * d->z);
    }
    const x87 side = x87(int32_t(int16_t(angle_of_cosine(d->z)))) * kDegreesPerStep;
    *yaw = float(side);
    if (d->x < kZero) *yaw = float(side * kMinus);
}
// Two sounds of which only one is heard.
void play_one_of_two(addr group, addr sound, uint32_t second, const Vector* place, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    if (uint8_t(second)) stop_sound(group + 0x14);
    else {
        stop_sound(group + 0x1c);
        stop_sound(group + 0x24);
    }
    update_steps(group, sound, second, place, a, b, c, group + 0x14, group + 0x1c, group + 0x24, d, e, 0);
}

// ---- life ---------------------------------------------------------------------------------------------------------------------------
IcemanCommands* IcemanCommands::construct_for(Player* p, Iceman* i) {
    construct(p);
    table = kIcemanCommandsTable;
    hero = keep(i);
    started = task = 0;
    forget_cameras();
    hit_camera_left = 0;
    wants_block = wants_hail = wants_beam = wants_turn = wants_next_target = locks = 0;
    yaw = pitch = 0;
    target_picture.create(guest::ptr<const char>(kTargetSelectedText));
    marker.create();
    targets.construct_for(i);
    waits_for_next = locked = 0;
    since_next = 0;
    reticle_picture.create(guest::ptr<const char>(kIcemanReticuleText));
    reticle_yaw = reticle_pitch = 0;
    beam.construct_for(i);
    victims = {{}, 0, PhysicsArray<uint32_t>::kBorrowed};
    recovers = told_by_message = slow_steps = 0;
    recovery_speed = stall_time = 0;
    since_block = 1e8f;
    return this;
}
void IcemanCommands::destroy_iceman() {
    table = kIcemanCommandsTable;
    free_array(victims);
    beam.destroy();
    reticle_picture.destroy();
    end_iceman_list(&targets);
    marker.destroy();
    target_picture.destroy();
    table = kCommandsTable;
}
IcemanCommands* IcemanCommands::delete_iceman(uint8_t frees) {
    destroy_iceman();
    if (frees & 1) zge::operator_delete(this);
    return this;
}
void IcemanCommands::start() {
    started = 1;
    if (!task) task = add_level_listener(9, kShowAim, this, 0x3f, kIcemanCommandsFile, 0x2ee);
    reset_aim();
    victims.count = 0;
}
void IcemanCommands::stop() {
    started = 0;
    free_array(victims);
    victims = {{}, 0, (victims.room & 0xc0000000) | PhysicsArray<uint32_t>::kBorrowed};
    if (task) remove_level_listener(task);
    task = 0;
}
void IcemanCommands::leave_hit_camera(uint32_t level, const Doing*) {
    if (level != 0 || !hit_camera) return;
    view()->remove(hit_camera.get());
    if (hit_camera) port::virtual_call<void>(hit_camera.get(), 0, 1u);
    hit_camera = {};
}
uint32_t IcemanCommands::hold_still_step(float) {
    if (phase) return 1;
    set_mover_state(hero.get(), uint32_t(xmn::world::Move::None));
    change(2, phase + 1u);
    return 0;
}
x87 IcemanCommands::health_of_victims() {
    float sum = 0;
    for (int32_t i = 0; i < victims.count; ++i) {
        const addr found = xmn::world::original::find_named(xmn::world::original::named_objects(), victims.data.get()[i]);
        auto* const thing = xmn::world::original::cast<xmn::world::Destructible>(guest::ptr(found), xmn::world::original::kDestructibleType);
        if (!thing) continue;
        void* const damageable = &thing->damage_interface;
        if (port::virtual_call<uint32_t>(damageable, 5) || (thing->pools.pools[0].flags & xmn::world::HealthPools::Pool::Empty)) continue;
        if (port::virtual_call<x87>(damageable, 1, 0u) <= x87(0)) continue;
        sum = float(port::virtual_call<x87>(damageable, 1, 0u) + sum); // asked twice
    }
    return sum;
}
uint32_t run_show_aim(IcemanCommands* c) {
    if (c) c->show_aim();
    return 1;
}
uint32_t IcemanCommands::receive(uint32_t message, uint32_t argument) {
    constexpr uint32_t kForget = 0x4a014e5, kKnown = 0x17b87a9, kMessage17e1f50 = 0x17e1f50, kCanFinish = 0x844e5a5, kRecovers = 0x7e1e764;
    const auto index = [&] {
        for (int32_t i = 0; i < victims.count; ++i)
            if (victims.data.get()[i] == argument) return i;
        return -1;
    };
    switch (message) {
    case kKnown: return 1;
    case kMessage17e1f50: told_by_message = 1; return 1;
    case kRecovers: recovers = 1; return 1;
    case kForget:
        if (const int32_t i = argument ? index() : -1; i >= 0) {
            --victims.count;
            victims.data.get()[i] = victims.data.get()[victims.count];
        }
        return 1;
    case kCanFinish:
        if (!argument || !object_of_level(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38, argument) || index() >= 0) return 1;
        if (victims.count == int32_t(victims.most())) grow_array(&victims, 4);
        victims.data.get()[victims.count++] = argument;
        return 1;
    default: return 0;
    }
}
void IcemanCommands::vibrate(float left, float right, uint32_t milliseconds) {
    static const float kStrongest = 55000;
    constexpr uint8_t kVibrates = 0x20;
    const PadSettings& p = pads()[pad];
    if (!(p.flags & kVibrates)) return;
    const auto strength = [](float v) {
        const float part = v < kOne ? (v > kZero ? v : 0.0f) : 1.0f;
        const uint32_t s = uint32_t(int32_t(float(x87(part) * kStrongest)));
        return s > 0xffff ? 0xffffu : s;
    };
    original::vibrate(p.device, strength(left), strength(right), milliseconds, 0);
}

// ---- animation -----------------------------------------------------------------------------------------------------------------------
void IcemanCommands::play_on(uint32_t place, uint32_t animation, float blend, uint32_t mode) {
    port::virtual_call<void>(hero.get(), 27, animation, blend, mode, 0u, 0u, hero->weight_places[place].layer, 0u);
}
void IcemanCommands::play_on_all(const Names& names, float blend, uint32_t mode) {
    constexpr uint32_t kOrder[] = {1, 0, 2, 3, 4, 5};
    hero->freeze_pose();
    for (uint32_t i = 0; i < std::size(kOrder); ++i) play_on(kOrder[i], find_animation_by_hash(names[i]), blend, mode);
}
void IcemanCommands::play_whole(uint32_t name, float blend) {
    port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(name), blend, 0u, 0u, 0u, kMainLayer, 0u);
    hero->reset_weights();
}
// An animation that moves him, too.
uint32_t IcemanCommands::play_with_way(uint32_t name) {
    const uint32_t animation = find_animation_by_hash(name);
    const uint32_t way = guest::ref<uint32_t>(guest::to_guest(hero.get()) + 0xcd0);
    port::virtual_call<void>(hero.get(), 27, animation, 0u, 0u, kMoveByAnimation, way, kMainLayer, 0u);
    start_root_motion(hero.get(), guest::ptr<const uint32_t>(animation), way);
    hero->reset_weights();
    return animation;
}
uint32_t damage_cry_line(uint32_t severity) { return original::damage_cries()[severity].line; }
void IcemanCommands::cry(uint32_t voice, uint32_t severity) {
    const uint32_t line = severity == ~0u ? 0 : damage_cry_line(severity);
    play_voice(guest::ptr<Voice>(guest::to_guest(hero.get()) + voice), guest::to_guest(hero->position()), 0, line, 1);
}

// ---- cameras -------------------------------------------------------------------------------------------------------------------------
void IcemanCommands::forget_cameras() { turn_camera = back_camera = hit_camera = {}; }
void IcemanCommands::remove_camera(Ptr<CameraBehaviour>* camera) {
    if (!*camera) return;
    view()->remove(camera->get());
    if (*camera) (*camera)->release();
    *camera = {};
}
void IcemanCommands::end_turn_camera(float smoothing) {
    if (!turn_camera.get()) return;
    GameCamera* const v = player->view.get();
    v->remove(turn_camera.get());
    if (turn_camera) turn_camera->release();
    turn_camera = {};
    if (smoothing > kZero)
        if (FlightCamera* const c = following_camera(v)) c->smoothing = smoothing;
}
namespace {
// A camera that slides after the hero from behind and above him, for `camera`.
CameraBehaviour* camera_behind(GameCamera* camera, const Matrix& a) {
    static const float kUp = -3, kBack = -5, kZero = 0;
    const StackObject<Vector> offset;
    offset->x = float((x87(kBack) * a.row[2].x + x87(kUp) * a.row[1].x) + x87(kZero) * a.row[0].x);
    offset->y = float((x87(kZero) * a.row[0].y + x87(kBack) * a.row[2].y) + x87(kUp) * a.row[1].y);
    offset->z = float((x87(kUp) * a.row[1].z + x87(kZero) * a.row[0].z) + x87(kBack) * a.row[2].z);
    void* const room = zge::operator_new(sizeof(SlidingCamera));
    return room ? static_cast<SlidingCamera*>(room)->construct(camera, offset.get()) : nullptr;
}
}
void IcemanCommands::begin_hit_camera() {
    const Matrix& a = body().axes;
    remove_camera(&turn_camera);
    remove_camera(&back_camera);
    if (hit_camera.get()) return;
    hit_camera = keep(camera_behind(view(), a));
    view()->push(hit_camera.get());
}
// When he begins to die: all his cameras go, one behind him stays.
void IcemanCommands::begin_dying(uint32_t level, const Doing*) {
    if (level) return;
    const Matrix& a = body().axes;
    GameCamera* const camera = the_camera();
    for (Ptr<CameraBehaviour>* const c : {&turn_camera, &back_camera, &hit_camera}) {
        if (!*c) continue;
        camera->remove(c->get());
        if (*c) (*c)->release();
        *c = {};
    }
    hit_camera = keep(camera_behind(camera, a));
    camera->push(hit_camera.get());
}
void IcemanCommands::end_hit_camera() {
    remove_camera(&hit_camera);
    if (FlightCamera* const c = following_camera(view())) c->smoothing = 3.5f;
}
void IcemanCommands::update_hit_camera(float seconds) {
    if (!(hit_camera_left > kZero)) return;
    hit_camera_left = float(x87(hit_camera_left) - seconds);
    if (hit_camera_left <= kZero) end_hit_camera();
}

// ---- one step ------------------------------------------------------------------------------------------------------------------------
void IcemanCommands::read_wants() {
    const auto read = [&](uint32_t* wants, uint32_t button) {
        *wants |= uint32_t(is_pressed_now(mask_of(button), pad));
        *wants &= uint32_t(is_held_down(mask_of(button), pad));
    };
    read(&wants_block, Block);
    read(&wants_hail, ThrowHail);
    read(&wants_beam, FireBeam);
    read(&wants_turn, TurnAround);
    read(&wants_next_target, NextTarget);
    read(&locks, Lock);
}
void IcemanCommands::update_all(float seconds) {
    const port::Frame frame = port::Frame::plain(8);
    read_wants();
    frame.inside(1, [&] { update_targets(seconds); });
    update_hit_camera(seconds);
    since_block = float(x87(seconds) + since_block);
    frame.inside(1, [&] { update(seconds); });
    if (current != Flies) return;
    GameCamera* const v = view();
    const bool looks_back = is_held(LookBehind);
    if (looks_back && !back_camera.get()) {
        void* const room = zge::operator_new(0x80);
        CameraBehaviour* const made = room ? construct_reverse_camera(static_cast<FlightCamera*>(room), v, hero.get()) : nullptr;
        back_camera = keep(made);
        v->push(back_camera.get());
        v->jump();
    } else if (!is_held(LookBehind) && back_camera.get()) {
        remove_camera(&back_camera);
        v->jump();
    }
    if (!back_camera.get()) return;
    if (v->behaviour_count && v->top() == back_camera.get()) return;
    v->remove(back_camera.get());
    v->push(back_camera.get());
}
uint32_t IcemanCommands::fall(float seconds) {
    if (action > 1) return 1;
    port::call_at_depth(0);
    return port::virtual_call<uint32_t>(this, 56u + action, seconds);
}
uint32_t IcemanCommands::die(float seconds) {
    if (action > 2) return 1;
    port::call_at_depth(0);
    return port::virtual_call<uint32_t>(this, action == 2 ? 59u : 58u, seconds);
}
// He is hit out of the sky: falls until he meets ground that is flat enough to lie on, or comes to rest.
uint32_t IcemanCommands::die_in_flight(float seconds) {
    enum : uint8_t { Begins = 0, Falls = 1 };
    constexpr uint32_t kPushed = 1;
    constexpr Global<int32_t> steps_on_ground_wanted{0x82c838};
    static const float kKeptOfPushed = 0.25f, kFromWall = 15, kDrop = 8, kMostPushed = 50, kMostFromWall = 20, kShortest = 4, kSteepest = 0.707099974f, kNone = 0, kDown = -1;
    Mover& m = body();
    uint32_t& on_ground = notes[1][0];
    switch (phase) {
    case Begins: {
        on_ground = 0;
        const bool pushed = action == kPushed;
        x87 x;
        float y, z, most;
        Vector& v = m.velocity;
        if (pushed) {
            const Vector& push = hero->last_push;
            x = push.x;
            z = push.z;
            y = -10;
            most = kMostPushed;
            v.x = float(x87(v.x) * kKeptOfPushed);
            v.y = float(x87(v.y) * kKeptOfPushed);
            v.z = float(x87(v.z) * kKeptOfPushed);
        } else {
            const Vector& wall = hero->wall;
            x = x87(wall.x) * kFromWall;
            z = float(x87(wall.z) * kFromWall);
            y = float(x87(wall.y) * kFromWall - kDrop);
            most = kMostFromWall;
        }
        x = x + v.x;
        x87 along = x87(z) + v.z;
        const x87 flat = zge::square_root(along * along + x * x);
        const float length = float(flat);
        x87 up = kNone;
        if (flat > x87(most)) {
            const float part = float(x87(most) / length);
            x = x * part;
            along = along * part;
            up = x87(part) * kNone;
        }
        up = up + y;
        v.x = float(x);
        v.y = float(up);
        v.z = float(along);
        body().speed = float(zge::square_root(along * along + x * x + up * up));
        hero->freeze_pose();
        port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(pushed ? 0xc86d814 : 0xdad8de4), 0.2f, 0u, 0u, 0u, 0xcc2d324u, 0u);
        hero->reset_weights();
        set_mover_state(hero.get(), 6);
        port::virtual_call<void>(this, 46, 1.0f, 1.0f, 1000u);
        return next_phase();
    }
    case Falls: {
        if (!(*die_drag_known & 1)) {
            *die_drag_known |= 1;
            *die_drag = seconds;                   // the length of the first step, kept
        }
        Vector& v = m.velocity;
        v.x = float(-x87(v.x) * *die_drag + v.x);
        v.z = float(-x87(v.z) * *die_drag + v.z);
        body().speed = float(zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z));
        const Support& ground = guest::ref<Support>(guest::to_guest(&m) + 0x2c0);
        const bool grounded = ground.state == Support::kStands;
        if (grounded) ++on_ground;
        else on_ground = 0;
        if (int32_t(on_ground) < *steps_on_ground_wanted && since[2] < kShortest) return 1;
        const auto level = [&] {
            xmn::world::level_basis(reinterpret_cast<xmn::world::Matrix*>(&m.axes), reinterpret_cast<const xmn::world::Vec*>(&m.axes.row[2]));
            return next_phase();
        };
        if (!grounded) return level();
        Vector& up = m.axes.row[1];
        up.x = ground.normal.x, up.y = ground.normal.y, up.z = ground.normal.z;
        const float nx = up.x, ny = up.y, nz = up.z;
        if (!(x87(kNone) * nz + x87(kDown) * ny + x87(kNone) * nx >= x87(kSteepest))) return level();
        up.x = -up.x, up.y = -up.y, up.z = -up.z;
        Vector &across = m.axes.row[0], &ahead = m.axes.row[2];
        {
            const float x = float(x87(ahead.z) * up.y - x87(ahead.y) * up.z), y = float(x87(ahead.x) * up.z - x87(up.x) * ahead.z),
                        z = float(x87(up.x) * ahead.y - x87(ahead.x) * up.y);
            across = {x, y, z, 0};
        }
        const float squared = float(x87(across.z) * across.z + x87(across.y) * across.y + x87(across.x) * across.x);
        if (zge::absolute(squared) < kNothing) return level();
        const x87 length = zge::square_root(x87(across.x) * across.x + x87(across.y) * across.y + x87(across.z) * across.z);
        if (!(length > x87(kNone))) {
            const StackObject<Vector> ones;
            *ones = {1, 1, 1, 1};
            normalize(&across, ones.get());
        } else {
            static const float kWhole = 1;
            const x87 part = kWhole / length;
            across.x = float(part * across.x), across.y = float(part * across.y), across.z = float(part * across.z);
        }
        {
            const float x = float(x87(up.z) * across.y - x87(up.y) * across.z), y = float(x87(across.z) * up.x - x87(across.x) * up.z),
                        z = float(x87(across.x) * up.y - x87(across.y) * up.x);
            ahead = {x, y, z, 0};
        }
        return next_phase();
    }
    default:
        change(1, 2);
        return 0;
    }
}
// Down where he is, without a flight: the mission is lost.
uint32_t IcemanCommands::die_at_once(float) {
    constexpr uint32_t kLies = 0x8b60034;
    hero->mover->velocity = {};
    body().speed = 0;
    const auto hush = [&] {                        // the sounds of his flight end
        const addr me = guest::to_guest(hero.get());
        const auto* const sounds = guest::ptr<const world::SoundSet>(me ? me + 0x4c : 0);
        const Vector* const at = hero->position();
        auto* const player = guest::ptr<world::LoopPlayer>(me + 0x80);
        world::VoiceSlot::forget(&player->ends[0]);
        world::VoiceSlot::forget(&player->ends[1]);
        world::LoopPlayer::update(player, sounds, 0, reinterpret_cast<const world::Vec*>(at), nullptr, 0, 1, &player->start, &player->ends[0], &player->ends[1], 0, 1, 0);
    };
    switch (phase) {
    case 0:
        port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(kLies), 0.2f, 0u, 0u, 0u, guest::ref<uint32_t>(guest::to_guest(hero.get()) + 0x1334), 0u);
        hero->reset_weights();
        hush();
        set_mover_state(hero.get(), 0x1f);
        return next_phase();
    case 1:
        if (animation_finished(hero->model())) change(2, phase + 1u);
        return 1;
    default:
        port::virtual_call<void>(this, 46, 0u, 0u, 0u);
        world::ObjectiveManager::fail_at_once(guest::ptr<world::ObjectiveManager>(guest::ref<addr>(kObjectives)));
        hush();
        return 1;
    }
}
// Takes from those whom he can finish what he lacks of his health, `amount` of it at most.
void IcemanCommands::drain_victims(float amount) {
    constexpr uint32_t kDrains = 0x15, kMayBeHurt = 0xc4, kHealthOfThing = 0xb0;
    static const float kNone = 0;
    if (!(amount > kNone)) return;
    float total = 0;
    for (int32_t i = 0; i < victims.count; ++i) {
        const x87 lacking = x87(amount) - total;
        const float left = float(lacking);
        if (lacking <= x87(kNone)) break;
        auto* const hub = reinterpret_cast<zge::ComponentHub*>(guest::ptr<uint8_t>(guest::ref<addr>(world::objects_of_mode() + 0xc) + 0x38));
        zge::Component* const found = hub->find(victims.data.get()[i]);
        if (!found) continue;
        void* const thing = zge::dynamic_cast_to(found, kEntityType, type_of(Kind::Destructible));
        if (!thing) continue;
        const addr health = guest::to_guest(thing) + kHealthOfThing;
        if (port::virtual_call<uint32_t>(guest::ptr(health), 5)) continue;
        if (guest::ref<int32_t>(guest::to_guest(thing) + kMayBeHurt) < 0) continue;
        if (port::virtual_call<x87>(guest::ptr(health), 1, 0u) <= x87(kNone)) continue;
        const StackObject<Damage> damage;
        make_damage(damage.get(), 0, 1, 0);
        damage->attacker = {guest::to_guest(hero.get())};
        damage->kind = kDrains;
        const StackObject<world::HealthPools::Result> result;
        damage->amount = left >= kNone ? left : 0;
        port::virtual_call<void>(guest::ptr(health), 0, damage.get(), result.get());
        total = float(x87(guest::ref<float>(guest::to_guest(result.get()))) + total);
    }
    float wanted = float(port::virtual_call<x87>(&hero->health, 1, 0u) + total);
    if (!(port::virtual_call<x87>(&hero->health, 2, 0u) > x87(wanted))) wanted = float(port::virtual_call<x87>(&hero->health, 2, 0u));
    hero->set_health(wanted);
}
// He drains those who can be finished until his animation ends.
uint32_t IcemanCommands::finish_victim(float seconds) {
    constexpr uint32_t kDrainsThem = 0x1c2cdec, kBusy = 0x20;
    static const float kHalfSecond = 0.5f, kLeast = 0.100000001f;
    Mover& m = body();
    float& per_second = guest::ref<float>(guest::to_guest(&notes[1][0]));
    switch (phase) {
    case 0: {
        hero->freeze_pose();
        port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(kDrainsThem), 0.2f, 0u, 0u, 0u, guest::ref<uint32_t>(guest::to_guest(hero.get()) + 0x1334), 0u);
        hero->set_direction_weights(0, 0, 0);
        velocity_before.x = m.velocity.x, velocity_before.y = m.velocity.y, velocity_before.z = m.velocity.z;
        set_mover_state(hero.get(), kBusy);
        m.velocity = {};
        body().speed = 0;
        hero->start_finishing_scene();
        float length = kLeast;
        if (!(playing_length(hero->model()) - kHalfSecond < x87(kLeast))) length = float(playing_length(hero->model()) - kHalfSecond);
        per_second = float(port::virtual_call<x87>(&hero->health, 2, 0u) / length);
        return next_phase();
    }
    case 1:
        if (!healthy(hero.get())) drain_victims(float(x87(seconds) * per_second));
        else hero->set_used(Power(0), true);
        if (!animation_finished(hero->model())) return 1;
        return next_phase();
    default:
        change(0, Flies);
        return 0;
    }
}

// ---- flying --------------------------------------------------------------------------------------------------------------------------
void IcemanCommands::begin_flying(uint32_t level, const Doing*) {
    if (level) return;
    remove_camera(&turn_camera);
    end_hit_camera();
    Flying& f = flying();
    f.part_of_speed = f.yaw_rate = f.measured_yaw = 0;
    slow_steps = 0;
    stall_time = 0;
}
void IcemanCommands::end_flying(uint32_t level, const Doing*) {
    if (level > 1) return;
    if (!level) {
        remove_camera(&turn_camera);
        remove_camera(&back_camera);
    }
    const auto no_direction = [&] { hero->set_direction_weights(0, 0, 0); };
    switch (action) {
    case Normal: no_direction(); break;
    case TurnsAround:
        flying().shown_pitch = 0;
        flying().across = 0;
        end_turn_camera(2);
        wants_turn = 0;
        break;
    case Beam:
        beam.show(0);
        no_direction();
        hero->straightened = Iceman::NoArm;
        break;
    case Hail:
        no_direction();
        wants_hail = 0;
        break;
    case Blocks:
        no_direction();
        hero->set_shield(0);
        since_block = 0;
        break;
    case FinishesVictim:
        end_finishing_scene(hero.get());
        put(&body().velocity, velocity_before);
        body().speed = length(body().velocity);
        break;
    case Stalls: stall_time = 0; break;
    default: break;
    }
}
bool IcemanCommands::begins_block() {
    if (!wants_block || since_block < float(Reaction::block_pause)) return false;
    wants_block = 0;
    return hero->is_allowed(Power(2));
}
// One of the two waves of water beside him.
void IcemanCommands::set_wave(uint32_t which, float strength) {
    const auto& w = hero->waves[which];
    if (!w.picture.get()) return;
    for (const uint32_t number : {w.sine[0], w.sine[1], w.sine[2], w.strength}) {
        if (!number) continue;
        const float most = guest::ref<float>(guest::ref<addr>(number + 0x1c) + 0x1c);
        guest::ref<float>(number + 0x28) = guest::ref<float>(number + 0x2c) = float(x87(strength) * most);
    }
}
void IcemanCommands::show_waves() {
    static const float kPerSpeed = 0.0192307699f, kPerTurn = 0.0250000004f, kFaster = 0.100000001f;
    const float speed = body().speed, across = flying().across;
    float left = 0, right = 0;
    if (is_held(Accelerate) && x87(float(Flight::brake_speed)) + kFaster < speed) left = right = float(x87(speed) * kPerSpeed);
    else {
        const x87 turn = x87(speed) * kPerTurn * across;
        if (across > kZero) left = float(turn);
        else right = float(-turn);
    }
    set_wave(0, left > kOne ? 1 : left);
    set_wave(1, right > kOne ? 1 : right);
}
uint32_t IcemanCommands::fly(float seconds) {
    static const float kSlow = 0.899999976f;
    constexpr uint32_t kSlots[] = {48, 49, 50, 51, 53, 52, 54, 55};
    constexpr int32_t kMostSlowSteps = 3;
    IcemanMover& m = body();
    const auto falls = [&] { change(0, Tumbles); return 0u; };
    if ((action < Stumbles || action > FinishesVictim) && hero->touches) {
        const bool blocks = action == Blocks;
        const auto too_fast = [&](float limit) { return hero->stability() * limit <= hero->speed_at_wall && hero->touches_hard && !blocks; };
        if (too_fast(Reaction::knockdown_speed)) {
            const port::Temporary<Damage> damage;
            make_damage(&*damage, Reaction::knockdown_damage, 10, 0);
            port::virtual_call<void>(&hero->health, 0, &*damage, 0u);
            cry(0xdd8, 1);
            if (current == Dying) return 0;
            return falls();
        }
        if (too_fast(Reaction::stumble_speed)) {
            cry(0xdd8, 0);
            change(1, Stumbles);
        } else if (!hero->touched) {
            port::virtual_call<void>(this, 46, 0.75f, 0.75f, 400);
            const float part = Reaction::collision_speed;
            m.speed = float(x87(part) * m.speed);
            flying().wanted_speed = m.speed;
            for (float* const f : {&m.velocity.x, &m.velocity.y, &m.velocity.z}) *f = float(x87(part) * *f);
        }
    }
    if (action != FinishesVictim) {
        const float least = float(Flight::least_speed) < float(Flight::brake_speed) ? Flight::least_speed : Flight::brake_speed;
        const x87 half = x87(least) * kHalf;
        if ((half > kSlow ? half : x87(kSlow)) > m.speed) ++slow_steps;
        else slow_steps = 0;
        if (slow_steps >= uint32_t(kMostSlowSteps)) return falls();
    }
    const auto free = [&] { return action == Normal || (action > TurnsAround && action <= Blocks); };
    if (free()) show_waves();
    if (!free()) stall_time = 0;
    else {
        const addr group = guest::to_guest(hero.get()) + 0x1210, sound = guest::to_guest(hero.get()) + 0xf70;
        if (is_held(Accelerate) && m.speed < float(Flight::least_speed) && !(flying().pitch < float(Flight::stall_pitch)) && !is_near_wall()) stall_time = float(x87(seconds) + stall_time);
        else {
            play_one_of_two(group, sound, 0, hero->position(), 0, 0, 1, 0, 1);
            stall_time = 0;
        }
        if (!(stall_time < float(Flight::stall_time))) {
            play_one_of_two(group, sound, 1, hero->position(), 0, 0, 1, 0, 1);
            change(0, Flies, Stalls);
            return 0;
        }
    }
    for (uint32_t done = 0; current == Flies && !done;)
        if (action < std::size(kSlots)) done = port::virtual_call<uint32_t>(this, kSlots[action], seconds);
    return 1;
}
uint32_t IcemanCommands::fly_normally(float) {
    uint32_t& style = notes[1][0];
    const auto mark = [&](uint32_t offset, bool on) {
        uint8_t& b = guest::ref<uint8_t>(guest::to_guest(hero.get()) + offset);
        b = uint8_t((b & ~1) | uint8_t(on));
    };
    constexpr uint32_t kFastLayer = 0x11b4, kBrakeLayer = 0x1180;
    switch (phase) {
    case 0:
        style = 0;
        set_mover_state(hero.get(), 0x21);
        mark(kFastLayer, false);
        mark(kBrakeLayer, false);
        return next_phase();
    case 1:
        style = flying_style(this);
        mark(kFastLayer, style == kAccelerates);
        mark(kBrakeLayer, style == kBrakes);
        play_on_all(style == kAccelerates ? kFliesFast : style == kBrakes ? kFliesBraking : kFliesSlowly, 0.15f, 1);
        return next_phase();
    case 2: break;
    default: return 1;
    }
    if (flying_style(this) != style) {
        change(2, 1);
        return 0;
    }
    hero->set_direction_weights(flying().across, flying().up, 0);
    const bool looks_back = back_camera.get() != nullptr;
    const auto begin = [&](uint32_t what) { change(1, what); return 0u; };
    if (wants_beam && victims.count > 0 && health_of_victims() > kZero && !healthy(hero.get())) {
        wants_beam = 0;
        return begin(FinishesVictim);
    }
    if (!looks_back && wants_beam) {
        wants_beam = 0;
        if (hero->is_allowed(Power(0))) return begin(Beam);
    }
    if (!looks_back && wants_hail) {
        wants_hail = 0;
        if (hero->is_allowed(Power(1))) return begin(Hail);
    }
    if (wants_turn) {
        wants_turn = 0;
        return begin(TurnsAround);
    }
    if (!looks_back && begins_block()) return begin(Blocks);
    return 1;
}
// Starts by itself, or a trigger gives the direction in which he has to fly on.
void IcemanCommands::glide_to(const Matrix* to) {
    if (!current || (current == Flies && action == TurnsAround && notes[1][0])) return;
    change(0, Flies, TurnsAround);
    notes[1][0] = 1;
    glide = *to;
}
uint32_t IcemanCommands::turn_around(float seconds) {
    constexpr uint32_t kAnimations[] = {0x35b6114, 0x5b051e4};
    static const float kLeft = -0.0500000007f, kShortest = 0.100000001f, kLongest = 5;
    IcemanMover& m = body();
    uint32_t &given = notes[1][0], &side = notes[1][1];
    float& duration = guest::ref<float>(guest::to_guest(&notes[1][2]));
    if (!phase) {
        if (given) {
            const Vector &right = m.axes.row[0], &wanted = glide.row[2];
            side = x87(right.z) * wanted.z + x87(right.y) * wanted.y + x87(right.x) * wanted.x > kZero;
            half_turn = kStraight;
            const Vector &x = glide.row[0], &y = glide.row[1], &z = glide.row[2];
            put(&half_turn.row[0], {-x.x, -x.y, -x.z, 0});
            put(&half_turn.row[1], y);
            put(&half_turn.row[2], {-z.x, -z.y, -z.z, 0});
            axes_before = axes_before_inverse = m.axes;
            axes_before_inverse.row[3] = {};
            invert_matrix(&axes_before_inverse, &axes_before_inverse);
            compose(&turned, half_turn, axes_before_inverse);
            turn_of_matrix(&turn, &turned);
        } else side = !(move_stick[0] < kLeft);
        set_mover_state(hero.get(), 0x20);
        hero->freeze_pose();
        play_with_way(kAnimations[side]);
        GameCamera* const v = hero->player->view.get();
        void* const room = zge::operator_new(sizeof(TurnCamera));
        turn_camera = keep<CameraBehaviour>(room ? static_cast<TurnCamera*>(room)->construct_turn(v, hero.get()) : nullptr);
        v->push(turn_camera.get());
        const x87 whole = playing_length(hero->model());
        duration = whole < kLongest ? (whole > kShortest ? float(whole) : kShortest) : kLongest;
        cry(0xdd0, ~0u);
        return next_phase();
    }
    if (phase > 1) {
        flying().wanted_speed = 17;
        flying().added_speed = 0;
        hero->set_direction_weights(0, flying().up, 0);
        return since[2] < kHalf ? 1 : action_ends(0);
    }
    if (given && since[2] < duration) {
        const StackObject<Quaternion> none, part;
        identity(none.get());
        blend_turns(part.get(), none.get(), &turn, float(x87(seconds) / duration));
        const Quaternion q = *part;
        const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
        const float z2 = float(x87(q.z) + q.z), xx = float(q.x * x2), xy = float(q.x * y2), xz = float(x87(q.x) * z2), yy = float(q.y * y2), yz = float(x87(q.y) * z2), zz = float(x87(q.z) * z2), wx = float(q.w * x2);
        const x87 wy = q.w * y2, wz = x87(q.w) * z2;
        const float unset = port::undefined_number(); // the original forgets the place of this one
        const Matrix rotation{{{float(kOne - (x87(zz) + yy)), float(xy + wz), float(xz - wy), 0}, {float(xy - wz), float(kOne - (x87(zz) + xx)), float(x87(wx) + yz), 0},
            {float(wy + xz), float(x87(yz) - wx), float(kOne - (x87(yy) + xx)), 0}, {unset, unset, unset, 0}}};
        compose(&m.axes, m.axes, axes_before_inverse);
        compose(&m.axes, m.axes, rotation);
        compose(&m.axes, m.axes, axes_before);
    }
    if (!model_finished(hero.get())) return 1;
    set_mover_state(hero.get(), 0x21);
    flying().wanted_speed = 17;
    flying().added_speed = 0;
    play_on_all(kFliesSlowly, 0.15f, 1);
    return next_phase();
}
uint32_t IcemanCommands::shoot_beam(float seconds) {
    constexpr uint32_t kBraking[] = {0x64ae256, 0xd4ae256, 0x44ae256, 0x64ae252, 0xd4ae252, 0x44ae252}, kUsual[] = {0x5892f56, 0xe892f56, 0x3892f56, 0x5892f52, 0xe892f52, 0x3892f52};
    static const float kPerDegree = 0.0222222228f, kBegins = 0.170000002f;
    uint32_t& style = notes[1][0];
    float& hitting = guest::ref<float>(guest::to_guest(&notes[1][1]));
    if (back_camera.get()) return action_ends(1);
    if (begins_block()) {
        change(1, Blocks);
        return 0;
    }
    if (phase == 0) {
        hitting = 0;
        hero->straightened = Iceman::RightArm;
        return next_phase();
    }
    if (phase == 1) {
        style = flying().brakes;
        play_on_all(style ? kBraking : kUsual, 0.2f, 1);
        return next_phase();
    }
    if (!(since[2] < kBegins) && !beam.is_on()) beam.show(1);
    if (style != flying().brakes) {
        change(2, 1);
        return 0;
    }
    const x87 to_side = x87(yaw) * kPerDegree + kHalf;
    hero->set_direction_weights(flying().across, to_side < kOne ? (to_side > kZero ? float(to_side) : 0) : 1, 0);
    if (!beam.victims) hitting = float(x87(seconds) + hitting);
    if (since[1] < float(Attacks::least_beam)) return 1;
    if (is_held(FireBeam) && hitting < float(Attacks::most_beam)) return 1;
    return action_ends(0);
}
uint32_t IcemanCommands::throw_hail(float) {
    constexpr uint32_t kBegin[] = {0xe03394c, 0xe033953, 0xe033952, 0xc03396c, 0xc033973, 0xc033972}, kThrow[] = {0x43fd97c, 0x43fd963, 0x43fd962, 0x63fd97c, 0x63fd963, 0x63fd962};
    static const float kPerDegree = 0.0714285746f;
    uint32_t& thrown = notes[1][0];
    uint32_t& flew = guest::ref<uint32_t>(guest::to_guest(hero.get()) + 0x1548);
    if (begins_block()) {
        change(1, Blocks);
        return 0;
    }
    const auto lean = [&] { hero->set_direction_weights(float(x87(guest::ref<float>(guest::to_guest(hero.get()) + 0x15a0)) * kPerDegree), float((x87(flying().across) + kOne) * kHalf), 0); };
    const auto goes_on = [&] {
        if (!model_finished(hero.get())) return 1u;
        advance(2);
        return 0u;
    };
    switch (phase) {
    case 0:
        thrown = 0;
        play_on_all(kBegin, 0.2f, 0);
        return next_phase();
    case 1:
        lean();
        return goes_on();
    case 2:
        flew = 0;
        ++thrown;
        play_on_all(kThrow, 0.2f, 0);
        return next_phase();
    case 3: break;
    default: return action_ends(1);
    }
    const float now = since[2];
    if (wants_beam && (!(now < float(Attacks::hail_begin)) || now <= float(Attacks::hail_end))) {
        change(2, ~0u);                            // no phase: the action ends in this step
        return 0;
    }
    if (wants_hail && (now < float(Attacks::hail_begin) || now > float(Attacks::hail_end))) wants_hail = 0;
    if (wants_hail && flew && thrown < uint32_t(Attacks::most_hail) && !back_camera.get()) {
        wants_hail = 0;
        change(2, 2);
        return 1;
    }
    lean();
    return goes_on();
}
uint32_t IcemanCommands::stumble(float) {
    constexpr uint32_t kAnimations[] = {0x337b604, 0x37d20e4, 0xfe7aa74, 0xe7ce724};
    if (phase) {
        if (model_finished(hero.get())) change(1, 0);
        return 1;
    }
    set_mover_state(hero.get(), 0x21);
    const Vector &w = hero->wall, &across = body().axes.row[0];
    const uint32_t side = !(x87(w.z) * across.z + x87(w.y) * across.y + x87(w.x) * across.x < kZero), up = flying().up > kHalf;
    const uint32_t animation = find_animation_by_hash(kAnimations[side + up * 2]);
    hero->freeze_pose();
    for (const uint32_t place : {1u, 0u, 2u, 3u, 4u, 5u}) play_on(place, animation, 0.1f, 0);
    hero->set_direction_weights(0, 0, 0);
    const x87 half = x87(flying().wanted_speed) * kHalf;
    flying().wanted_speed = half > float(Flight::least_speed) ? float(half) : float(Flight::least_speed);
    port::virtual_call<void>(this, 46, 0.75f, 0.75f, 800);
    return next_phase();
}
uint32_t IcemanCommands::block(float) {
    constexpr uint32_t kAnimations[] = {0x6217c34, 0xce3fa24, 0x21183b4}, kPlaces[] = {1, 0, 2};
    if (phase) {
        hero->set_direction_weights(flying().across, 0, 0);
        if (!(since[1] < float(Reaction::block_time))) change(1, 0);
        return 1;
    }
    set_mover_state(hero.get(), 0x21);
    hero->set_shield(1);
    hero->freeze_pose();
    for (uint32_t i = 0; i < std::size(kPlaces); ++i) play_on(kPlaces[i], find_animation_by_hash(kAnimations[i]), 0.15f, 1);
    flying().added_speed = Reaction::block_speed;
    return next_phase();
}
// Too slow and too steep: he loses the trail for a moment.
uint32_t IcemanCommands::stall(float) {
    uint32_t& braking = notes[1][0];
    const auto goes_on = [&] {
        if (!model_finished(hero.get())) return 1u;
        advance(2);
        return 0u;
    };
    const auto is_over = [&] { return !(body().speed < float(Flight::stall_exit)) || is_near_wall(); };
    switch (phase) {
    case 0:
        braking = 0;
        set_mover_state(hero.get(), 0x21);
        hero->freeze_pose();
        play_whole(0x4d23477, 0.2f);
        advance(2);
        return 0;
    case 1:
        if (!is_held(Accelerate) || flying().pitch < float(Flight::stall_pitch) || is_near_wall()) break;
        if (!model_finished(hero.get())) return 1;
        set_mover_state(hero.get(), 0x23);
        play_whole(0x2917a35, 0.2f);
        advance(2);
        return 0;
    case 2:
        if (is_over()) break;
        return goes_on();
    case 3:
        braking = flying().brakes;
        play_on_all(braking ? kFliesBraking : kFliesSlowly, 0.15f, 1);
        advance(2);
        return 0;
    case 4:
        if (is_over()) break;
        if (flying().brakes != braking) {
            change(2, 3);
            return 0;
        }
        hero->set_direction_weights(flying().across, flying().up, 0);
        return 1;
    default: break;
    }
    return action_ends(0);
}

// ---- falling -------------------------------------------------------------------------------------------------------------------------
// The player can press a button to get up sooner.
void IcemanCommands::quicken_recovery(float seconds) {
    const x87 now = x87(recovery_speed) - x87(float(Reaction::recovery_loss)) * seconds;
    recovery_speed = now > kOne ? float(now) : 1;
    if (!is_held_down(mask_of(Recover), pad) || !is_pressed_now(mask_of(Recover), pad)) return;
    const x87 more = x87(float(Reaction::recovery_gain)) + recovery_speed;
    recovery_speed = more < float(Reaction::most_recovery) ? float(more) : float(Reaction::most_recovery);
}
uint32_t IcemanCommands::crash(float seconds) {
    static const float kPushed = 0.25f, kFromWall = 20, kDown = 10, kFalls = -10;
    constexpr uint32_t kLies = 0x4d7b4e4, kLands = kLies + 0x902c170, kStandsUp = 0x22;
    IcemanMover& m = body();
    Vector& v = m.velocity;
    int32_t& landed_steps = guest::ref<int32_t>(guest::to_guest(&notes[1][0]));
    const auto recover = [&] {
        quicken_recovery(seconds);
        set_animation_speed(hero->model(), recovery_speed);
    };
    switch (phase) {
    case 0: {
        landed_steps = 0;
        recovers = 0;
        recovery_speed = 1;
        begin_hit_camera();
        x87 x, z;
        float up, most;
        if (action == IsHit) {
            const Vector& push = hero->last_push;
            for (float* const f : {&v.x, &v.y, &v.z}) *f = float(x87(*f) * kPushed);
            x = push.x, z = push.z, up = kFalls, most = 50;
        } else {
            const Vector& w = hero->wall;
            x = x87(w.x) * kFromWall, z = float(x87(w.z) * kFromWall), up = float(x87(w.y) * kFromWall - kDown), most = 20;
        }
        x += v.x;
        z += v.z;
        x87 y = kZero;
        const float size = float(zge::square_root(z * z + x * x));
        if (size > most) {
            const float part = float(x87(most) / size);
            x *= part;
            z *= part;
            y = x87(part) * kZero;
        }
        y += up;
        v.x = float(x);
        v.y = float(y);
        v.z = float(z);
        m.speed = float(zge::square_root(z * z + x * x + y * y));
        hero->freeze_pose();
        play_whole(0xf169277, 0.2f);
        set_mover_state(hero.get(), 6);
        port::virtual_call<void>(this, 46, 1.0f, 1.0f, 1000);
        return next_phase();
    }
    case 1: {
        // He gets slower by the length of the very first of these steps in the game.
        if (!(*slowing_known & 1)) {
            *slowing_known |= 1;
            *slowing = seconds;
        }
        for (float* const f : {&v.x, &v.z}) *f = float(-x87(*f) * *slowing + *f);
        m.speed = length(v);
        if (guest::ref<uint32_t>(guest::to_guest(&m) + 0x2c0) == Support::kStands) ++landed_steps;
        else landed_steps = 0;
        const bool lands = landed_steps >= *steps_until_landed;
        if (!lands && !model_finished(hero.get())) {
            recover();
            return 1;
        }
        play_with_way(lands ? kLands : kLies);
        set_mover_state(hero.get(), 0x24);
        v = {};
        m.speed = 0;
        return next_phase();
    }
    case 2:
        if (model_finished(hero.get())) return next_phase();
        recover();
        if (recovers && m.state != kStandsUp) {
            set_mover_state(hero.get(), kStandsUp);
            m.speed = Reaction::recovery_speed;
            const Vector& ahead = m.axes.row[2];
            put(&v, {float(x87(m.speed) * ahead.x), float(x87(m.speed) * ahead.y), float(x87(m.speed) * ahead.z), 0});
        }
        return 1;
    default:
        change(0, Flies);
        return 0;
    }
}

// ---- aiming --------------------------------------------------------------------------------------------------------------------------
uint32_t IcemanCommands::is_near_wall() {
    static const float kNear = 9;
    const StackObject<Vector> place, direction;
    if (!hero->read_aim(0, place.get(), direction.get())) return 0;
    const Vector& mine = body().place;
    const x87 x = x87(place->x) - mine.x, y = x87(place->y) - mine.y, z = x87(place->z) - mine.z;
    return z * z + y * y + x * x < kNear;
}
void IcemanCommands::reset_aim() {
    aim = kStraight;
    yaw = pitch = 0;
    port::call_at_depth(0);
    port::virtual_call<void>(&targets, 15);
}
void IcemanCommands::aim_along(const Vector* direction) {
    const StackObject<Vector> d;
    const float size = length(*direction);
    if (zge::absolute(size) < kNothing) put(d.get(), guest::ref<Vector>(kArmDown));
    else {
        const x87 part = kOne / x87(size);
        put(d.get(), {float(part * direction->x), float(part * direction->y), float(part * direction->z), 0});
    }
    angles_of(d.get(), &yaw, &pitch);
    pitch = within(pitch, -float(Aiming::most_down), float(Aiming::most_up));
    yaw = within(yaw, -float(Aiming::most_yaw), float(Aiming::most_yaw));
    aim = kStraight;
    rotate_about_x(&aim, &aim, steps(pitch));
    rotate_about_y(&aim, &aim, steps(yaw));
}
void IcemanCommands::aim_in_direction(const Vector* v) {
    const StackMatrix own;
    Matrix& m = *own.get();
    m = body().axes;
    m.row[3] = {};
    invert_matrix(&m, &m);
    const StackObject<Vector> to;
    const auto part = [&](float Vector::* k) { return (v->x * m.row[0].*k + v->y * m.row[1].*k) + (v->z * m.row[2].*k + m.row[3].*k); };
    *to = {part(&Vector::x), part(&Vector::y), part(&Vector::z), part(&Vector::w)};
    aim_along(to.get());
}
void IcemanCommands::aim_at_place(const Vector* place) {
    const Vector* const mine = hero->position();
    const StackObject<Vector> d;
    if (mine) put(d.get(), *mine);
    d->x = float(x87(place->x) - d->x);
    d->y = float(place->y - (x87(d->y) - kOne));
    d->z = float(x87(place->z) - d->z);
    if (zge::absolute(float(x87(d->z) * d->z + x87(d->y) * d->y + x87(d->x) * d->x)) < kNothing) return;
    aim_in_direction(d.get());
}
void IcemanCommands::aim_in_world(Matrix* to) { compose(to, aim, body().axes); }
void IcemanCommands::read_velocity_of(void* entity, Vector* to) {
    *to = {};
    if (const addr body = body_of_entity(entity)) {
        put(to, velocity_of_body(body));
        return;
    }
    const auto cast = [&](addr type) { return zge::dynamic_cast_to(entity, kEntityType, type); };
    if (void* const fighter = cast(type_of(Kind::Fighter))) {
        put(to, *port::virtual_call<const Vector*>(fighter, 26));
        return;
    }
    if (void* const ghost = cast(kFreezableType))
        if (Capsule* const capsule = guest::ref<Ptr<Capsule>>(guest::to_guest(ghost) + 0x54c).get()) put(to, *velocity_of_capsule(capsule));
}
void IcemanCommands::update_targets(float seconds) {
    GameCamera* const v = view();
    const StackMatrix axes;
    port::virtual_call<void>(v, 14, axes.get());
    port::virtual_call<void>(v, 13);
    targets.slot(16);
    const uint32_t before = locked;
    locked = locks;
    if (!before && locks)
        if (FlightCamera* const c = following_camera(v)) c->smoothing = Aiming::lock_smoothing;
    if (waits_for_next) since_next = float(x87(seconds) + since_next);
    // Pressed twice: no target. Pressed once: another one, after a short time.
    if (wants_next_target) {
        wants_next_target = 0;
        if (waits_for_next) {
            targets.slot(24, 0u);
            waits_for_next = 0;
        } else {
            waits_for_next = 1;
            since_next = 0;
        }
    }
    if (!waits_for_next || since_next < float(Aiming::switch_time)) return;
    waits_for_next = 0;
    Targetable* const now = targets.slot<Targetable*>(23);
    Targetable* const first = targets.slot<Targetable*>(13, 0u);
    Targetable* const second = targets.slot<Targetable*>(13, 1u);
    Targetable* const next = now && now == first ? second : first;
    if (!next) return;
    const StackObject<Vector> place;
    next->read_place(place.get());
    if (!is_on_screen(place.get())) return;
    Entity* const e = port::virtual_call<Entity*>(next, 1);
    if (!e || is_visible(hero.get(), e)) targets.slot(24, next);
}
void IcemanCommands::show_target(Targetable* target) {
    if (!target) {
        target_picture.hide();
        return;
    }
    const StackObject<Vector> place;
    target->read_place(place.get());
    target_picture.show_from_camera(place.get(), 0xff);
}
void IcemanCommands::show_aim() {
    const Frame frame = Frame::aligned(0x20);  // the beam starts scenes
    const float seconds = float(seconds_of_step());
    const auto playing = [] { return guest::ref<uint32_t>(guest::ref<addr>(guest::to_guest(the_level()) + 8)) == 1; };
    if (playing()) {
        Targetable* const target = targets.slot<Targetable*>(23);
        show_target(target);
        if (target) {
            const StackObject<Vector> place;
            target->read_place(place.get());
            marker.set_target(place.get());
            marker.shown = !is_on_screen(place.get());
        } else marker.shown = 0;
    } else {
        target_picture.hide();
        reticle_picture.hide();
        marker.shown = 0;
    }
    frame.inside(1, [&] { update_reticle(seconds); });
    frame.inside(1, [&] { beam.update(seconds); });
}
// The stick moves the reticle within a window around the middle; he aims at a place 100 m behind it.
void IcemanCommands::update_reticle(float seconds) {
    static const float kFar = 100;
    Targetable* const target = targets.slot<Targetable*>(23);
    GameCamera* const v = view();
    const StackMatrix axes;
    port::virtual_call<void>(v, 14, axes.get());
    Vector eye{};
    if (const Vector* const at = port::virtual_call<const Vector*>(v, 13)) put(&eye, *at);
    bool visible = Reticle::visible && current != Dying;
    if (visible) {
        if ((current == Flies && action == TurnsAround) || (current == Tumbles && !action) || back_camera.get()) visible = false;
        else visible = guest::ref<uint32_t>(guest::ref<addr>(guest::to_guest(the_level()) + 8)) == 1;
    }
    x87 up = signed_power(move_stick[1], Reticle::exponent);
    const float across = float(signed_power(move_stick[0], Reticle::exponent));
    up = float(up);
    if (guest::ref<uint32_t>(guest::to_guest(options()) + 0x34)) up *= kMinus;
    const float wanted_pitch = float(x87(float(Reticle::most_yaw)) * up); // not that of the pitch
    const x87 wanted_yaw = x87(float(Reticle::most_yaw)) * across;
    const float fastest = Reticle::fastest;
    const float pitch_rate = within(float((x87(within(wanted_pitch, -float(Reticle::most_down), Reticle::most_up)) - reticle_pitch) * float(Reticle::sensitivity)), -fastest, fastest);
    const x87 yaw_wish = (wanted_yaw - reticle_yaw) * float(Reticle::sensitivity); // not rounded before it is used
    const x87 yaw_rate = std::max(std::min(yaw_wish, x87(fastest)), x87(-fastest));
    const x87 pitch = x87(pitch_rate) * seconds + reticle_pitch;
    reticle_pitch = float(pitch);
    reticle_yaw = float(yaw_rate * seconds + reticle_yaw);
    const StackMatrix turned_by;
    Matrix& m = *turned_by.get();
    m = kStraight;
    const auto exact_steps = [](x87 degrees) { return int32_t(int64_t(degrees * kStepsPerDegree)); };
    rotate_about_x(&m, &m, exact_steps(pitch));
    rotate_about_y(&m, &m, exact_steps(reticle_yaw));
    compose(&m, m, locked && target ? body().axes : *axes.get());
    const StackObject<Vector> far;
    const Vector& ahead = m.row[2];
    far->x = float(x87(ahead.x) * kFar + eye.x);
    far->y = float(x87(ahead.y) * kFar + eye.y);
    far->z = float(x87(float(x87(ahead.z) * kFar)) + eye.z);
    if (visible) {
        const x87 x = x87(eye.x) - far->x, y = x87(eye.y) - far->y, z = x87(eye.z) - far->z;
        const float square = float(z * z + y * y + x * x);
        reticle_picture.show(far.get(), float(zge::square_root(zge::absolute(square))), 0xff);
    } else reticle_picture.hide();
    aim_at_place(far.get());
}
} // namespace xmn::heroes
