// Nightcrawler on the ground: walking, falling, his blows, sitting on somebody's shoulders, and the objects that he uses.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/targets.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kMainLayer = 0xcc2d324;
const float kNothing = 9.99999975e-06f;
const Tuning<float> kReach{0x8c7a74};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
// Something that he can use, like a lever.
struct Usable {
    uint32_t button_of(uint32_t what) { return port::virtual_call<uint32_t>(this, 1, what); }
    uint32_t kind() { return port::virtual_call<uint32_t>(this, 2); }
    void stop() { port::virtual_call<void>(this, 3); }
    void finish() { port::virtual_call<void>(this, 4); }
    uint32_t animation(uint32_t who) { return port::virtual_call<uint32_t>(this, 5, who); }
    bool read_place(Vector* to) { return port::virtual_call<bool>(this, 6, to); }
    bool read_turn(Quaternion* to) { return port::virtual_call<bool>(this, 7, to); }
};
}

// ---- parts -----------------------------------------------------------------------------------------------------------------------------
void NightcrawlerCommands::play(uint32_t number, float blend, uint32_t mode, bool with_way) {
    const uint32_t way = with_way ? at(hero.get(), 0xcd0) : 0;
    port::virtual_call<void>(hero.get(), 27, numbered_animation(number), blend, mode, with_way ? kUnknown4cbb80 : 0u, way, kMainLayer, 0u);
}
void NightcrawlerCommands::play_walk(uint32_t kind, float blend, uint32_t mode) { port::virtual_call<void>(hero.get(), 28, kind, blend, mode, 0u, 0u, kMainLayer, 0u); }
uint32_t NightcrawlerCommands::begins_other_teleport() {
    const StackObject<Vector> direction;
    return aims_teleport(direction.get()) && teleport(direction.get(), ToEdge, 0);
}
// Whom his blow is meant for: the one that he has chosen, when it is near enough, or the nearest.
uint32_t NightcrawlerCommands::looks_for_blow(BlowQuery* q, const Vector* direction) {
    make_blow_query(q);
    q->hero = keep<Hero>(hero.get());
    q->one = 1;
    q->what = hero->combo->unknown_08_of_step();
    look_for_targets(hero.get(), direction, guest::to_guest(q), kReach);
    return port::virtual_call<uint32_t>(hero.get(), 51);
}
uint32_t NightcrawlerCommands::stands_or_goes_on() {
    if (!animation_finished(hero->model())) return 0;
    falls_or_stands();
    return 1;
}

// ---- all of it -----------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::move(float seconds) {
    constexpr uint8_t kFalls = 0xb;
    call_scream(std::bit_cast<uint32_t>(seconds));
    switch (action) {
    case kFalls: return fall();
    case Vaults:
        if (!reacts_to_hit()) return 0;
        switch (phase) {
        case 0: case 1: return fight_on_ground();
        case 2: return sit_on_shoulder();
        case 3: return end_fight();
        default: return 1;
        }
    case IsHit: return be_hit();
    case Unknown12: return use_object(seconds);
    default: return walk(seconds);
    }
}
uint32_t NightcrawlerCommands::fall() {
    static const float kSlow = 0.100000001f;
    constexpr uint8_t kLands = 0x32;
    Mover* const m = hero->mover.get();
    if (phase > 1) return 1;
    if (!phase) {
        play(0x69, 0.1f, 1);
        set_mover_state(hero.get(), 6);
        hero->start_tail();
        advance(2);
    }
    if (!reacts_to_hit() || !begins_teleport_blow_on_ground() || !begins_ground_blow() || begins_other_teleport() || !reset_view()) return 0;
    if (at(m, 0x298) || at(m, 0x28c)) {
        change(0, Moving, 0, kLands);
        return 0;
    }
    if (!is_landing(guest::ptr<uint8_t>(guest::to_guest(m) + 0x280)) || unknown_4eb3a0(hero.get(), 1.70000005f)) {
        change(0, 2);
        return 0;
    }
    if ((!at(m, 0x2a0) && !at(m, 0x294)) || !(at<float>(m, 0x440) < kSlow)) return 1;
    climbing_flags |= 1;
    change(1, 0, kLands);
    return 0;
}

