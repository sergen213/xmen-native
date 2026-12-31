#include "world/sound_slot.h"
#include "zge/animation.h"
#include "world/movement.h"
#include "world/figure_cloth.h"
#include "zge/model.h"
#include "zge/animation_player.h"
#include "heroes/hero_body.h"
#include "port/frame.h"
#include "heroes/mission.h"
#include "heroes/original.h"
#include "heroes/nightcrawler.h"
#include "heroes/wolverine.h"
#include "zge/runtime_types.h"
#include <bit>
#include <cstring>

namespace xmn::heroes {
namespace { Hero* hero_of(Health* h) { return guest::ptr<Hero>(guest::to_guest(h) - offsetof(Hero, health)); } }
Hero* the_hero() {
    const auto word = [](uint32_t at) { return guest::ref<uint32_t>(at); };
    return guest::ptr<Hero>(word(word(word(guest::to_guest(original::the_level()) + 0xc) + 0xac) + 0xd4));
}
void* cast_character(Hero* h, Kind kind) { return zge::dynamic_cast_to(h, original::type_of(Kind::Character), original::type_of(kind)); }
uint32_t index_of(Who w) { return w == Who::Nightcrawler ? 1 : w == Who::Iceman ? 2 : 0; }
uint8_t profile_index_of(Who w) { return w == Who::Iceman ? 1 : w == Who::Nightcrawler ? 2 : 0; }
uint8_t upgrade_of(Who w, uint32_t which) { return original::profile()->upgrades[profile_index_of(w)][which]; }

// ---- places on the body -----------------------------------------------------------------------------------------
void read_bone_place(Entity* e, uint32_t bone, Vector* to) {
    const uint32_t skeleton = original::skeleton(e->model());
    xmn::zge::point_of_bone(guest::ptr<const zge::ModelInstance>(skeleton), guest::ptr<const zge::ModelPart>(original::find_bone(skeleton, bone)), guest::ptr<const zge::Vector>(original::kOrigin), to, 0);
}
void read_bone_matrix(Entity* e, uint32_t bone, Matrix* to) {
    const uint32_t skeleton = original::skeleton(e->model());
    original::bone_matrix(skeleton, original::find_bone(skeleton, bone), to, 0);
}
void Hero::between_hands(Vector* to) {
    static const float kHalf = 0.5f;
    port::Temporary<Vector> right;
    port::virtual_call<void>(this, 34, &*right);
    read_bone_place(this, "Fingers1_R"_id, to);
    to->x = float((x87(right->x) + to->x) * kHalf);
    to->y = float((x87(right->y) + to->y) * kHalf);
    to->z = float((x87(right->z) + to->z) * kHalf);
}
void Hero::read_front(Vector* to) {
    const StackMatrix axes;
    read_orientation(axes.get());
    const Vector& ahead = axes.get()->row[2];
    to->x = ahead.x;
    to->y = ahead.y;
    to->z = ahead.z;
}

// ---- powers, points -------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t bit(Power p) { return 1u << (uint32_t(p) & 31); }
void set(uint32_t& bits, Power p, bool on) { bits = on ? bits | bit(p) : bits & ~bit(p); }
}
bool Hero::is_allowed(Power p) { return allowed & bit(p); }
void Hero::allow(Power p, bool on) { set(allowed, p, on); }
bool Hero::has_used(Power p) { return used & bit(p); }
void Hero::set_used(Power p, bool on) { set(used, p, on); }

