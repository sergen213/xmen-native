// Wolverine's blows, and how he blocks, dodges and strikes back.
#include "world/ai_task.h"
#include "zge/model.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kVictim = 0x4f0;                // of the hero: whom he holds
const float kZero = 0, kNothing = 9.99999975e-06f, kAlmost = 0.0500000007f, kBlend = 0.150000006f, kShort = 0.0500000007f;
constexpr Tuning<float> kAlignDistance{0x8c5750}, kUsualBlowSpeed{0x8c59f0};
constexpr Tuning<uint8_t> kAlignsByDistance{0x8c5768}, kSnappyTurn{0x8c5678}, kJumpToDodge{0x8c5894}, kTurnsToEnemy{0x8c5888};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
bool is_none(float v) { return zge::absolute(v) < kNothing; }
x87 dot(const Vector& a, const Vector& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
void switch_reactions(Hero* h, uint32_t on) { port::virtual_call<void>(h, 57, on); }
void copy_axes(Matrix* to, const Mover* m) { *to = m->axes; }
// The blow for the comparisons with the bodies of the enemies, a part of the hero.
struct RunningBlow {
    float damage;                                  // 4e0 of the hero
    uint32_t is_heavy;
    uint8_t unknown_08[0x10];
    uint32_t value_4f8, animation, reaction, value_504, throws, throw_behaviour;
    uint8_t shakes, unknown_31[3];
    uint32_t lying_victim;
    float reach;
    uint32_t only_victim, value_520, value_524, counts_one_more, value_52c, shakes_at_walls;
};
RunningBlow& blow_of(Hero* h) { return at<RunningBlow>(h, 0x4e0); }
}

