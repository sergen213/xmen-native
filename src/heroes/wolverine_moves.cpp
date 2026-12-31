// Wolverine on the ground and in the air: standing, running, jumping, falling, and the time after a blow has hit him.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
const float kZero = 0, kNothing = 9.99999975e-06f, kAlmost = 0.0500000007f, kBlend = 0.150000006f, kShort = 0.0500000007f;
constexpr uint32_t kFallStage = 2, kStandStage = 3;
constexpr float kFar = 12;
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
bool is_none(float v) { return zge::absolute(v) < kNothing; }
void switch_reactions(Hero* h, uint32_t on) { port::virtual_call<void>(h, 57, on); }
void end_blow(Hero* h) { port::virtual_call<void>(h, 47); }
float& turning_speed(Mover* m) { return at<float>(m, 0x59c); }
}

// ---- parts -------------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::stop_stick() { at<Vector>(mover.get(), 0x30) = {}; }
void WolverineCommands::stop() { hero->mover->velocity = {}; }
void WolverineCommands::take_objects(float seconds) {
    constexpr uint32_t kLevelWithStorm = 5;
    if (!button(Lightning).pressed || *level_number != kLevelWithStorm) return;
    if (StormLightning* const l = storm_lightning->get()) l->strike(hero.get(), std::bit_cast<uint32_t>(seconds), 0);
}
void WolverineCommands::jump_off() { limit_speed(mover.get(), guest::ref<uint32_t>(kJumpOffSpeeds + index_of_hero(hero.get()) * 24 + 8)); }