uint8_t Hero::scoring_class_of(uint32_t name) {
    // Later stages of two bosses, and the brutes that Nightcrawler meets, have a class of their own.
    constexpr uint32_t kDeathstrike = 0xd893821, kSabretooth = 0x7941fc1, kBruiserOfNightcrawler = 0x9e7e253;
    if (name == "LdyDeath"_id) name = kDeathstrike;
    else if (name == "SbrTooth"_id) name = kSabretooth;
    else if (name == "Bruiser"_id && who == Who::Nightcrawler) name = kBruiserOfNightcrawler;
    struct Entry { uint32_t name; port::addr value; };
    constexpr Entry kClasses[] = {{"Complete Wave"_id, 0x8d7ba8}, {"Complete Room"_id, 0x8d7bc0}, {"Complete Objective"_id, 0x8d7bd8}, {"Slicer"_id, 0x8d7950},
        {"Bruiser"_id, 0x8d7968}, {"Lancer"_id, 0x8d7980}, {0x8c7c3f, 0x8d7998}, {"Lieutnt"_id, 0x8d79b0}, {kSabretooth, 0x8d79e0}, {kDeathstrike, 0x8d79f8},
        {"SilvSam"_id, 0x8d7a10}, {0xd893822, 0x8d7a28}, {0x7941fc2, 0x8d7a40}, {"SldrGrnt"_id, 0x8d7a58}, {kBruiserOfNightcrawler, 0x8d7a70}, {"LancerNC"_id, 0x8d7a88},
        {0x5215e, 0x8d7ab8}, {"DemonNC"_id, 0x8d7ad0}, {"HovSent"_id, 0x8d7b00}, {"FireRptr"_id, 0x8d7b30}, {"FSerpent"_id, 0x8d7b48}, {"FlySent"_id, 0x8d7b60},
        {"DefSent"_id, 0x8d7b78}, {"HrvSent"_id, 0x8d7b90}};
    for (const Entry& e : kClasses)
        if (e.name == name) return uint8_t(original::Tuning<uint32_t>{e.value});
    return 0;
}
uint32_t Hero::points_of_class(uint8_t c) { return c ? original::tuning_array<uint32_t>(original::kPointsOfClass, c) : 0; }
uint32_t Hero::points_of(uint32_t name) { return points_of_class(scoring_class_of(name)); }
uint8_t Hero::scoring_class_of_entity(Entity* e) {
    auto* const f = static_cast<Fighter*>(cast_entity(e, Kind::Fighter));
    return f ? scoring_class_of(f->definition->name) : 0;
}
uint8_t Hero::rank_of(float score) {
    for (uint32_t i = 8; i-- > 0;)
        if (original::tuning_array<float>(original::kRankScores[index_of(who)], i) <= score) return uint8_t(i + 1);
    return 1;
}
x87 Hero::difficulty_factor(uint32_t difficulty) {
    return original::tuning_array<float>(original::kDifficultyFactors, index_of(who) * 3 + (difficulty > 2 ? 0 : difficulty));
}

// ---- health ----------------------------------------------------------------------------------------------------------
x87 current_health(Health* h, uint32_t) { return hero_of(h)->health_now; }
uint32_t is_dead(Health* h) { return hero_of(h)->commands->current == Commands::kDying; }
bool Hero::healthy() { return original::healthy(this); }
void Hero::show_length_of_health_bar() {
    original::set_length_of_health_bar(original::tuning_array<float>(original::kHealthBarLengths, upgrade_of(who, 0)));
}
void Hero::change_health(float value) {
    static const float kHundred = 100, kNoticeable = 0.001f;
    const float before = health_now;
    x87 now = value;
    if (health.maximum() < value) now = health.maximum();
    if ((!*original::invincible && !invincible) || now > health_now) health_now = float(now);
    if (zge::absolute(float(now - before)) < kNoticeable) return;
    original::show_health(0, float(x87(health_now) / health.maximum() * kHundred), 0, 1, 0);
    show_length_of_health_bar();
}
void Hero::add_health(float value) { set_health(float(health.current() + value)); }
void Hero::take_health(float value) { set_health(float(health.current() - value)); }
uint32_t Hero::rise_again() {
    if (health_now > 0) return 0;
    set_health(float(health.maximum()));
    respawn_at(this, start_place, 0);
    original::send_to_all(original::scene_objects(), 0x98ba945, this);
    end_all_projectiles();
    return 1;
}

