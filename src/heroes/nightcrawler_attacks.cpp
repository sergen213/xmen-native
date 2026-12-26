// Nightcrawler in the air: jumping, falling, vaulting over somebody, and the blows from there.
#include "heroes/hero_parts.h"
#include "port/frame.h"
#include "heroes/physics_original.h"
#include "heroes/objects.h"
#include "heroes/original.h"
#include "heroes/targets.h"
#include <utility>

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kMainLayer = 0xcc2d324, kInAir = 1; // the usual animation of falling
constexpr uint8_t kToOnePlace = 0x32, kLands = 0xb;
const float kNothing = 9.99999975e-06f, kLessThanNothing = -9.99999975e-06f, kShort = 0.200000003f, kPerDegree = 182.044449f, kSlow = 0.100000001f;
constexpr Tuning<float> kSpringBlend{0x8c8250}, kFlightBlend{0x8c8268}, kHighJumpTime{0x8c7b10}, kVaultDamage{0x8c7bb8}, kTapSide{0x8c7984}, kTapUp{0x8c799c}, kWallAngle{0x8c7924}, kWallSide{0x8c7954}, kWallUp{0x8c796c},
    kPoleAngle{0x8c79cc}, kPoleJumpSpeed{0x8c79b4}, kSwingAngle{0x8c7a5c}, kSwingJumpSpeed{0x8c7a44}, kKnockdownSpeed{0x8c7408}, kKnockdownWeight{0x8c7420}, kJumpReach{0x8c7a8c}, kGroundReach{0x8c7a74};
constexpr Tuning<uint8_t> kPunchKeepsControl{0x8c7ad4};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
x87 dot(const Vector& a, const Vector& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
bool is_none(float v) { return zge::absolute(v) < kNothing; }
int32_t to_angle(float degrees) { return int32_t(x87(degrees) * kPerDegree); }
bool lands(const Mover* m) { return is_landing(&at<uint8_t>(m, 0x280)) != 0; }
float& weight(Mover* m) { return at<float>(m, 0xb8); }  // how much of it counts
float& speed(Mover* m) { return at<float>(m, 0x440); }
float time_in_air(const Mover* m) { return at<float>(m, 0x520); }
bool stands(const Mover* m) { return at(m, 0x298) || at(m, 0x28c); }
bool lies_still(Mover* m) { return (at(m, 0x2a0) || at(m, 0x294)) && speed(m) < kSlow; }
void stop(Mover* m) {
    set_velocity(m, &*origin);
    speed(m) = 0;
}
// The original does not set the direction in which relocation_blow() looks for enemies. It finds what the call before has left at this place
// of its stack: the direction of the blow that has led there in the same step, or some addresses, which are numbers next to 0.
float time_of_game() { return guest::ref<float>(guest::to_guest(physics()) + 0xc); }
float square_length(const Vector& v) { return v.x * v.x + v.y * v.y + v.z * v.z; }
float g_time = -1;                                 // of the last call
Vector g_left, g_direction, g_direction_before;    // by the last call; by this one; what this one finds
bool keep_direction(uint32_t wants, const Vector* d) {
    if (wants) g_direction = *d;
    return wants != 0;
}
void push_up(Mover* m, float by) {
    const Vector& up = guest::ref<Vector>(kUp);
    const Vector v{float(x87(by) * up.x), float(x87(by) * up.y), float(x87(by) * up.z), 0};
    put(&m->velocity, {float(x87(v.x) + m->velocity.x), float(x87(v.y) + m->velocity.y), float(x87(v.z) + m->velocity.z), 0});
}
}

// ---- parts -----------------------------------------------------------------------------------------------------------------------------
// Whether he stands or lies on something. 1: the command has changed.
uint32_t NightcrawlerCommands::lands_or_stops(bool also_unknown_28c) {
    const Mover* const m = hero->mover.get();
    if (at(m, 0x298) || (also_unknown_28c && at(m, 0x28c))) change(0, Moving, 0, kToOnePlace);
    else if (lands(m)) change(0, Moving, kLands);
    else return 0;
    return 1;
}
uint32_t NightcrawlerCommands::begins_blow_in_air() { return !begins_teleport_blow_in_air() || !begins_air_blow(); }
// Turned upwards out of the direction to which he looks.
void NightcrawlerCommands::leap(float angle, float fast) {
    Mover* const m = hero->mover.get();
    const StackObject<Quaternion> q;
    quaternion_around(q.get(), &m->axes.row[0], to_angle(angle));
    const StackObject<Vector> way, velocity;
    rotate(way.get(), q.get(), &m->axes.row[2]);
    put(velocity.get(), {float(x87(fast) * way->x), float(x87(fast) * way->y), float(x87(fast) * way->z), 0});
    set_velocity(m, velocity.get());
    speed(m) = fast;
}

