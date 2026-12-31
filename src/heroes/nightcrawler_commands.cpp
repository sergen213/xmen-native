// What Nightcrawler does: the wishes of the player, and teleporting from one place to another.
#include "heroes/hero_parts.h"
#include "heroes/iceman_commands.h"
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
using port::Frame;
constexpr uint32_t kMainLayer = 0xcc2d324;
const float kZero = 0, kOne = 1, kHalf = 0.5f, kNothing = 9.99999975e-06f, kLessThanNothing = -9.99999975e-06f, kThousandth = 0.00100000005f;
struct Teleport {
    static constexpr Tuning<uint8_t> shows{0x8c78a0};
    static constexpr Tuning<float> fuzzy{0x8c78ac}, before_button{0x8c78c4}, after_button{0x8c78dc}, target_radius{0x8c7a74}, air_radius{0x8c7a8c}, hearing_distance{0x8c8df0}, short_distance{0x8cc448}, forgets_attack{0x8c7c48};
    static constexpr Tuning<int32_t> relocation_delay{0x8c7798}, relocation_chain{0x8c77b0};
    static constexpr Tuning<uint32_t> button{0x8c7834}, lock_button{0x8c7864}, shadow_button{0x8c787c};
    static constexpr Tuning<uint8_t> invincible{0x8d7680};
};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
uint32_t mask_of_setting(uint32_t setting) { return guest::ref<uint32_t>(kButtonMasks + setting * 4); }
bool is_none(float v) { return zge::absolute(v) < kNothing; }
bool is_none(const Vector& v) {
    const Vector& none = *origin;
    return is_none(float(x87(v.x) - none.x)) && is_none(float(x87(v.y) - none.y)) && is_none(float(x87(v.z) - none.z));
}
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
void scale(Vector* to, const Vector& v, x87 by) { put(to, {float(by * v.x), float(by * v.y), float(by * v.z), 0}); }
Fighter* fighter_of(void* object, addr type = kEntityType) { return static_cast<Fighter*>(zge::dynamic_cast_to(object, type, type_of(Kind::Fighter))); }
GameCamera* view() { return the_camera(); }
CameraBehaviour* active_camera(const GameCamera* v) { return v->behaviour_count ? v->top() : nullptr; }
float running_speed(Hero* h) { return tuning_array<float>(kRunningSpeeds, index_of_hero(h)); }
void read_axes(Hero* h, Matrix* to) { axes_of_stick(h, to); }
}

// ---- life ---------------------------------------------------------------------------------------------------------------------------
NightcrawlerCommands* NightcrawlerCommands::construct_for(Nightcrawler* n) {
    construct(n->player.get());
    table = kNightcrawlerCommandsTable;
    hero = keep(n);
    teleport_camera = {};
    reset_times();
    return this;
}
void NightcrawlerCommands::reset_times() {
    since_attacked = since_hit_ended = since_teleport = since_relocation = relocations = 0;
    climbing_flags = 0;
}
AttackList& NightcrawlerCommands::attacks() { return *reinterpret_cast<AttackList*>(hero->vault_targets.get()); }
void NightcrawlerCommands::look_ahead(Vector* to) { put(to, hero->mover->axes.row[2]); }