// ---- place -------------------------------------------------------------------------------------------------------------
x87 Hero::mass() { return original::tuning_array<float>(original::kMasses, index_of(who)); }
uint32_t Hero::set_mover_place(const Vector* v) {
    Vector& place = mover->place;
    place.x = v->x;
    place.y = v->y;
    place.z = v->z;
    if (body) {
        const Vector& centre = guest::ref<Vector>(guest::to_guest(body.get()) + 0xc0);
        const StackVector to({v->x + centre.x, v->y + centre.y, v->z + centre.z, 0.0f + centre.w});
        original::set_body_place(body.get(), to.get());
    }
    return 1;
}
uint32_t Hero::set_mover_axes(const Matrix* m) {
    mover->axes = *m;
    return 1;
}
uint32_t Hero::set_mover_quaternion(const Quaternion* q) {
    const StackMatrix axes;
    zge::set_axes(axes.get(), *q);
    port::virtual_call<void>(this, 25, axes.get());
    return 1;
}
void Hero::turn(const Matrix* m) {
    set_orientation(m);
    port::virtual_call<void>(this, 25, m);
    flags |= Moved;
}
void Hero::turn(const Quaternion* q) {
    port::virtual_call<void>(this, 4, q);
    port::virtual_call<void>(this, 24, q);
}
void Hero::put(const Vector* v) {
    set_position(v);
    port::virtual_call<void>(this, 23, v);
    flags |= Moved;
    const auto& level = guest::ref<original::LevelObjects>(guest::ref<uint32_t>(guest::to_guest(original::the_level()) + 0xc));
    if (v->y > level.lowest_place && level.has_lowest_place && level.respawns_below) respawn_near(this, original::kBelowTheWorld); // y points down
    original::the_camera()->since_teleport = 1;
}
void Hero::respawn(const Vector* place, const Matrix* axes, uint32_t) {
    original::send_to_all(original::scene_objects(), 0x8fc405b, this);
    xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(model()));
    put(place);
    turn(axes);
    xmn::world::Movement::place_at(reinterpret_cast<world::Movement*>(mover.get()), reinterpret_cast<const world::Vec*>(place), reinterpret_cast<const world::Matrix*>(axes));
    original::set_mover_state(this, 2);
    commands->reset();
    blow_state.get()[4] = 0;
    if (cloth)
        for (uint32_t i = 0; i < guest::ref<uint16_t>(guest::to_guest(cloth.get()) + 0xa); ++i) world::Cloth::reset(guest::ptr<world::Cloth>(original::element(cloth.get(), i)));
    if (GameCamera* const view = player->view.get()) view->jump();
}
void Hero::respawn_with(const Vector* place, const Quaternion* q, uint32_t reason) {
    const StackMatrix axes;
    zge::set_axes(axes.get(), *q);
    for (Vector& v : axes.get()->row) port::garbage(&v.w, 4);
    port::virtual_call<void>(this, 81, place, axes.get(), reason);
}
void Hero::look_at(Entity* target, uint32_t level) {
    static const float kOne = 1, kNothing = 1e-5f;
    Mover* const m = mover.get();
    port::Temporary<Vector> to;
    read_position(target, &*to);
    Vector way{float(x87(to->x) - m->place.x), float(x87(to->y) - m->place.y), float(x87(to->z) - m->place.z), 0};
    if (level) way.y = 0;
    const float length = float(zge::square_root(x87(way.z) * way.z + x87(way.x) * way.x + x87(way.y) * way.y));
    if (zge::absolute(length) < kNothing) return;
    const x87 part = x87(kOne) / length;
    const StackVector ahead({float(way.x * part), float(way.y * part), float(way.z * part), 0});
    port::garbage(&ahead.get()->w, 4);
    original::face(m, ahead.get());
}
void Hero::move_phantom() {
    const Mover& m = *mover;
    const x87 offset = -x87(float(original::Tuning<float>{original::kPhantomOffset}));
    const Vector& up = m.axes.row[1];
    const float x = float(offset * up.x), y = float(offset * up.y);
    const x87 z = offset * up.z;
    const StackVector at({float(x87(x) + m.place.x), float(x87(y) + m.place.y), float(z + m.place.z), 0});
    original::set_phantom_place(phantom.get(), at.get(), 0);
}
void Hero::remember_axes(const Matrix* m) { remembered_axes = *m; }