// ---- blows -------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::fight_on_ground() {
    constexpr int32_t kLastStep = 2;
    Mover* const m = hero->mover.get();
    MeleeCombo& combo = *hero->combo;
    TargetChoice& near = *hero->unknown_f7c;
    const auto turn_to = [&](uint32_t target) { unknown_4cc010(m, target, 1); };
    const auto finds = [&](uint32_t target) { return target ? near.slot<uint32_t>(18, target) ? target : 0u : near.slot<uint32_t>(17, 0u); };
    if (parts[0] > 3) return 1;
    const StackObject<BlowQuery> query;            // the choice of targets still asks it later
    if (!parts[0]) {
        hero->stop_tail();
        combo.begin(phase ? MeleeCombo::Kick : MeleeCombo::Punch);
        if (const uint32_t target = finds(looks_for_blow(query.get(), nullptr))) turn_to(target);
        set_mover_state(hero.get(), 7);
        advance(3);
        return 1;
    }
    // First the stick has to go back to the middle, then he can move out of the blow.
    if (parts[0] == 1 && stick_is_still()) advance(3);
    if (parts[0] == 2 && !stick_is_still()) advance(3);

    const StackObject<Vector> direction;
    const port::Temporary<MeleeCombo::Series> series;
    const port::Temporary<uint32_t> locked;
    Vector* const d = direction.get();
    const auto* const wanted = reinterpret_cast<const uint32_t*>(d);
    const uint32_t punches = wants_punch(d);
    if (combo.step == kLastStep) *locked = locks_and_punches(d);
    if (punches || *locked) combo.want(MeleeCombo::Punch, wanted, *locked);
    const uint32_t kicks = wants_kick(d);
    if (combo.step == kLastStep) *locked = locks_and_kicks(d);
    if (kicks || *locked) combo.want(MeleeCombo::Kick, wanted, *locked);
    if (!reacts_to_hit()) return 0;
    if (combo.can_go_on(&*series, reinterpret_cast<uint32_t*>(d), &*locked)) {
        combo.go_on(&*series, reinterpret_cast<uint32_t*>(d), nullptr);
        const uint32_t target = looks_for_blow(query.get(), d);
        if (*locked && target) {
            if (*series == MeleeCombo::Punch && teleport_beyond(d, Shoulder, 1.39999998f)) return 0;
            if (*series == MeleeCombo::Kick && teleport_beyond(d, Middle, 0.899999976f)) return 0;
        }
        if (target) turn_to(target);
        else face_direction(hero.get(), d, 0);
        change(3, 1);
        return 1;
    }
    if (parts[0] == 3 && wants_to_hit(d) && teleport_beyond(d, Unknown6, 0)) return 0;
    if (!begins_teleport() || (wants_relocation(d) && teleport(d, Behind, 0))) return 0;
    if (stands_or_goes_on()) return 1;
    if (const uint32_t target = finds(port::virtual_call<uint32_t>(hero.get(), 51))) turn_to(target);
    return 1;
}
uint32_t NightcrawlerCommands::end_fight() {
    if (parts[0] > 1) return 1;
    if (!parts[0]) {
        hero->stop_tail();
        set_mover_state(hero.get(), 6);
        play(0x6a, 0.1f, 0);
        advance(3);
    }
    stands_or_goes_on();
    return 1;
}
uint32_t NightcrawlerCommands::sit_on_shoulder() {
    static const float kHalf = 0.5f;
    if (parts[0] > 1) return 1;
    if (parts[0]) {
        // Down again: between both hands or feet, a step back.
        const StackMatrix one, other;
        port::virtual_call<void>(hero.get(), 39, one.get());
        port::virtual_call<void>(hero.get(), 42, other.get());
        Mover& m = *hero->mover;
        const Vector &a = other.get()->row[3], &b = one.get()->row[3], &ahead = m.axes.row[2];
        const auto middle = [&](float Vector::* k) { m.place.*k = float(x87(float(x87(float(x87(a.*k) + b.*k)) * kHalf)) - ahead.*k); };
        middle(&Vector::x);
        middle(&Vector::y);
        middle(&Vector::z);
        put_hero(hero.get(), &m.place);
        change(0, Attacking, IsHitInFight);
        return 0;
    }
    if (parts[1] > 1) return 1;
    const auto target = [&] { return attacks().slot<uint8_t*>(19); };
    if (!parts[1]) {
        if (!target()) {
            falls_or_stands();
            return 0;
        }
        share_bodies(hero.get(), at<Ptr<Entity>>(target(), 0xc).get(), 0);
        set_mover_state(hero.get(), 0x1f);
        play(0x59, 0.1f, 1);
        hero->set_used(Power::SentinelShoulder, 1);
        advance(4);
    }
    auto* const t = target();
    if (was_hit()) {
        change(3, 1);
        return 0;
    }
    if (is_just_pressed(Vault)) {
        change(0, Attacking, 1);
        return 0;
    }
    if (!begins_teleport_blow_on_ground() || !begins_teleport()) return 0;
    if (!t) {
        falls_or_stands();
        return 0;
    }
    const Matrix* const frame = frame_of_grab(reinterpret_cast<GrabTarget*>(t));
    port::virtual_call<void>(hero.get(), 23, &frame->row[3]);
    port::virtual_call<void>(hero.get(), 25, frame);
    return 1;
}