// ---- buttons ------------------------------------------------------------------------------------------------------------------------
namespace {
uint32_t is_just_down(uint32_t mask, uint32_t pad) { return is_pressed_now(mask, pad) && is_held_down(mask, pad); }
}
uint32_t lock_button_mask() { return mask_of_setting(Teleport::lock_button); }
uint32_t NightcrawlerCommands::is_just_pressed(uint32_t button) { return is_just_down(mask_of(button), pad); }
bool NightcrawlerCommands::locks() { return is_held_down(lock_button_mask(), pad); }
bool NightcrawlerCommands::aims_at_enemy(uint32_t slot) {
    return zge::dynamic_cast_to(slot == 13 ? attacks().slot<void*>(13, 0u) : attacks().slot<void*>(19), kTargetableType, kGrabTargetType) != nullptr;
}
// The stick in the directions of the camera; upright: ahead means up. False when the stick is in the middle.
uint32_t wanted_direction(Vector* to, Hero* h, uint32_t upright) {
    const Commands& c = *h->commands;
    put(to, upright ? Vector{c.move_stick[0], -c.move_stick[1], 0, 0} : Vector{c.move_stick[0], 0, -c.move_stick[1], 0});
    if (is_none(*to)) return 0;
    const StackMatrix axes;
    read_axes(h, axes.get());
    const Matrix& m = *axes.get();
    const Vector v = *to;
    to->x = float(x87(m.row[2].x) * v.z + x87(m.row[0].x) * v.x + x87(m.row[1].x) * v.y);
    to->y = float(x87(m.row[2].y) * v.z + x87(m.row[1].y) * v.y + x87(m.row[0].y) * v.x);
    to->z = float(x87(m.row[2].z) * v.z + x87(m.row[1].z) * v.y + x87(m.row[0].z) * v.x);
    const x87 length = zge::square_root(x87(to->y) * to->y + x87(to->x) * to->x + x87(to->z) * to->z);
    if (length <= kZero) {
        const Vector ones{1, 1, 1, 1};
        zge::normalize(to, &ones);
    } else scale(to, *to, kOne / length);
    return 1;
}
uint32_t NightcrawlerCommands::teleport_direction(Vector* to, float before, float since) {
    if (float(Teleport::fuzzy) == 0) {
        if (!wanted_direction(to, hero.get(), 0)) look_ahead(to);
        return 1;
    }
    uint32_t result = 0;
    if (!(since <= float(Teleport::after_button))) {
        look_ahead(to);
        result = 2;
    } else if (move_stick[0] != 0 || move_stick[1] != 0) {
        wanted_direction(to, hero.get(), 0);
        result = 1;
    } else {
        // He may have let go of the stick just before.
        if (!direction_count) return 0;
        const float early = float(Teleport::before_button) < before ? float(Teleport::before_button) : before;
        if (!(still_since < x87(since) + early)) return 0;
        vector_of_direction(to, directions[0]);
        const StackMatrix axes;
        read_axes(hero.get(), axes.get());
        const Matrix& m = *axes.get();
        const Vector v = *to;
        to->x = float(x87(m.row[2].x) * v.z + x87(m.row[1].x) * v.y + x87(m.row[0].x) * v.x);
        to->y = float(x87(m.row[2].y) * v.z + x87(m.row[1].y) * v.y + x87(m.row[0].y) * v.x);
        to->z = float(x87(m.row[2].z) * v.z + x87(m.row[1].z) * v.y + x87(m.row[0].z) * v.x);
        const x87 length = zge::square_root(x87(to->z) * to->z + x87(to->y) * to->y + x87(to->x) * to->x);
        if (length <= kZero) {
            const Vector ones{1, 1, 1, 1};
            zge::normalize(to, &ones);
        } else scale(to, *to, kOne / length);
        result = 1;
    }
    flags |= ForgetsDirections | ForgetsButtons;
    return result;
}
uint32_t NightcrawlerCommands::was_pressed(uint32_t button, float* before, float* since, uint32_t released) {
    if (float(Teleport::fuzzy) == 0) return is_just_pressed(button);
    float first, second;
    x87 now = kZero;
    if (is_held(button)) {
        first = held_since[button][1];
        if (first <= kZero) return 0;
        second = held_since[button][0];
    } else {
        first = held_since[button][2];
        second = held_since[button][1];
        if (first <= kZero || second <= kZero) return 0;
        now = held_since[button][0];
    }
    if (released) {
        *before = first;
        *since = float(now + second);
    } else {
        *before = float(x87(second) + first);
        *since = float(now);
    }
    return 1;
}
uint32_t NightcrawlerCommands::is_direction_pressed(uint32_t button, Vector* direction) {
    if (float(Teleport::fuzzy) == 0) return is_just_pressed(button) && teleport_direction(direction, 0, 0) != 2;
    const port::Temporary<float> before, since;
    return was_pressed(button, &*before, &*since, 0) && teleport_direction(direction, *before, *since) == 1;
}
uint32_t NightcrawlerCommands::wants_blow(uint32_t button, Vector* direction) {
    if (!is_just_pressed(button)) return 0;
    if (!is_direction_pressed(button, direction)) look_ahead(direction);
    return 1;
}
uint32_t NightcrawlerCommands::wants_punch(Vector* direction) { return wants_blow(Punch, direction); }
uint32_t NightcrawlerCommands::wants_kick(Vector* direction) { return wants_blow(Kick, direction); }
uint32_t NightcrawlerCommands::locks_and_punches(Vector* direction) { return locks() && !aims_at_enemy(19) ? wants_punch(direction) : 0; }
uint32_t NightcrawlerCommands::locks_and_kicks(Vector* direction) { return locks() && !aims_at_enemy(19) ? wants_kick(direction) : 0; }
uint32_t NightcrawlerCommands::wants_to_hit(Vector* direction) {
    if (!current && action == Vaults && phase == 2 && !parts[0]) return 0;
    const bool relocates = locks() && wants_blow(Relocate, direction);
    return locks() && (relocates || wants_kick(direction) || wants_punch(direction)) && aims_at_enemy(19);
}
uint32_t NightcrawlerCommands::wants_relocation(Vector* direction) {
    if (!hero->is_allowed(Power::RelocatingAttack) || !attacks().in_reach || !(hero->value_of_upgrade(3) > relocations)) return 0;
    if (!(x87(int32_t(Teleport::relocation_delay)) * kThousandth <= since_relocation) || !is_just_pressed(Relocate) || aims_at_enemy(13)) return 0;
    if (!is_direction_pressed(Relocate, direction)) look_ahead(direction);
    return 1;
}
uint32_t NightcrawlerCommands::wants_teleport() { return is_just_down(mask_of_setting(Teleport::button), pad); }
uint32_t NightcrawlerCommands::aims_teleport(Vector* direction) {
    if (!wants_teleport()) return 0;
    read_teleport_direction(direction);
    return 1;
}
Vector* NightcrawlerCommands::read_teleport_direction(Vector* to) {
    wanted_direction(to, hero.get(), 0);
    read_camera_direction(to);
    return to;
}
// Where the camera looks counts more than the stick, except when nobody moves it.
Vector* NightcrawlerCommands::read_camera_direction(Vector* to) {
    GameCamera* const v = view();
    const Mover& m = *hero->mover;
    const StackMatrix axes;
    port::virtual_call<void>(v, 14, axes.get());
    const Vector ahead = axes.get()->row[2];
    auto* const camera = static_cast<uint8_t*>(zge::dynamic_cast_to(active_camera(v), kCameraType, kTeleportCameraType));
    if ((!(ahead.y > kNothing) && ahead.y < kLessThanNothing) || (camera && at<float>(camera, 0x3c) > kHalf)) {
        put(to, ahead);
        return to;
    }
    const bool still = is_none(look_stick[1]) && is_none(look_stick[0]);
    if (!is_none(*to) && still) return to;
    Vector level{};
    if (still && current == Attacking && action == 2 && !(is_none(m.velocity.x) && is_none(m.velocity.z))) level = {m.velocity.x, 0, m.velocity.z, 0};
    else if (is_none(ahead.x) && is_none(ahead.z)) {
        look_ahead(to);                            // the original goes on with numbers that it has never set
        return to;
    } else level = {ahead.x, 0, ahead.z, 0};
    const float length = float(zge::square_root(x87(level.z) * level.z + x87(level.y) * level.y + x87(level.x) * level.x));
    if (!is_none(length)) scale(to, level, kOne / x87(length));
    return to;
}
uint32_t NightcrawlerCommands::begins_shadow() {
    if (!hero->is_allowed(Power::Heal) || !is_just_down(mask_of_setting(Teleport::shadow_button), pad)) return 0;
    if (cooldown() == 0) return 1;
    if (!hangs_hidden()) show_teleport_ready(guest::ref<Ptr<uint8_t>>(kTeleportPanel).get(), 0);
    return 0;
}
uint32_t NightcrawlerCommands::begins_teleport() {
    const StackObject<Vector> direction;
    return !(aims_teleport(direction.get()) && teleport(direction.get(), ToEdge, 0));
}
uint32_t NightcrawlerCommands::begins_vault() {
    if (!is_just_pressed(UsesTarget) || !near_target) return 1;
    TargetChoice& near = *hero->near_choice;
    face_entity(hero->mover.get(), near.slot<uint32_t>(17, 0u), 1);
    near.slot(22, near.slot<uint32_t>(17, 0u));
    change(0, Moving, UsesObject);
    return 0;
}
void NightcrawlerCommands::call_scream(uint32_t with) {
    constexpr uint32_t kPlays = 9;
    if (!is_just_pressed(Lightning) || *level_number != kPlays) return;
    if (StormLightning* const l = storm_lightning->get()) l->strike(hero.get(), with, 0);
}
// The camera goes behind him with a button of the cross that nothing else uses.
uint32_t NightcrawlerCommands::reset_view() {
    constexpr uint32_t kLeft = 0x100, kRight = 0x200, kLeftToo = 0x400, kRightToo = 0x800;
    const uint32_t button = mask_of(ResetView);
    const bool taken = button == mask_of_setting(Teleport::button);
    bool wants;
    if (taken ? button == kRight : button == kLeft) wants = is_just_down(kLeft, pad) || is_just_down(kLeftToo, pad);
    else if (taken || button == kRight) wants = is_just_down(kRight, pad) || is_just_down(kRightToo, pad);
    else wants = is_just_down(button, pad);
    if (wants)
        if (GameCamera* const v = player->view.get()) v->jump();
    return 1;
}

