// Nightcrawler on walls, edges and poles: running along a wall, hanging, sitting in corners, swinging and climbing.
#include "heroes/hero_parts.h"
#include "world/movement.h"
#include "heroes/original.h"
#include "heroes/targets.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
constexpr uint32_t kMainLayer = 0xcc2d324, kToOnePlace = 0x32;
const float kNothing = 9.99999975e-06f, kLessThanNothing = -9.99999975e-06f, kSteep = 0.342020154f, kFull = 1;
const float kPerDegree = 182.044449f;              // angles of the engine
constexpr Tuning<float> kWallRunAngle{0x8c7af8}, kEdgeSpeed{0x8c73c0}, kSwingSpeed{0x8c7a2c}, kPoleSpeed{0x8c7288}, kPoleAim{0x8c79fc}, kPoleTurn{0x8c79e4};
constexpr Global<Ptr<uint8_t>> kView{0x8bdd48};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
x87 dot(const Vector& a, const Vector& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
bool is_same(const Vector& a, const Vector& b) {
    return zge::absolute(float(x87(a.x) - b.x)) < kNothing && zge::absolute(float(x87(a.y) - b.y)) < kNothing && zge::absolute(float(x87(a.z) - b.z)) < kNothing;
}
const Vector& ahead(const Mover* m) { return m->axes.row[2]; }
const Vector& normal_of_wall(const Mover* m) { return at<Vector>(m, 0x490); }
bool lands(const Mover* m) { return is_landing(&at<uint8_t>(m, 0x280)) != 0; }
void stop(Mover* m) {
    set_velocity(m, &*origin);
    at<float>(m, 0x440) = 0;
}
}

// ---- parts -----------------------------------------------------------------------------------------------------------------------------
// The animation goes to one side of the wall; for the other side something mirrors it.
void mirror_along_wall(uint32_t, uint32_t, uint32_t, uint32_t, addr bone_pairs) {
    constexpr addr kMirrorPoseOfPairs = 0x41a8a0;
    port::Original<void(addr)>{"xmen", kMirrorPoseOfPairs, port::Convention::Cdecl}(bone_pairs);
}
void NightcrawlerCommands::play_along_wall(uint32_t number, uint32_t mode) {
    const Mover* const m = hero->mover.get();
    const Vector &up = guest::ref<Vector>(kUp), &n = at<Vector>(m, 0x500);
    const Vector along{float(x87(up.z) * n.y - x87(up.y) * n.z), float(x87(up.x) * n.z - x87(up.z) * n.x), float(x87(up.y) * n.x - x87(up.x) * n.y), 0};
    const bool mirrored = dot(along, ahead(m)) > kNothing;
    port::virtual_call<void>(hero.get(), 27, numbered_animation(number), 0.0f, mode, mirrored ? kMirrorPose : 0u, mirrored ? at(hero.get(), 0xcfc) : 0u, kMainLayer, 0u);
}
void NightcrawlerCommands::rest() {
    hero->start_tail();
    stop(hero->mover.get());
}
void NightcrawlerCommands::hide_in_shadow() {
    hero->enter_shadow();
    hero->delay_healing();
    hero->set_used(Power::Heal, 1);
}
uint32_t NightcrawlerCommands::begins_shadow_climb(uint32_t kind) {
    if (!begins_shadow()) return 0;
    change(1, kind);
    return 1;
}
// Whether something else has begun while he hangs on an edge.
uint32_t NightcrawlerCommands::ends_hanging() {
    if (hero->mover->state != 0xc) {
        falls_or_stands();
        return 1;
    }
    if (is_just_pressed(Vault)) {
        direction_count = 0;
        change(0, Attacking, 6);
        return 1;
    }
    return !begins_vault() || !begins_teleport_blow_on_ground() || !begins_teleport() || !reset_view();
}

