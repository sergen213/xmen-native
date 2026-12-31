// What Wolverine can do now, what the pad says, and the pictures and times that go with it. The steps are in wolverine_moves.cpp and
// wolverine_blows.cpp.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"
#include "zge/runtime_types.h"
#include "world/movement.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kMainLayer = 0xcc2d324;
const float kZero = 0, kOne = 1, kHalf = 0.5f, kNothing = 9.99999975e-06f;
constexpr Tuning<float> kConeSize{0x8c5738};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
bool is_none(float v) { return zge::absolute(v) < kNothing; }
bool is_knocked_down(const Fighter* f) { return at(f, 0x544) == 2; }
// A vector whose length is 1; (1, 1, 1) out of nothing.
void make_unit(Vector* to, const Vector& v, x87 length) {
    const x87 part = kOne / length;
    to->x = float(part * v.x);
    to->y = float(part * v.y);
    to->z = float(part * v.z);
}
}
WolverineBlow* WolverineCommands::blows() { return guest::ptr<WolverineBlow>(kWolverineBlows); }
WolverineBlow& WolverineCommands::running_blow() { return blows()[blow]; }

// ---- life -------------------------------------------------------------------------------------------------------------------------------
WolverineCommands* WolverineCommands::construct_for(Player* p) {
    constexpr addr kUpgradeNames[] = {0x7b211c, 0x7b2144, 0x7b216c, 0x7b2198};
    construct(p);
    listener = kWolverineListenerTable;
    table = kWolverineCommandsTable;
    set_only_750 = 1;
    last_stance = claws = wish_count = 0;
    can_block = 1;
    dodges = impaled = set_only_8f0 = pushed_a_camera = held_scene = reaction = 0;
    attacker = {};
    attack = {};
    set_only_9dc = falls_next = falls_other_way = 0;
    until_claws = 0;
    std::memset(static_cast<void*>(&thrown_from), 0, 0x40);      // with what follows
    for (uint32_t i = 0; i < std::size(upgrades); ++i) upgrades[i] = guest::ref<int32_t>(find_statistic(kUpgradeNames[i]));
    heartbeat = {};
    healing = set_only_a94 = cleared_after_run_8d0 = 0;
    for (uint32_t i = 1; i < kWolverineButtons; ++i) states[i].pressed = states[i].held = states[i].released = 0, states[i].seconds = 0;
    arm_layer = 0;
    arm_state = 2;
    for (auto& s : shuffled) s[0] = 0, s[1] = 1, s[2] = 2;
    claw_flash = 0;
    watched = {};
    blow = -1;
    return this;
}
void WolverineCommands::destroy_parts() {
    table = kWolverineCommandsTable;
    listener = kWolverineListenerTable;
    zge::operator_delete(heartbeat.get());
    if (watched) remove_entity_listener(watched.get(), guest::to_guest(&listener));
    watched = {};
    listener = kEntityListenerTable;
    table = kCommandsTable;
}
void* WolverineCommands::destroy_with(uint32_t frees) {
    destroy_parts();
    if (frees & 1) zge::operator_delete(this);
    return this;
}
void WolverineCommands::prepare() {
    const uint32_t usual = zge::name_hash(0, "Default");
    hero = keep(static_cast<Wolverine*>(player->hero.get()));
    mover = hero->mover;
    auto* const h = static_cast<Heartbeat*>(zge::operator_new(sizeof(Heartbeat)));
    if (h) {
        h->time = 0;
        h->hero = hero;
        h->on = h->beat = 0;
        h->commands = hero->commands;
    }
    heartbeat = keep(h);
    const CharacterEffects* const groups = effects_of(hero.get());
    for (uint32_t i = 0; i < kBlows; ++i) {
        WolverineBlow& b = blows()[i];
        b.sounds = groups ? groups->find_sounds(b.name) : 0;
        if (groups && !b.sounds) b.sounds = groups->find_sounds(usual);
    }
}
void WolverineCommands::reset_listener() {
    if (watched) remove_entity_listener(watched.get(), guest::to_guest(&listener));
    watched = {};
    hide_healing(health_panel->get());
    is_falling_down = 0;
}