// ---- states --------------------------------------------------------------------------------------------------------------------------
uint32_t NightcrawlerCommands::keeps_usual_constraints() { return !((current == Moving ? action == Vaults : current == Attacking && action == AirBlow) && phase <= 1); }
uint32_t NightcrawlerCommands::can_look_for_targets() {
    switch (current) {
    case Moving: return !(action == Vaults && phase == 2);
    case Teleporting: return !(action >= 6 && action <= 9);
    case Attacking: return !((action == 0 && phase >= 1 && phase <= 3) || (action == AirBlow && phase >= 2 && phase <= 3));
    default: return 1;
    }
}
void NightcrawlerCommands::ends_vault() {
    if (current == Moving && action == Vaults) change(2, 3);
}
void NightcrawlerCommands::falls_or_stands() {
    const float seconds = float(seconds_of_step());
    if (stands_after(hero.get(), seconds)) change(0, Moving);
    else change(0, 2);
}
uint32_t is_landing(const uint8_t* support) { return at(support, 0x24) && at<float>(support, 0x34) < -0.5f; }
uint32_t tell_teleported(Hero* h, void* entity) {
    if (Fighter* const f = fighter_of(entity)) hears_arrival(f, h);
    return 1;
}
// The hits of the last step are in the mover. A light one only costs health.
uint32_t NightcrawlerCommands::was_hit() {
    constexpr uint8_t kLight = 6;
    if (Teleport::invincible) return 0;
    Mover* const m = hero->mover.get();
    uint8_t& hits = at<uint8_t>(m, 0x301);
    if (!hits) return 0;
    hits = 0;
    if (at<uint8_t>(m, 0x300) != kLight || at(m, 0x338) == "Knockdown"_id || action == UsesObject) return 1;
    hero->take_health(at<float>(m, 0x330));
    return 0;
}
uint32_t NightcrawlerCommands::reacts_to_hit() {
    constexpr uint8_t kThrown = 7;
    if (!was_hit()) return 1;
    Mover* const m = hero->mover.get();
    const port::Temporary<Voice> voice;
    make_voice(&*voice, 0);
    load_voice(&*voice, 0x53a0c, 0, 1);
    set_voice(guest::to_guest(hero.get()) + 0x50, &*voice);
    set_voice(guest::to_guest(hero.get()) + 0x58, &*voice);
    if (at<uint8_t>(m, 0x300) == kThrown || at(m, 0x338) == "Knockdown"_id) change(0, Attacking, IsKnockedDown);
    else if (current) change(0, Attacking, IsHitInFight);
    else change(0, Moving, IsHit);
    forget_voice(&*voice);
    return 0;
}
// He flies up or stands, nobody touches the camera, he moves, and the camera looks somewhere else than `direction`.
uint32_t NightcrawlerCommands::looks_away(const Vector* direction) {
    if (current != Attacking || hero->mover->velocity.y < kLessThanNothing) return 0;
    if (!is_none(look_stick[1]) || !is_none(look_stick[0]) || (is_none(move_stick[1]) && is_none(move_stick[0]))) return 0;
    const StackMatrix axes;
    port::virtual_call<void>(view(), 14, axes.get());
    const Vector& ahead = axes.get()->row[2];
    const float length = float(zge::square_root(x87(ahead.x) * ahead.x + x87(ahead.z) * ahead.z));
    if (is_none(length)) return 0;
    const float other = float(zge::square_root(x87(direction->z) * direction->z + x87(direction->x) * direction->x));
    if (is_none(other)) return 0;
    const x87 part = kOne / x87(length), other_part = kOne / x87(other);
    return (direction->z * other_part) * (ahead.z * part) + (direction->x * other_part) * (ahead.x * part) < kHalf;
}