// ---- all of it -----------------------------------------------------------------------------------------------------------------------------
void take_blow_direction(const Vector* place) {
    const float square = square_length(*place);
    g_left = square > 0.99f && square < 1.01f ? *place : Vector{};
    g_time = time_of_game();
}
uint32_t NightcrawlerCommands::attack_step(float seconds) {
    g_direction_before = g_time == time_of_game() ? g_left : Vector{};
    g_direction = {};
    const uint32_t result = attack(seconds);
    g_left = g_direction;
    g_time = time_of_game();
    if (square_length(g_left) > 0) {               // for the original, if the next call is compared with it
        const Frame frame = Frame::aligned(0x160, 32);
        *frame.local<Vector>(0x40) = g_left;
    }
    return result;
}
uint32_t NightcrawlerCommands::attack(float seconds) {
    constexpr uint8_t kFalls = 2;
    call_scream(std::bit_cast<uint32_t>(seconds));
    if (current == kFalls) return reacts_to_hit() ? action ? 1 : fall_down() : 0;
    if (current != Attacking) return 1;
    switch (action) {
    case LeavesWall: return leave_wall();
    case Jumps: case JumpsHigher: return reacts_to_hit() ? jump() : 0;
    case TapsWall: return reacts_to_hit() ? reach_wall() : 0;
    case JumpsFromWall: return reacts_to_hit() ? wall_jump() : 0;
    case JumpsFromSwing: return reacts_to_hit() ? swing_jump() : 0;
    case JumpsFromPole: return reacts_to_hit() ? pole_jump() : 0;
    case Unknown8: return reacts_to_hit() ? vault() : 0;
    case Unknown0b:
        if (!reacts_to_hit()) return 0;
        return phase <= 1 ? blow_in_air() : phase <= 3 ? relocation_blow(seconds) : 1;
    case IsHitInFight: return recoil_in_air();
    case IsKnockedDown: return be_knocked_down();
    default: return 1;
    }
}

// ---- falling -------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::fall_down() {
    if (phase > 2) return 1;
    if (!phase) {
        hero->start_tail();
        set_mover_state(hero.get(), 5);
        play_walk(kInAir, 0.150000006f, 1);
        advance(2);
    }
    if (phase == 1 && !finds_wall(hero.get())) advance(2);
    if (phase == 2 && !begins_climbing()) return 0;
    if (since[1] > 0 && lands_or_stops()) return 0;
    const bool after_blow = before.at[0] == Attacking && before.at[1] == Unknown0b;
    if (!after_blow && begins_blow_in_air()) return 0;
    return ends_step();
}
uint32_t NightcrawlerCommands::leave_wall() {
    constexpr uint8_t kPunches = 1, kKicks = 2;
    if (phase < 1 || phase > 3) return 1;
    if (hero->mover->state == 0x1f && since[1] > kShort) set_mover_state(hero.get(), 6);
    if (parts[0] > 2) return 1;
    if (!parts[0]) {
        hero->start_tail();
        set_mover_state(hero.get(), 0x1f);
        play(0x46, 0.1f, 1);
        if (const uint32_t target = port::virtual_call<uint32_t>(hero.get(), 51)) unknown_4cc010(hero->mover.get(), target, 1);
        advance(3);
    }
    if (parts[0] < 2 && !finds_wall(hero.get())) advance(3);
    if (parts[0] == 2 && !begins_climbing()) return 0;
    if (since[1] > 0 && lands_or_stops()) return 0;
    const StackObject<Vector> direction;
    if (phase != 3 && keep_direction(wants_punch(direction.get()), direction.get())) {
        change(1, Unknown0b, kPunches + 1u);
        return 0;
    }
    if (phase == 1 && keep_direction(wants_kick(direction.get()), direction.get())) {
        change(1, Unknown0b, kKicks + 1u);
        return 0;
    }
    if (wants_relocation(direction.get()) && teleport(direction.get(), Beside, 0)) return 0;
    return begins_teleport_blow_in_air() && ends_step();
}