// ---- all of it -----------------------------------------------------------------------------------------------------------------------------
void turn_back_to_front(Hero* hero) {
    world::Movement* const movement = guest::ref<port::Ptr<world::Movement>>(guest::to_guest(hero) + 0xd0).get();
    port::Temporary<world::Matrix> axes;
    *axes = movement->axes;
    axes->right.x = -axes->right.x, axes->right.y = -axes->right.y, axes->right.z = -axes->right.z;
    axes->forward.x = -axes->forward.x, axes->forward.y = -axes->forward.y, axes->forward.z = -axes->forward.z;
    world::Movement::set_axes(movement, &*axes);
    port::virtual_call<void>(hero, 3, &*axes);
}
uint32_t NightcrawlerCommands::climb_step(float seconds) {
    call_scream(std::bit_cast<uint32_t>(seconds));
    if (!reacts_to_hit()) return 0;
    switch (action) {
    case JumpsOffWall: return jump_from_wall();
    case RunsOnWall: return run_on_wall();
    case SitsInShadow: since_teleport = 0; [[fallthrough]];
    case SitsInCorner: return sit_in_corner();
    case HangsInShadow: since_teleport = 0; [[fallthrough]];
    case Hangs: case StopsAlongEdge: return hang(1);
    case MovesAlongEdge: case MovesToEdge: return move_along_edge();
    case Swings: return swing();
    case GrabsEdge: case GrabsCorner: return grab_wall();
    case HoldsPoleInShadow: since_teleport = 0; [[fallthrough]];
    case GrabsPole: return use_pole(1);
    case ClimbsUp: case SlidesDown: case HoldsPole: return climb_pole(1);
    case TurnsOnPole: return jump_from_pole(seconds);
    default: return 1;
    }
}

// ---- running -------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::jump_from_wall() {
    Mover* const m = hero->mover.get();
    if (phase > 1) return 1;
    if (!phase) {
        put_at_next_wall(hero.get(), &at<uint8_t>(m, 0x4c0));
        const Vector& normal = at<Vector>(m, 0x500);
        const StackObject<Vector> away;
        put(away.get(), {-normal.x, -normal.y, -normal.z, 0});
        face_level(hero.get(), away.get(), 1);
        hero->stop_tail();
        set_mover_state(hero.get(), 0x1f);
        stop(m);
        play(0x53, 0.1f, 0, true);
        advance(2);
        return 1;
    }
    if (!begins_teleport_blow_on_ground()) return 0;
    const StackObject<Vector> direction;
    if (aims_teleport(direction.get())) return !teleport(direction.get(), ToEdge, 0);
    if (is_just_pressed(Vault)) change(0, Attacking, 2);
    else if (at(m, 0x298)) change(0, Moving, 0, kToOnePlace);
    else if (lands(m)) change(0, Moving, 0xb);
    else if (animation_finished(hero->model())) {
        hero->start_tail();
        change(0, 2);
    } else return 1;
    return 0;
}
uint32_t NightcrawlerCommands::run_on_wall() {
    static const float kShort = 0.200000003f, kSlow = 3;
    Mover* const m = hero->mover.get();
    if (phase > 2) return 1;
    if (phase < 2) {
        put_at_next_wall(hero.get(), &at<uint8_t>(m, 0x4c0));
        hero->stop_tail();
        set_mover_state(hero.get(), 0x14);
        play_along_wall(0x54, 1);
        if (phase == 1) {
            const StackObject<Quaternion> q;
            quaternion_around(q.get(), &m->axes.row[0], int32_t(x87(float(kWallRunAngle)) * kPerDegree));
            rotate(&m->velocity, q.get(), &m->velocity);
        }
        change(2, 2);
    }
    if (!begins_climbing()) return 0;
    if (at(m, 0x298)) {
        change(0, Moving, 0, kToOnePlace);
        set_mover_state(hero.get(), 2);
        return 0;
    }
    if (lands(m)) {
        change(0, Moving, 0xb);
        return 0;
    }
    const auto falls = [&] {
        change(0, 2);
        return 0u;
    };
    if (!finds_next_wall_near(hero.get()) || !looks_along_next_wall(hero.get())) return falls();
    if (!begins_teleport_blow_on_ground()) return 0;
    const StackObject<Vector> direction;
    if (aims_teleport(direction.get())) return !teleport(direction.get(), ToEdge, 0);
    if (is_just_pressed(Vault)) {
        change(0, Attacking, since[1] > kShort ? 3 : 2);
        return 0;
    }
    if (zge::absolute(move_stick[0]) < kNothing && zge::absolute(move_stick[1]) < kNothing) return falls();
    if (dot(m->velocity, ahead(m)) < kSlow) return falls();
    if (animation_finished(hero->model())) change(0, 2);
    return 1;
}