// ---- being hit -----------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::be_hit() {
    Mover* const m = hero->mover.get();
    if (parts[0] > 1) return 1;
    if (parts[0]) {
        if (!animation_finished(hero->model())) return reacts_to_hit() != 0;
        hero->rise_again();
        if (begins_climbing()) falls_or_stands();
        return 1;
    }
    hero->stop_tail();
    const uint32_t name = at(m, 0x338);
    if (phase != 1 && !name) change(2, 1);
    if (phase != 1) {
        const Vector& from = at<Vector>(m, 0x320);
        if (!(zge::absolute(from.x) < kNothing) || !(zge::absolute(from.z) < kNothing)) {
            const StackObject<Vector> direction;
            put(direction.get(), {-from.x, 0, -from.z, 0});
            original::face(m, direction.get());
        } else if (at(m, 0x334)) unknown_4cc010(m, at(m, 0x334), 1);
    }
    hero->take_health(at<float>(m, 0x330));
    set_mover_state(hero.get(), 7);
    if (const uint32_t animation = name ? find_animation_by_hash(name) : 0) port::virtual_call<void>(hero.get(), 27, animation, 0.1f, 0u, kUnknown4cbb80, at(hero.get(), 0xcd0), kMainLayer, 0u);
    else play(phase == 1 ? 0x4e : 0x6b, 0.1f, 0, true);
    port::virtual_call<void>(hero.get(), 47);
    advance(3);
    return 1;
}

// ---- objects ---------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::use_object(float seconds) {
    constexpr uint32_t kWhat = 2, kIsHeld = 1;
    constexpr uint8_t kLoops = 4;
    const auto leaves = [&] {
        if (begins_climbing()) falls_or_stands();
        return 1u;
    };
    if (!near_target) return leaves();
    Usable& object = *guest::ptr<Usable>(near_target);
    const auto goes_back = [&] {
        put_hero(hero.get(), &place_before);
        turn_hero_to(hero.get(), &turn_before);
        forget_turn(*hero->mover);
    };
    if (phase && phase != kLoops) {
        bool interrupted = true;
        if (reacts_to_hit()) {
            if (animation_finished(hero->model())) {
                object.finish();
                const port::Temporary<Voice> voice;
                make_voice(&*voice, 0);
                load_voice(&*voice, 0x53a0c, 0, 1);
                set_voice(guest::to_guest(hero.get()) + 0x50, &*voice);
                set_voice(guest::to_guest(hero.get()) + 0x58, &*voice);
                leaves();
                forget_voice(&*voice);
                return 1;
            }
            if (is_just_pressed(Vault)) change(0, Attacking, 1);
            else interrupted = (object.button_of(kWhat) != kIsHeld && !begins_teleport_blow_on_ground()) || (object.button_of(kWhat) != kIsHeld && !begins_ground_blow()) || begins_other_teleport();
        }
        reset_view();
        if (!interrupted) return 1;
        object.stop();
        return 0;
    }
    if (!phase) {
        Mover* const m = hero->mover.get();
        hero->stop_tail();
        set_mover_state(hero.get(), 0x1f);
        unknown_4e4f60(hero.get(), 0);
        set_velocity(m, &*origin);
        at<float>(m, 0x440) = 0;
        read_position(hero.get(), &place_before);
        port::virtual_call<void>(hero.get(), 15, &turn_before);
        const StackObject<Vector> place;
        if (object.read_place(place.get())) put_hero(hero.get(), place.get());
        const StackObject<Quaternion> turn;
        if (object.read_turn(turn.get())) {
            turn_hero_to(hero.get(), turn.get());
            forget_turn(*hero->mover);
        }
        const uint32_t name = object.animation(kWhat);
        uint32_t animation = name ? find_animation_by_hash(name) : 0;
        struct Way { uint32_t phase, animation, mode; };
        const uint32_t kind = object.kind();
        const Way way = kind == 1 ? Way{2, 0x6c, 0} : kind == 2 ? Way{3, 0x6d, 0} : kind == 3 ? Way{kLoops, 0x59, 1} : Way{1, 0x6d, 0};
        if (!animation) animation = guest::to_guest(numbered_animation(way.animation));
        change(2, way.phase);
        port::virtual_call<void>(hero.get(), 27, animation, 0.1f, way.mode, 0u, 0u, kMainLayer, 0u);
    }
    const float most = float(hero->health.maximum());
    if (!(zge::absolute(float(hero->health.current() - most)) < kNothing)) hero->heal(seconds);
    if (!reacts_to_hit()) {
        object.stop();
        goes_back();
        return 0;
    }
    const uint32_t* const buttons = &pads()[pad].device;
    if (!(since[1] > 0) || !(buttons[1] & buttons[2])) return 1;
    object.finish();
    goes_back();
    return leaves();
}