// ---- jumping -------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::jump() {
    static const float kLeavesGround = 0.0599999987f;
    Mover* const m = hero->mover.get();
    uint32_t result = 1;
    if (phase > 3) return 1;
    if (!phase) {
        if (action == JumpsHigher) play(0x47, kSpringBlend, 0);
        else play_walk(0, kSpringBlend, 0);
        hero->start_tail();
        set_mover_state(hero.get(), 0x1f);
        advance(2);
    }
    if (phase < 2) {
        if (since[1] < kLeavesGround) return 1;
        advance(2);
        set_mover_state(hero.get(), 4);
        return 1;
    }
    if (phase == 2 && animation_finished(hero->model())) {
        play_walk(kInAir, kFlightBlend, 1);
        advance(2);
    }
    if (finds_vault()) {
        change(1, Unknown8);
        return 0;
    }
    if (begins_blow_in_air()) result = 0;          // and yet it goes on
    if (!begins_teleport()) return 0;
    const auto is_away = [&] { return !(time_in_air(m) < kShort); };
    if (is_away() && !begins_climbing()) return 0;
    if (is_away() && stands(m)) {
        change(0, Moving, 0, kToOnePlace);
        return 0;
    }
    const auto falls = [&] { return !(m->velocity.y > kNothing) && m->velocity.y < kLessThanNothing; };
    if (is_away() && (phase >= 3 || !falls()) && lands(m)) {
        change(0, Moving, kLands);
        return 0;
    }
    if (is_away() && finds_next_wall(hero.get()) && grabs_next_wall(this)) return 0;
    // As long as the button is held since the start, he does not get heavier.
    if (time_in_air(m) < kHighJumpTime && falls() && is_held(Vault)) {
        const float time = time_in_air(m);
        const float released = float(seconds_as(Vault, 1));
        if (!(seconds_as(Vault, 0) + released < time)) {
            weight(m) = 0;
            return result;
        }
    }
    weight(m) = 1;
    return result;
}
uint32_t NightcrawlerCommands::reach_wall() {
    Mover* const m = hero->mover.get();
    if (phase > 2) return 1;
    if (!phase) {
        face_level(hero.get(), &at<Vector>(m, 0x500), 1);
        hero->stop_tail();
        set_mover_state(hero.get(), 8);
        const Vector& ahead = m->axes.row[2];
        const x87 side = float(kTapSide);
        put(&m->velocity, {float(side * ahead.x), float(side * ahead.y), float(side * ahead.z), 0});
        push_up(m, kTapUp);
        play(0x4a, 0, 0);
        advance(2);
        return 1;
    }
    if (phase == 1 && animation_finished(hero->model())) {
        play_walk(kInAir, 0.150000006f, 1);
        advance(2);
    }
    if (!begins_climbing() || lands_or_stops()) return 0;
    if (finds_next_wall(hero.get()) && grabs_next_wall(this)) return 0;
    return !begins_blow_in_air() && ends_step();
}
uint32_t NightcrawlerCommands::wall_jump() {
    static const float kWaits = 0.300000012f;
    Mover* const m = hero->mover.get();
    if (phase > 2) return 1;
    if (!phase) {
        put_at_next_wall(hero.get(), &at<uint8_t>(m, 0x4c0));
        const Vector &normal = at<Vector>(m, 0x500), &across = m->axes.row[0];
        const int32_t side = dot(normal, across) > kNothing ? 1 : dot(normal, across) < kLessThanNothing ? -1 : 0;
        const StackObject<Vector> way;
        turn_around(way.get(), &normal, int32_t(x87(-side) * float(kWallAngle) * kPerDegree));
        const x87 part = 1 / zge::square_root(x87(way->z) * way->z + x87(way->x) * way->x);
        const float y = float(part * 0.0f), z = float(part * way->z);
        const x87 fast = float(kWallSide);
        put(&m->velocity, {float(fast * (part * way->x)), float(fast * y), float(fast * z), 0});
        push_up(m, kWallUp);
        hero->start_tail();
        set_mover_state(hero.get(), 6);
        play_along_wall(0x4b, 0);
        advance(2);
        return 1;
    }
    if (phase == 1 && animation_finished(hero->model())) {
        play_walk(kInAir, 0.1f, 1);
        advance(2);
    }
    if (!begins_climbing() || lands_or_stops()) return 0;
    if (!(since[1] < kWaits) && finds_next_wall(hero.get())) {
        if (!stick_is_still()) {
            change(0, Climbing, RunsOnWall, 1);
            return 0;
        }
        if (unknown_58b580(this)) {
            change(0, Climbing, JumpsOffWall);
            return 0;
        }
    }
    return !begins_blow_in_air() && ends_step();
}
uint32_t NightcrawlerCommands::pole_jump() {
    Mover* const m = hero->mover.get();
    if (phase > 2) return 1;
    if (phase < 2) {
        original::face(m, &climbing);
        turn_hero(hero.get(), &m->axes);
        leap(kPoleAngle, kPoleJumpSpeed);
        play(0x4c, 0, 0);
        hero->start_tail();
        set_mover_state(hero.get(), phase == 1 ? 6 : 8);
        change(2, 2);
        return 1;
    }
    if (!(since[1] < kShort) && !begins_climbing()) return 0;
    const bool started = since[1] != 0;
    if (started && at(m, 0x298)) {
        change(0, Moving, 0, kToOnePlace);
        return 0;
    }
    if (started && lands(m)) {
        change(0, Moving, kLands);
        return 0;
    }
    if (begins_blow_in_air() || !begins_teleport()) return 0;
    if (since[1] != 0 && finds_next_wall(hero.get())) return !grabs_next_wall(this);
    if (!animation_finished(hero->model())) return 1;
    change(0, 2);
    return 0;
}
uint32_t NightcrawlerCommands::swing_jump() {
    if (phase > 2) return 1;
    if (!phase) {
        leap(kSwingAngle, kSwingJumpSpeed);
        play(0x4d, 0.1f, 1);
        hero->stop_tail();
        set_mover_state(hero.get(), 8);
        advance(2);
        return 1;
    }
    if (phase == 1 && animation_finished(hero->model())) {
        play_walk(kInAir, 0.850000024f, 1);
        advance(2);
    }
    if ((since[1] > kShort && !begins_climbing()) || lands_or_stops(false)) return 0;
    if (begins_blow_in_air() || !begins_teleport()) return 0;
    return !finds_next_wall(hero.get()) || !grabs_next_wall(this);
}