// ---- each step -----------------------------------------------------------------------------------------------------------------------
namespace {
void look_for(TargetChoice* choice, Nightcrawler* n, const Vector* direction, uint32_t message, float reach, float most_height_squared, float up) {
    const StackObject<ChoiceQuery> q;
    const Mover& m = *n->mover;
    put(&q->place, m.place);
    q->place.y = float(x87(q->place.y) + up);
    put(&q->direction, direction ? *direction : m.axes.row[2]);
    q->least_ahead = -3.40282347e+38f;
    q->least_level = -1;
    q->least_distance = 0;
    q->reach = reach;
    q->most_distance = most_height_squared;
    q->most_height = 3.40282347e+38f;
    q->angle_weight = 0.5f;
    q->hero = keep(n);
    q->message = message;
    choice->look(q.get());
}
}
void look_for_targets(Nightcrawler* n, const Vector* direction, uint32_t message, float reach) { look_for(n->near_choice.get(), n, direction, message, reach, float(x87(reach) * reach), 0); }
void look_for_vault(Nightcrawler* n, const Vector* direction) { look_for(n->vault_choice.get(), n, direction, 0, 1.5f, 2.25f, 2); }
uint32_t NightcrawlerCommands::search_targets(float) {
    attacks().search(nullptr);
    return 1;
}
void NightcrawlerCommands::each_step_of(float seconds) {
    const float most = float(x87(3.40282347e+38f) - (x87(seconds) + seconds));
    const auto count = [&](float* t) {
        if (*t < most) *t = float(x87(seconds) + *t);
    };
    count(&since_hit_ended);
    count(&since_teleport);
    count(&since_relocation);
    attacks().turn(seconds);
    if ((current == Moving && action == IsHit) || (current == Attacking && action >= IsHitInFight && action <= IsKnockedDown)) count(&since_attacked);
    else if (!(since_hit_ended < float(Teleport::forgets_attack))) since_attacked = 0;
    if (relocations > kZero && x87(int32_t(Teleport::relocation_chain)) * kThousandth < since_relocation) relocations = 0;
    port::virtual_call<void>(this, 34, seconds);
    look_for_targets(hero.get(), nullptr, 0, Teleport::target_radius);
    near_target = guest::to_guest(zge::dynamic_cast_to(hero->near_choice->slot<void*>(17, 0u), kEntityType, kButtonType));
}

// ---- the end of a command ---------------------------------------------------------------------------------------------------------------
namespace {
void recover_from_command(NightcrawlerCommands* c) { port::virtual_call<void>(c->player->hero.get(), 47); }
void use_shadow(NightcrawlerCommands* c) {
    c->hero->leave_shadow();
    c->since_teleport = 0;
    const float most = float(c->hero->health.maximum());
    if (!is_none(float(c->hero->health.current() - most))) c->hero->set_used(Power::HealCooldown, 1);
}
}
void NightcrawlerCommands::leave_attack(uint32_t level, const Doing* next) {
    const uint8_t command = next->at[0], then = next->at[1];
    if (level <= 1 && current == Attacking) {
        if (action == VaultsEnemy) {
            if (phase <= 1 && !(command == Attacking && then == VaultsEnemy))
                if (Fighter* const f = fighter_of(hero->vault_choice->slot<void*>(17, 0u))) share_bodies(hero.get(), f, 1);
        } else if (action == IsHitInFight || action == IsKnockedDown) {
            if (action == IsKnockedDown) {
                set_animation_speed(hero->model(), 1);
                at<float>(hero->mover.get(), 0xb8) = 1;
            }
            since_hit_ended = 0;
        }
    }
    if (action != AirBlow || level > 2) return;
    if ((command == Teleporting && (then == 4 || then == 5)) || (command == Attacking && then == AirBlow)) return;
    recover_from_command(this);
}
void NightcrawlerCommands::leave_climbing(uint32_t level, const Doing* next) {
    if (level > 1) return;
    if (!level) std::memset(guest::ptr<void>(guest::to_guest(hero->mover.get()) + 0x470), 0, 0x20);
    switch (action) {
    case 10: case 11: case 17: case 18: set_animation_speed(hero->model(), 1); break;
    case 15: case 16: case 22: use_shadow(this); break;
    default: break;
    }
    const auto jumps = [](uint8_t a) { return a >= 7 && a <= 14; };
    if (jumps(action) && !jumps(next->at[1])) at(hero->target.get(), 0xb0) = 0;
}
void NightcrawlerCommands::leave_moving(uint32_t level, const Doing* next) {
    constexpr uint32_t kReleased = 0x17b87ac;
    switch (action) {
    case 0:
        if (level <= 1 && next->at[0] && next->at[1]) climbing_flags &= ~1u;
        break;
    case Vaults: {
        if (level > 2) break;
        recover_from_command(this);
        if (phase <= 1) {
            if (hero->shadow_flags & Nightcrawler::Vanished) hero->appear();
        } else if (phase == 2 && attacks().slot<uint32_t>(19)) share_bodies(hero.get(), at<Ptr<Entity>>(attacks().slot<void*>(19), 0xc).get(), 1);
        break;
    }
    case IsHit:
        if (level <= 1) since_hit_ended = 0;
        break;
    case 15:
        if (level <= 1)
            if (Entity* const e = hero->near_choice->slot<Entity*>(21)) e->receive(kReleased, 0);
        break;
    case UsesObject:
        if (level > 1) break;
        at(hero.get(), 0xc4) |= 8;
        hero->near_choice->slot(20);
        break;
    case 20:
        if (level <= 1) use_shadow(this);
        break;
    default: break;
    }
}