// ---- what he can do -----------------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::stands() { return at(mover.get(), 0x298) || at(mover.get(), 0x28c) || at(mover.get(), 0x2c0) == 2; }
bool WolverineCommands::has_upgrade(int32_t which) { return which == -1 || (which >= 0 && which < int32_t(std::size(upgrades)) && upgrades[which] > 0); }
uint32_t WolverineCommands::stands_still() { return current == Moving && action == Stands; }
uint32_t WolverineCommands::is_dodging() { return current == Defending && action == Dodges; }
uint32_t WolverineCommands::is_in_action_66() { return current == Moving && action == 0x66; }
uint32_t WolverineCommands::is_free() { return current == Defending && action != Counters && action != HoldsVictim && action != HitsVictim; }
uint32_t WolverineCommands::is_out_of_reach(const Fighter* f) { return f && current == Defending && at(hero.get(), 0x4f0) == guest::to_guest(f); }
uint32_t WolverineCommands::hits_ten_times() {
    constexpr uint32_t kTenHits = 0x46381;
    return port::virtual_call<uint32_t>(hero.get(), 66) && running_blow().name == kTenHits;
}
uint32_t WolverineCommands::is_dead() { return port::virtual_call<x87>(hero.get(), 55, 0u) <= kZero; }
uint32_t WolverineCommands::stance() { return hero->in_fury ? Furious : claws ? WithClaws : Calm; }
uint32_t WolverineCommands::stance_changed() {
    const uint32_t now = stance();
    const uint32_t fury_ended = now != Furious && last_stance == Furious;
    last_stance = now;
    return fury_ended;
}
int32_t WolverineCommands::next_blow(uint32_t wish_kind, uint32_t fury_has_ended) {
    constexpr int32_t kFirst[] = {0, 5, 9};
    if (fury_has_ended && wish_kind < std::size(kFirst)) return kFirst[wish_kind];
    if (wish_kind == None) return NoBlow;
    const WolverineBlow& b = running_blow();
    return has_upgrade(b.needs[wish_kind]) ? b.next[wish_kind] : NoBlow;
}
// Three blows in changing order, never the same one twice.
uint32_t WolverineCommands::next_of_shuffled(uint32_t which) {
    uint8_t* const s = shuffled[which ? 0 : 1];
    std::swap(s[0], s[(next_random() & 1) + 1]);
    return s[0] + (which ? 0xfu : 0xcu);
}
uint32_t WolverineCommands::can_impale(Entity* e) {
    constexpr uint32_t kFirst = 0x4e551, kLast = 0x4e554;
    if (!port::virtual_call<uint32_t>(e, 45)) return 0;
    const uint32_t name = running_blow().name;
    return name >= kFirst && name <= kLast;
}
uint32_t WolverineCommands::runs_into_wall(const Vector* direction) {
    static const float kSteep = -0.800000012f;
    const Mover& m = *mover;
    if (!at(&m, 0x2a4)) return 0;
    const Vector& d = direction ? *direction : m.velocity;
    const float length = float(zge::square_root(x87(d.x) * d.x + x87(d.y) * d.y + x87(d.z) * d.z));
    if (is_none(length)) return 0;
    Vector unit;
    make_unit(&unit, d, length);
    const Vector& wall = at<Vector>(&m, 0x2b0);
    return (unit.y * wall.y + unit.x * wall.x) + unit.z * wall.z < kSteep;
}
// Which kind of walking fits to the stick.
uint32_t WolverineCommands::walking_action() {
    constexpr Tuning<float> full{0x8c5e04}, stands_after{0x8c5eac};
    static const float kLittle = 0.0500000007f;
    const float runs = full;
    const StackObject<Vector> direction;
    if (stick_direction(direction.get()) && runs_into_wall(direction.get())) return Stands;
    const Commands& c = *hero->commands;
    const x87 x = c.move_stick[0], y = -x87(c.move_stick[1]), length = zge::square_root(y * y + x * x);
    switch (action) {
    case Stands: case StopsRunning:
        if (length > x87(runs) + kLittle) return Runs;
        return length > kLittle ? uint32_t(Walks) : uint32_t(action);
    case Walks:
        if (length < kLittle) return since[1] < float(stands_after) ? StopsRunning : Stands;
        return length > x87(runs) + kLittle ? uint32_t(Runs) : uint32_t(action);
    case Jogs: return action;
    case Runs:
        if (length < kLittle) return StopsRunning;
        return length < x87(runs) - kLittle ? uint32_t(Walks) : uint32_t(action);
    default:
        if (length < kLittle) return Stands;
        return length < x87(runs) - kLittle ? Walks : Runs;
    }
}
Fighter* WolverineCommands::find_lying() {
    Fighter* const f = find_enemy(&mover->place, &mover->axes.row[2], 3, 45, 0, 4, 0, hero.get());
    return f && at(f, 0xa0) ? f : nullptr;
}
// Begins something else when the player wants it.
uint32_t WolverineCommands::begins(uint32_t what) {
    constexpr Tuning<float> most_distance{0x8c5750};
    const auto allowed = [&](uint32_t power) { return hero->is_allowed(Power(power)) != 0; };
    if (what & ToWalk) {
        if (const uint32_t kind = walking_action(); kind != running_kind) {
            change(1, kind);
            return 1;
        }
    }
    if (what & ToJump && allowed(5) && button(Jump).pressed) {
        if (hero->in_fury) {
            wish.kind = Lunge;
            change(0, Attacking);
        } else change(1, Crouches);
        return 1;
    }
    if (what & ToAttack) {
        const bool quick = button(QuickBlow).pressed && allowed(2), heavy = button(HeavyBlow).pressed && allowed(3), area = button(AreaBlow).pressed && allowed(3) && !allowed(4);
        if (quick || heavy || area) {
            if (button(QuickBlow).pressed) {
                Fighter* const f = find_lying();
                lying = keep(f);
                if (f && !find_enemy(&mover->place, &mover->axes.row[2], most_distance, float(x87(float(kConeSize)) * kHalf), 0, 1, 0, hero.get())) {
                    change(1, TakesLying);
                    return 1;
                }
                wish.kind = Quick;
            } else wish.kind = button(HeavyBlow).pressed ? Heavy : Area;
            change(0, Attacking);
            return 1;
        }
    }
    if (what & ToBlock && allowed(1) && can_block && button(Block).held) {
        change(0, Defending);
        return 1;
    }
    if (what & ToRage && allowed(7) && hero->has_full_fury() && !hero->in_fury && button(Fury).held) {
        change(1, BecomesFurious);
        return 1;
    }
    return 0;
}
uint32_t is_finisher(uint32_t move) { return (move >= 0x4e551 && move <= 0x4e555) || move == 0x4c96bc1 || move == 0x4c96bc2; }
void forget_watched(uint8_t* listener, uint32_t entity) {
    auto* const c = reinterpret_cast<WolverineCommands*>(listener - offsetof(WolverineCommands, listener));
    const uint32_t mover = guest::to_guest(c->mover.get());
    if (entity == guest::ref<uint32_t>(mover + 0x130)) guest::ref<uint32_t>(mover + 0x134) = 1;
    c->watched = {};
}
void WolverineCommands::be_thrown(const Matrix* to) {
    std::memcpy(&thrown_from, to, sizeof(Matrix)); // the place and what follows it
    change(0, Thrown, IsThrown);
}
void WolverineCommands::begin_floating() {
    set_mover_state(hero.get(), uint32_t(xmn::world::Move::ZeroGee));
    change(0, Floating);
}
void WolverineCommands::stand_again() {
    set_mover_state(hero.get(), uint32_t(xmn::world::Move::Stand));
    change(0, Moving);
}
uint32_t WolverineCommands::update_fall(float) {
    constexpr uint32_t kFloats = 0xa270711, kBlend = 0xcc2d324;
    if (action == 0) {
        port::virtual_call<void>(hero.get(), 27, find_animation_by_hash(kFloats), 0.150000006f, 1u, 0u, 0u, kBlend, 0u);
        change(1, 1);
        return 0;
    }
    const uint32_t m = guest::to_guest(mover.get());
    if (action != 1 || (!guest::ref<uint32_t>(m + 0x298) && !guest::ref<uint32_t>(m + 0x28c) && guest::ref<uint32_t>(m + 0x2c0) != 2)) return 1;
    stand_again();
    return 0;
}
uint32_t WolverineCommands::update_boredom(float) {
    constexpr uint32_t kBored = 0x500b361;
    if (phase == 0) {
        play_running(kBored, 0.200000003f, 0, 0);
        change(2, 1);
    } else if (phase == 1) {
        if (begins(~0u)) return 0;
        if (!ends_within(hero->model(), 0.0500000007f)) return 1;
        change(1, 0);
        return 0;
    }
    return 1;
}
uint32_t WolverineCommands::wakes(uint32_t changes) {
    if (!is_asleep || (is_none(move_stick[0]) && is_none(move_stick[1]))) return 0;
    if (changes) {
        set_mover_state(hero.get(), 2);
        change(0, Moving, Walks);
    }
    return 1;
}
Fighter* WolverineCommands::align(float distance, uint32_t not_lying, uint32_t turns, uint32_t by_angle) {
    Fighter* const f = find_enemy(&mover->place, &mover->axes.row[2], distance, float(x87(float(kConeSize)) * kHalf), by_angle, 1, 0, hero.get());
    if (uint8_t(turns) && f && !f->health.dead() && (!uint8_t(not_lying) || !is_knocked_down(f))) hero->look_at(f, 0);
    return f;
}