// ---- edges and corners ------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::grab_wall() {
    static const float kHalf = 0.5f;
    Mover* const m = hero->mover.get();
    if (phase > 1) return 1;
    if (!phase) {
        hero->stop_tail();
        stop(m);
        const bool corner = action == GrabsCorner;
        set_mover_state(hero.get(), corner ? 0x1f : 0xc);
        play(corner ? 0x56 : 0x55, 0.1f, 0);
        advance(2);
    }
    put_hero(hero.get(), &at<Vector>(hero->mover.get(), 0x4b0));
    if (action == GrabsCorner) face_along_wall(hero.get());
    else {
        const Vector& n = normal_of_wall(m);
        const StackObject<Vector> away;
        const StackMatrix axes;
        const bool same = dot(ahead(m), n) > kNothing;
        if (!same) put(away.get(), {-n.x, -n.y, -n.z, 0});
        look_along(axes.get(), same ? &n : away.get());
        port::virtual_call<void>(hero.get(), 25, axes.get());
    }
    if (action == GrabsEdge && m->state != 0xc) {
        falls_or_stands();
        return 0;
    }
    if (is_just_pressed(Vault)) {
        direction_count = 0;
        change(0, Attacking, 6);
        return 0;
    }
    if (!begins_vault() || !begins_teleport_blow_on_ground() || !begins_teleport() || !reset_view()) return 0;
    const StackObject<Vector> direction;
    if (wanted_direction(direction.get(), hero.get(), 0) && (action != GrabsCorner || !(zge::absolute(float(dot(*direction, normal_of_wall(m)))) < kHalf))) {
        change(1, MovesAlongEdge);
        return 0;
    }
    if (!animation_finished(hero->model())) return 1;
    change(1, action == GrabsCorner ? SitsInCorner : Hangs);
    return 0;
}
uint32_t NightcrawlerCommands::hang(uint32_t result) {
    Mover* const m = hero->mover.get();
    if (phase > 2) return result;
    if (!phase) {
        rest();
        set_mover_state(hero.get(), 0xc);
        advance(2);
    }
    if (phase < 2) {
        if (action == HangsInShadow) hide_in_shadow();
        if (action == HangsInShadow || action == Hangs) play(0x57, 0.1f, 1);
        else if (action == StopsAlongEdge) play(0x58, 0.1f, 0);
        advance(2);
    }
    put_at_wall(hero.get(), since[0] == 0);
    face_wall(hero.get());
    if (action == HangsInShadow && hero->shadow_flags & Nightcrawler::WasHurt) {
        change(1, Hangs, 2);
        result = 0;
        if (!begins_vault() || !begins_teleport_blow_on_ground() || !begins_teleport() || !reset_view()) return 0;
    } else if (ends_hanging()) return 0;
    const StackObject<Vector> direction;
    if (!is_same(m->place, at<Vector>(m, 0x3c0)) && wanted_direction(direction.get(), hero.get(), 0)) {
        const float across_wall = zge::absolute(float(dot(*direction, normal_of_wall(m))));
        if (is_wall_smooth(hero.get()) && across_wall < kSteep) {
            original::face(m, direction.get());
            change(1, SitsInCorner);
        } else change(1, MovesAlongEdge);
        return 0;
    }
    if (action == StopsAlongEdge && animation_finished(hero->model())) {
        change(1, Hangs, 1);
        return result;
    }
    return begins_shadow_climb(HangsInShadow) ? 0 : result;
}
uint32_t NightcrawlerCommands::move_along_edge() {
    static const float kPerSpeed = 0.699999988f, kLeast = 0.300000012f, kLong = 0.5f, kFast = 0.400000006f;
    Mover* const m = hero->mover.get();
    if (phase > 2) return 1;
    if (!phase) {
        stop(m);
        if (since[0] == 0) at<float>((*kView).get(), 0x11c) = 1;
        if (is_same(at<Vector>(m, 0x470), *origin) && is_same(at<Vector>(m, 0x480), *origin)) finds_wall(hero.get());
        set_mover_state(hero.get(), 0xc);
        advance(2);
    }
    if (phase < 2) {
        if (action == MovesAlongEdge) {
            play(0x5c, 0.1f, 1);
            hero->start_tail();
        } else {
            play(0x5d, 0.1f, 0);
            hero->stop_tail();
        }
        advance(2);
    }
    face_wall(hero.get());
    if (ends_hanging()) return 0;
    const StackObject<Vector> direction;
    if (is_same(m->place, at<Vector>(m, 0x3c0)) || !wanted_direction(direction.get(), hero.get(), 0)) {
        if (!(since[1] > 0)) return 1;
        change(1, !(since[1] < kLong) && !(x87(at<float>(m, 0x440)) / float(kEdgeSpeed) < kFast) ? StopsAlongEdge : Hangs);
        return 1;
    }
    const float across_wall = zge::absolute(float(dot(*direction, normal_of_wall(m))));
    if (is_wall_smooth(hero.get()) && across_wall < kSteep) {
        original::face(m, direction.get());
        change(1, SitsInCorner);
        return 0;
    }
    if (action == MovesToEdge) {
        if (animation_finished(hero->model())) change(1, MovesAlongEdge, 1);
        return 1;
    }
    set_animation_speed(hero->model(), float(x87(at<float>(m, 0x440)) / float(kEdgeSpeed) * kPerSpeed + kLeast));
    return 1;
}
uint32_t NightcrawlerCommands::sit_in_corner() {
    constexpr uint32_t kCanMove = 0x63;
    constexpr uint8_t kAfterSwing = 0x64, kStands = 0x65;
    Mover* const m = hero->mover.get();
    put_at_wall(hero.get(), !phase && before.at[0] == 1);
    const auto swings = [&](uint32_t from, bool shakes) {
        if (!animation_finished(hero->model())) return 1u;
        change(1, Swings, from);
        if (shakes) turn_back_to_front(hero.get());
        return 0u;
    };
    const auto goes_on = [&] {
        advance(2);
        return 0u;
    };
    switch (phase) {
    case 0:
        if (action == SitsInShadow) hide_in_shadow();
        else play(0x59, 0.1f, 1);
        advance(2);
        [[fallthrough]];
    case 1: case kAfterSwing:
        rest();
        face_along_wall(hero.get());
        set_mover_state(hero.get(), 0x1f);
        advance(2);
        break;
    case 2: case kStands: break;
    case 3: return is_just_pressed(Vault) ? goes_on() : swings(0, false);   // 3 to 6: turning to swing
    case 4: return swings(1, false);
    case 5: return is_just_pressed(Vault) ? goes_on() : swings(0, true);
    case 6: return swings(1, true);
    default: return 1;
    }
    if (action == SitsInShadow && hero->shadow_flags & Nightcrawler::WasHurt) {
        change(1, SitsInCorner, 2);
        return 0;
    }
    if (phase == kStands && animation_finished(hero->model())) {
        play(0x59, 0.1f, 1);
        change(2, 2);
    }
    reset_view();
    if (!begins_vault() || !begins_teleport_blow_on_ground() || !begins_teleport()) return 0;
    const StackObject<Vector> direction;
    if (wanted_direction(direction.get(), hero.get(), 0)) {
        const float across_wall = zge::absolute(float(dot(*direction, normal_of_wall(m))));
        if (is_wall_smooth(hero.get()) && across_wall < kSteep) {
            const bool back = !(dot(*direction, ahead(m)) > kNothing) && dot(*direction, ahead(m)) < kLessThanNothing;
            play(back ? 0x5a : 0x5b, 0.1f, 0);
            change(2, back ? 5 : 3);
            return 0;
        }
        const Mover* const now = hero->mover.get();
        if (zge::has_property(properties_of_place(at(now, 0x460), at(now, 0x450)), 1, kCanMove) && !(across_wall < kSteep)) {
            change(1, MovesAlongEdge);
            return 0;
        }
    }
    if (is_just_pressed(Vault)) {
        change(0, Attacking, 1);
        return 0;
    }
    return begins_shadow_climb(SitsInShadow) ? 0 : 1;
}