// ---- vaulting ------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::vault() {
    constexpr uint32_t kReaction = 0x5a6a14;       // name
    Mover* const m = hero->mover.get();
    const auto victim_now = [&] { return hero->unknown_f80->slot<Entity*>(17, 0u); };
    if (phase > 2) return 1;
    if (!phase) {
        Entity* const victim = victim_now();
        if (!victim) {
            falls_or_stands();
            return 0;
        }
        share_bodies(hero.get(), victim, 0);
        const StackMatrix his;
        port::virtual_call<void>(victim, 14, his.get());
        const Vector &a = his.get()->row[2], &ahead = m->axes.row[2];
        const bool behind = x87(a.y) * ahead.y + x87(a.z) * ahead.z + x87(a.x) * ahead.x > kNothing;
        const StackObject<Vector> place;
        read_position(victim, place.get());
        put_hero(hero.get(), place.get());
        port::virtual_call<void>(victim, 3, &m->axes);
        play(behind ? 0x49 : 0x48, 0.1f, 0, true);
        const StackObject<Damage> damage;
        make_damage(damage.get(), kVaultDamage, 1, guest::to_guest(hero.get()));
        const StackObject<AttackInfo> attack;
        make_attack_info(attack.get());
        damage->attack = {guest::to_guest(attack.get())};
        attack->unknown_4c = behind ? 0x03d5722bu : "nightcrawler.vault.front"_id;
        attack->reaction = kReaction;
        port::virtual_call<void>(&at<uint8_t>(victim, 0x70), 0, damage.get(), 0u);
        hero->stop_tail();
        set_mover_state(hero.get(), 0x1f);
        advance(2);
        return 1;
    }
    if (phase == 1) {
        if (animation_finished(hero->model())) {
            if (Entity* const victim = victim_now()) share_bodies(hero.get(), victim, 1);
            set_mover_state(hero.get(), 6);
            play_walk(kInAir, kFlightBlend, 1);
            advance(2);
            return 1;
        }
        if (hero->shadow_flags & 2) return 1;
        if (!reacts_to_hit() || (!(since[1] < kShort) && !begins_climbing())) return 0;
    } else {
        if (!reacts_to_hit()) return 0;
        if (finds_vault()) {
            change(1, Unknown8);
            return 0;
        }
        if (!(since[1] < kShort) && !begins_climbing()) return 0;
        if (since[1] != 0 && at(m, 0x298)) {
            change(0, Moving, 0, kToOnePlace);
            return 0;
        }
    }
    if (since[1] != 0 && lands(m)) {
        change(0, Moving, kLands);
        return 0;
    }
    if (begins_blow_in_air() || !begins_teleport()) return 0;
    if (since[1] < kShort || !finds_next_wall(hero.get())) return 1;
    return !grabs_next_wall(this);
}

