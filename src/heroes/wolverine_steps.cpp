// Wolverine: messages, damage, and what happens in every step.
#include "heroes/frame.h"
#include "heroes/hero_body.h"
#include "heroes/mission.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kFull = 100, kNearlyFull = 0.001f;
struct StepTuning {
    static constexpr original::Tuning<uint8_t> always_furious{0x8c66d4}, closes_completely{0x8c6a94}, recoils{0x8c6500}, shakes_pad{0x8c68a8};
    static constexpr original::Tuning<float> loss{0x8c6644}, loss_while_healing{0x8c6a28}, fury_after_scene{0x8c662c};
    static constexpr original::Tuning<float> severe_healing{0x8c6a64}, fury_healing{0x8c6a7c}, full_healing{0x8c69f8}, healing_in_motion{0x8c6a10}, healing_in_dodge{0x8c58b8}, healing_pause{0x8c6ab8};
    static constexpr original::Tuning<float> fury_per_damage{0x8c665c}, fury_per_damage_by_furious{0x8c6674}, beam_of_cyclops{0x8c6c30};
    static constexpr original::Tuning<float> pad_left{0x8c68b4}, pad_right{0x8c68cc}, pad_milliseconds{0x8c68e4};
};
void command(WolverineCommands* c, uint32_t a, uint32_t b, uint32_t d) { port::virtual_call<void>(c, 45, a, b, d, 0u, 0u, 0u, 0u); }
constexpr uint32_t kHitCommand = 0xe, kFallCommand = 0x10, kBlockCommand = 8;
}

// ---- messages ----------------------------------------------------------------------------------------------------------------
uint32_t Wolverine::receive_message(uint32_t message, port::addr* arguments) {
    constexpr uint32_t kIsWolverine = 0x17b87a9, kUnknown1 = 0x17b87aa, kUnknown2 = 0x17b87ae, kUnknown3 = 0x17b87af, kUnknown4 = 0x17b87b0, kUnknown5 = 0x17b87b1, kUnknown6 = 0x17b87c5;
    constexpr uint32_t kUnknown7 = 0x3e68b24, kSwing = 0x55e4cfb, kFuryEnds = 0x7282044, kReset = 0x8fc405b, kFootfall = 0x8eb2e90, kDies = 0x98ba945, kStopAnimation = 0xa3e6495;
    constexpr uint32_t kFallAsleep = 0xbf5d620, kInterrupt = 0xf10e67f, kStep = 0x584a24, kStep2 = 0xf431a44, kBeams = 0xf4c3c04;
    WolverineCommands* const c = controls();
    uint8_t& fury_sound = guest::ref<uint8_t>(guest::to_guest(this) + 0xea8);
    switch (message) {
    case kIsWolverine:
    case kStopAnimation: return 1;
    case kUnknown1: original::unknown_595450(c, arguments); return 1;
    case kUnknown2: original::unknown_5953f0(c); return 1;
    case kUnknown3: original::unknown_595420(c); return 1;
    case kUnknown4: arguments[1] = 0; break;
    case kUnknown5:
        c->unknown_8b8 = guest::to_guest(arguments);
        command(c, 0, 0, kFallCommand);
        break;
    case kUnknown6: (guest::ref<uint8_t>(guest::to_guest(arguments)) ? c->unknown_9dd : c->unknown_9de) = 1; return 1;
    case kUnknown7: guest::ref<uint8_t>(guest::to_guest(this) + 0xf60) = 1; break;
    case kSwing: {
        const uint32_t number = *original::field(arguments[1], 0x54674, 0);
        const port::Temporary<uint32_t> limb;
        *limb = guest::ref<uint32_t>(original::kLimbs + limb_of_event(number) * 4);
        auto* const spheres = guest::ptr<uint8_t>(guest::to_guest(this) + 0x30);
        if (is_start_event(number)) {
            constexpr uint8_t kSilentAction = 0x69;
            if (c->current == 0 && c->action == kSilentAction) return 1;
            guest::ref<uint32_t>(guest::to_guest(this) + 0xf64) = 1;
            original::remember_limb(spheres, &*limb);
            has_met &= ~1;
            unknown_10b0 = 0;
            original::play_voice(guest::ptr<Voice>(guest::to_guest(sounds) + 0x14), guest::to_guest(position()), 0, 0, 1);
            break;
        }
        const uint32_t whistle = c->attack ? guest::ref<uint32_t>(guest::to_guest(c->attack.get()) + 0x40) : 0;
        if (!(has_met & 1) && whistle) original::play_whistle(guest::ref<Ptr<uint8_t>>(guest::to_guest(this) + 0xd68).get(), whistle, position(), 0, 0, 0, 2);
        original::forget_limb(spheres, &*limb);
        break;
    }
    case "claws_out"_id: original::set_claws(c, 1, 0); return 1;
    case kFuryEnds:
        port::virtual_call<void>(this, 94);
        stop_fury_picture();
        fury_sound &= ~1;
        restart_steps(true);
        break;
    case "IGC_Enable"_id:
    case "IGC_disable"_id:
        if (in_fury) {
            stop_fury_picture();
            set_fury(0);
            fury = StepTuning::fury_after_scene;
        }
        command(c, 0, 0, 0);
        break;
    case kReset:
        port::virtual_call<void>(this, 47);
        c->unknown_9de = c->unknown_9dd = 0;
        restart_steps(true);
        break;
    case kDies:
        restart_steps(false);
        fury_sound &= ~1;
        break;
    case kFallAsleep: c->unknown_8dc = 1; return 1;
    case kInterrupt: c->interrupted = 1; break;
    case kFootfall:
        if (in_fury) {
            const port::addr ground = guest::to_guest(mover.get()) + 0x2f0;
            const uint32_t sound = original::sound_of_ground(guest::ref<uint32_t>(ground + 4), guest::ref<uint32_t>(ground));
            original::play_footfall(arguments, position(), 0, *original::surface_of_fury, sound, nullptr);
        }
        break;
    case kStep:
    case kStep2:
        if (in_fury) original::play_step(arguments, position(), 0, *original::surface_of_fury, 0x84a2884, nullptr);
        break;
    case kBeams:
        if (!in_fury) return 1;
        break;
    }
    return Hero::receive_message(message, arguments);
}