// ---- swinging --------------------------------------------------------------------------------------------------------------------------------
// Two phases of each kind: he comes from one side or from the other one.
uint32_t NightcrawlerCommands::swing() {
    static const float kCanTurn = 0.349999994f, kCanStop = 0.800000012f, kStill = 0.100000001f, kBeforeEnd = 0.529999971f, kSoon = 0.0700000003f, kFirst = 1.08000004f, kLast = 1.39999998f;
    constexpr uint8_t kEnters = 0, kStarts = 2, kSwings = 4, kSwingsBack = 5, kStops = 6, kTurns = 7, kLetsGo = 8, kAfterSwing = 0x64;
    Mover* const m = hero->mover.get();
    put_along_wall(hero.get(), since[0] == 0 && phase <= 1);
    const auto usual = [&] { return uint32_t(begins_teleport_blow_on_ground() && begins_teleport()); };
    const auto time = [&] {
        const port::Temporary<float> t;
        *t = 0;
        time_of_animation(hero->model(), &*t);
        return *t;
    };
    const auto ends_with = [&](uint32_t animation, uint8_t next) {
        play(animation, 0.1f, 0);
        set_animation_speed(hero->model(), 1);
        change(2, next);
        return 1u;
    };
    switch (phase) {
    case kEnters: case kEnters + 1:
        hero->stop_tail();
        stop(m);
        set_mover_state(hero.get(), 0x1f);
        change(2, phase + 2u);
        [[fallthrough]];
    case kStarts: case kStarts + 1:
        play(0x5e, 0, 1);
        set_animation_speed(hero->model(), kSwingSpeed);
        change(2, phase + 2u);
        [[fallthrough]];
    case kSwings: case kSwingsBack: {
        if (is_just_pressed(Vault) || phase == kSwingsBack) {
            change(2, kLetsGo);
            return 0;
        }
        const float t = time();
        const StackObject<Vector> direction;
        const bool wants = wanted_direction(direction.get(), hero.get(), 0) != 0;
        if (t > kCanTurn && t <= kFull && wants && !(dot(*direction, ahead(m)) > kNothing) && dot(*direction, ahead(m)) < kLessThanNothing) return ends_with(0x5f, kTurns);
        if (t > kCanStop && t <= kFull && !(still_since < kStill) && !wants) return ends_with(0x60, kStops);
        return usual();
    }
    case kStops:
        if (!ends_within(hero->model(), kBeforeEnd)) return usual();
        change(1, SitsInCorner, kAfterSwing);
        return 0;
    case kTurns:
        if (!animation_finished(hero->model())) return usual();
        turn_back_to_front(hero.get());
        change(2, kStarts);
        return 0;
    case kLetsGo: {
        const float t = time();
        if (since[1] < kSoon || (t > kFirst && t < kLast)) return usual();
        change(0, Attacking, 4);
        return 0;
    }
    default: return 1;
    }
}