// ---- being hit -----------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::recoil_in_air() {
    static const float kLeast = 0.370000005f, kPush = 5, kDown = 7;
    Mover* const m = hero->mover.get();
    if (phase > 1) return 1;
    if (phase) {
        if (since[1] < kLeast || !animation_finished(hero->model())) return reacts_to_hit() != 0;
        hero->rise_again();
        if (begins_climbing()) falls_or_stands();
        return 0;
    }
    hero->take_health(at<float>(m, 0x330));
    hero->stop_tail();
    set_mover_state(hero.get(), 6);
    const Vector& from = at<Vector>(m, 0x320);
    const float length = float(zge::square_root(x87(from.x) * from.x + x87(from.y) * from.y + x87(from.z) * from.z));
    if (!is_none(length)) {
        const x87 part = x87(kPush) / length;
        put(&m->velocity, {float(part * from.x), float(part * from.y), float(part * from.z), 0});
        m->velocity.y = float(x87(m->velocity.y) - kDown);
    }
    play(0x4e, 0.1f, 0);
    port::virtual_call<void>(hero.get(), 47);
    advance(2);
    return 1;
}
uint32_t NightcrawlerCommands::be_knocked_down() {
    static const float kMostTime = 5;
    Mover* const m = hero->mover.get();
    if (phase && (!reacts_to_hit() || !begins_teleport())) return 0;
    const auto rebounds = [&] {
        change(2, 3);
        return 0u;
    };
    switch (phase) {
    case 0: {
        hero->stop_tail();
        const Vector& from = at<Vector>(m, 0x320);
        if (!is_none(from.x) || !is_none(from.z)) {
            const StackObject<Vector> direction;
            put(direction.get(), {-from.x, 0, -from.z, 0});
            original::face(m, direction.get());
        } else if (at(m, 0x334)) unknown_4cc010(m, at(m, 0x334), 1);
        hero->take_health(at<float>(m, 0x330));
        set_mover_state(hero.get(), 0x1f);
        play(0x4f, 0.1f, 0, true);
        set_animation_speed(hero->model(), kKnockdownSpeed);
        port::virtual_call<void>(hero.get(), 47);
        advance(2);
        return 1;
    }
    case 1:                                        // up into the air
        if (!animation_finished(hero->model())) return 1;
        play(0x50, 0.1f, 1);
        set_animation_speed(hero->model(), 1);
        set_mover_state(hero.get(), 6);
        weight(m) = kKnockdownWeight;
        return rebounds();
    case 3:                                        // down again
        if (!stands(m) && !lies_still(m)) return 1;
        set_mover_state(hero.get(), 7);
        play(0x51, 0.1f, 0, true);
        weight(m) = 1;
        advance(2);
        return 1;
    case 4:                                        // lying
        if (animation_finished(hero->model())) {
            if (hero->rise_again()) return 0;
            play(0x52, 0.1f, 0, true);
            advance(2);
            return 0;
        }
        return since[1] < kMostTime && !stands(m) && !lies_still(m) ? rebounds() : 1;
    case 5:                                        // getting up
        if (animation_finished(hero->model())) {
            if (begins_climbing()) falls_or_stands();
            return 0;
        }
        if (unknown_4eb3a0(hero.get(), 1.70000005f)) {
            change(0, 2);
            return 0;
        }
        if (stands(m) || !lands(m)) return 1;
        change(0, Moving, kLands);
        return 0;
    default: return 1;
    }
}