// ---- the pad ---------------------------------------------------------------------------------------------------------------------------------
uint32_t WolverineCommands::button_of(uint32_t mask) {
    constexpr Tuning<uint32_t> left1{0x8c6320}, left2{0x8c6338}, left3{0x8c6350}, right1{0x8c6368}, right2{0x8c6380};
    const auto chosen = [](uint32_t which) { return guest::ref<uint32_t>(kPadButtons + which * 4); };
    switch (mask) {
    case 1: return 0x1f;
    case 2: return 0x20;
    case 4: return 0x1d;
    case 8: return 0x1e;
    case 0x10: return HeavyBlow;
    case 0x20: return QuickBlow;
    case 0x40: return AreaBlow;
    case 0x80: return Jump;
    case 0x100: return chosen(left1);
    case 0x200: return chosen(right1);
    case 0x400: return chosen(left2);
    case 0x800: return chosen(right2);
    case 0x1000: return chosen(left3);
    case 0x2000: return 7;
    default: return 0;
    }
}
uint32_t trigger_of(WolverineCommands*, uint32_t mask) {
    constexpr struct { uint32_t mask, number; } kTriggerNumbers[] = {{1, 6}, {2, 7}, {4, 4}, {8, 5}, {0x10, 8}, {0x20, 9}, {0x40, 0xa},
        {0x80, 0xb}, {0x100, 0xe}, {0x200, 0xf}, {0x400, 0x10}, {0x800, 0x11}, {0x1000, 0x12}, {0x2000, 0x13}, {0x4000, 0x14},
        {0x8000, 0x15}, {0x10000, 0xc}, {0x20000, 0xd}};
    for (const auto& t : kTriggerNumbers)
        if (t.mask == mask) return t.number;
    return 0x16;
}
void WolverineCommands::update_buttons(float seconds) {
    constexpr Tuning<uint8_t> has_trigger{0x8c5620};
    constexpr Tuning<float> trigger_point{0x8c5608};
    constexpr uint32_t kLastMask = 0x2000;
    for (uint32_t i = 1; i < kWolverineButtons; ++i) {
        ButtonState& s = states[i];
        s.last_count = s.count;
        s.count = 0;
        s.pressed = s.released = s.held = 0;
    }
    for (uint32_t mask = 1; mask <= kLastMask; mask <<= 1) {
        const uint32_t number = button_of(mask);
        bool is_down, changes;
        if (number == Block && has_trigger) {
            const uint32_t axis = trigger_of(this, mask);
            last_triggers[axis] = triggers[axis];
            const float limit = trigger_point;
            const x87 value = axis_of(axis, pad);
            triggers[axis] = float(value);
            is_down = value > limit;
            changes = is_down != (last_triggers[axis] > limit);
        } else {
            is_down = is_held_down(mask, pad);
            changes = is_pressed_now(mask, pad);
        }
        ButtonState& s = states[number];
        s.held |= is_down;
        if (is_down) {
            ++s.count;
            if (changes) s.pressed |= 1;
        } else if (changes) s.released |= 1;
    }
    // Several masks can stand for one button. It counts as pressed with the first of them, and as released with the last.
    for (uint32_t i = 1; i < kWolverineButtons; ++i) {
        ButtonState& s = states[i];
        if (s.count > 1) {
            if (s.last_count) s.pressed = 0;
        } else if (s.count) s.released = 0;
        if (s.held) s.seconds = float(x87(seconds) + s.seconds);
        if (s.pressed) s.seconds = 0;
    }
}
void WolverineCommands::vibrate(float left, float right, uint32_t milliseconds) {
    static const float kMostLeft = 32000, kMostRight = 50000;
    constexpr uint8_t kVibrates = 0x20;
    const PadSettings& p = pads()[pad];
    if (p.flags & kVibrates) original::vibrate(p.device, uint32_t(int32_t(x87(left) * kMostLeft)), uint32_t(int32_t(x87(right) * kMostRight)), milliseconds * 5, 0);
}
// The stick in the directions of the camera.
bool WolverineCommands::stick_direction(Vector* to) {
    *to = {};
    const Commands& c = *hero->commands;
    to->x = c.move_stick[0];
    to->z = -c.move_stick[1];
    const StackMatrix axes;
    axes_of_stick(hero.get(), axes.get());
    const Matrix& a = *axes.get();
    const Vector v = *to;
    to->x = float(x87(a.row[2].x) * v.z + x87(a.row[0].x) * v.x + x87(a.row[1].x) * v.y);
    to->y = float(x87(a.row[2].y) * v.z + x87(a.row[1].y) * v.y + x87(a.row[0].y) * v.x);
    to->z = float(x87(a.row[2].z) * v.z + x87(a.row[1].z) * v.y + x87(a.row[0].z) * v.x);
    return !is_none(to->x) || !is_none(to->z);
}
uint32_t WolverineCommands::read_stick(Vector* to) {
    stick_direction(to);
    return !is_none(float(zge::square_root(x87(to->x) * to->x + x87(to->y) * to->y + x87(to->z) * to->z)));
}
void WolverineCommands::read_stick_into_mover() {
    Vector &stick = at<Vector>(mover.get(), 0x20), &wanted = at<Vector>(mover.get(), 0x30);
    const Commands& c = *hero->commands;
    stick.x = c.move_stick[0];
    stick.z = -c.move_stick[1];
    stick.y = 0;
    const StackMatrix axes;
    axes_of_stick(hero.get(), axes.get());
    const Matrix& a = *axes.get();
    const auto turned = [&](float Vector::* k) { wanted.*k = float(x87(a.row[2].*k) * stick.z + x87(a.row[1].*k) * stick.y + x87(a.row[0].*k) * stick.x); };
    turned(&Vector::x);
    turned(&Vector::y);
    turned(&Vector::z);
}
void WolverineCommands::take_wish(Wish* to) {
    if (!wish_count) {
        to->kind = None;
        to->has_direction = 0;
        return;
    }
    std::memcpy(static_cast<void*>(to), &wishes[0], sizeof(Wish));
    if (--wish_count) std::memmove(static_cast<void*>(&wishes[0]), &wishes[1], wish_count * sizeof(Wish));
}
void WolverineCommands::add_wish(uint32_t kind, uint32_t most) {
    constexpr Tuning<uint32_t> kept{0x8c57c8};
    if (wish_count >= kMostWishes || wish_count >= std::min(most, uint32_t(kept))) return;
    Wish& w = wishes[wish_count];
    w.kind = kind;
    w.has_direction = read_stick(&w.direction);
    ++wish_count;
}
// The last one counts.
void WolverineCommands::read_wishes() {
    const uint32_t kind = button(QuickBlow).pressed ? Quick : button(HeavyBlow).pressed ? Heavy : button(AreaBlow).pressed ? Area : None;
    if (kind == None) return;
    wish_count = 0;
    add_wish(kind, kMostWishes);
}