// ---- blows ---------------------------------------------------------------------------------------------------------------------------------
// Full speed until the first time, then down to the slow one, slow for a while, and back up.
zge::x87 slowed_time(float seconds) {
    constexpr Tuning<float> from{0x8c629c}, goes_down{0x8c62b4}, stays{0x8c62cc}, comes_back{0x8c62e4}, slow{0x8c62fc};
    static const float kWhole = 1, kNone = 9.99999975e-06f;
    const float start = from;
    if (!(seconds > start)) return kWhole;
    const float down = goes_down, held = stays, up = comes_back;
    if (!(zge::float_absolute(down) < x87(kNone)) && x87(down) + start > x87(seconds))
        return (x87(kWhole) - (x87(seconds) - start) / down) * (x87(kWhole) - x87(float(slow))) + x87(float(slow));
    if (x87(held) + down + start > x87(seconds)) return float(slow);
    if (!(zge::float_absolute(up) < x87(kNone)) && x87(up) + held + down + start > x87(seconds))
        return (x87(seconds) - start - down - held) / up * (x87(kWhole) - x87(float(slow))) + x87(float(slow));
    return kWhole;
}
uint32_t WolverineCommands::strike(float seconds) {
    constexpr uint32_t kJumps = 5, kBlocks = 1;
    const bool quick = button(QuickBlow).pressed, heavy = button(HeavyBlow).pressed, area = button(AreaBlow).pressed;
    if (button(Block).pressed) blocks = 1;
    const bool may_jump = hero->is_allowed(Power(kJumps)) != 0;
    const bool jumps = may_jump && button(Jump).pressed, holds_jump = may_jump && button(Jump).held;
    const bool blocks_now = hero->is_allowed(Power(kBlocks)) && button(Block).held;
    switch (action) {
    case Begins: {
        running_kind = Stands;
        was_furious = hero->in_fury;
        last_wish = wish.kind;
        same_wishes = same_wishes_that_hit = 0;
        switch (wish.kind) {
        case Quick: blow = hero->in_fury ? FirstFuryBlow : 0; break;
        case Heavy:
            if (hero->in_fury) {
                change(0, FuryFinisher);
                return 0;
            }
            blow = 5;
            break;
        case Area: blow = 9; break;
        default: break;
        }
        begin_strike();
        change(1, Aims);
        return 1;
    }
    case Aims: {
        constexpr Tuning<uint8_t> lunges{0x8c61ac};
        constexpr Tuning<float> lunge_distance{0x8c61b8};
        continues = 0;
        hero->strikes_now = 1;
        at(hero.get(), 0xf64) = 0;
        const uint32_t victim = serial_of(align(kAlignDistance, 1, 1, !kAlignsByDistance));
        if (last_victim != victim && victim && blow >= 0xc && blow <= 0x11) blow = FirstFuryBlow;
        last_victim = victim;
        if (kSnappyTurn) {
            const StackObject<Vector> direction;
            if (read_stick(direction.get())) face_at(hero.get(), direction.get());
        }
        if (lunges && wish.kind == Lunge) {
            looked_at = guest::to_guest(align(lunge_distance, 1, 1, !kAlignsByDistance));
            change(1, Lunges);
            return 0;
        }
        strike_now();
        return 1;
    }
    case LungeHits: strike_now(); return 1;
    case Impales: return impale(seconds);
    case Lunges: return lunge(seconds);
    case Strikes: break;
    default: return 1;
    }

    constexpr Tuning<uint8_t> slows_time{0x8c6290}, turns_after{0x8c5774};
    constexpr Tuning<float> no_wishes_before{0x8c63f8};
    static const float kFullSpeed = 1, kLittle = 0.00999999978f, kOneStep = 0.016666667f;
    if (phase > 1) return 1;
    if (!phase) {
        if (slows_time && running_blow().kind == 1) {
            const x87 speed = slowed_time(since[1]);
            const float stored = float(speed);
            in_slow_time = !(zge::absolute(float(speed - kFullSpeed)) < kLittle);
            set_time_speed(stored);
        } else {
            set_time_speed(1);
            in_slow_time = 0;
        }
        const bool turns_now = turns_after && interrupted && !parts[0];
        if (turns_now) {
            const StackObject<Vector> direction;
            if (stick_direction(direction.get())) original::face(mover.get(), direction.get());
            change(3, 1);
        }
        if (turns_now || (in_strike && running_blow().turns)) align(kAlignDistance, 1, 1, !kAlignsByDistance);
        if ((quick || heavy || area) && running_blow().kind == 1 && !in_slow_time) {
            continues = 1;
            wish_count = 0;
        }
        if (!continues && since[1] > float(no_wishes_before)) {
            const auto asks = [&](bool pressed, uint32_t kind) {
                if (!pressed) return;
                wish_count = 0;
                add_wish(kind, kMostWishes);
            };
            asks(quick, Quick);
            asks(heavy, Heavy);
            asks(area, Area);
            asks(jumps, Lunge);
        }
    }
    if (hero->lying_victim && can_impale(guest::ptr<Entity>(hero->lying_victim))) {
        change(0, Moving, LandsFromBlow);
        return 0;
    }
    if (blocks_now && blocks) {
        change(0, Defending);
        return 0;
    }
    if (holds_jump && !hero->in_fury) {
        jump_off();
        change(0, Moving, Crouches);
        return 1;
    }
    if (wakes(1)) return 0;
    if (!(wish_count && interrupted) && !ends_within(hero->model(), kOneStep) && !animation_finished(hero->model())) return 1;
    return choose_next_blow();
}
void WolverineCommands::begin_strike() {
    constexpr Tuning<float> turning{0x8c57e0};
    set_animation_speed(hero->model(), 1);
    set_mover_state(hero.get(), 0x1e);
    wish.has_direction = 0;
    wish_count = strikes = interrupted = 0;
    is_asleep = pushed_a_camera = follows_animation = in_strike = set_only_816 = 0;
    set_only_9dc = 1;
    in_slow_time = last_victim = blocks = looked_at = 0;
    if (stance() == Calm) last_stance = WithClaws;
    hero->blow_state.get()[4] = 1;
    at<float>(mover.get(), 0x59c) = turning;
}
// Starts the animation, warns the enemies, and says what the claws do when they touch somebody.
void WolverineCommands::strike_now() {
    constexpr Tuning<float> warned_ahead{0x8c5780}, warned_cone{0x8c5798}, warned_distance{0x8c57b0};
    set_claws(1, 1);
    const WolverineBlow& b = running_blow();
    attack = {guest::to_guest(&b)};
    ++strikes;
    {
        const Vector &ahead = mover->axes.row[2], &here = mover->place;
        const float distance = warned_ahead;
        const StackObject<Vector> place;
        const auto set = [&](float Vector::* k) { place.get()->*k = float(x87(float(x87(distance) * ahead.*k)) + here.*k); };
        set(&Vector::x);
        set(&Vector::y);
        set(&Vector::z);
        tell_enemies(place.get(), &ahead, warned_distance, warned_cone, hero.get(), kWarnOfAttack, this);
    }
    forget_unknown_90(hero.get());
    port::virtual_call<void>(hero.get(), 47);
    start(b.animation, kBlend, 0);
    const float damage = b.damage;
    at(hero.get(), 0xf44) = 0;
    set_animation_speed(hero->model(), kUsualBlowSpeed);
    RunningBlow& r = blow_of(hero.get());
    r.animation = b.animation;
    r.reaction = b.reaction;
    r.value_504 = b.value_0c;
    const x87 whole = hero->value_of_upgrade(1);
    r.value_524 = 0;
    r.value_520 = 0;
    r.damage = float(whole * damage);
    r.value_52c = b.value_18;
    r.counts_one_more = b.counts_one_more != 0;
    r.is_heavy = b.is_heavy;
    r.throws = b.throws;
    r.throw_behaviour = b.throw_behaviour;
    r.shakes = 1;
    r.value_4f8 = r.lying_victim = r.shakes_at_walls = 0;
    r.reach = 99999;
    last_wish = wish.kind;
    wish.kind = None;
    in_strike = 1;
    set_time_speed(1);
    change(1, Strikes);
    at(hero.get(), 0xf48) = 0;
    at<float>(overlay->get(), 0x3c) = 5;
}
uint32_t WolverineCommands::choose_next_blow() {
    constexpr uint32_t kTenHits = 0x46381, kMostHits = 5, kSimple = 4, kQuickBlows = 2, kHeavyBlows = 3;
    interrupted = 0;
    if (pushed_a_camera) {
        hero->player->view->pop();
        pushed_a_camera = 0;
    }
    if (follows_animation) {
        follows_animation = 0;
        follow_animation_place(hero.get());
    }
    take_wish(&wish);
    if (!kSnappyTurn && wish.has_direction) face_at(hero.get(), &wish.direction);
    const bool fury_has_ended = !hero->in_fury && was_furious;
    int32_t next = next_blow(wish.kind, fury_has_ended);
    if (fury_has_ended) was_furious = 0;
    if (hero->is_allowed(Power(kSimple)) && !is_finisher(blows()[next].name)) wish.kind = None;
    blocks = 0;
    if (last_wish != wish.kind) same_wishes = same_wishes_that_hit = 0;
    else ++same_wishes;
    if (hero->swing_hits) {
        if (same_wishes) ++same_wishes_that_hit;
        if (running_blow().name == kTenHits && hero->swing_hits >= kMostHits) count_victim(kVictimsOfTenHits);
    } else if (hero->in_fury && wish.kind == Quick) {
        // Nothing hit: the two first blows take turns.
        if (blow == 0xa || (blow >= 0xc && blow <= 0xe)) next = OtherFuryBlow;
        else if (blow == 0xb || (blow >= 0xf && blow <= 0x11)) next = FirstFuryBlow;
    }
    blow = next;
    if (next == NoBlow || wish.kind == None) return stands_again();
    if (next == QuitsFury) {
        change(0, FuryFinisher);
        return 0;
    }
    if (next == RandomFury || next == OtherRandomFury) blow = int32_t(next_of_shuffled(next == OtherRandomFury));
    if (blow >= 0 && blow <= 8 && !hero->is_allowed(Power(blow <= 4 ? kQuickBlows : kHeavyBlows))) return stands_again();
    change(1, Aims);
    return 0;
}
// The enemy that he has skewered: at his place, turned as he is.
void WolverineCommands::place_impaled(Entity* victim) {
    if (!victim) victim = guest::ptr<Entity>(impaled);
    Fighter* const fighter = as<Fighter>(victim);
    const StackObject<Vector> place;
    const Vector &ahead = mover->axes.row[2], &here = mover->place;
    static const float kDistance = 0;
    place->x = float(x87(float(x87(kDistance) * ahead.x)) + here.x);
    place->y = float(x87(float(x87(kDistance) * ahead.y)) + here.y);
    place->z = float(x87(float(x87(kDistance) * ahead.z)) + here.z);
    if (fighter) {
        fighter->teleport(place.get());
        port::virtual_call<void>(fighter, 2, place.get());
    } else {
        port::virtual_call<void>(victim, 2, place.get());
    }
    const StackMatrix axes;
    hero->read_orientation(axes.get());
    port::virtual_call<void>(victim, 3, axes.get());
}
// He has run the claws of one arm through an enemy: lifts him, stabs him again as often as there is time for, then throws him off.
uint32_t WolverineCommands::impale(float) {
    enum : uint8_t { Begins = 0, Holds = 1, Chooses = 2, Lifts = 0xb, ThrowsOff = 0x64, StabsAgain = 0x65 };
    constexpr uint32_t kHands[] = {0x4b44a42, 0x583b444, 0xbd90694}, kOtherHands[] = {0x4b44a3c, 0x523b444, 0x9b8b744};
    constexpr uint32_t kCounterAttack = 3, kPoints = 500, kThrown = 0x1b;
    constexpr uint32_t kLift = 0x78d5a18, kSwing = 0xeb58d57, kStab = 0x1ea0ea5, kPull = 0x1eb5df2;
    constexpr uint32_t kRagdollTouches = 0x78;     // of the definition of an enemy
    constexpr Tuning<float> lets_react_after{0x8c5d8c}, most_stabs{0x8c5da4}, throw_up{0x8c5dbc}, throw_ahead{0x8c5dd4};
    const uint32_t on_claws = at(hero.get(), 0xf48);
    uint8_t& claws_are_in = at<uint8_t>(hero.get(), 0xf60);
    const auto victim = [&] { return guest::ptr<Fighter>(on_claws); };
    const auto ends = [&](float within) { return ends_within(hero->model(), within); };
    const auto give = [&](uint32_t reaction, uint32_t animation, float amount) {
        const StackObject<AttackInfo> info;
        info->set_only_40 = 1;
        info->reaction = reaction;
        info->attack_name = animation;
        const StackObject<Damage> damage;
        damage->amount = amount;
        damage->kind = kCounterAttack;
        damage->attacker = {guest::to_guest(hero.get())};
        damage->attack = {guest::to_guest(info.get())};
        port::virtual_call<void>(&victim()->health, 0, damage.get(), 0u);
    };
    switch (phase) {
    case Begins:
        impaled = on_claws;
        if (!on_claws) {
            set_mover_state(hero.get(), 2);
            change(0, Moving);
            return 0;
        }
        switch_reactions(hero.get(), 0);
        let_through(victim(), hero.get());
        start(kLift, kBlend, 0);
        claws_are_in = 0;
        change(2, Lifts);
        return 0;
    case Holds:
        place_impaled(victim());
        if (!ends(0.100000001f)) return 1;
        start(kStab, kBlend, 1);
        change(2, Chooses);
        return 0;
    case Chooses:
        place_impaled(victim());
        if (since[2] > float(lets_react_after)) switch_reactions(hero.get(), 1);
        change(2, x87(counters) < x87(float(most_stabs)) ? StabsAgain : ThrowsOff);
        return 0;
    case Lifts:
        if (!claws_are_in && !ends(0.100000001f)) return 1;
        place_impaled(victim());
        give(0x476878, 0x476878, 0);
        counters = 0;
        award_points(kScore, nullptr, kPoints, 0, 0, 0, 1);
        change(2, Holds);
        return 0;
    case ThrowsOff:
        if (parts[0] == 0) {
            start(kSwing, kBlend, 0);
            give(0x7dca1c7, kSwing, float(hero->value_of_upgrade(1) * 20.0f));
            claws_are_in = 0;
            change(3, 1);
            return 0;
        }
        if (parts[0] == 2) {
            if (!ends(0.100000001f)) return 1;
            set_mover_state(hero.get(), 2);
            change(0, Moving);
            return 0;
        }
        if (parts[0] != 1) return 1;
        place_impaled(guest::ptr<Entity>(impaled));
        if (!claws_are_in) return 1;
        claws_are_in = 0;
        {
            struct Throw { Vector from, speed; uint32_t behaviour; uint8_t unknown_24[0x18]; Ptr<Wolverine> thrower; };
            const StackObject<Vector> hands, other;
            const uint32_t skeleton = original::skeleton(victim()->model());
            const auto bone = [&](const uint32_t (&names)[3], Vector* to) {
                uint32_t part = 0;
                for (const uint32_t name : names)
                    if ((part = original::find_bone(skeleton, name))) break;
                zge::point_of_bone(guest::ptr<const zge::ModelInstance>(skeleton), guest::ptr<const zge::ModelPart>(part), guest::ptr<const zge::Vector>(original::kOrigin),
                    reinterpret_cast<zge::Vector*>(to), 0);
            };
            bone(kHands, hands.get());
            bone(kOtherHands, other.get());
            const float middle_x = float((x87(other->x) + hands->x) * 0.5f), middle_y = float((x87(other->y) + hands->y) * 0.5f),
                        middle_z = float((x87(other->z) + hands->z) * 0.5f);
            // A way ahead of Wolverine and upwards: `ahead` along his front, `up` against his down.
            const auto before_him = [&](float ahead, float up, Vector* to) {
                const Vector &front = mover->axes.row[2], &down = mover->axes.row[1];
                to->x = float(x87(ahead) * front.x);
                to->y = float(x87(ahead) * front.y);
                to->z = float(x87(ahead) * front.z);
                const x87 against = -x87(up);
                const float down_y = float(against * down.y), down_z = float(against * down.z);
                to->x = float(against * down.x + to->x);
                to->y = float(x87(down_y) + to->y);
                to->z = float(x87(down_z) + to->z);
            };
            const StackObject<Vector> start;
            before_him(1.29999995f, -0.5f, start.get());
            start->x = float(x87(start->x) + middle_x);
            start->y = float(x87(start->y) + middle_y);
            start->z = float(x87(start->z) + middle_z);
            Fighter* const fighter = as<Fighter>(guest::ptr<Entity>(on_claws));
            if (fighter) {
                const uint32_t kind = at(guest::ptr<void>(at(fighter, 0x4d0)), 0x74);
                port::virtual_call<void>(fighter, 18, find_animation_by_hash(type_of_text(kind, guest::ptr<const char>(kReleaseSuffix))), 0u, 0u, 0u, 0u);
            }
            nudge(victim()->model());
            const StackObject<Throw> t;
            t->from = {start->x, start->y, start->z, t->from.w};
            before_him(throw_ahead, throw_up, &t->speed);
            t->behaviour = kReleaseSuffix;             // the original writes the address of that text here
            void* const room = original::allocate_behaviour(0x50);
            const uint8_t touches = at<uint8_t>(guest::ptr<void>(at(victim(), 0x4d0)), kRagdollTouches);
            void* const task = room ? world::construct_thrown_task(static_cast<world::ThrownTask*>(room), reinterpret_cast<const world::ThrowOrder*>(t.get()), touches) : nullptr;
            original::start_behaviour(victim()->actions.get(), kThrown, task);
            xmn::world::release_task(static_cast<world::TaskData*>(task));
            change(3, 2);
        }
        return 1;
    case StabsAgain:
        place_impaled(victim());
        if (parts[0] == 0) {
            start(kPull, kBlend, 0);
            ++counters;
            claws_are_in = 0;
            change(3, 1);
            return 0;
        }
        if (parts[0] != 1) return 1;
        if (claws_are_in) {
            claws_are_in = 0;
            give(0x87dcf32, kStab, 0);
        }
        if (!ends(0.0299999993f)) return 1;
        start(kStab, kBlend, 1);
        change(2, Chooses);
        return 0;
    default: return 1;
    }
}
// Over a distance at an enemy, in fury.
uint32_t WolverineCommands::lunge(float) {
    static const float kSoon = 0.100000001f;
    constexpr Tuning<float> fast{0x8c61e8}, up_speed{0x8c6200}, steep{0x8c6230};
    constexpr int32_t kLungeBlow = 0x12;
    const float rises = up_speed;
    Vector& v = mover->velocity;
    if (phase > 1) return 1;
    if (phase) {
        const x87 sinks = -x87(rises);
        if (sinks > v.y) v.y = float(sinks);
        if (!(since[2] > kSoon && stands()) && !at(mover.get(), 0x288)) return 1;
        blow = kLungeBlow;
        change(1, LungeHits);
        return 0;
    }
    set_mover_state(hero.get(), 6);
    clamp_direction(steep);
    play(find_animation_by_hash(0x5e688f0), kBlend, 0);
    const Vector &ahead = mover->axes.row[2], &up = guest::ref<Vector>(kUp);
    const x87 speed = float(fast);
    v.x = float(speed * ahead.x);
    v.y = float(speed * ahead.y);
    v.z = float(speed * ahead.z);
    v.x = float(x87(up.x) * rises + v.x);
    v.y = float(x87(up.y) * rises + v.y);
    v.z = float(x87(float(x87(up.z) * rises)) + v.z);
    return restart(1);
}
void WolverineCommands::leave_attack(uint32_t level, const Doing* next) {
    constexpr float kUsualTurning = 12;
    if (!level) {
        if (!(next->at[0] == Moving && next->at[1] == Jumps) && next->at[0] != Defending) set_mover_state(hero.get(), 2);
        hero->blow_state.get()[4] = 0;
        set_animation_speed(hero->model(), 1);
        set_time_speed(1);
        forget_unknown_90(hero.get());
        RunningBlow& r = blow_of(hero.get());
        r.only_victim = 0;
        r.value_524 = 0;
        if (pushed_a_camera) {
            hero->player->view->pop();
            pushed_a_camera = 0;
        }
        at<float>(mover.get(), 0x59c) = kUsualTurning;
        port::virtual_call<void>(hero.get(), 47);
        hero->strikes_now = 0;
        at(hero.get(), 0xf64) = 0;
        show(0xc828156);
    }
    if (level > 1) return;
    if (current == Attacking && action == Impales) {
        void* const f = zge::dynamic_cast_to(guest::ptr<void>(impaled), kFighterBaseType, type_of(Kind::Fighter));
        switch_reactions(hero.get(), 1);
        if (f) release_body_of(hero.get(), static_cast<Fighter*>(f));
    }
    if (current == Attacking && action == Lunges) set_mover_state(hero.get(), 0x1e);
}