// ---- blows in the air ------------------------------------------------------------------------------------------------------------------------
// Phase 0: punches, 1: kicks.
uint32_t NightcrawlerCommands::blow_in_air() {
    Mover* const m = hero->mover.get();
    MeleeCombo& combo = *hero->combo;
    TargetChoice& near = *hero->unknown_f7c;
    if (parts[0] > 3) return 1;
    const StackObject<BlowQuery> query;            // the choice of targets still asks it later
    const StackObject<Vector> direction;
    Vector* const d = direction.get();
    auto* const wanted = reinterpret_cast<uint32_t*>(d);
    const auto current_target = [&] { return port::virtual_call<uint32_t>(hero.get(), 51); };
    const auto looks = [&] {
        make_blow_query(query.get());
        query->hero = keep<Hero>(hero.get());
        query->one = 1;
        query->what = combo.unknown_08_of_step();
        look_for_targets(hero.get(), nullptr, guest::to_guest(query.get()), kJumpReach);
    };
    // 0: the one that he had already cannot be reached any more.
    const auto chooses = [&] {
        const uint32_t target = current_target();
        return !target ? near.slot<uint32_t>(17, 0u) : near.slot<uint32_t>(18, target) ? target : 0u;
    };
    if (!parts[0]) {
        hero->stop_tail();
        const port::Temporary<MeleeCombo::Series> series;
        put(d, {});
        combo.want(phase ? MeleeCombo::AirKick : MeleeCombo::AirPunch, wanted, 1);
        port::garbage(combo.wanted_10, sizeof combo.wanted_10); // he does not say a direction
        combo.go_on(&*series, wanted, nullptr);
        looks();
        if (const uint32_t target = chooses()) unknown_4cc010(m, target, 1);
        advance(3);
    }
    if (parts[0] < 2) {
        const bool keeps_control = kPunchKeepsControl && before.at[0] != Teleporting && !combo.step && !phase;
        set_mover_state(hero.get(), keeps_control ? 5 : 0x1f);
        advance(3);
        return 1;
    }
    if (parts[0] == 2 && !combo.step && stands(m)) {
        hero->forget_unknown_534();
        play(phase ? 0x7c : 0x78, 0.1f, 0, true);
        advance(3);
    }
    if (since[2] > 0) {
        const uint32_t punches = wants_punch(d), locked_punch = locks_and_punches(d);
        if (punches || locked_punch) combo.want(MeleeCombo::AirPunch, wanted, locked_punch);
        const uint32_t kicks = wants_kick(d), locked_kick = locks_and_kicks(d);
        if (kicks || locked_kick) combo.want(MeleeCombo::AirKick, wanted, locked_kick);
    }
    if (!reacts_to_hit()) return 0;
    const port::Temporary<MeleeCombo::Series> series;
    const port::Temporary<uint32_t> locked;
    if ((stands(m) || combo.step > 0) && combo.can_go_on(&*series, wanted, &*locked)) {
        const uint32_t last = current_target();
        attacks().search(d);
        const uint32_t target = current_target();
        if (*locked && target && target != last) {
            if (*series == MeleeCombo::AirPunch && teleport(d, Above, 0)) return 0;
            if (*series == MeleeCombo::AirKick && teleport(d, FarAbove, 0)) return 0;
        }
        if (target) unknown_4cc010(m, target, 1);
        else face_direction(hero.get(), d, 0);
        combo.go_on(&*series, wanted, nullptr);
        looks();
        change(3, 1);
        return 1;
    }
    if (!begins_teleport() || (wants_relocation(d) && teleport(d, Behind, 0))) return 0;
    if (animation_finished(hero->model())) {
        falls_or_stands();
        return 0;
    }
    look_for_targets(hero.get(), nullptr, 0, kJumpReach);
    if (const uint32_t target = chooses()) unknown_4cc010(m, target, 1);
    return 1;
}
// After he has appeared next to an enemy. Phase 2: punches, 3: kicks. `climbing` keeps the height of the last step and the lowest one.
uint32_t NightcrawlerCommands::relocation_blow(float seconds) {
    static const float kSinkTime = 0.850000024f, kPerSinkTime = 1.17647052f, kDepth = 0.5f, kStepsPerSecond = 14.9999924f, kMetre = 1;
    constexpr uint8_t kPunches = 2, kKicks = 3;
    constexpr uint32_t kFixed = 0x1f;
    Mover* const m = hero->mover.get();
    MeleeCombo& combo = *hero->combo;
    const auto* const ahead = reinterpret_cast<const uint32_t*>(&m->axes.row[2]);
    if (parts[0] > 2) return 1;
    const StackObject<BlowQuery> query;            // the choice of targets still asks it later
    const StackObject<Vector> direction;
    Vector* const d = direction.get();
    const port::Temporary<MeleeCombo::Series> series;
    if (!parts[0]) {
        hero->set_used(Power(1), 1);
        combo.want(phase == kPunches ? MeleeCombo::RelocatePunch : MeleeCombo::RelocateKick, ahead, 1);
        climbing.x = m->place.y;
        climbing.y = float(x87(m->place.y) - kMetre);
        stop(m);
        advance(3);
    }
    if (parts[0] < 2) {
        hero->start_tail();
        set_mover_state(hero.get(), phase == kKicks || since[0] <= kSinkTime ? kFixed : 6);
        if (m->place.y > climbing.y && since[0] <= kSinkTime) {
            const x87 left = (x87(kSinkTime) - since[0]) * kPerSinkTime;
            const x87 height = x87(m->place.y) - (left < 1 ? left > 0 ? left : x87(0) : x87(1)) * kDepth;
            const x87 next = height < climbing.y ? x87(climbing.y) : height;
            climbing.y = float(next);
            climbing.x = m->place.y;
            const StackObject<Vector> velocity;
            put(velocity.get(), {0, float((next - m->place.y) * kStepsPerSecond), 0, 0});
            set_velocity(m, velocity.get());
            speed(hero->mover.get()) = velocity->y;
        }
        combo.go_on(&*series, reinterpret_cast<uint32_t*>(query.get()), nullptr);
        if (const uint32_t target = port::virtual_call<uint32_t>(hero.get(), 51)) unknown_4cc010(hero->mover.get(), target, 1);
        make_blow_query(query.get());
        query->hero = keep<Hero>(hero.get());
        query->one = 1;
        query->what = combo.unknown_08_of_step();
        *d = g_direction_before;
        look_for_targets(hero.get(), d, guest::to_guest(query.get()), kGroundReach);
        advance(3);
    }
    if (!is_none(since[3]) && !stands_after(hero.get(), seconds) && combo.flags & MeleeCombo::Interrupted && phase == kPunches && keep_direction(wants_punch(d), d)) combo.want(MeleeCombo::RelocatePunch, ahead, 1);
    if (keep_direction(wants_relocation(d), d) && teleport(d, Beside, 0)) return 0;
    if (!begins_teleport()) return 0;
    if (combo.can_go_on(&*series, reinterpret_cast<uint32_t*>(query.get()), nullptr) && (*series == MeleeCombo::RelocatePunch || *series == MeleeCombo::RelocateKick)) {
        change(2, *series == MeleeCombo::RelocatePunch ? kPunches : kKicks, 1);
        return 0;
    }
    if (phase == kPunches && m->state == kFixed) {
        const float y = m->place.y;
        if (y > climbing.x || (!(m->velocity.y > kNothing) && y < climbing.x && y <= climbing.y)) {
            stop(m);
            set_mover_state(hero.get(), 6);
        }
    }
    if (stands(m)) {
        change(0, Moving);
        return 0;
    }
    if (!animation_finished(hero->model())) return 1;
    change(1, LeavesWall, phase == kKicks ? 3 : 2);
    return 0;
}
} // namespace xmn::heroes
