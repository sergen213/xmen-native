// Wolverine's fury finisher: he leaps at one enemy, holds him on his claws, stabs him with one hand after the other as long as the player asks
// for it, and throws him off. Some enemies he finishes at once. No mission of ours enters it.
#include "heroes/character_effects.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/wolverine.h"
#include "world/movement.h"
#include "world/pads.h"
#include "zge/entity.h"
#include "zge/model.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
// Of the mover: the enemy of the finisher, that he is gone, what the flight has run into, that it has touched the ground, that it may not go on.
constexpr uint32_t kQuarry = 0x130, kQuarryGone = 0x134, kRunInto = 0x288, kTouchedDown = 0x28c, kStopped = 0x2a0, kMoverStopsHim = 0x150;
constexpr uint32_t kClawsAreIn = 0xf60;            // of the hero: an event of the stabbing animation
constexpr uint32_t kHeld = 0x554, kKeptAlive = 0x400, kCannotBeHeld = 0x80000; // of the enemy
const float kBlend = 0.150000006f, kAlmost = 0.0500000007f;
constexpr Tuning<float> kFuryOfStab{0x8c5810}, kPounceDistance{0x8c5840}, kStandBeforeStab{0x8c5828}, kShrinking{0x8c5858}, kPulling{0x8c5870},
    kKnockSpeed{0x8c64a0}, kKnockValue{0x8c64b8}, kNearest{0x8c8cd4}, kFarthest{0x8c8cec}, kDamageOfStab{0x8c8d1c}, kDamageAtEnd{0x8c8d04},
    kDamageAtOnce{0x8c8d34}, kWaitForWish{0x8c8d94}, kLeft{0x8c69b0}, kRight{0x8c69c8}, kShakeTime{0x8c69e0}, kStabLeft{0x8c695c},
    kStabRight{0x8c6974}, kStabTime{0x8c698c};
constexpr Tuning<uint32_t> kMostStabs{0x8c8dac};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void switch_reactions(Hero* h, uint32_t on) { port::virtual_call<void>(h, 57, on); }
// Whether the enemy does what the name says.
uint32_t reacts(Fighter* f, uint32_t name) { return port::virtual_call<uint32_t>(f, 80, name); }
}

// The enemy hangs in front of him; how far in front shrinks. Behind him or through a wall he is not pulled.
void WolverineCommands::place_quarry(float seconds) {
    static const float kNoLength = 0, kOne = 1;
    Fighter* const quarry = at<Ptr<Fighter>>(mover.get(), kQuarry).get();
    if (!victim_stays) {
        const StackObject<Vector> from;             // the original leaves it as it was on its stack when the enemy has no place
        if (const Vector* const p = port::virtual_call<const Vector*>(quarry, 13)) *from = {p->x, p->y, p->z, from->w};
        const Vector &here = mover->place, &ahead = mover->axes.row[2];
        const Vector to{float(x87(here.x) - from->x), float(x87(here.y) - from->y), float(x87(here.z) - from->z), 0};
        const float distance = victim_distance;
        const float x = float(x87(distance) * ahead.x + here.x);
        const float y = float(x87(float(x87(distance) * ahead.y)) + here.y);
        const float z = float(x87(float(x87(distance) * ahead.z)) + here.z);
        const x87 whole_z = x87(z) - from->z;
        const StackObject<Vector> way;
        *way = {float(x87(x) - from->x), float(x87(y) - from->y), float(whole_z), 0};
        const x87 length = zge::square_root(whole_z * way->z + x87(way->y) * way->y + x87(way->x) * way->x);
        if (length == x87(kNoLength)) {
            const StackObject<Vector> ones;
            *ones = {1, 1, 1, 1};
            normalize(way.get(), ones.get());
        } else {
            const x87 part = x87(kOne) / length;
            way->x = float(x87(way->x) * part);
            way->y = float(x87(way->y) * part);
            way->z = float(x87(way->z) * part);
        }
        const x87 step = x87(float(kPulling)) * seconds;
        const StackObject<Vector> place;
        const float step_y = float(x87(way->y) * step), step_z = float(x87(way->z) * step);
        place->x = float(x87(way->x) * step + from->x);
        place->y = float(x87(step_y) + from->y);
        place->z = float(x87(step_z) + from->z);
        const Vector left{float(x87(x) - place->x), float(x87(y) - place->y), float(x87(z) - place->z), 0};
        const StackMatrix axes;
        port::virtual_call<void>(quarry, 14, axes.get());
        const Vector& theirs = axes.get()->row[2];
        const x87 goes_on = x87(left.z) * way->z + x87(left.y) * way->y + x87(left.x) * way->x;
        if (goes_on < x87(kNoLength) || x87(theirs.z) * to.z + x87(theirs.y) * to.y + x87(theirs.x) * to.x < x87(kNoLength)) {
            victim_stays = 1;
        } else {
            quarry->teleport(place.get());
            port::virtual_call<void>(quarry, 2, place.get());
        }
    }
    if (victim_stays) {
        quarry->teleport(&mover->place);
        port::virtual_call<void>(quarry, 2, &mover->place);
    }
    // He faces Wolverine.
    const StackMatrix axes;
    port::virtual_call<void>(hero.get(), 14, axes.get());
    for (Vector* const v : {&axes.get()->row[2], &axes.get()->row[0]}) {
        v->x = -v->x;
        v->y = -v->y;
        v->z = -v->z;
    }
    port::virtual_call<void>(quarry, 3, axes.get());
    const x87 left = x87(victim_distance) - x87(float(kShrinking)) * seconds;
    victim_distance = float(left);
    if (left < x87(kNoLength)) victim_distance = 0;
}