// ---- thrown, lying, dying ------------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::update_thrown(float) {
    enum : uint8_t { Begins = 0, Flies = 1, GetsUp = 2 };
    constexpr addr kThrownAnimation = 0x82d23c, kLandingAnimation = 0x82d240;
    static const float kThrownBlend = 0.150000006f, kRisen = 0.0500000007f;
    switch (phase) {
    case Begins:
        set_mover_state(hero.get(), 6);
        hero->put(&thrown_from);
        mover->velocity.x = thrown_speed.x, mover->velocity.y = thrown_speed.y, mover->velocity.z = thrown_speed.z;
        port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(guest::ref<uint32_t>(kThrownAnimation)), kThrownBlend, 1u, 0u, 0u, 0xcc2d324u, 0u);
        change(2, Flies);
        return 0;
    case Flies: {
        if (!mover->at_wall) return 1;
        const uint32_t animation = find_animation_by_hash(guest::ref<uint32_t>(kLandingAnimation));
        port::virtual_call<void>(hero.get(), 27, animation, kThrownBlend, 0u, kMoveByAnimation, at(hero.get(), 0xcd0), 0xcc2d324u, 0u);
        start_root_motion(hero.get(), guest::ptr<const uint32_t>(animation), at(hero.get(), 0xcd0));
        change(2, GetsUp);
        return 0;
    }
    case GetsUp:
        if (!ends_within(hero->model(), kRisen)) return 1;
        set_mover_state(hero.get(), 2);
        change(0, Moving);
        return 0;
    default: return 1;
    }
}
// Takes the one who lies in front of him from the ground, on his claws.
uint32_t WolverineCommands::take_lying(float) {
    enum : uint8_t { Begins = 0, Lifts = 1 };
    constexpr uint32_t kTakes = 0x5b8f173, kHeldPart = 0x4b0;
    static const float kTakeBlend = 0.150000006f, kTaken = 0.0500000007f;
    const auto held = [&] { return guest::ptr<uint8_t>(guest::to_guest(lying.get()) + kHeldPart); };
    switch (phase) {
    case Begins: {
        face_entity(mover.get(), guest::to_guest(lying.get()), 1);
        set_mover_state(hero.get(), 6);
        port::virtual_call<void>(held(), 2);
        const uint32_t animation = find_animation_by_hash(kTakes);
        port::virtual_call<void>(hero.get(), 27, animation, kTakeBlend, 0u, kMoveByAnimation, at(hero.get(), 0xcd0), 0xcc2d324u, 0u);
        start_root_motion(hero.get(), guest::ptr<const uint32_t>(animation), at(hero.get(), 0xcd0));
        change(2, Lifts);
        return 1;
    }
    case Lifts:
        if (!ends_within(hero->model(), kTaken)) return 1;
        port::virtual_call<void>(held(), 4);
        lying = {};
        set_mover_state(hero.get(), 2);
        change(0, Moving);
        return 0;
    default: return 1;
    }
}
uint32_t WolverineCommands::die(float) {
    enum : uint8_t { Begins = 0, Falls = 1, Drops = 2, Sinks = 3, Lies = 4, Over = 5 };
    static const float kUpright = 9.99999975e-06f, kSlow = 0.100000001f, kLongEnough = 1;
    constexpr uint32_t kDies = 0x782a4e8;
    Mover& m = *mover;
    const auto halt = [&] {                        // no wish, no way, no speed
        Vector& wanted = at<Vector>(&m, 0x30);
        wanted.x = origin->x, wanted.y = origin->y, wanted.z = origin->z;
        m.velocity.x = origin->x, m.velocity.y = origin->y, m.velocity.z = origin->z;
        at<float>(&m, 0x440) = 0;
    };
    const auto halt_across = [&] { m.velocity.z = 0, m.velocity.x = 0; };
    switch (action) {
    case Begins: {
        halt();
        *set_only_8dde7c = 0;
        guest::ref<uint8_t>(0x8dde80) = 1;
        const Vector& ahead = m.axes.row[2];
        if (!(zge::float_absolute(ahead.y) < x87(kUpright))) {
            const StackObject<Vector> level;
            *level = {ahead.x, 0, ahead.z, level->w};
            face(&m, level.get());
        }
        const uint32_t animation = find_animation_by_hash(kDies);
        port::virtual_call<void>(hero.get(), 27, animation, kSlow, 0u, kMoveByAnimation, at(hero.get(), 0xcd0), 0xcc2d324u, 0u);
        start_root_motion(hero.get(), guest::ptr<const uint32_t>(animation), at(hero.get(), 0xcd0));
        set_mover_state(hero.get(), 6);
        advance(1);
        return 1;
    }
    case Falls:
        halt();
        if (!animation_finished(hero->model())) return 1;
        if (m.at_wall || at(&m, 0x28c)) change(1, Sinks);
        else advance(1);
        return 1;
    case Drops:
        if (!m.at_wall && !at(&m, 0x28c) && !(m.velocity.y < kSlow)) return 1;
        advance(1);
        return 0;
    case Sinks: {
        Vector& wanted = at<Vector>(&m, 0x30);
        wanted.x = origin->x, wanted.y = origin->y, wanted.z = origin->z;
        halt_across();
        set_mover_state(hero.get(), 3);
        advance(1);
        return 1;
    }
    case Lies:
        halt_across();
        if (!(since[1] > kLongEnough)) return 1;
        clear_objective_list(guest::ref<Ptr<uint8_t>>(kObjectives).get());
        advance(1);
        return 1;
    case Over:
        halt_across();
        return 1;
    default: return 1;
    }
}
// Slot of the tables: the finisher ends, however it ends.
void WolverineCommands::end_finisher(uint32_t level, const Doing*) {
    constexpr uint32_t kLetGo = 0x4ba9a0, kByScript = 1;
    if (level) return;
    if (Fighter* const quarry = at<Ptr<Fighter>>(mover.get(), 0x130).get()) {
        if (!at(mover.get(), 0x134)) {
            const StackObject<AttackInfo> info;
            const StackObject<Damage> damage;
            make_attack_info(info.get());
            damage->attacker = {guest::to_guest(hero.get())};
            damage->attack = {guest::to_guest(info.get())};
            info->reaction = kLetGo;
            info->attack_name = 0;
            damage->kind = kByScript;
            port::virtual_call<void>(&quarry->health, 0, damage.get(), 0u);
            release_body_of(hero.get(), quarry);
        }
        clear_ignored_bodies(hero.get());
    }
    hero->blow_state.get()[4] = 0;
    switch_reactions(hero.get(), 1);
    at<uint32_t>(hero->mover.get(), 0x130) = 0;
}