// ---- walking -----------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::ends_walk() {
    if (is_just_pressed(Vault)) {
        change(0, Attacking, 1);
        return 0;
    }
    return begins_vault() && begins_teleport_blow_on_ground() && begins_ground_blow() && !begins_other_teleport() && reset_view();
}
uint32_t NightcrawlerCommands::walk(float seconds) {
    static const float kLong = 0.400000006f, kAlmost = 0.0500000007f;
    constexpr uint8_t kStands = 0, kSlow = 1, kFaster = 2, kRuns = 3, kRunsToo = 4, kWaits = 6, kShadow = 0x14, kStops = 0x32, kStopped = 0x33;
    Mover* const m = hero->mover.get();
    hero->start_tail();
    if (!reacts_to_hit()) return 0;
    if (unknown_4eb3a0(hero.get(), 1.70000005f)) {
        change(0, 2);
        return 0;
    }
    if (!(climbing_flags & 1) && !at(m, 0x298) && !at(m, 0x28c) && at<float>(m, 0x520) > kLong && is_landing(guest::ptr<uint8_t>(guest::to_guest(m) + 0x280))) return another_walk(0xb);
    Vector &stick = at<Vector>(m, 0x20), &wanted = at<Vector>(m, 0x30);
    put(&stick, {move_stick[0], 0, -move_stick[1], 0});
    {
        const StackMatrix axes;
        axes_of_stick(hero.get(), axes.get());
        const Matrix& a = *axes.get();
        const auto turned = [&](float Vector::* k) { wanted.*k = float(x87(a.row[2].*k) * stick.z + x87(a.row[1].*k) * stick.y + x87(a.row[0].*k) * stick.x); };
        turned(&Vector::x);
        turned(&Vector::y);
        turned(&Vector::z);
    }
    const auto begins = [&](uint32_t state) {
        set_mover_state(hero.get(), state);
        change(2, 1);
        return 0u;
    };
    const auto waits = [&] {                       // until the animation is almost over
        climbing = {};
        change(2, kStopped);
        return 0u;
    };
    const auto wants_shadow = [&] {
        if (!begins_shadow()) return false;
        change(1, kShadow);
        return true;
    };
    const auto stands_up = [&](uint32_t then) -> uint32_t {
        if (then == kStands && wants_shadow()) return 0;
        return ends_within(hero->model(), kAlmost) ? another_walk(then) : ends_walk();
    };
    switch (action) {
    case kShadow: since_teleport = 0; [[fallthrough]];
    case kStands:
        if (!phase) {
            if (action == kShadow) {
                hero->enter_shadow();
                hero->delay_healing();
                hero->set_used(Power::Heal, 1);
                change(2, 1);
                return 0;
            }
            play_walk(5, 0.1f, 1);
            set_animation_speed(hero->model(), 1);
            climbing = {};
            return begins(2);
        }
        if (phase == 1) {
            if (action == kShadow && hero->shadow_flags & Nightcrawler::Unknown10) {
                change(1, 0, 1);
                return 0;
            }
            if (const uint32_t kind = climbing_animation(); kind != action) return another_walk(kind);
            return wants_shadow() ? 0 : ends_walk();
        }
        if (phase == kStops) {
            if (!stick_is_still()) {
                change(1, kRuns, kStops);
                return 0;
            }
            play_walk(2, 0, 0);
            waits();
            set_mover_state(hero.get(), 2);
            return 0;
        }
        if (phase == kStopped) {
            if (const uint32_t kind = climbing_animation()) return another_walk(kind);
            return stands_up(kStands);
        }
        break;
    case kWaits:
        if (!phase) {
            play(0x66, 0.1f, 0, true);
            set_mover_state(hero.get(), 7);
            climbing = {};
            advance(2);
            return 0;
        }
        if (phase == 1) {
            if (const uint32_t kind = climbing_animation(); kind != kWaits) return another_walk(kind);
            return stands_up(kStands);
        }
        break;
    case kSlow: case kFaster: case kRuns: case kRunsToo:
        if (!phase) {
            if (action == kSlow) play_walk(4, 0.1f, 1);
            else if (action == kRuns) play_walk(3, 0.1f, 1);
            else play(0x67, 0.1f, 1);
            return begins(0);
        }
        if (phase == 1) {
            climb(seconds);
            if (const uint32_t kind = climbing_animation(); kind != action) change(1, kind);
        } else if (action >= kRuns && phase == kStops) {
            play(0x68, 0, 0);
            set_mover_state(hero.get(), 0);
            return waits();
        } else if (action >= kRuns && phase == kStopped) {
            if (const uint32_t kind = climbing_animation(); kind != action) return another_walk(kind);
            return stands_up(kRuns);
        }
        break;
    default: break;
    }
    return ends_walk();
}
} // namespace xmn::heroes