// ---- claws and arms ----------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::set_claws(uint32_t out, uint32_t sounds) {
    constexpr Tuning<float> stay_out{0x8c63b0};
    const bool on = uint8_t(out) != 0, changes = claws != uint8_t(out);
    claws = uint8_t(out);
    if (on) {
        claws_left = stay_out;
        if (!claw_flash) effects_of(hero.get())->play_event("ClawFlash"_id, hero->model(), reinterpret_cast<Ptr<uint8_t>*>(&claw_flash), 0);
    } else if (claw_flash) {
        stop_effect(claw_flash);
        claw_flash = 0;
    }
    if (!changes) return;
    if (void* const seen_by = closest_observer(senses(), hero.get()))
        if (void* const f = zge::dynamic_cast_to(seen_by, kEntityType, type_of(Kind::Fighter))) make_say(f, zge::name_hash(port::virtual_call<uint32_t>(hero.get(), 10), on ? ".clawsOut" : ".clawsIn"));
    if (uint8_t(sounds)) play_voice(&at<Voice>(hero.get(), on ? 0xe60 : 0xe68), guest::to_guest(hero->position()), 0, 0, 1);
}
void WolverineCommands::stretch_arms() {
    constexpr Tuning<float> pause{0x8c63c8};
    constexpr uint32_t kIn = 0x34a3a3e, kOut = 0x4a3ba94;
    if (!arm_layer) {
        const uint32_t layer = add_named_layer(hero->model(), "UpperBody"_id), last = at(guest::ptr<void>(hero->model()), 0x48);
        const uint32_t name = zge::name_hash(0, "RootMerge");
        arm_layer = add_pose_step(hero->model(), name, last, last, layer, 0.949999988f);
    }
    const uint32_t animation = find_animation_by_hash(claws ? kIn : kOut);
    start_animation(hero->model(), "UpperBody"_id, guest::ptr<const uint32_t>(animation), 0.150000006f, 0, 0, 0);
    arm_state = 0;
    arm_time = 0;
    set_claws(!claws, 0);
    until_claws = pause;
}
uint32_t WolverineCommands::change_claws(uint32_t in_any_case) {
    if (!(button(Claws).pressed && until_claws <= kZero) && !in_any_case) return 0;
    stretch_arms();
    return 1;
}
void WolverineCommands::update_arms(float seconds) {
    static const float kPerSecond = 5;
    float& weight = guest::ref<float>(arm_layer + 0x1c);
    if (arm_state == 1) {
        const x87 part = x87(arm_time) * kPerSecond, back = kOne - (part < kOne ? part > kZero ? part : x87(0) : x87(1));
        weight = float(back);
        if (is_none(float(back))) {
            arm_state = 2;
            arm_time = 0;
        }
    } else if (!arm_state) {
        weight = 0.949999988f;
        if (part_finished(hero->model(), "UpperBody"_id)) {
            arm_state = 1;
            arm_time = 0;
        }
    }
    arm_time = float(x87(seconds) + arm_time);
}