// Hits of one step count with their mean place.
void Hero::obey(const Frame& frame, float seconds) {
    static const float kOne = 1;
    Blow& blow = guest::ref<Blow>(guest::to_guest(mover.get()) + 0x300);
    if (blow.count > 1) {
        const x87 part = kOne / int32_t(blow.count);
        blow.place.x = float(part * blow.place.x);
        blow.place.y = float(part * blow.place.y);
        blow.place.z = float(part * blow.place.z);
    }
    frame.next_call(1);
    port::virtual_call<void>(commands.get(), 44, seconds);
    frame.inside(1, [&] { advance_animation(seconds); });
    std::memset(static_cast<void*>(&blow), 0, sizeof blow);
    frame.next_call(5);
    xmn::world::step_move(reinterpret_cast<world::MovingHero*>(this), seconds);
}
void Hero::look(const Frame& frame, uint32_t matrix, float seconds) {
    frame.next_call(8);
    xmn::world::show_move(reinterpret_cast<world::MovingHero*>(this), seconds, 1);
    frame.next_call(1);
    port::virtual_call<void>(this, 90, seconds);
    frame.inside(1, [&] { refresh_animation(seconds); });
    if (!(guest::ref<uint8_t>(guest::to_guest(commands.get()) + 0x614) & 0x10)) {
        Matrix* const view = frame.local<Matrix>(matrix);
        frame.inside(1, [&] { player->view->read_upright(view); }); // it has a matrix of its own on the stack
        remember_axes(view);
    }
    animation_done = 0;
    float& pause = guest::ref<float>(guest::to_guest(mover.get()) + 0x598);
    const x87 left = x87(pause) - seconds;
    pause = 0 > left ? 0 : float(left);
}
void Hero::move(const Frame& frame, uint32_t room, float seconds) {
    static const x87 kOne = 1;
    struct Step { float from, to, seconds, rate; };
    Step* const step = frame.local<Step>(room);
    Physics* const physics = original::physics();
    const float now = physics->now;
    const x87 then = x87(seconds) + now;
    step->from = now;
    step->to = float(then);
    step->seconds = float(then - now);
    step->rate = step->seconds == 0 ? 0 : float(kOne / step->seconds);
    frame.next_call(2);
    port::virtual_call<void>(this, 79, physics, step);
    frame.next_call(1);
    port::virtual_call<void>(this, 80, seconds);
}

// ---- animation, attacks --------------------------------------------------------------------------------------------------
// How long the new animation blends into the old one depends on both, or on one of them.
uint32_t Hero::play_animation(const uint32_t* animation, float blend, uint32_t mode, uint32_t stepped, uint32_t context, uint32_t layer, float skip) {
    constexpr uint32_t kMainLayer = 0xcc2d324;
    const uint32_t m = model();
    if (layer != kMainLayer && !original::find_layer(m, layer)) xmn::zge::add_pose(guest::ptr<zge::SceneObject>(m), layer);
    const uint32_t* const running = original::running_animation(m);
    if (who != Who::Wolverine || !*original::raw_animations) {
        const auto blend_between = [&](uint32_t from, uint32_t to) { return original::find_transition(transitions.get(), from, to); };
        const original::Transition* t = running ? blend_between(*running, *animation) : nullptr;
        if (!t) t = blend_between(0, *animation);
        if (!t) t = blend_between(*animation, 0);
        if (!t) t = blend_between(0, 0);
        if (t) blend = t->seconds;
    }
    const uint32_t started = original::start_animation(m, layer, animation, blend, mode | 8, stepped, context);
    if (skip > 0) {
        const uint32_t track = zge::newest_run_of(guest::ptr<zge::SceneObject>(m), layer);
        xmn::zge::shift_times(guest::ptr<zge::SceneObject>(m), guest::ptr<zge::Pose>(original::find_layer(m, layer)), track, skip);
    }
    return started;
}
void stop_animation(Hero* h) { xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(h->model())); }
uint32_t Hero::advance_animation(float seconds) {
    const uint32_t m = model();
    Frame::plain(12).next_call(2);
    const uint32_t result = xmn::zge::update_animations(guest::ptr<zge::SceneObject>(m), seconds);
    if (original::animation_finished(m)) animation_done |= 1;
    return result;
}
void Hero::stop_moving() {
    xmn::world::stop_with_blend(reinterpret_cast<world::MovingHero*>(this));
    xmn::zge::nudge(guest::ptr<zge::SceneObject>(model()));
}
void Hero::read_bones() { bone_pairs = original::pair_bones(model(), original::kBonePairs); }
void Hero::forget_hits() {
    for (HitList& l : hits) l.count = 0;
}
uint32_t Hero::was_hit(uint32_t list, uint32_t victim) {
    const HitList& l = hits[list];
    for (uint32_t i = 0; i < l.count; ++i)
        if (l.victims[i] == victim) return victim;
    return 0;
}
void Hero::add_hit(uint32_t list, uint32_t victim) {
    HitList& l = hits[list];
    if (victim && was_hit(list, victim)) return;
    if (l.count < HitList::kMost) l.victims[l.count++] = victim;
}
void Hero::forget_limbs() { limbs_that_wait = swinging_limbs = 0; }
void Hero::remove_listed(uint32_t object) {
    for (uint32_t i = 0; i < listed_count;) {
        if (listed[i] == object) listed[i] = listed[--listed_count];
        else ++i;
    }
}
void Hero::set_flag_2(uint32_t on) { flags ^= (on * 2 ^ flags) & Flag2; }
void Hero::reset_attacks() {
    forget_limbs();
    last_swing_missed = set_only_cd4 = 0;
    forget_hits();
    blow_state.get()[6] = 0;
}
void Hero::cancel_commands() {
    if (commands) commands->cancel();
}
void Hero::make_commands() {
    if (who == Who::Nightcrawler || who == Who::Iceman) return; // they do it themselves
    const bool wolverine = who == Who::Wolverine;
    void* const room = zge::operator_new(wolverine ? 0xda0 : 0x74c);
    Commands* made = nullptr;
    if (room) made = wolverine ? static_cast<WolverineCommands*>(room)->construct_for(player.get()) : static_cast<Commands*>(room)->construct(player.get());
    commands = keep(made);
}
uint32_t Hero::costume() {
    const original::Profile* const p = original::profile();
    const uint32_t chosen = who == Who::Wolverine ? p->costumes[0] : who == Who::Iceman ? p->costumes[1] : who == Who::Nightcrawler ? p->costumes[2] : 0;
    return guest::ptr<uint32_t>(original::kCostumes)[uint32_t(who) * 3 + chosen];
}
x87 Hero::cooldown() { return static_cast<Nightcrawler*>(this)->controls()->cooldown(); }
bool Hero::teleporting() { return static_cast<Nightcrawler*>(this)->teleport_target() != nullptr; }