// ---- each step -----------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::each_step_of(float seconds) {
    constexpr Tuning<uint8_t> given[] = {{0x8c617c}, {0x8c6188}, {0x8c6194}, {0x8c61a0}};
    if (falls_next) {
        falls_next = 0;
        change(0, Thrown, FallsDown);
    }
    update_arms(seconds);
    for (uint32_t i = 0; i < std::size(given); ++i)
        if (given[i]) upgrades[i] = 1;
    if (hero->in_fury && is_none(hero->fury)) {
        show("Fury_FullScreenStop"_id);
        hero->fury = 0;
        hero->set_fury(0);
    }
    if (claws) claws_left = float(x87(claws_left) - seconds);
    update_buttons(seconds);
    until_claws = float(x87(until_claws) - seconds);
    if (!hero->is_allowed(Power(0))) stands_again();
    update_fury(seconds);
    float& since = guest::ref<float>(guest::to_guest(&since_block));
    since = float(x87(seconds) + since);
    can_block = 1;
    heartbeat->step(seconds);
}
uint32_t WolverineCommands::move(float seconds) {
    take_objects(seconds);
    switch (action) {
    case Stands: return stand(seconds);
    case Walks: return walk(seconds);
    case Runs: return run(seconds);
    case RunsFromLanding: return run_from_landing(seconds);
    case StopsRunning: return stop_running(seconds);
    case IsHit: return be_hit(seconds);
    case FallsAsleep: return fall_asleep(seconds);
    case TakesLying: return take_lying(seconds);
    case LandsFromBlow: return land_from_blow(seconds);
    case BecomesFurious: return become_furious(seconds);
    case Crouches: return crouch(seconds);
    case IsBored: return update_boredom(this, seconds);
    case DivesAtEnemy: return dive_at_enemy(seconds);
    case LandsFromDive: return land_from_dive(seconds);
    case Lands: return land(seconds);
    case ChangesClaws: return change_claws_now(seconds);
    default: return 1;
    }
}
uint32_t WolverineCommands::fly(float seconds) {
    take_objects(seconds);
    switch (current) {
    case Moving: return action == Jumps ? jump(seconds) : 1;
    case Falling: return update_fall(this, seconds);
    case Thrown:
        if (action == IsThrown) return update_thrown(seconds);
        if (action == FallsDown) return fall_down(seconds);
        if (action == Floats && !phase) {
            set_mover_state(hero.get(), 0x1c);
            restart(1);
        }
        return 1;
    default: return 1;
    }
}