// ---- poles ----------------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::use_pole(uint32_t result) {
    if (!phase) {
        if (action == HoldsPoleInShadow) hide_in_shadow();
        else {
            rest();
            put_hero(hero.get(), &at<Vector>(hero->mover.get(), 0x4b0));
            set_mover_state(hero.get(), 0x1f);
            play(0x61, 0.1f, 0);
        }
        advance(2);
    } else if (phase != 1) return climb_pole(result);
    if (action != HoldsPoleInShadow && animation_finished(hero->model())) {
        play(0x62, 0.1f, 1);
        set_mover_state(hero.get(), 0xf);
        change(1, HoldsPole);
    }
    return climb_pole(result);
}
uint32_t NightcrawlerCommands::climb_pole(uint32_t result) {
    static const float kStill = 0.00100000005f, kLeast = 0.100000001f, kNear = 4, kFar = 100, kRadians = 9.58738019e-05f;
    Mover* const m = hero->mover.get();
    const auto ends_sliding = [&] { hero->shadow_flags &= ~uint32_t(Nightcrawler::SlidesDownPole); };
    if (action == HoldsPoleInShadow && hero->shadow_flags & Nightcrawler::WasHurt) {
        ends_sliding();
        change(1, HoldsPole);
        result = 0;
    }
    reset_view();
    if (action != GrabsPole && m->state != 0xf) {
        ends_sliding();
        change(0, 2);
        return 0;
    }
    if (is_just_pressed(Vault)) {
        ends_sliding();
        if (!wanted_direction(&climbing, hero.get(), 0)) put(&climbing, ahead(m));
        // To the place where he would teleport to, when that is about where he wants to go.
        const auto aims = [&] {
            const Nightcrawler::Target* const target = hero->target.get();
            const float square = at<float>(target, 0xe0);
            if (!target->found || !(square > kNear) || !(square <= kFar)) return false;
            const StackObject<Vector> place;
            read_teleport_place(target, place.get());
            const x87 x = x87(place->x) - m->place.x, y = x87(place->y) - m->place.y;
            const float z = float(x87(place->z) - m->place.z);
            const x87 exact = 1 / zge::square_root(x87(zge::absolute(square)));
            const float part = float(exact);
            const Vector way{float(exact * x), float(y * part), float(x87(part) * z), 0};
            const x87 least = zge::cosine(x87(float(x87(int32_t(int16_t(int32_t(x87(float(kPoleAim)) * kPerDegree)))) * kRadians)));
            if (x87(way.y) * climbing.y + x87(way.z) * climbing.z + x87(way.x) * climbing.x < least) return false;
            const float length = float(zge::square_root(x87(way.x) * way.x + x87(way.z) * way.z));
            if (length < kNothing) return false;
            const x87 level = 1 / x87(length);
            put(&climbing, {float(level * way.x), float(level * 0.0f), float(level * way.z), 0});
            return true;
        };
        if (aims()) change(1, TurnsOnPole, 1);
        else change(1, TurnsOnPole);
        set_animation_speed(hero->model(), 1);
        play(0x63, 0.1f, 1);
        return 0;
    }
    if (!begins_teleport_blow_on_ground() || !begins_teleport()) {
        ends_sliding();
        return 0;
    }
    if (action == HoldsPole && begins_shadow()) {
        ends_sliding();
        change(1, HoldsPoleInShadow);
        return 0;
    }
    if (action == GrabsPole) return result;
    const x87 up = -x87(move_stick[1]);
    const int32_t way = up > kNothing ? 1 : up < kLessThanNothing ? -1 : 0;
    if (!way || zge::absolute(at<float>(m, 0x440)) < kStill) {
        if (action == HoldsPole || action == HoldsPoleInShadow) return result;
        ends_sliding();
        play(0x62, 0.1f, 1);
        set_animation_speed(hero->model(), 1);
        change(1, HoldsPole);
        return result;
    }
    if (way > 0) {
        if (action != ClimbsUp) {
            ends_sliding();
            play(0x64, 0.1f, 1);
            change(1, ClimbsUp);
        }
        const x87 speed = x87(at<float>(m, 0x440)) / float(kPoleSpeed);
        set_animation_speed(hero->model(), speed < kFull ? speed > kLeast ? float(speed) : kLeast : kFull);
    } else if (action != SlidesDown) {
        play(0x65, 0.1f, 0);
        hero->shadow_flags |= Nightcrawler::SlidesDownPole;
        set_animation_speed(hero->model(), 1);
        change(1, SlidesDown);
    }
    return result;
}
uint32_t NightcrawlerCommands::jump_from_pole(float seconds) {
    static const float kDegrees = 0.00549316406f, kBack = -1;
    Mover* const m = hero->mover.get();
    if (phase > 1) return 1;
    hero->stop_tail();
    const x87 cosine = dot(climbing, m->axes.row[0]);
    const float angle_cosine = cosine < kFull ? cosine > kBack ? float(cosine) : kBack : kFull;
    const x87 left = zge::absolute(float(x87(int32_t(int16_t(angle_of_cosine(angle_cosine)))) * kDegrees));
    const float most = float(x87(float(kPoleTurn)) * seconds);
    if (left < most) {
        change(0, Attacking, 7, phase ? 1 : 0);
        return 0;
    }
    Vector& forward = m->axes.row[2];
    const float side = dot(climbing, forward) < kLessThanNothing ? 1.0f : -1.0f;
    turn_about_y(&forward, &forward, int32_t(x87(side) * most * kPerDegree));
    original::face(m, &forward);
    return 1;
}
} // namespace xmn::heroes