// ---- defence ---------------------------------------------------------------------------------------------------------------------------------
// The victim that he holds, moved by an animation and not hurt before the last blow.
void WolverineCommands::hurt_victim(uint32_t how, uint32_t animation, float amount) { hurt(guest::ptr<Fighter>(at(hero.get(), kVictim)), how, animation, amount); }
void WolverineCommands::hurt(Fighter* victim, uint32_t how, uint32_t animation, float amount) {
    constexpr uint32_t kCounterAttack = 3;
    const StackObject<AttackInfo> info;
    info->set_only_40 = 1;
    info->reaction = how;
    info->attack_name = animation;
    const StackObject<Damage> damage;
    damage->amount = amount;
    damage->kind = kCounterAttack;
    damage->attacker = {guest::to_guest(hero.get())};
    damage->attack = {guest::to_guest(info.get())};
    port::virtual_call<void>(&victim->health, 0, damage.get(), 0u);
}
uint32_t WolverineCommands::defend(float seconds) {
    if (button(Jump).released && kJumpToDodge) dodges = 1;
    take_objects(seconds);
    const auto is_moved = [&](uint32_t name) {     // a blow that he has blocked
        set_mover_state(hero.get(), 6);
        start(name, kBlend, 0);
        change(1, EndsBlockedHit);
        return 0u;
    };
    switch (action) {
    case BeginsBlock: return begin_block();
    case Blocks: return wait_for_dodge();
    case Dodges: return dodge();
    case EndsDodge:
        if (!ends_within(hero->model(), kAlmost)) return 1;
        change(1, BeginsBlock);
        return 0;
    case IsHitLeft: return is_moved(0xd2dccc4);
    case IsHitRight: return is_moved(0xc015a79);
    case EndsBlockedHit: return end_blocked_hit();
    case Counters: {
        constexpr uint32_t kImpales = 0x527b8b5;
        switch_reactions(hero.get(), 0);
        const uint32_t victim = at(hero.get(), kVictim);
        since_counter = 0;
        show("Wolverine_Block"_id);
        hurt_victim("CounterImpale"_id, kImpales, 0);
        start(kImpales, kBlend, 0);
        let_through(guest::ptr<Entity>(victim), hero.get());
        change(1, HoldsVictim);
        return 0;
    }
    case HoldsVictim: return hold_victim(seconds);
    case HitsVictim:
        stop();
        if (!ends_within(hero->model(), kAlmost)) return 1;
        ++counters;
        change(1, HoldsVictim);
        return 0;
    default: return 1;
    }
}
constexpr uint32_t kBlocking = 0xc1713f2;          // animation
uint32_t WolverineCommands::begin_block() {
    constexpr Tuning<float> forgets_after{0x8c55f0};
    stop_stick();
    set_mover_state(hero.get(), 3);
    start(kBlocking, kShort, 1);
    at(hero.get(), kVictim) = 0;
    change(1, Blocks);
    can_block = 0;
    counters = 0;
    float& since = guest::ref<float>(guest::to_guest(&since_block));
    if (since > float(forgets_after)) hero->blocked_hits = 0;
    since = 0;
    dodges = kJumpToDodge && !button(Jump).held;
    set_animation_speed(hero->model(), 1);
    direction_count = 0;
    return 0;
}
uint32_t WolverineCommands::stop_blocking() {
    hero->blow_state.get()[4] = 0;
    set_mover_state(hero.get(), 2);
    return stands_again();
}
uint32_t WolverineCommands::wait_for_dodge() {
    static const float kPerHalfDegree = 91.0222244f, kRadians = 9.58738019e-05f;
    constexpr Tuning<float> back_cone{0x8c58a0};
    stop();
    if (!button(Block).held) return stands_again();
    const StackObject<Vector> direction;
    Vector& d = *direction;
    const bool moved = stick_direction(&d);
    if (kJumpToDodge) {
        if (!dodges || !button(Jump).held) return 1;
    } else {
        if (!moved) dodges = 1;                    // the stick has to be in the middle first
        if (!dodges) return 1;
    }
    if (is_none(float(x87(d.x) * d.x + x87(d.z) * d.z + x87(d.y) * d.y))) return 1;
    mover->velocity = {};
    dodges = 0;
    const float ahead = float(dot(d, mover->axes.row[2]));
    const float angle = float(x87(int32_t(int16_t(int32_t(x87(float(back_cone)) * kPerHalfDegree)))) * kRadians);
    uint32_t name = 0xbd057c4;
    if (-zge::cosine(angle) > ahead) {
        d.x = -d.x;
        d.y = -d.y;
        d.z = -d.z;
        name = 0xe1a6c0b;                          // backwards
    }
    original::face(mover.get(), &d);
    const uint32_t animation = find_animation_by_hash(name);
    set_mover_state(hero.get(), 3);
    start_with_way(animation, kShort, 0);
    is_asleep = 0;
    change(1, Dodges);
    return 0;
}
// As fast as the animation moves him, but only straight ahead, back or to the side.
uint32_t WolverineCommands::dodge() {
    if (!kJumpToDodge && !dodges) {
        const StackObject<Vector> direction;
        dodges = !stick_direction(direction.get());
    }
    if (wakes(0) || ends_within(hero->model(), kAlmost)) {
        direction_count = 0;
        if (!button(Block).held) return stop_blocking();
        set_mover_state(hero.get(), 2);
        start(kBlocking, kBlend, 1);
        change(1, Blocks);
        return 0;
    }
    if (kTurnsToEnemy) align(kAlignDistance, 0, 1, 0);
    Vector& v = mover->velocity;
    const float length = float(zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z));
    if (is_none(length)) return 1;
    const Vector &ahead = mover->axes.row[2], &across = mover->axes.row[0];
    const float along = float(dot(ahead, v)), side = float(dot(across, v));
    const auto go = [&](const Vector& axis, bool back) {
        const x87 fast = back ? -x87(length) : x87(length);
        v.x = float(fast * axis.x);
        v.y = float(fast * axis.y);
        v.z = float(fast * axis.z);
        return 1u;
    };
    if (zge::absolute(along) > zge::absolute(side)) return along < kZero ? go(ahead, true) : 1;
    return go(across, side < kZero);
}
uint32_t WolverineCommands::hold_victim(float seconds) {
    static const float kAhead = 1.23800004f, kAside = 0.193000004f, kPerBlow = 10;
    constexpr Tuning<float> safe_after{0x8c56a8}, longest{0x8c5690};
    constexpr uint8_t kMostBlows = 4;
    constexpr uint32_t kHits = 0xb83910, kBreaksUp = 0xb368bf0;
    const auto victim = [&] { return guest::ptr<Fighter>(at(hero.get(), kVictim)); };
    const StackMatrix axes;
    {
        Fighter* const f = victim();
        copy_axes(axes.get(), mover.get());
        port::virtual_call<void>(f, 3, axes.get());
        const Vector &ahead = mover->axes.row[2], &across = mover->axes.row[0], &here = mover->place;
        const StackObject<Vector> place;
        place->x = float(x87(float(x87(across.x) * kAside)) + x87(ahead.x) * kAhead);
        place->y = float(x87(float(x87(across.y) * kAside)) + x87(ahead.y) * kAhead);
        place->z = float(x87(float(x87(across.z) * kAside)) + float(x87(ahead.z) * kAhead));
        place->x = float(x87(place->x) + here.x);
        place->y = float(x87(place->y) + here.y);
        place->z = float(x87(place->z) + here.z);
        f->teleport(place.get());
    }
    stop();
    since_counter = float(x87(seconds) + since_counter);
    if (Fighter* const f = victim()) {
        port::virtual_call<void>(hero.get(), 14, axes.get());
        port::virtual_call<void>(f, 3, axes.get());
        port::virtual_call<void>(f, 97, &*origin, 0u, 0u);
    }
    if (counters < kMostBlows && (button(QuickBlow).pressed || button(HeavyBlow).pressed)) {
        start(kHits, kBlend, 0);
        show("Wolverine_Counter"_id);
        hurt_victim("CounterHit"_id, kHits, float(hero->value_of_upgrade(1) * kPerBlow));
        since_counter = 0;
        change(1, HitsVictim);
        return 0;
    }
    if (since[1] > float(safe_after)) switch_reactions(hero.get(), 1);
    if (button(Block).held && !(since_counter > float(longest)) && counters < kMostBlows) return 1;
    start(kBreaksUp, kBlend, 1);
    hurt_victim("CounterBreakup"_id, kBreaksUp, 0);
    switch_reactions(hero.get(), 1);
    return stands_again();
}
uint32_t WolverineCommands::end_blocked_hit() {
    constexpr Tuning<float> strikes_after{0x8c55c0};
    if (since[1] > float(strikes_after) && begins(ToAttack)) return 1;
    if (!ends_within(hero->model(), kAlmost)) {
        if (kTurnsToEnemy) align(kAlignDistance, 0, 1, 0);
        return 1;
    }
    direction_count = 0;
    if (!button(Block).held) return stop_blocking();
    set_mover_state(hero.get(), 2);
    start(kBlocking, kBlend, 0);
    change(1, Blocks);
    return 0;
}
void WolverineCommands::leave_defence(uint32_t level, const Doing* next) {
    constexpr uint32_t kIsReleased = 0x17b87af;
    if (level || next->at[0] == Defending) return;
    const uint32_t victim = at(hero.get(), kVictim);
    if (victim) {
        at(hero.get(), kVictim) = 0;
        port::virtual_call<void>(guest::ptr<Fighter>(victim), 8, kIsReleased, 0u);
        release_body_of(hero.get(), guest::ptr<Entity>(victim));
    }
    switch_reactions(hero.get(), 1);
}
} // namespace xmn::heroes