// ---- fury ----------------------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::update_fury(float seconds) {
    if (!hero->in_fury) return;
    const x87 time = x87(seconds) + fury_time;
    fury_time = float(time);
    if (time > kHalf) fury_time = 0;               // something happened here twice a second once; the function is empty
}
void WolverineCommands::show(uint32_t scene) { show_at(scene, hero->model()); }
void WolverineCommands::show_at(uint32_t scene, uint32_t model) {
    const void* const definition = find_director(scene);
    if (!definition) return;
    Director* const d = new_free_director(definition);
    if (model) d->model = model;
    d->is_kept = 0;
    d->start();
}
void WolverineCommands::change_controls(uint32_t on, uint32_t was_on) {
    if (was_on && !on) show("Fury_FullScreenStop"_id);
}
void WolverineCommands::set_time_speed(float v) {
    if (guest::ref<uint8_t>(kSlowsOnlyOthers)) set_speed_of_player(v);
    else set_speed_of_game(v);
}
void Heartbeat::step(float seconds) {
    if (!on) return;
    const x87 now = x87(seconds) + time;
    time = float(now);
    if (!(now > delays[beat])) return;
    port::virtual_call<void>(commands.get(), 46, left[beat], right[beat], milliseconds[beat]);
    time = 0;
    if (beat == 0) beat = 1;
    else if (beat == 1) beat = 0;
}
void WolverineCommands::fill_heartbeat() {
    constexpr Tuning<uint8_t> beats{0x8c6ad0};
    constexpr Tuning<float> delay[] = {{0x8c6adc}, {0x8c6af4}}, left[] = {{0x8c6b0c}, {0x8c6b54}}, right[] = {{0x8c6b24}, {0x8c6b6c}};
    constexpr Tuning<uint32_t> duration[] = {{0x8c6b3c}, {0x8c6b84}};
    if (!beats) return;
    Heartbeat& h = *heartbeat;
    for (uint32_t i = 0; i < 2; ++i) {
        h.delays[i] = delay[i];
        h.left[i] = left[i];
        h.right[i] = right[i];
        h.milliseconds[i] = duration[i];
    }
    if (!h.on) {
        h.beat = 0;
        h.time = 1e7f;                             // at once
    }
    h.on = 1;
}
void WolverineCommands::end_healing() {
    hide_healing(health_panel->get());
    healing = 0;
    heartbeat->on = 0;
}