// ---- attacks ---------------------------------------------------------------------------------------------------------------
namespace { constexpr uint32_t kNoLimb = 9999; }
uint32_t is_start_event(uint32_t number) { return number <= 10 && number % 2 == 0; }
uint32_t limb_of_event(uint32_t number) { return number <= 11 ? number / 2 : kNoLimb; }
void set_bit(uint32_t* bits, uint32_t i) { *bits |= 1u << (i & 31); }
uint32_t take_lowest_bit(uint32_t* bits) {
    if (!*bits) return kNoLimb;
    const uint32_t i = uint32_t(std::countr_zero(*bits));
    *bits &= *bits - 1;
    return i;
}
void remember_direction(Hero* h, const Vector* v) {
    static const float kNothing = 1e-5f, kOne = 1;
    Vector& to = guest::ref<Vector>(guest::to_guest(h->blow_state.get()) + 0x20);
    const float length = float(zge::square_root(x87(v->x) * v->x + x87(v->y) * v->y + x87(v->z) * v->z));
    if (zge::absolute(length) < kNothing) {
        const Vector& ahead = h->mover->axes.row[2];
        to.x = ahead.x;
        to.y = ahead.y;
        to.z = ahead.z;
        return;
    }
    const x87 part = kOne / x87(length);
    const float x = float(part * v->x), y = float(part * v->y), z = float(part * v->z);
    to.x = x;
    to.y = y;
    to.z = z;
}
void Hero::restart_steps(bool alive) {
    const Vector* const place = position();
    const port::addr steps = guest::to_guest(this) + 0x80;
    if (alive) xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x14));
    else {
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x1c));
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x24));
    }
    original::update_steps(steps, guest::to_guest(this) + 0x4c, alive, place, 0, 0, 1, steps + 0x14, steps + 0x1c, steps + 0x24, 0, 1, 0);
}
void Hero::refresh_animation(float) { xmn::zge::mix_poses(guest::ptr<zge::SceneObject>(model())); }
bool Hero::supported() {
    constexpr uint32_t kStands = 2;
    const port::addr m = guest::to_guest(mover.get());
    return mover->at_wall || guest::ref<uint32_t>(m + 0x28c) || guest::ref<uint32_t>(m + 0x2c0) == kStands;
}
} // namespace xmn::heroes