// ---- standing and running -------------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::stand(float seconds) {
    constexpr uint32_t kHeals = 6;
    constexpr Tuning<float> button_delay{0x8c63e0}, bored_after{0x8c6398};
    static const float kLittle = 0.00999999978f;
    const bool allowed = hero->is_allowed(Power(0)) != 0;
    if (phase > 1) return 1;
    if (!phase) {
        running_kind = Stands;
        bored = 0;
        play(animation_of_action(), kShort, 1);
        stop_stick();
        set_mover_state(hero.get(), kFallStage);
        return restart(1);
    }
    forget_unknown_90(hero.get());
    const uint32_t now = stance();
    const float health = float(hero->health.current());
    const bool is_hurt = hero->health.maximum() - kLittle > health, can_heal = hero->is_allowed(Power(kHeals)) != 0;
    ButtonState& b = button(Claws);                // held it heals him, pressed for a short time it changes the claws
    if (healing && !(b.held && is_hurt && can_heal && !hero->in_combat)) end_healing();
    if (healing) bored = 0;
    const auto changes_claws = [&] {
        change(1, ChangesClaws);
        return 0u;
    };
    if (now != Furious && allowed) {
        const bool waits = can_heal && is_hurt && !healing && b.held && !(b.seconds < float(button_delay));
        if (waits) {
            if (!hero->in_combat) {
                healing = 1;
                show_healing(health_panel->get());
                fill_heartbeat();
                if (stance() == WithClaws) return changes_claws();
            }
        } else {
            const bool short_press = is_hurt && b.released && b.seconds < float(button_delay);
            if (short_press || (b.pressed && !is_hurt)) {
                if (until_claws <= kZero) return changes_claws();
            }
        }
    }
    if (!hero->in_fury) {
        if (claws && claws_left <= kZero) {
            set_claws(0, 1);
            return restart();
        }
        if (!claws) {
            const x87 time = x87(seconds) + bored;
            bored = float(time);
            if (time > float(bored_after)) {
                change(1, IsBored);
                return 0;
            }
        }
    }
    return !allowed || !begins(Everything);
}
uint32_t WolverineCommands::walk(float) {
    if (phase > 1) return 1;
    if (!phase) {
        if (running_kind != Runs) run_phase = 0;
        running_kind = Walks;
        play_running(running_animation_name(), kBlend, 1, 1);
        set_mover_state(hero.get(), 0);
        return restart(1);
    }
    read_stick_into_mover();
    set_walking_speed(action, hero.get());
    if (begins(Everything)) return 0;
    return change_claws(0) || stance_changed() ? restart() : 1;
}
uint32_t WolverineCommands::run(float) {
    constexpr Tuning<uint8_t> draws_in{0x8c59c0};
    constexpr Tuning<float> after{0x8c59a8};
    if (phase > 1) return 1;
    if (!phase) {
        if (running_kind != Walks) run_phase = 0;
        running_kind = Runs;
        play_running(running_animation_name(), kBlend, 1, 1);
        set_mover_state(hero.get(), 0);
        return restart(1);
    }
    read_stick_into_mover();
    set_walking_speed(action, hero.get());
    if (begins(Everything)) return 0;
    const bool long_enough = claws && !hero->in_combat && draws_in && !(since[2] < float(after));
    return change_claws(long_enough) || stance_changed() ? restart() : 1;
}
uint32_t WolverineCommands::run_from_landing(float) {
    if (phase > 1) return 1;
    if (!phase) {
        running_kind = Runs;
        play(find_animation_by_hash(claws ? 0x9f904e : 0xeed838e), kShort, 0);
        set_mover_state(hero.get(), 0);
        return restart(1);
    }
    read_stick_into_mover();
    set_walking_speed(action, hero.get());
    if (begins(Everything & ~ToWalk)) return 0;
    uint32_t next = walking_action();
    if (next == Runs && !ends_within(hero->model(), kAlmost) && !change_claws(0) && !stance_changed()) return 1;
    change(1, next);
    return 0;
}
uint32_t WolverineCommands::stop_running(float) {
    if (phase > 1) return 1;
    if (!phase) {
        running_kind = StopsRunning;
        start_with_way(animation_of_action(), kShort, 0);
        return restart(1);
    }
    if (begins(Everything)) return 0;
    return ends_within(hero->model(), kAlmost) ? stands_again() : 1;
}
uint32_t WolverineCommands::change_claws_now(float) {
    constexpr Tuning<float> pause{0x8c63c8};
    if (phase > 1) return 1;
    if (!phase) {
        set_claws(!claws, 0);
        play(animation_of_action(), kShort, 1);
        stop_stick();
        set_mover_state(hero.get(), kStandStage);
        until_claws = pause;
        return restart(1);
    }
    Vector& v = mover->velocity;
    v.x = origin->x;
    v.y = origin->y;
    v.z = origin->z;
    if (begins(Everything)) return 0;
    return ends_within(hero->model(), kAlmost) ? stands_again() : 1;
}
uint32_t WolverineCommands::become_furious(float) {
    constexpr uint8_t kRoars = 0x64;
    if (phase == kRoars) {
        if (!ends_within(hero->model(), 0.100000001f)) return 1;
        stands_again();
        set_mover_state(hero.get(), kFallStage);
        return 0;
    }
    if (phase) return 1;
    fury_time = 0;
    show("Fury_FullScreenExecute"_id);
    at<uint8_t>(hero.get(), 0xea8) |= 1;
    set_mover_state(hero.get(), 6);
    start(0x91b4355, kBlend, 0);
    restart(kRoars);
    switch_reactions(hero.get(), 0);
    return 0;
}