// ---- animation -----------------------------------------------------------------------------------------------------------------------------------
void WolverineCommands::play(uint32_t animation, float blend, uint32_t mode) { port::virtual_call<void>(hero.get(), 27, animation, blend, mode, 0u, 0u, kMainLayer, 0u); }
uint32_t WolverineCommands::start_with_way(uint32_t animation, float blend, uint32_t mode) {
    port::virtual_call<void>(hero.get(), 27, animation, blend, mode, kMoveByAnimation, at(hero.get(), 0xcd0), kMainLayer, 0u);
    start_root_motion(hero.get(), guest::ptr<const uint32_t>(animation), at(hero.get(), 0xcd0));
    return 1;
}
uint32_t WolverineCommands::start(uint32_t name, float blend, uint32_t mode) { return start_with_way(find_animation_by_hash(name), blend, mode); }
uint32_t WolverineCommands::running_animation_name() {
    constexpr uint32_t kNames[3][3] = {
        {0x7972f1, 0x6d0d6f1, "wolverine.ground.runloop_01"_id},
        {0xb5c69b1, 0x9a27b21, 0x9a3f691},
        {0x10bdf91, 0x8d9fc41, 0x8d87431},
    };
    return kNames[stance()][action >= Walks && action <= Runs ? action - Walks : 0];
}
uint32_t WolverineCommands::animation_of_action() {
    const auto choose = [](bool first, uint32_t a, uint32_t b) { return find_animation_by_hash(first ? a : b); };
    switch (action) {
    case Stands: {
        const uint32_t s = stance();
        return find_animation_by_hash(s == WithClaws ? "wolverine.ground.fight.standloop_01"_id : s == Furious ? 0xe01d7b1 : "wolverine.ground.standloop_01"_id);
    }
    case StopsRunning: return choose(!claws && !hero->in_fury, 0xcbe260c, 0x5c65124);
    case Crouches:
        if (running_kind >= Jogs && running_kind <= Runs) return choose(claws, 0x5ac4fbe, 0xe8a6efe);
        return choose(claws, 0x17fe4ba, "air.fall_01"_id);
    case LandsFromDive: return find_animation_by_hash(wish.kind == Heavy ? 0xf8fb754 : wish.kind == Area ? 0xd90b524 : 0x4905fe4);
    case Lands: {
        const bool runs_on = walking_action() == Runs;
        return runs_on ? choose(stance(), 0x9f904e, 0xeed838e) : choose(stance(), 0x8a7d094, 0xab41ee4);
    }
    case ChangesClaws: return choose(stance() == WithClaws, 0xad4e264, 0x276989e);
    default: return 0;
    }
}
void remember_run(uint32_t, uint32_t, uint32_t animation, float phase, WolverineCommands* c) {
    if (animation >= c->running_animation) c->run_phase = phase;
}
// Goes on in the same part of the step as the running animation before.
void WolverineCommands::play_running(uint32_t name, float blend, uint32_t mode, uint32_t goes_on) {
    constexpr Tuning<uint8_t> raw{0x8c5684};
    const uint32_t model = hero->model();
    const bool has_phase = !raw && uint8_t(goes_on);
    const uint32_t looped = uint8_t(mode) != 0;
    if (raw) blend = 0;
    if (!has_phase) {
        play(find_animation_by_hash(name), blend, looped);
        return;
    }
    const float length = float(playing_length(model));
    float part = 0;
    if (!is_none(length)) {
        const x87 runs = x87(run_phase) / length;
        part = float(runs - int32_t(runs));
        if (part > kHalf) part = float(x87(part) - kHalf);
    }
    const uint32_t animation = find_animation_by_hash(name);
    port::virtual_call<void>(hero.get(), 27, animation, blend, looped, kRememberRun, guest::to_guest(this), kMainLayer, 0u);
    running_animation = last_run(model);
    const float skipped = float(animation_length(animation) * part);
    const uint32_t layer = at(guest::ptr<void>(model), 0x48);
    skip_animation(model, layer, last_run(model), skipped);
}
// The feet stand still on the ground when the animation is as fast as he is.
void set_walking_speed(uint32_t action, Wolverine* w) {
    constexpr Tuning<float> walk{0x8c8b50}, run{0x8c8b80}, walk_slip{0x8c5e64}, run_slip{0x8c5e94}, least{0x8c5e34}, most{0x8c5e4c};
    enum : uint8_t { AsWalking, AsRunning, Free };
    constexpr uint8_t kWays[] = {Free, AsWalking, AsRunning, AsRunning, Free, AsRunning, Free, AsRunning};
    const Commands& c = *w->commands;
    const x87 x = -x87(c.move_stick[0]), y = -x87(c.move_stick[1]);
    x87 stick = zge::square_root(y * y + x * x);
    if (stick > kOne) stick = kOne;
    float speed = 1;
    if (action && action != WolverineCommands::StopsRunning && action < std::size(kWays) && kWays[action] != Free) {
        const Vector& v = w->mover->velocity;
        const float now = float(zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z));
        if (kWays[action] == AsWalking) speed = float(x87(now) / float(walk) * float(walk_slip));
        else speed = float(w->in_fury ? x87(now) / float(run) : x87(now) / float(run) * float(run_slip));
    }
    const x87 slowest = stick * float(least);
    const float fastest = most;
    if (speed < slowest) speed = float(slowest);
    else if (speed > fastest) speed = fastest;
    set_animation_speed(w->model(), speed);
}