// Original functions turn a hero with a matrix that has these numbers from the stack.
void forget_turn(const Mover& m) {
    for (uint32_t i = 0; i < 3; ++i) port::garbage(&m.axes.row[i].w, 4);
    port::garbage(&m.axes.row[3], sizeof m.axes.row[3]);
}
// ---- teleporting -----------------------------------------------------------------------------------------------------------------------
void NightcrawlerCommands::begin_teleport() {
    constexpr uint32_t kTeleports = 0x6e;
    GameCamera* const v = view();
    void* const room = zge::operator_new(0xc0);
    teleport_camera = keep<CameraBehaviour>(room ? static_cast<BesideCamera*>(room)->construct_teleport(v, 0xc0) : nullptr);
    v->push(teleport_camera.get());
    if (Teleport::shows && !(hero->shadow_flags & Nightcrawler::Vanished)) hero->vanish(action > 1, 1);
    port::virtual_call<void>(hero.get(), 27, numbered_animation(kTeleports), 0.1f, 1u, 0u, 0u, kMainLayer, 0u);
    climbing.x = float(speed_of_game());
    set_speed_of_game(0);
    const StackObject<Vector> direction;
    if (!wanted_direction(direction.get(), hero.get(), 0)) look_ahead(direction.get());
    look_for_targets(hero.get(), direction.get(), 0, Teleport::target_radius);
    for (uint32_t i = 0; void* const e = hero->near_choice->slot<void*>(17, i); ++i)
        if (Fighter* const f = fighter_of(e)) hears_teleport(f, hero.get());
}
void NightcrawlerCommands::end_teleport() {
    GameCamera* const v = view();
    if (teleport_camera.get()) {
        v->remove(teleport_camera.get());
        if (teleport_camera) teleport_camera->release();
        teleport_camera = {};
    }
    if (void* const c = zge::dynamic_cast_to(followed_camera(), kCameraType, kTeleportCameraType)) at(c, 0x18) |= 0x10;
    at<float>(v, 0x11c) = 1;
    if (Teleport::shows && hero->shadow_flags & Nightcrawler::Vanished) hero->appear();
    set_speed_of_game(climbing.x);
    if (float(Teleport::hearing_distance) > float(Teleport::short_distance)) announce_loss(senses(), hero.get());
    const StackObject<Vector> direction;
    if (!wanted_direction(direction.get(), hero.get(), 0)) look_ahead(direction.get());
    look_for_targets(hero.get(), direction.get(), 0, Teleport::target_radius);
    for_all_who_see(senses(), hero.get(), kTellTeleported);
    at(hero->target.get(), 0xe8) &= ~1u;
    hero->stop_tail();
    hero->stop_coat();
    hero->tail_state = hero->coat_state = 1;
}
void NightcrawlerCommands::leave_teleport(uint32_t level, const Doing* next) {
    Mover* const m = hero->mover.get();
    float& speed = at<float>(m, 0x440);
    if (level > 1 || action > 9) return;
    if (next->at[0] != Teleporting) end_teleport();
    if (action >= 2) {
        if (Fighter* const f = fighter_of(port::virtual_call<void*>(hero.get(), 48), kTargetableType)) share_bodies(hero.get(), f, 1);
        if (notes[0][0]) stop_ignoring(port::virtual_call<Capsule*>(hero.get(), 59), notes[0][0]);
        notes[0][0] = 0;
    }
    if (next->at[0] || next->at[1]) {
        put(&m->velocity, *origin);
        speed = 0;
        return;
    }
    scale(&m->velocity, m->axes.row[2], running_speed(hero.get()));
    speed = running_speed(hero.get());
}
// To the first one in his list, unless that one is too near.
uint32_t NightcrawlerCommands::teleport_beyond(Vector* direction, uint32_t kind, float distance) {
    AttackList& list = attacks();
    if (!list.in_reach) return 0;
    Targetable* const t = list.slot<Targetable*>(13, 0u);
    if (!t) return 0;
    const StackObject<Vector> there;
    if (Entity* const e = port::virtual_call<Entity*>(t, 1)) {
        if (const Vector* const p = e->position()) put(there.get(), *p);
    } else t->read_place(there.get());
    const Vector& here = hero->mover->place;
    const x87 x = x87(here.x) - there->x, y = x87(here.y) - there->y, z = x87(here.z) - there->z;
    return x87(distance) * distance < z * z + y * y + x * x && teleport(direction, kind, 0);
}
// Tries the wanted place next to the target and then the eight directions around it: free to see, and with room for him.
uint32_t NightcrawlerCommands::teleport(Vector* direction, uint32_t kind, uint32_t) {
    constexpr uint32_t kTries = 9;
    const float third = 120, other_third = -120, kNarrow = 0.159999996f, kUsualRadius = 0.400000006f, kLower = 0.0500000007f;
    const Frame frame = Frame::aligned(0x270);
    Nightcrawler* const n = hero.get();
    const Mover& m = *n->mover;
    uint32_t found = 0;
    addr ignored = 0;
    const auto fails = [&] {
        frame.next_call(0);
        const Vector* const mine = n->position();
        frame.next_call(4);
        play_voice(guest::ptr<Voice>(guest::to_guest(n) + 0xdf8), guest::to_guest(mine), 0, 0, 1);
        if (ignored) {
            frame.next_call(0);
            auto* const capsule = port::virtual_call<Capsule*>(n, 59);
            frame.next_call(1);
            stop_ignoring(capsule, ignored);
        }
        return found;
    };
    const auto succeeds = [&] {
        frame.next_call(7);
        change(0, Teleporting, kind);
        if (ignored) notes[0][0] = ignored;
        return found;
    };
    if (!n->is_allowed(Power::Teleport)) return 0;
    if (kind > Beside + 1) return fails();
    if (kind <= ToEdgeBehind) {
        const Nightcrawler::Target& edge = *n->target;
        Vector* const way = frame.local<Vector>(0x10);
        put(way, edge.place);
        if (edge.found) {
            put(way, {float(x87(way->x) - m.place.x), float(x87(way->y) - m.place.y), float(x87(way->z) - m.place.z), 0});
            const float length = float(zge::square_root(x87(way->x) * way->x + x87(way->y) * way->y + x87(way->z) * way->z));
            if (!is_none(length)) {
                scale(way, *way, kOne / x87(length));
                frame.next_call(4);
                found = begin_way(n, way, length, 1);
                forget_turn(m);
            }
        }
        if (kind == ToEdge && looks_away(direction)) kind = ToEdgeBehind;
        return found ? succeeds() : fails();
    }

    AttackList& list = attacks();
    frame.inside(1, [&] { list.search(direction); });
    if (!list.in_reach) return fails();
    frame.next_call(0);
    auto* target = port::virtual_call<Targetable*>(n, 49);
    if (kind >= Behind && !target) {
        frame.next_call(0);
        target = port::virtual_call<Targetable*>(n, 48);
    }
    if (!target) return fails();
    frame.next_call(0);
    Entity* const entity = port::virtual_call<Entity*>(target, 1);
    Vector* const there = frame.local<Vector>(0x50);
    Fighter* fighter = nullptr;
    frame.next_call(1);
    if (entity) {
        read_position(entity, there);
        frame.next_call(5);
        fighter = fighter_of(entity);
    } else target->read_place(there);
    if (kind != Beyond && fighter) {
        frame.next_call(2);
        if (!port::virtual_call<uint32_t>(fighter, 29, 0u, 0u)) return 0;
    }
    float radius = kUsualRadius;
    if (fighter) {
        frame.inside(2, [&] { share_bodies(n, fighter, 0); });
        there->y = float(x87(there->y) - kLower);
        frame.next_call(0);
        radius = float(port::virtual_call<x87>(fighter, 94));
    } else if (entity) {
        frame.next_call(0);
        if (const addr body = body_of_entity(entity)) {
            ignored = collidable_in(guest::ptr<void>(body));
            frame.next_call(0);
            auto* const capsule = port::virtual_call<Capsule*>(n, 59);
            frame.next_call(1);
            ignore_body(capsule, ignored);
            auto* const box = frame.local<zge::Box>(0xb0);
            frame.next_call(3);
            read_box(ignored, body, box);
            radius = float((x87(box->high.x) - box->low.x) * kHalf);
        }
    }
    float height, lift = 0;
    Vector way{float(x87(there->x) - m.place.x), 0, float(x87(there->z) - m.place.z), 0};
    float length = float(zge::square_root(x87(way.x) * way.x + x87(way.z) * way.z));
    if (is_none(length)) {
        length = 1;
        const Vector& ahead = m.axes.row[2];
        way = {-ahead.x, -ahead.y, -ahead.z, 0};
    }
    const auto ends = [&] {
        if (fighter) frame.inside(2, [&] { share_bodies(n, fighter, 1); });
        return found ? succeeds() : fails();
    };
    switch (kind) {
    case Shoulder: height = float(x87(radius) + 1.39999998f); break;
    case Middle: height = float(x87(radius) + 0.899999976f); break;
    case Above: height = float(x87(radius) + 1.49000001f); lift = 1; break;
    case FarAbove: height = float(x87(radius) + 1.57000005f); lift = 1.39999998f; break;
    case Beyond: height = 0; break;
    default: height = float(x87(radius) + 0.5f); lift = 0.800000012f; break;
    }
    frame.next_call(0);
    auto* const capsule = port::virtual_call<Capsule*>(n, 59);
    uint8_t* const phantom = capsule->phantom.get();
    Vector* const before = frame.local<Vector>(0x140);
    *before = place_of_phantom(phantom);
    const Vector offset = capsule->offset;
    Way* const to = frame.local<Way>(0xb0);
    to->most_overlap = kLower;
    to->start_distance = 1.1920929e-07f;
    Vector* const tries = frame.local<Vector>(0x160);
    scale(&tries[0], way, x87(kind == Behind ? 1.0f : -1.0f) / length);
    uint32_t next = 1;
    if (kind == Beside) {
        const int32_t angle = int32_t(float(x87(next_random() & 1 ? other_third : third) * 182.044449f));
        put(&tries[0], {-tries[0].x, -tries[0].y, -tries[0].z, 0});
        frame.next_call(3);
        turn_about_y(&tries[0], &tries[0], angle);
        frame.next_call(6);
        turn_about_y(&tries[1], &tries[0], angle);
        next = 2;
    }
    for (; next < kTries; ++next) vector_of_direction(&tries[next], next);

    Vector *const place = frame.local<Vector>(0x70), *const from = frame.local<Vector>(0x90), *const unit = frame.local<Vector>(0xd0);
    auto* const hit = frame.local<NearestHit>(0x230);
    auto* const contact = frame.local<FirstContact>(0x1f0);
    auto* const ray = frame.local<Ray>(0x110);
    for (uint32_t i = 0; i < kTries && !found; ++i) {
        const Vector& d = tries[i];
        const Vector near{float(x87(radius) * d.x + there->x), float(x87(radius) * d.y + there->y), float(x87(there->z) + float(x87(radius) * d.z)), 0};
        *from = {near.x + offset.x, near.y + offset.y, near.z + offset.z, 0 + offset.w};
        hit->begin(NearestHit::kWall);
        ray->filters[0] = 0;
        ray->filter = 0xf;
        Vector* const eyes = frame.local<Vector>(0xf0);
        frame.next_call(1);
        target->read_place(eyes);
        ray->from = {eyes->x, eyes->y, eyes->z, 0};
        ray->to = {near.x, float(x87(near.y) - float(eye_height)), near.z, 0};
        frame.next_call(0);
        void* const world = physics();
        frame.next_call(2);
        cast_ray(world, ray, hit);
        if (!hit->what) {
            place->x = float(x87(height) * d.x + there->x);
            place->y = float(x87(height) * d.y + there->y - lift);
            place->z = float(x87(there->z) + float(x87(height) * d.z));
            to->to = {place->x + offset.x, place->y + offset.y, place->z + offset.z, 0 + offset.w};
            contact->begin(guest::to_guest(capsule));
            frame.next_call(4);
            cast_phantom(phantom, from, to, contact);
            frame.next_call(2);
            set_phantom_place(phantom, before, 0);
            bool room = true;
            if (contact->found) {
                const float part = contact->part;
                const auto between = [&](float Vector::* k) { return (1 - part) * from->*k + part * to->to.*k; };
                const Vector end{between(&Vector::x), between(&Vector::y), between(&Vector::z), between(&Vector::w)};
                const Vector gone{end.x - from->x, end.y - from->y, end.z - from->z, 0};
                if (gone.z * gone.z + (gone.y * gone.y + gone.x * gone.x) < kNarrow) room = false;
                else put(place, {end.x - offset.x, end.y - offset.y, end.z - offset.z, 0});
            }
            if (room) {
                const Vector v{float(x87(place->x) - m.place.x), float(x87(place->y) - m.place.y), float(x87(place->z) - m.place.z), 0};
                length = float(zge::square_root(x87(v.x) * v.x + x87(v.z) * v.z + x87(v.y) * v.y));
                if (!is_none(length)) {
                    scale(unit, v, kOne / x87(length));
                    frame.next_call(3);
                    found = can_go(n, unit, length);
                }
            }
            contact->table = FirstContact::kEnded;
        }
        hit->table = kRayHitTable;
    }
    if (found) {
        frame.next_call(4);
        found = begin_way(n, unit, length, 0);
        forget_turn(m);
        if (found) return succeeds();
    }
    return ends();
}
// He vanishes, flies to the place, and goes on there with what the kind says.
// Command 8. Nothing that is rewritten starts it; the name says what it does: a blow throws him off his feet, he falls, lands and
// gets up. From standing and walking he only plays the short animation.
uint32_t NightcrawlerCommands::knocked_down_step(float) {
    enum : uint8_t { Starts, Reels, Falls, Lands, GetsUp, Staggers = 7 };
    constexpr uint32_t kShortBlow = 6, kRootedBlow = 8, kFalling = 9, kGettingUp = 0xa;
    constexpr uint32_t kHeld = 0x1f, kInAir = 6, kLanded = 7;          // states of the mover
    constexpr float kBlend = 0.1f, kEarliestCatch = 0.27f, kSlow = 0.1f, kLongestFall = 10.0f;
    Mover* const m = hero->mover.get();
    const auto nothing = [](float v) { return zge::float_absolute(v) < kNothing; };
    const auto grounded = [&] { return m->at_wall || at(m, 0x28c); };
    const auto stop = [&] {
        m->velocity.x = origin->x, m->velocity.y = origin->y, m->velocity.z = origin->z;
        at<float>(m, 0x440) = 0;
    };
    const auto rooted = [&](uint32_t animation) {
        port::virtual_call<void>(hero.get(), 28, animation, kBlend, 0u, kMoveByAnimation, at(hero.get(), 0xcd0), kMainLayer, 0u);
    };
    const auto fall = [&] {
        play_walk(kFalling, kBlend, 1);
        set_mover_state(hero.get(), kInAir);
    };
    const auto clear_objectives = [] { clear_objective_list(guest::ref<Ptr<uint8_t>>(kObjectives).get()); };
    switch (action) {
    case Starts: {
        *set_only_8dde7c = 0;
        guest::ref<uint8_t>(set_only_8dde7c.at + 4) = 1;
        const Vector& ahead = m->axes.row[2];
        if (!nothing(ahead.y)) {
            port::Temporary<Vector> flat;
            flat->x = ahead.x, flat->y = 0, flat->z = ahead.z;
            face(m, &*flat);
        }
        if (before.at[0] == Moving) {
            play_walk(kShortBlow, kBlend, 0);
            set_mover_state(hero.get(), kHeld);
            stop();
            change(1, Staggers);
            return 1;
        }
        rooted(kRootedBlow);
        set_mover_state(hero.get(), kHeld);
        // He turns to where the blow came from.
        const Vector& blow = at<Vector>(m, 0x320);
        if (!nothing(blow.x) || !nothing(blow.z)) {
            port::Temporary<Vector> back;
            back->x = -blow.x, back->y = 0, back->z = -blow.z;
            face(m, &*back);
        } else if (const uint32_t attacker = at(m, 0x334)) face_entity(m, attacker, 1);
        advance(1);
        return 1;
    }
    case Reels:
        if (!animation_finished(hero->model())) return 1;
        if (grounded()) change(1, Lands);
        else {
            fall();
            advance(1);
        }
        return 1;
    case Falls:
        if (grounded() || (since[1] > kEarliestCatch && (at(m, 0x2a0) || at(m, 0x294)) && at<float>(m, 0x440) < kSlow)) {
            advance(1);
            return 0;
        }
        if (since[1] > kLongestFall) {
            clear_objectives();
            change(1, 5);
        }
        return 1;
    case Lands:
        stop();
        set_mover_state(hero.get(), kLanded);
        rooted(kGettingUp);
        advance(1);
        return 1;
    case GetsUp:
        if (!animation_finished(hero->model())) {
            if (grounded()) return 1;
            if (since[0] == 0) {
                fall();
                change(1, Falls);
                return 1;
            }
        }
        clear_objectives();
        advance(1);
        return 1;
    case Staggers:
        if (!animation_finished(hero->model())) return 1;
        change(1, GetsUp);
        return 0;
    default: return 1;
    }
}
uint32_t NightcrawlerCommands::fly_to_place(float) {
    constexpr uint8_t kBegins = 0;
    Mover* const m = hero->mover.get();
    const auto starts = [&] {
        hero->stop_tail();
        begin_teleport();
    };
    const auto arrives = [&](uint32_t command, uint32_t then, uint32_t with) {
        change(0, command, then, with);
        return 0u;
    };
    const bool first = phase == kBegins, flies = phase == 1;
    switch (action) {
    case ToEdge: case ToEdgeBehind:
        if (first) {
            hero->stop_tail();
            at(hero->target.get(), 0xe8) |= 1;
            begin_teleport();
            advance(2);
        } else if (flies && has_arrived(m)) {
            if (!port::virtual_call<uint32_t>(this, 38) || (finds_next_wall(hero.get()) && grabs_next_wall(this))) return 0;
            falls_or_stands();
            return 0;
        }
        break;
    case Shoulder: case Middle: case Above: case FarAbove:
        if (first) {
            starts();
            advance(2);
        } else if (flies && has_arrived(m)) {
            if (action <= Middle) return arrives(Moving, Vaults, action != Shoulder);
            return arrives(Attacking, AirBlow, action == FarAbove);
        }
        break;
    case Beyond:
        if (first) {
            starts();
            change(2, 1);
        } else if (flies && has_arrived(m)) return arrives(Moving, Vaults, 2);
        break;
    case Behind: case Beside: case Beside + 1:
        if (first) {
            starts();
            since_relocation = 0;
            relocations = float(x87(relocations) + kOne);
            if (!attacks().slot<uint32_t>(19)) attacks().slot(20, attacks().slot<uint32_t>(13, 0u));
            advance(2);
        } else if (phase <= 3) {
            // A blow that is wanted on the way comes at once.
            const StackObject<Vector> direction;
            if (wants_kick(direction.get())) change(2, 3);
            if (wants_punch(direction.get())) change(2, 2);
            if (!has_arrived(m)) break;
            hero->set_used(Power::RelocatingAttack, 1);
            return phase == 2 || phase == 3 ? arrives(Attacking, AirBlow, phase) : arrives(Attacking, 0, 1);
        }
        break;
    default: break;
    }
    set_speed_of_game(0);
    return 1;
}
uint32_t NightcrawlerCommands::begins_blow(float reach, uint32_t command, uint32_t then) {
    const StackObject<Vector> direction;
    const uint32_t punches = wants_punch(direction.get()), kicks = wants_kick(direction.get());
    if (!punches && !kicks) return 1;
    TargetChoice& near = *hero->near_choice;
    look_for_targets(hero.get(), direction.get(), 0, reach);
    uint32_t target = port::virtual_call<uint32_t>(hero.get(), 51);
    if (!target) target = near.slot<uint32_t>(17, 0u);
    else if (!near.slot<uint32_t>(18, target)) target = 0;
    if (target) face_entity(hero->mover.get(), target, 1);
    else face_direction(hero.get(), direction.get(), 0);
    change(0, command, then, !punches);
    return 0;
}
uint32_t NightcrawlerCommands::begins_ground_blow() { return begins_blow(Teleport::target_radius, Moving, Vaults); }
uint32_t NightcrawlerCommands::begins_air_blow() { return begins_blow(Teleport::air_radius, Attacking, AirBlow); }
uint32_t NightcrawlerCommands::begins_teleport_blow(uint32_t punch, float punch_distance, uint32_t kick, float kick_distance) {
    const StackObject<Vector> direction;
    Vector* const d = direction.get();
    if (locks_and_punches(d) && teleport_beyond(d, punch, punch_distance)) return 0;
    if (locks_and_kicks(d) && teleport_beyond(d, kick, kick_distance)) return 0;
    if (wants_to_hit(d) && teleport_beyond(d, Beyond, 0)) return 0;
    return !(wants_relocation(d) && teleport(d, Behind, 0));
}
uint32_t NightcrawlerCommands::begins_teleport_blow_on_ground() { return begins_teleport_blow(Shoulder, 1.39999998f, Middle, 0.899999976f); }
uint32_t NightcrawlerCommands::begins_teleport_blow_in_air() { return begins_teleport_blow(Above, 1.49000001f, FarAbove, 1.57000005f); }
// What he does on a wall in front of him depends on its marks and on the direction in which he looks.
uint32_t NightcrawlerCommands::begins_climbing() {
    constexpr uint16_t kShadow = 5;
    seconds_of_step();
    if (finds_wall(hero.get()) != 1) return 1;
    Mover* const m = hero->mover.get();
    const auto mark = [&](uint32_t offset) { return at<uint16_t>(m, offset); };
    uint32_t how;
    if (mark(0x45e)) {
        if (mark(0x45e) != kShadow) return 1;
        how = 0x14;
    } else if (mark(0x45c)) how = 0xb;
    else if (mark(0x45a)) {
        const Vector &ahead = m->axes.row[2], &n = at<Vector>(m, 0x490);
        const float towards = float(x87(ahead.z) * n.z + x87(ahead.y) * n.y + x87(ahead.x) * n.x);
        how = zge::absolute(towards) < kHalf ? 0xd : move_stick[0] == 0 && move_stick[1] == 0 ? 0xc : 0xe;
    } else return 1;
    change(0, Climbing, how);
    at(hero->target.get(), 0xb0) = at(m, 0x460);
    return 0;
}
} // namespace xmn::heroes