// ---- after a blow has hit him -----------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::be_hit(float) {
    constexpr uint32_t kUsual = 0xfb1b824;
    if (phase > 1) return 1;
    if (!phase) {
        set_mover_state(hero.get(), kStandStage);
        start(reaction ? reaction : kUsual, kBlend, 0);
        interrupted = 0;
        return restart(1);
    }
    if (begins(ToRage) || (interrupted && begins(Everything))) return 0;
    if (!ends_within(hero->model(), kAlmost)) return 1;
    set_mover_state(hero.get(), kFallStage);
    return stands_again();
}
uint32_t WolverineCommands::fall_asleep(float) {
    stop();
    if (phase > 1) return 1;
    if (!phase) {
        set_mover_state(hero.get(), kStandStage);
        if (looked_at) hero->look_at(guest::ptr<Entity>(looked_at), 1);
        start(0x2a234f4, kBlend, 0);
        switch_reactions(hero.get(), 0);
        interrupted = 0;
        return restart(1);
    }
    if (interrupted && begins(Everything)) return 0;
    if (!ends_within(hero->model(), kAlmost)) return 1;
    change(1, Stands);
    return 0;
}
// He falls in a mission of its own, looks at the same place then, and gets up.
uint32_t WolverineCommands::fall_down(float seconds) {
    static const float kLookEvery = 0.200000003f, kSamePlace = 0.00249999994f, kLeast = 0.400000006f, kX = -27.5f, kY = -18, kZ = 24.2999992f;
    constexpr Tuning<float> left{0x8c68b4}, right{0x8c68cc}, duration{0x8c68e4};
    Mover* const m = mover.get();
    if (phase > 2) return 1;
    if (!phase) {
        is_falling_down = 1;
        start(0x3e53694, kBlend, 0);
        set_claws(1, 0);
        since_moved = 0;
        set_mover_state(hero.get(), 0x1c);
        return restart(1);
    }
    if (phase == 2) {
        if (!ends_within(hero->model(), 0.00999999978f)) return 1;
        set_mover_state(hero.get(), kFallStage);
        return stands_again();
    }
    const x87 time = x87(seconds) + since_moved;
    since_moved = float(time);
    bool ends = false;
    if (time > kLookEvery) {
        const x87 x = x87(m->place.x) - last_place.x, y = x87(m->place.y) - last_place.y, z = x87(m->place.z) - last_place.z;
        if (z * z + y * y + x * x < kSamePlace) ends = true;
        else {
            last_place.x = m->place.x;
            last_place.y = m->place.y;
            last_place.z = m->place.z;
            since_moved = 0;
        }
    }
    if (!ends) ends = animation_finished(hero->model()) != 0;
    if (!ends && !(since[2] > kLeast && stands())) return 1;
    if (ends) {
        const StackObject<Vector> direction;
        Vector& d = *direction;
        d.x = float(x87(kX) - m->place.x);
        d.y = float(x87(kY) - m->place.y);
        const x87 z = x87(kZ) - m->place.z;
        d.z = float(z);
        if (!is_none(float(z * d.z + x87(d.y) * d.y + x87(d.x) * d.x))) original::face(m, &d);
    }
    m->axes.row[2].y = 0;
    original::face(m, &m->axes.row[2]);
    start(0xd4471c4, kBlend, 0);
    set_mover_state(hero.get(), 7);
    port::virtual_call<void>(this, 46, float(left), float(right), uint32_t(int32_t(x87(float(duration)))));
    return restart(2);
}