// ---- directions -----------------------------------------------------------------------------------------------------------------------------------
// Turns him so that he looks at most so far up or down.
void WolverineCommands::clamp_direction(float most) {
    if (most < kZero) most = -most;
    const StackObject<Vector> direction;
    Vector& d = *direction;
    const Vector& ahead = mover->axes.row[2];
    d.x = ahead.x;
    d.y = ahead.y;
    d.z = ahead.z;
    const float old = d.y, least = -most;
    const float limited = old < most ? old : most;
    d.y = limited > least ? limited : least;
    if (is_none(float(x87(d.y) - old))) return;
    const x87 length = zge::square_root(x87(d.z) * d.z + x87(d.x) * d.x + x87(d.y) * d.y);
    if (length > kZero) make_unit(&d, d, length);
    else {
        const StackObject<Vector> any;
        *any.get() = {1, 1, 1, 1};
        normalize(&d, any.get());
    }
    original::face(mover.get(), &d);
}
// Down at an enemy; ahead when there is none.
Fighter* WolverineCommands::dive(uint32_t tracks) {
    constexpr Tuning<float> forward{0x8c5c84}, down{0x8c5c9c}, cone{0x8c5cf0}, most_distance{0x8c5d08};
    const Vector &ahead = mover->axes.row[2], &up = guest::ref<Vector>(kUp);
    const x87 fast = float(forward), sinks = -x87(float(down));
    const Vector v{float(sinks * up.x + fast * ahead.x), float(x87(float(sinks * up.y)) + fast * ahead.y), float(x87(float(sinks * up.z)) + float(fast * ahead.z)), 0};
    const x87 exact_z = x87(float(sinks * up.z)) + float(fast * ahead.z);
    const x87 exact = zge::square_root(exact_z * v.z + x87(v.y) * v.y + x87(v.x) * v.x);
    const StackObject<Vector> unit, any;
    const auto make = [&](const Vector& from, x87 length) {
        if (length > kZero) {
            make_unit(unit.get(), from, length);
            return length;
        }
        *any.get() = {1, 1, 1, 1};
        return normalize(unit.get(), any.get());
    };
    const float speed = float(make(v, exact));
    Fighter* const f = find_enemy_that(hero.get(), &mover->place, most_distance, 2, float(x87(float(cone)) * kHalf), kAskForDive, this);
    if (!tracks || !f || f->health.dead() || is_knocked_down(f)) {
        mover->velocity.x = v.x;
        mover->velocity.y = v.y;
        mover->velocity.z = v.z;
        return f;
    }
    hero->look_at(f, 0);
    const StackObject<Vector> there;
    read_position(f, there.get());
    const Vector& here = mover->place;
    const x87 x = x87(there->x) - here.x, z = x87(there->z) - here.z;
    const float y = float(x87(there->y) - here.y);
    const x87 length = zge::square_root(z * z + x87(y) * y + x * x);
    if (length > kZero) {
        const x87 part = kOne / length;
        unit->x = float(part * x);
        unit->y = float(part * y);
        unit->z = float(part * z);
    } else make({}, 0);
    mover->velocity.x = float(x87(unit->x) * speed);
    mover->velocity.y = float(x87(unit->y) * speed);
    mover->velocity.z = float(x87(unit->z) * speed);
    return f;
}

// ---- the enemies ------------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kIsAttacked = 0x17b87b3;
struct AttackWarning { uint32_t unknown_00, one; Ptr<Hero> hero; uint32_t how, unknown_10; };
uint32_t warn(Entity* e, Hero* h, uint32_t how) {
    const port::Temporary<AttackWarning> w;
    *w = {0, 1, keep(h), how, 0};
    port::virtual_call<void>(e, 8, kIsAttacked, &*w);
    return 1;
}
}
uint32_t warn_of_attack(Entity* e, WolverineCommands* c) { return warn(e, c->player->hero.get(), at(c->attack.get(), 0xc)); }
uint32_t ask_for_dive(Entity* e, WolverineCommands* c) { return warn(e, c->hero.get(), at(c->hero.get(), 0x504)); }
} // namespace xmn::heroes