// ---- damage --------------------------------------------------------------------------------------------------------------------
namespace {
// Once blood sprayed in a random direction. The direction is still made, and the numbers count.
void spray_blood(Wolverine* w) {
    for (uint32_t i = 0; i < 3; ++i) next_random();
    w->position();
}
}
uint8_t Wolverine::take_damage(Damage* damage, float* taken) {
    constexpr uint32_t kFriendly = 1, kFurious = 0x800;
    WolverineCommands* const c = controls();
    if (*original::ignores_damage || health.dead()) return 0;
    AttackInfo* const attack = const_cast<AttackInfo*>(damage->attack.get());
    float lost = 0, severe = 0;
    bool reacts = true, hurts = true, unavoidable = false, heavy = false, by_furious = false;
    uint8_t result = 0;
    auto* const fighter = static_cast<Fighter*>(original::dynamic_cast_(damage->attacker.get(), 0, original::kEntityType, original::type_of(Kind::Fighter), 0));
    if (fighter) {
        if (guest::ref<uint32_t>(guest::to_guest(fighter) + 0x514) == kFriendly) return 0;
        heavy = attack && is_heavy(attack->reaction);
        if (attack) severe = attack->severe;
        in_combat = 1;
        by_furious = fighter->flags & kFurious;
        unavoidable = attack && attack->unavoidable;
        allow(Power::Teleport, true);              // the same bit is something else for Wolverine
        c->attacker = keep(fighter);
        if (damage->kind >= 1 && damage->kind <= 3 && original::is_free(c)) {
            ++blocked_hits;
            const float all = float(x87(severe) + severe + damage->amount);
            if (fortitude() < all) unavoidable = true;
            if (unavoidable) blocked_hits = 0;
            else {
                set_used(Power::Teleport, true);
                guest::ref<uint32_t>(guest::to_guest(this) + 0x4f0) = 0;
                command(c, 0, kBlockCommand, 0x65 + heavy);
                hurts = reacts = false;
                look_at(fighter, 1);
            }
        }
        if (original::unknown_595040(c)) reacts = false;
        if (original::unknown_595720(c) && !heavy) reacts = false;
        if (!port::virtual_call<uint32_t>(this, 56, 0u, 0u)) hurts = reacts = false;
        if (in_fury) reacts = false;
        original::set_claws(c, 1, 1);
    }
    if (!StepTuning::recoils || !unknown_f6c || c->unknown_9e0) reacts = false;

    const auto lose = [&] {
        port::virtual_call<void>(this, 54, damage->amount);
        lost = damage->amount;
    };
    const auto react = [&](uint32_t how) {
        c->reaction = how;
        command(c, 0, 0, kHitCommand);
    };
    constexpr uint32_t kBlast = 6, kSteam = 8, kPierce = 9, kBeam = 0xf, kQuiet = 0x11, kFall = 0x13, kSteam2 = 0x14; // kinds of damage
    constexpr uint32_t kThrownBack = 0xfb1b824, kFromFront = 0x458ba2b, kFromLeft = 0x459d6e4, kFromRight = 0x59b2e94, kFromBehind = 0x586a774;
    bool counts = true;                            // as a hit; else only health is lost
    switch (damage->kind) {
    case kBeam: damage->amount = StepTuning::beam_of_cyclops; [[fallthrough]];
    case kSteam:
    case kSteam2: react(kThrownBack); break;
    case kQuiet:
        lose();
        counts = false;
        break;
    case kFall:
        lose();
        command(c, 0, 0, kFallCommand);
        counts = false;
        break;
    case kPierce: {
        const float seconds = damage->unknown_04;
        if (zge::absolute(seconds) < kNothing) lose();
        else {
            start_bleeding(seconds, float(x87(damage->amount) / seconds), 2);
            lost = damage->amount;
        }
        result = 1;
        counts = false;
        break;
    }
    case kBlast:
        if (reacts && damage->source->kind >= 5 && damage->source->kind <= 13) {
            const uint32_t side = original::side_of(&mover->place, &mover->axes, guest::ptr<Vector>(guest::to_guest(damage->source.get()) + 0x40), 0.342f);
            react(side == 2 ? kFromFront : side == 3 ? kFromLeft : side == 4 ? kFromRight : kFromBehind);
        }
        original::set_claws(c, 1, 0);
        break;
    default:
        if (!attack) break;
        attack->missed = original::is_out_of_reach(c, fighter);
        if (attack->missed) break;
        if (hurts) open_wound(damage);
        if (reacts) react(reaction_to(attack->reaction, damage->attacker.get(), unavoidable));
        original::set_claws(c, 1, 0);
    }
    if (counts) {
        if (hurts) {
            add_fury(by_furious ? StepTuning::fury_per_damage_by_furious : StepTuning::fury_per_damage);
            spray_blood(this);
            if (!*original::invincible) set_healable(float(x87(healable) - severe));
            lose();
            since_damage = 0;
            result = 1;
        }
        if (StepTuning::shakes_pad) port::virtual_call<void>(c, 46, float(StepTuning::pad_left), float(StepTuning::pad_right), int32_t(x87(float(StepTuning::pad_milliseconds))));
    }
    if (taken) {
        taken[0] = lost;
        taken[1] = 0;
    }
    const bool alive = port::virtual_call<x87>(this, 55, 0u) > 0;
    original::cry_of_wolverine(guest::to_guest(this) + 0x80, guest::to_guest(this) + 0x4c, alive, position(), 0, 0, 1, 0, 1);
    return result;
}