// ---- jumping -----------------------------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::crouch(float) {
    constexpr Tuning<float> longest{0x8c57f8};
    if (phase > 1) return 1;
    if (!phase) {
        play(animation_of_action(), kBlend, 0);
        running_kind = Jumps;
        wish_count = 0;
        return restart(1);
    }
    read_wishes();
    if (!(since[2] > float(longest))) return 1;
    change(1, Jumps);
    return 0;
}
uint32_t WolverineCommands::jump(float) {
    static const float kInAir = 0.200000003f;
    constexpr Tuning<float> not_before{0x8c5cb4}, not_after{0x8c5ccc};
    constexpr uint32_t kNoBlowsInAir = 4;
    if (phase > 1) return 1;
    if (!phase) {
        wish.kind = None;
        restart(1);
        jump_off();
        set_mover_state(hero.get(), 4);
        return 1;
    }
    const bool may_attack = since[2] > float(not_before) && since[2] < float(not_after);
    read_wishes();
    if (may_attack && wish_count && !hero->is_allowed(Power(kNoBlowsInAir))) {
        change(1, DivesAtEnemy);
        return 0;
    }
    if (ends_within(hero->model(), kAlmost)) play(find_animation_by_hash("air.fall_01"_id), kBlend, 1);
    if (!stands() || !(since[2] > kInAir)) return 1;
    change(1, walking_action() == Runs ? RunsFromLanding : Lands);
    return 0;
}
uint32_t WolverineCommands::land(float) {
    if (phase > 1) return 1;
    if (!phase) {
        stop_stick();
        set_mover_state(hero.get(), kStandStage);
        start_with_way(animation_of_action(), kShort, 0);
        return restart(1);
    }
    if (ends_within(hero->model(), kAlmost)) {
        change(1, Stands);
        return 0;
    }
    if (begins(Everything & ~ToWalk)) return 0;
    const uint32_t next = walking_action();
    if (!next) return 1;
    change(1, next);
    return 0;
}
uint32_t WolverineCommands::land_from_blow(float) {
    constexpr uint32_t kFirst = 0x4e551;
    if (phase > 1) return 1;
    if (!phase) {
        const uint32_t which = running_blow().name - kFirst;
        set_mover_state(hero.get(), 6);
        start(which == 1 || which == 3 ? 0xd0c565c : 0xd0c5642, kBlend, 0);
        return restart(1);
    }
    if (!ends_within(hero->model(), kAlmost)) return 1;
    set_mover_state(hero.get(), kFallStage);
    return stands_again();
}
uint32_t WolverineCommands::land_from_dive(float) {
    if (phase > 1) return 1;
    if (!phase) {
        start_with_way(animation_of_action(), kShort, 0);
        stop_stick();
        set_mover_state(hero.get(), kStandStage);
        is_asleep = 0;
        hero->may_recoil = 0;
        return restart(1);
    }
    if (wakes(1)) return 0;
    if (!ends_within(hero->model(), kAlmost)) return 1;
    change(1, Stands);
    return 0;
}
// Out of the air down at an enemy, with one of three blows.
uint32_t WolverineCommands::dive_at_enemy(float) {
    struct DiveBlow { uint32_t next_wish, animation, reaction, value_0c, value_10; };
    constexpr Tuning<float> damages[] = {{0x8c5c30}, {0x8c5c48}, {0x8c5c60}};
    constexpr Tuning<uint8_t> dives{0x8c5c78}, tracks{0x8c5ce4};
    constexpr uint8_t kPlaces[] = {0, 5, 9};
    if (phase > 1) return 1;
    if (phase) {
        if (!stands()) return 1;
        change(1, LandsFromDive);
        return 0;
    }
    if (!claws) {
        last_stance = WithClaws;
        set_claws(1, 1);
    }
    const StackObject<Wish> asked;
    take_wish(asked.get());
    const uint32_t kind = asked->kind == Heavy || asked->kind == Area ? asked->kind : uint32_t(Quick);
    const DiveBlow& b = guest::ref<DiveBlow>(kDiveBlows + kind * uint32_t(sizeof(DiveBlow)));
    attack = {guest::to_guest(&blows()[kPlaces[kind]])};
    wish.kind = b.next_wish;
    const float usual = damages[kind];
    const float damage = float(hero->value_of_upgrade(1) * usual);
    hero->blow_name = b.animation;
    hero->blow_reaction = b.reaction;
    at(hero.get(), 0x504) = b.value_0c;
    at(hero.get(), 0x52c) = b.value_10;
    hero->throws = hero->throw_behaviour = 0;
    hero->blow_damage = damage;
    at(hero.get(), 0x530) = 1;
    play(find_animation_by_hash(b.animation), kBlend, 0);
    if (dives) dive(uint8_t(tracks));
    at<float>(overlay->get(), 0x3c) = 5;
    hero->may_recoil = 0;
    return restart(1);
}