uint32_t WolverineCommands::finisher(float seconds) {
    static const float kNear = 0.100000001f, kLong = 1, kStickAtRest = 0.200000003f, kBackwards = -0.5f;
    constexpr uint32_t kThrown = 1, kKnocked = 0x17b87b0, kSentinel = 0x2f751f8, kOtherSentinel = 0x7e1f2bd, kPoints = 500;
    const auto pressed = [&](uint32_t button) { return xmn::world::is_held(mask_of(button), pad) && xmn::world::has_changed(mask_of(button), pad); };
    const bool quick = pressed(QuickBlow), heavy = pressed(HeavyBlow), jump = pressed(Jump);
    const auto quarry = [&] { return at<Ptr<Fighter>>(mover.get(), kQuarry).get(); };
    const auto set_quarry = [&](Fighter* f) { at<Ptr<Fighter>>(mover.get(), kQuarry) = {guest::to_guest(f)}; };
    const auto gone = [&] { return at(mover.get(), kQuarryGone); };
    const auto misses = [&](uint32_t result) {
        change(1, Misses);
        return result;
    };
    const auto fail = [&]() -> uint32_t {          // the enemy does not play along
        set_mover_state(hero.get(), 5);
        change(0, Falling);
        return 1;
    };
    const auto ask_for_more = [&] {
        if (quick || heavy) add_wish(Quick, 1);
    };
    const auto stop_blow = [&] {
        uint32_t* const state = hero->blow_state.get();
        state[4] = 0;
        guest::ptr<Hero>(state[5])->forget_limbs();
    };
    const auto ends = [&](float within) { return ends_within(hero->model(), within); };
    const auto hold = [&] {                        // what both ways to seize him begin with
        stop_stick();
        set_mover_state(hero.get(), 3);
        at(quarry(), kHeld) = 0;
        reinterpret_cast<zge::Entity*>(quarry())->add_component(&listener);
        watched = {guest::to_guest(static_cast<Entity*>(quarry()))};
        stop();
        hero->blow_state.get()[4] = 1;
    };
    const auto pull_in = [&] {
        victim_distance = kPounceDistance;
        victim_stays = 0;
        place_quarry(seconds);
    };
    const auto let_go = [&](Fighter* f) {
        release_body_of(hero.get(), f);
        clear_ignored_bodies(hero.get());
    };
    const auto forget = [&] {
        reinterpret_cast<zge::Entity*>(quarry())->remove_component(&listener);
        watched = {};
        set_quarry(nullptr);
    };
    const auto kill = [&](Fighter* f, uint32_t reaction, float amount) {
        const bool was_kept = at(f, 0x504) & kKeptAlive;
        at(f, 0x504) |= kKeptAlive;
        hurt(f, reaction, 0, amount);
        if (was_kept) at(f, 0x504) |= kKeptAlive;
        else at(f, 0x504) &= ~kKeptAlive;
    };
    const auto back_on_the_ground = [&]() -> uint32_t {
        set_mover_state(hero.get(), 2);
        change(0, Moving);
        return 0;
    };

    switch (action) {
    case SeeksVictim: {
        if (phase == 0xf) {
            change(2, 1);
            set_mover_state(hero.get(), 0x18);
            return 0;
        }
        if (phase > 1) return 1;
        if (!phase) {
            at(mover.get(), kQuarryGone) = 0;
            const port::Temporary<float> distance;
            Fighter* const found = as<Fighter>(find_enemy(&mover->place, &mover->axes.row[2], 5, 30, 0, 1, guest::to_guest(&*distance), hero.get()));
            set_quarry(found && x87(*distance) < x87(float(kFarthest)) && x87(*distance) > x87(float(kNearest)) ? found : nullptr);
            stabs = 0;
            stabs_other_hand = 1;
            switch_reactions(hero.get(), 0);
            wish_count = 0;
            stop_blow();
            play(find_animation_by_hash(0x40fd222), kBlend, 0);
            change(2, 0xf);
            return 1;
        }
        Fighter* const ahead = as<Fighter>(find_enemy(&mover->place, &mover->axes.row[2], 5, 30, 0, 1, 0, hero.get()));
        if (quarry()) set_quarry(ahead);
        if (const uint32_t met = at(mover.get(), kRunInto)) {
            set_quarry(as<Fighter>(guest::ptr<Entity>(met)));
            Fighter* const f = quarry();
            if (!f) return misses(1);
            if (at(f, 0x544) == kThrown || at(f, 0x50c) & kCannotBeHeld) {
                struct Knock { Vector way; float value, unused[3]; };
                const StackObject<Knock> knock;
                const float speed = kKnockSpeed;
                const Vector& v = mover->axes.row[2];
                knock->way = {float(x87(speed) * v.x), float(x87(speed) * v.y), float(x87(speed) * v.z), 0};
                knock->value = kKnockValue;
                port::virtual_call<void>(f, 8, kKnocked, knock.get());
                return fail();
            }
            if (port::virtual_call<uint32_t>(&f->health, 5)) return misses(1);
            const uint32_t kind = port::virtual_call<uint32_t>(f, 10);
            const bool at_once = kind == kSentinel || kind == kOtherSentinel;
            if (!at_once) award_points(kScore, nullptr, kPoints, 0, 0, 0, 1); // the name and the rest are not read
            let_through(f, hero.get());
            set_mover_state(hero.get(), 2);
            change(1, at_once ? KillsAtOnce : Pounces);
            return 0;
        }
        if (mover->at_wall || (at(mover.get(), kTouchedDown) && since[1] > kNear)) return misses(1);
        if (at(mover.get(), kStopped) || at<uint8_t>(hero->mover.get(), kMoverStopsHim)) return misses(0);
        if (!(since[1] > kLong)) return 1;
        change(0, Falling);
        return 0;
    }
    case Pounces:
        if (!phase) {
            hold();
            start(0x40fdb24, kBlend, 0);
            pull_in();
            if (!reacts(quarry(), 0xa27c9a4)) return fail();
            port::virtual_call<void>(this, 46, float(kLeft), float(kRight), uint32_t(zge::whole_towards_zero(x87(float(kShakeTime)))));
            change(2, 1);
            return 0;
        }
        if (phase != 1) return 1;
        if (!gone()) {
            place_quarry(seconds);
            ask_for_more();
        }
        if (!ends(kAlmost)) return 1;
        change(1, gone() ? Misses : Stabs);
        return 0;
    case Stabs:
        switch (phase) {
        case 0:
            at<float>(overlay->get(), 0x3c) = 5;
            start(0x41625f5, kBlend, 1);
            interrupted = 0;
            change(2, 1);
            return 0;
        case 1: {
            if (gone()) break;
            if (since[1] >= float(kStandBeforeStab)) switch_reactions(hero.get(), 1);
            ask_for_more();
            victim_stays = 1;
            place_quarry(seconds);
            stop();
            const float* const stick = hero->commands.get()->move_stick;
            float x = stick[0], y = 0, z = -stick[1];
            if (zge::square_root(x87(z) * z + x87(x) * x) > x87(kStickAtRest)) {
                const StackMatrix view;
                xmn::world::copy_stick_axes(reinterpret_cast<xmn::world::MovingHero*>(hero.get()), reinterpret_cast<xmn::world::Matrix*>(view.get()));
                const Vector &across = view.get()->row[0], &up = view.get()->row[1], &ahead = view.get()->row[2];
                static const float kNone = 0;
                const float old_x = x;
                x = float(x87(across.x) * old_x + x87(ahead.x) * z + x87(up.x) * kNone);
                y = float(x87(ahead.y) * z + x87(across.y) * old_x + x87(up.y) * kNone);
                z = float(x87(ahead.z) * z + x87(across.z) * old_x + x87(up.z) * kNone);
            } else {
                x = z = 0;
            }
            take_wish(&wish);
            const Vector& facing = mover->axes.row[2];
            if (jump || x87(y) * facing.y + x87(z) * facing.z + x87(x) * facing.x < x87(kBackwards)) break;
            if (wish.kind == None) {
                if (!stabs && !(since[2] > float(kWaitForWish))) return 1;
                break;
            }
            at<uint8_t>(hero.get(), kClawsAreIn) = 0;
            const bool other = stabs_other_hand;
            change(2, 2);
            play(find_animation_by_hash(other ? 0x1791494 : 0x417f544), kBlend, 0);
            if (!reacts(quarry(), other ? 0x5a9d554 : 0x85cf954)) return fail();
            stabs_other_hand = !other;
            ++stabs;
            hero->add_fury(kFuryOfStab);
            at(quarry(), kHeld) = 0;
            return 1;
        }
        case 2: {
            if (gone()) break;
            place_quarry(seconds);
            stop();
            forget_unknown_90(hero.get());
            if (since[1] >= float(kStandBeforeStab)) switch_reactions(hero.get(), 1);
            ask_for_more();
            if (at<uint8_t>(hero.get(), kClawsAreIn)) {
                at<uint8_t>(hero.get(), kClawsAreIn) = 0;
                port::virtual_call<void>(this, 46, float(kStabLeft), float(kStabRight), uint32_t(zge::whole_towards_zero(x87(float(kStabTime)))));
                Fighter* const f = quarry();
                show_at(0x8febed5, f->model());
                const uint32_t hand = stabs_other_hand ? 0x4c62a3c : 0x4c62a42;
                const uint32_t skeleton = original::skeleton(hero->model());
                const StackMatrix at_hand;
                zge::point_of_bone(guest::ptr<const zge::ModelInstance>(skeleton), guest::ptr<const zge::ModelPart>(original::find_bone(skeleton, hand)),
                    guest::ptr<const zge::Vector>(original::kOrigin), reinterpret_cast<zge::Vector*>(&at_hand.get()->row[0]), 0);
                const StackObject<Vector> down;
                *down = {0, -1, 0, down->w};
                show_hit(1, 0, quarry(), 0, &at_hand.get()->row[0], down.get(), 0);
                CharacterEffects* const effects = effects_of(hero.get());
                const StackObject<SoundRequest> sound;
                sound->sounds = effects->find_sounds(0x8e47628);
                sound->place = {guest::to_guest(&at_hand.get()->row[0])};
                sound->velocity = {guest::to_guest(&mover->velocity)};
                sound->normal = {guest::to_guest(down.get())};
                sound->surface = port::virtual_call<uint32_t>(quarry(), 5);
                sound->model = hero->model();
                sound->other_model = quarry()->model();
                effects->play(sound.get(), true);
            }
            if (!(wish_count && interrupted) && !ends(0)) return 1;
            if (stabs < kMostStabs) {
                change(2, 0);
                return 0;
            }
            break;
        }
        default: return 1;
        }
        change(1, FinishesOff);
        return 0;
    case Misses:
        if (!phase) {
            at(hero->mover.get(), kQuarry) = 0;
            stop();
            forget_unknown_90(hero.get());
            start(0xfe7a64, kBlend, 0);
            is_asleep = 0;
            change(2, 1);
            return 0;
        }
        if (phase != 1) return 1;
        if (wakes(1)) return 0;
        return ends(kAlmost) ? back_on_the_ground() : 1;
    case FinishesOff:
        if (!phase) {
            hero->blow_state.get()[4] = 1;
            stop();
            forget_unknown_90(hero.get());
            start(0x1544562, kBlend, 0);
            is_asleep = 0;
            change(2, 1);
            return 0;
        }
        if (phase != 1) return 1;
        if (!wakes(0) && !ends(kAlmost)) return 1;
        if (!gone()) {
            Fighter* const f = quarry();
            const float damage = float(x87(stabs) * float(kDamageOfStab) + float(kDamageAtEnd));
            kill(f, 0x85cf954, float(hero->value_of_upgrade(1) * damage));
            if (!reacts(quarry(), 0x4ba9a0)) return fail();
            let_go(f);
            forget();
        }
        switch_reactions(hero.get(), 1);
        return back_on_the_ground();
    case KillsAtOnce:
        if (!phase) {
            hold();
            start(0x717d419, kBlend, 0);
            pull_in();
            if (!reacts(quarry(), 0xf5887ee)) return fail();
            interrupted = 0;
            is_asleep = 0;
            port::virtual_call<void>(this, 46, float(kLeft), float(kRight), uint32_t(zge::whole_towards_zero(x87(float(kShakeTime)))));
            change(2, 10);
            return 0;
        }
        if (phase != 10) return 1;
        if (!gone() && !interrupted) place_quarry(seconds);
        if (!wakes(0) && !ends(kAlmost)) return 1;
        {
            Fighter* const f = quarry();
            let_go(f);
            const float damage = kDamageAtOnce;
            kill(f, 0x554a275, float(hero->value_of_upgrade(1) * damage));
        }
        forget();
        set_mover_state(hero.get(), 2);
        change(0, Moving, 1);
        return 0;
    default: return 1;
    }
}
} // namespace xmn::heroes