// ---- every step ------------------------------------------------------------------------------------------------------------------
void Wolverine::update_fury(float seconds) {
    x87 loss = 0;
    if (StepTuning::always_furious) add_fury(kFull);
    if (controls()->healing) loss = float(StepTuning::loss_while_healing);
    else if (in_fury) {
        const float rate = original::tuning_array<float>(original::kFuryLoss, upgrade_of(who, 4));
        loss = x87(rate) * original::tuning_array<float>(original::kFuryDifficulty, original::options()->difficulty);
    } else {
        fury_delay = float(x87(fury_delay) - seconds);
        if (fury_delay < 0) {
            fury_delay = 0;
            loss = float(StepTuning::loss);
        }
    }
    bool empty = false;
    if (!StepTuning::always_furious) {
        const x87 left = fury - loss * seconds;
        empty = left < 0;
        fury = empty ? 0 : float(left);
    }
    if (in_fury && empty) set_fury(0);
    const bool full = zge::absolute(float(x87(fury) - kFull)) < kNearlyFull;
    original::show_health(1, fury, kFull, full, 0);
}
// His health rises to `healable`, and that rises as well, but more slowly.
void Wolverine::update_healing(float seconds) {
    WolverineCommands* const c = controls();
    const x87 most = StepTuning::closes_completely ? health.maximum() : x87(healable);
    if (most < health_now) health_now = float(most);
    float severe_rate = StepTuning::severe_healing;
    if (in_fury) severe_rate = healing_rate = StepTuning::fury_healing;
    else if (c->healing) severe_rate = healing_rate = StepTuning::full_healing;
    else {
        healing_rate = original::tuning_array<float>(original::kWolverineHealing, upgrade_of(who, 3));
        if (in_combat && !original::stands_still(c)) healing_rate = float(x87(float(StepTuning::healing_in_motion)) * healing_rate);
    }
    const auto scale = [&](float factor) {
        healing_rate = float(x87(factor) * healing_rate);
        severe_rate = float(x87(factor) * severe_rate);
    };
    scale(original::tuning_array<float>(in_fury ? original::kFuryHealingDifficulty : original::kHealingDifficulty, original::options()->difficulty));
    if (original::is_dodging(c)) scale(StepTuning::healing_in_dodge);
    const x87 waited = x87(seconds) + since_damage;
    since_damage = float(waited);
    if (waited > StepTuning::healing_pause) {
        port::virtual_call<void>(this, 53, float(x87(seconds) * healing_rate));
        close_wounds(seconds);
    }
    if (healable > 0) {
        healable = float(x87(severe_rate) * seconds + healable);
        const x87 limit = health.maximum();
        if (limit < healable) healable = float(limit);
    }
}
void Wolverine::update_sounds(const Frame& frame, float seconds) {
    const port::addr me = guest::to_guest(this);
    const auto place = [&] {
        frame.next_call(0);
        return position();
    };
    static const float kFades = 0.1f;
    frame.next_call(0);
    bool talks = port::virtual_call<uint32_t>(this, 61) != 0;
    if (talks && !(guest::ref<uint8_t>(me + 0xebc) & 1)) {
        frame.next_call(0);
        const uint32_t my_model = model();
        frame.next_call(1);
        if (original::unknown_4033f0(my_model) < kFades) talks = false;
    }
    const Vector* at = place();
    frame.next_call(12);
    original::update_steps(me + 0xeac, me + 0xdfc, talks, at, 0, 0, 1, 0, 0, 0, 0, 1, 0);
    constexpr uint8_t kFuryPhase = 0x64;
    const bool roars = (in_fury || controls()->phase == kFuryPhase) && !*original::unknown_8c17f8;
    uint8_t &fury_sound = guest::ref<uint8_t>(me + 0xea8), &healing_sound = guest::ref<uint8_t>(me + 0xef0);
    fury_sound = uint8_t((fury_sound & ~1) | roars);
    const bool heals = controls()->healing && healing_rate != 0;
    healing_sound = uint8_t((healing_sound & ~1) | heals);
    at = place();
    frame.inside(4, [&] { update_wolverine_sounds(me + 0xe78, me + 0xda4, seconds, at, 0); });
    at = place();
    frame.next_call(4);
    original::update_slide_sound(me + 0x80, me + 0x4c, seconds, at, 0);
}
void Wolverine::update(float seconds) {
    const Frame frame = Frame::aligned(0x60, 32);
    obey(frame, seconds);
    look(frame, 0x20, seconds);
    move(frame, 0x10, seconds);
    update_sounds(frame, seconds);
    frame.next_call(1);
    port::virtual_call<void>(this, 88, seconds);
    frame.inside(1, [&] { update_fury(seconds); });
    frame.inside(1, [&] { update_healing(seconds); });
    frame.inside(1, [&] { bleed(seconds); });
    frame.inside(1, [&] { look_for_enemies(seconds); });
    if (*original::sets_health_to_50) {            // a switch for testing
        *original::sets_health_to_50 = 0;
        healable = 50;
        set_health(50);
        add_fury(kFull);
    }
    since_hit = float(x87(seconds) + since_hit);
    update_mood(0);
}
} // namespace xmn::heroes