// ---- leaving -----------------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::leave_thrown(uint32_t level, const Doing*) {
    if (!level) end_blow(hero.get());
    const auto gets_up = [&] {
        if (mover->state == kFallStage) return;
        set_mover_state(hero.get(), kFallStage);
        stands_again();
    };
    if (current == Thrown && action == IsThrown && level <= 1) gets_up();
    if (current == Thrown && action == FallsDown && level <= 1) {
        is_falling_down = 0;
        gets_up();
    }
}
void WolverineCommands::leave_moving(uint32_t level, const Doing* next) {
    if (level == 1 && next->at[0] == Moving && next->at[1] == Jumps) dodges = 0;
    const auto leaves = [&](uint32_t what) { return !current && action == what && level <= 1; };
    if (!current && (action == Walks || action == Jogs || action == Runs || action == StopsRunning || action == Action7) && level <= 1) {
        set_animation_speed(hero->model(), 1);
        cleared_after_run_8d4 = 0;
        cleared_after_run_8d0 = 0;
    }
    if (leaves(IsCaught)) {
        turning_speed(mover.get()) = kFar;
        set_mover_state(hero.get(), kFallStage);
        switch_reactions(hero.get(), 1);
        if (held_scene) {
            end_director(guest::ptr<Director>(held_scene));
            held_scene = 0;
        }
        if (impaled) {
            if (void* const f = zge::dynamic_cast_to(guest::ptr<void>(impaled), kFighterBaseType, type_of(Kind::Fighter))) release_body_of(hero.get(), static_cast<Entity*>(static_cast<Fighter*>(f)));
            impaled = 0;
        }
    }
    if (leaves(FallsAsleep)) switch_reactions(hero.get(), 1);
    if (leaves(Action11)) switch_reactions(hero.get(), 1);
    if (leaves(TakesLying) && lying) {
        port::virtual_call<void>(&at<uint8_t>(lying.get(), 0x4b0), 3);
        lying = {};
    }
    if (leaves(BecomesFurious)) {
        switch_reactions(hero.get(), 1);
        hero->set_fury(1);
    }
    if (leaves(DivesAtEnemy)) hero->may_recoil = 1;
    if (leaves(LandsFromDive)) {
        end_blow(hero.get());
        hero->may_recoil = 1;
    }
    if (leaves(Stands) && healing) end_healing();
}
} // namespace xmn::heroes
