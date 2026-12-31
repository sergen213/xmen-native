#include "world/sound_play.h"
#include "world/anim_object.h"
#include "world/sights.h"
#include "world/weapons_ray.h"
#include "zge/animation.h"
#include "zge/object_lights.h"
#include "zge/graphic_object.h"
#include "world/sound_slot.h"
#include "heroes/nightcrawler.h"
#include "zge/physics_world.h"
#include "port/frame.h"
#include "heroes/mission.h"
#include "heroes/targets.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kOne = 1, kFull = 100, kThousand = 1000, kThousandth = 0.001f, kHalf = 0.5f;
struct ShadowTuning {
    static constexpr original::Tuning<float> heal_rate{0x8c73d8}, heal_delay{0x8c73f0}, attack_pause{0x8c7c30};
    static constexpr original::Tuning<uint8_t> shows_target{0x8c7894}, stiff_tail{0x8c7aec};
};
uint8_t* hint_panel() { return guest::ref<Ptr<uint8_t>>(original::kHintPanel).get(); }
void set_light(Entity* who, float red, float green, float blue) {
    const port::Temporary<Vector> light;
    light->x = red;
    light->y = green;
    light->z = blue;
    xmn::zge::set_light_colour(guest::ptr<zge::GraphicObject>(original::model_of(who)), &*light);
}
void restart_cloth(zge::Cloth* cloth, uint32_t* state) {
    if (!cloth) return;
    if (*state == zge::Cloth::On) *state = zge::Cloth::Starts;
    if (*state != zge::Cloth::Starts) return;
    zge::settle_cloth(cloth);
    *state = zge::Cloth::On;
}
void place_on_bone(const zge::ClothPoint& p, const Vector* to) { original::point_on_bone(p.object.value, p.bone.value, &p.on_bone, const_cast<Vector*>(to), 0); }
template <class F> void for_free_points(zge::Cloth* cloth, F&& f) {
    for (zge::ClothPoint* p = cloth->points.get(); p; p = p->next.get())
        if (p->fixed != 1) f(*p);
}
} // namespace

// ---- commands -------------------------------------------------------------------------------------------------------------
bool NightcrawlerCommands::hangs_hidden() {
    if (current == Moving) return (action == 0x12 && phase == 4) || action == 0x14;
    return current == Climbing && (action == 0xf || action == 0x10 || action == 0x16);
}
uint32_t NightcrawlerCommands::teleports() { return current == Moving && action == 0xc && phase == 2; }
uint32_t NightcrawlerCommands::is_being_hit() { return current == Moving ? action == 0xe : current == Attacking && (action == 0xc || action == 0xd); }
uint32_t NightcrawlerCommands::recoils(uint32_t, uint32_t) {
    if (!(since_attacked < ShadowTuning::attack_pause) || current == kDying) return 0;
    if (current == Attacking && action == 0xb && phase <= 1) return hero->combo->step < 2;
    return 1;
}
uint32_t NightcrawlerCommands::begins_jump_attack() { return current == Attacking && action == 0xb && phase == 1 && hero->combo->step == 0; }
x87 NightcrawlerCommands::cooldown() {
    const x87 left = (hero->value_of_upgrade(4) * kThousandth - since_teleport) * kThousand;
    return left > kNothing ? left : x87(0);
}

// ---- tail and clothes ---------------------------------------------------------------------------------------------------------
void Nightcrawler::stop_tail() {
    if (tail && tail_state) tail_state = zge::Cloth::Off;
}
void Nightcrawler::start_tail() {
    if (!tail || tail_state) return;
    zge::settle_cloth(tail.get());
    tail_state = zge::Cloth::Starts;
}
void Nightcrawler::restart_tail() { restart_cloth(tail.get(), &tail_state); }
void Nightcrawler::stop_coat() {
    if (coat && coat_state) coat_state = zge::Cloth::Off;
}
void Nightcrawler::restart_coat() {
    if (!coat || coat_state != zge::Cloth::Starts) return;
    zge::Cloth* const cloth = coat.get();
    const port::Temporary<Quaternion> straight;
    original::identity(&*straight);
    for (zge::ClothBone* bone = cloth->bones.get(); bone; bone = bone->next.get()) xmn::zge::set_turn(guest::ptr<zge::BonePose>(bone->pose.value), &*straight);
    const uint32_t skeleton = cloth->object.value;
    xmn::zge::mark_changed(guest::ptr<zge::SceneObject>(skeleton));
    original::update_places(skeleton);
    for (zge::ClothHull* h = cloth->hulls.get(); h; h = h->next.get())
        for (zge::ClothPlane* plane = h->planes.get(); plane; plane = plane->next.get()) zge::place_cloth_plane(cloth, plane);
    coat_state = zge::Cloth::Starts;
    original::update_places(skeleton);
    zge::settle_cloth(coat.get());
    coat_state = zge::Cloth::On;
}
// Every point is pulled to its bone. Afterwards the tail moves only as far as `tail_freedom` allows.
void Nightcrawler::update_tail(float seconds) {
    static const float kStrength = 20, kMost = 20;
    if (!tail) return;
    const Frame frame = Frame::aligned(0x50);
    if (tail_state == zge::Cloth::Starts) frame.inside(0, [&] { restart_tail(); });
    if (tail_state != zge::Cloth::On) return;
    const uint32_t me = model();
    frame.next_call(1);
    original::refresh_pose(me);
    const StackVector goal{Vector{}};
    const Vector& at = *goal.get();
    for_free_points(tail.get(), [&](zge::ClothPoint& p) {
        frame.next_call(5);
        place_on_bone(p, &at);
        const float mass = p.mass;
        const x87 dx = x87(at.x) - p.place.x, dy = x87(at.y) - p.place.y;
        const float dz = float(x87(at.z) - p.place.z);
        const float px = float(float(mass * dx) * x87(kStrength)), py = float(mass * dy * kStrength), pz = float(x87(mass) * dz * kStrength);
        x87 x = x87(mass) * px;
        float y = float(x87(mass) * py);
        const x87 z_long = x87(mass) * pz;
        float z = float(z_long);
        const x87 length = zge::square_root(z_long * z + x87(y) * y + x * x);
        if (length > kMost) {
            const float shorter = float(x87(kOne) / length);
            x = x * shorter * kMost;
            y = float(x87(float(x87(shorter) * y)) * kMost);
            z = float(x87(float(x87(shorter) * z)) * kMost);
        }
        p.force.x = float(x);
        p.force.y = y;
        p.force.z = z;
    });
    zge::simulate_cloth(tail.get(), seconds, 0, 1);
    for_free_points(tail.get(), [&](zge::ClothPoint& p) {
        frame.next_call(5);
        place_on_bone(p, &at);
        const float freedom = tail_freedom;
        p.place.x = float((x87(p.place.x) - at.x) * freedom + at.x);
        p.place.y = float((x87(p.place.y) - at.y) * freedom + at.y);
        p.place.z = float((x87(p.place.z) - at.z) * freedom + at.z);
    });
    zge::finish_cloth(tail.get());
}
// Points that are farther than ten centimetres from their bone come back to that distance.
void Nightcrawler::update_clothes(float seconds, zge::Cloth* cloth, uint32_t* state) {
    static const float kReach = 0.1f, kBounce = 1.7f;
    if (!cloth) return;
    const Frame frame = Frame::aligned(0x50);
    if (*state == zge::Cloth::Starts) {
        if (cloth == clothes[0].get()) frame.inside(0, [&] { restart_cloth(cloth, &clothes_state[1]); });
        else if (cloth == clothes[1].get()) frame.inside(0, [&] { restart_cloth(cloth, &clothes_state[0]); });
    }
    if (*state != zge::Cloth::On) return;
    zge::simulate_cloth(cloth, seconds, 0, 0);
    const StackVector goal{Vector{}};
    const Vector& at = *goal.get();
    for_free_points(cloth, [&](zge::ClothPoint& p) {
        frame.next_call(5);
        place_on_bone(p, &at);
        float x = float(x87(p.place.x) - at.x), y = float(x87(p.place.y) - at.y);
        const x87 z_long = x87(p.place.z) - at.z;
        const float z_short = float(z_long);
        const x87 length = zge::square_root(z_long * z_short + x87(y) * y + x87(x) * x);
        if (!(length > kReach)) return;
        const x87 shorter = kOne / length;
        x = float(x * shorter);
        y = float(y * shorter);
        const x87 z = shorter * z_short;
        const x87 outwards = z * p.velocity.z + x87(y) * p.velocity.y + x87(x) * p.velocity.x;
        if (outwards > 0) {
            const x87 back = -(outwards * kBounce);
            const float by = float(back * y), bz = float(back * z);
            p.velocity.x = float(x * back + p.velocity.x);
            p.velocity.y = float(x87(by) + p.velocity.y);
            p.velocity.z = float(x87(bz) + p.velocity.z);
        }
        const float rz = float(z * kReach);
        p.place.x = float(x87(x) * kReach + at.x);
        p.place.y = float(x87(y) * kReach + at.y);
        p.place.z = float(x87(at.z) + rz);
    });
}

// ---- teleporting ---------------------------------------------------------------------------------------------------------------
void Nightcrawler::vanish(uint32_t how, uint32_t kind) {
    Frame::plain(4).next_call(4);
    heroes::vanish(this, kind, 1, how);
    xmn::zge::set_mode_of(guest::ptr<zge::GraphicObject>(original::model_of(this)), 0);
    shadow_flags |= Vanished;
}
void Nightcrawler::appear() {
    heroes::appear(this);
    xmn::zge::set_mode_of(guest::ptr<zge::GraphicObject>(original::model_of(this)), 1);
    shadow_flags &= ~Vanished;
}
void* Nightcrawler::teleport_target() {
    if (!controls()->teleports()) return nullptr;
    const port::addr chosen = port::virtual_call<port::addr>(vault_targets.get(), 19);
    return chosen ? guest::ref<Ptr<uint8_t>>(chosen + 0xc).get() : nullptr;
}
void Nightcrawler::end_teleport_picture() {
    if (picture_request) {
        zge::operator_delete(picture_request.get());
        picture_request = {};
    }
    destroy_teleport_smoke();
    if (!teleport_picture) return;
    --guest::ref<uint32_t>(guest::to_guest(teleport_picture.get()) + 0x10c);
    original::forget_picture(&teleport_picture);
}
void Nightcrawler::show_teleport_target(float) {
    uint8_t* const picture = teleport_picture.get();
    if (!picture) return;
    if (!ShadowTuning::shows_target || !is_allowed(Power::Teleport) || !target->found) {
        if (xmn::world::effect_runs(guest::to_guest(picture))) original::show_picture(picture, 0);
        return;
    }
    const Vector place = target->place;
    if (!xmn::world::effect_runs(guest::to_guest(picture))) original::show_picture(picture, 1);
    Vector& at = guest::ref<Vector>(guest::to_guest(picture) + 0x70);
    at.x = place.x;
    at.y = place.y;
    at.z = place.z;
    picture[0x91] |= 2;
}

// ---- shadows, health -------------------------------------------------------------------------------------------------------------
void Nightcrawler::play_scene(uint32_t name) {
    const void* const definition = original::find_director(name);
    if (!definition) return;
    Director* const d = new_free_director(definition);
    d->is_kept = 0;
    d->model = model();
    d->start();
}
// The sound of sliding down a pole: a player of loops inside the object that plays it.
void play_climbing(uint8_t* playing, uint8_t* sounds, uint32_t on, const Vector* where, const Vector* velocity, uint32_t material) {
    auto* const player = reinterpret_cast<world::LoopPlayer*>(playing + 0x94);
    if (on) xmn::world::VoiceSlot::forget(&player->start);
    else {
        xmn::world::VoiceSlot::forget(&player->ends[0]);
        xmn::world::VoiceSlot::forget(&player->ends[1]);
    }
    xmn::world::LoopPlayer::update(player, reinterpret_cast<const world::SoundSet*>(sounds + 0xc8), uint8_t(on), reinterpret_cast<const world::Vec*>(where),
        reinterpret_cast<const world::Vec*>(velocity), 0, 1, &player->start, &player->ends[0], &player->ends[1], material, 1, 0);
}

void Nightcrawler::enter_shadow() {
    ++shadows;
    play_scene("Shadow_Hiding_Zone_Enter"_id);
}
void Nightcrawler::leave_shadow() {
    if (shadows) --shadows;
    play_scene("Shadow_Hiding_Zone_Exit"_id);
}
uint32_t Nightcrawler::hidden() { return shadows || healing_shadows || controls()->hangs_hidden(); }
void Nightcrawler::delay_healing() { until_healing = ShadowTuning::heal_delay; }
void Nightcrawler::heal(float seconds) {
    if (shadow_flags & Heals) return;
    shadow_flags |= Heals;
    const float rate = ShadowTuning::heal_rate;
    const float healed = float(x87(rate) * seconds + health.current());
    const x87 most = health.maximum();
    set_health(most > healed ? healed : float(most));
}
x87 Nightcrawler::value_of_upgrade(uint32_t which) { return original::tuning_array<float>(original::kNightcrawlerUpgrades, upgrade_of(who, which) + which * 6); }
float Nightcrawler::teleport_reserve() {
    if (!is_allowed(Power::Heal)) return 0;
    const float whole = float(value_of_upgrade(4));
    if (zge::absolute(whole) < kNothing) return kFull;
    const float part = float(x87(kOne) / whole);
    const x87 percent = (kOne - controls()->cooldown() * part) * kFull;
    if (!(percent < kFull)) return kFull;
    return percent > 0 ? float(percent) : 0.0f;
}
void Nightcrawler::show_mood() {
    const int32_t now = hidden() ? Hidden : xmn::world::is_seen(reinterpret_cast<world::SightManager*>(original::senses()), this) ? Unseen : Seen;
    if (mood == now) return;
    original::show_mood(now);
    mood = now;
}
void Nightcrawler::show_hint(bool can_teleport) {
    constexpr uint32_t kButtonHint = 2, kHide = 0xb;
    port::Temporary<uint32_t> shown;
    const bool any = original::shown_hint(hint_panel(), &*shown);
    const NightcrawlerCommands* const c = controls();
    if (c->current == 0 && c->action == 0x12) return;
    uint32_t hint = 0;
    if (hint_zones && c->near_target) hint = kButtonHint;
    else if (mood == Seen && can_teleport) {
        const float now = float(health.current());
        if (now / health.maximum() < kHalf) hint = kHide;
    }
    if (hint && !(any && *shown == hint)) original::show_hint_panel(hint_panel(), hint);
}

// ---- fighting --------------------------------------------------------------------------------------------------------------------
void Nightcrawler::reset_attacks() {
    if (combo) combo->reset();
    Hero::reset_attacks();
}
void Nightcrawler::award(Fighter* victim, float damage) {
    uint32_t points = points_of_class(rank_of(damage));
    if (victim->health.current() <= 0) points += points_of(victim->definition->name);
    original::add_points(original::kScore, points);
}
void Nightcrawler::set_punch_radius(float radius) { punch_shape->radius = radius; }
void Nightcrawler::play_sound(uint32_t series, const Vector* place, const Vector* velocity, uint32_t surface, uint32_t, Entity* other, uint32_t which) {
    const uint32_t sounds = combo->sounds_of(series);
    if (!sounds) return;
    const port::Temporary<SoundRequest> request;
    request->sounds = sounds;
    request->place = {guest::to_guest(place)};
    request->velocity = {guest::to_guest(velocity)};
    request->normal = {};
    request->surface = surface;
    request->model = model();
    request->other_model = other ? other->model() : 0;
    request->which = which;
    effects_of(this)->play(&*request, true);
}
// Collects what hits him; the mover works it off in the next step.
uint32_t Nightcrawler::take_damage(const Damage* damage) {
    Blow& blow = guest::ref<Blow>(guest::to_guest(mover.get()) + 0x300);
    port::virtual_call<void>(&health, 8, damage);
    ++blow.count;
    blow.amount = float(x87(damage->amount) + blow.amount);
    const auto add = [](Vector& to, const Vector& v) {
        to.x = float(x87(v.x) + to.x);
        to.y = float(x87(v.y) + to.y);
        to.z = float(x87(v.z) + to.z);
    };
    if (const HitPlace* const hit = damage->hit.get()) {
        add(blow.place, hit->place);
        const auto none = [](float a, float b) { return zge::absolute(float(x87(a) - b)) < kNothing; };
        const Vector& o = *original::origin;
        const bool first = none(blow.direction.x, o.x) && none(blow.direction.y, o.y) && none(blow.direction.z, o.z);
        add(blow.direction, first ? hit->normal : hit->direction);
    } else if (const Vector* const at = position()) add(blow.place, *at);
    blow.attacker = guest::to_guest(damage->attacker.get());
    blow.kind = uint8_t(damage->kind);
    if (damage->kind == 6 && damage->source && damage->source->kind == 8) blow.reaction = "Knockdown"_id;
    else blow.reaction = damage->attack ? damage->attack->reaction : 0;
    return 1;
}

// ---- animation, commands --------------------------------------------------------------------------------------------------------
void Nightcrawler::make_commands() {
    void* const room = zge::operator_new(0x7c0);
    commands = keep(room ? original::make_nightcrawler_commands(room, this) : nullptr);
}
void Nightcrawler::pair_bones() { bone_pairs = original::pair_bones(model(), original::kHairBones); }
uint32_t Nightcrawler::is_striking() {
    const NightcrawlerCommands* const c = controls();
    return c->current == 0 ? c->action == 0xc : c->current == NightcrawlerCommands::Attacking && c->action == 0xb;
}
uint32_t Nightcrawler::body_he_climbs() {
    constexpr uint32_t kVerticalPole = 0xf;
    if (mover->state != kVerticalPole) return 0;
    const uint32_t object = guest::ref<uint32_t>(guest::to_guest(mover.get()) + 0x460);
    if (!object) return 0;
    const port::addr found = original::body_of_node(object);
    return found ? guest::ref<uint32_t>(found + 0x14) : 0;
}
uint32_t Nightcrawler::play_animation(const uint32_t* animation, float blend, uint32_t mode, uint32_t stepped, uint32_t context, uint32_t layer, float skip) {
    if (!Hero::play_animation(animation, blend, mode | 4, stepped, context, layer, skip)) return 0;
    if (context == root_motion) original::start_root_motion(this, animation, context);
    return 1;
}

// ---- messages --------------------------------------------------------------------------------------------------------------------
void Nightcrawler::create_parts() {
    const auto make = [&](uint32_t size, auto&& construct) {
        void* const room = zge::operator_new(size);
        return room ? construct(room) : nullptr;
    };
    target = keep(make(0xf0, [&](void* r) { return reinterpret_cast<Target*>(static_cast<TeleportList*>(r)->construct_for(this)); }));
    vault_targets = keep(make(0xa0, [&](void* r) { return reinterpret_cast<List*>(static_cast<AttackList*>(r)->construct_for(this)); }));
    vault_choice = keep(make(0x70, [&](void* r) { return static_cast<TargetChoice*>(r)->construct(); }));
    near_choice = keep(make(0x80, [&](void* r) { return static_cast<TargetChoice*>(r)->construct_for(this); }));
    target_pictures = keep(make(0x14, [&](void* r) { return static_cast<TargetPictures*>(r)->construct(this); }));
    Frame::aligned(0x30).inside(0, [] { make_edges(); }); // the frame of receive_message
    make_grab_targets();
}
void Nightcrawler::reset_parts() {
    constexpr uint32_t kSilence = 0x53a0c;
    const port::Temporary<Voice> silence;
    original::make_voice(&*silence, 0);
    xmn::world::NamedSound::set(reinterpret_cast<world::NamedSound*>(&*silence), kSilence, 0, 1);
    xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(guest::to_guest(this) + 0x50), reinterpret_cast<const world::NamedSound*>(&*silence));
    xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(guest::to_guest(this) + 0x58), reinterpret_cast<const world::NamedSound*>(&*silence));
    tail_state = coat_state = zge::Cloth::Starts;
    set_health(float(health.maximum()));
    original::show_health(1, 100, 0, 0, 0);
    set_light(this, 1, 1, 1);
    original::reset_nightcrawler_commands(controls());
    shadow_flags &= Vanished | 2;
    xmn::world::NamedSound::destruct(reinterpret_cast<world::NamedSound*>(&*silence));
}
// The animation tells when a fist or foot is out. It whistles then, or when it has met nobody.
void Nightcrawler::swing(const port::addr* event) {
    if (!event) {
        if (!(swinging_limbs & 1)) {
            swinging_limbs |= 0x3f;
            shadow_flags &= ~HitSomething;
            return;
        }
        swinging_limbs = 0;
        if (shadow_flags & HitSomething) return;
        const StackVector still{Vector{}};
        play_sound(combo->now, position(), still.get(), 0, 0, nullptr, 2);
        return;
    }
    const uint32_t number = *original::field(event[1], 0x54674, 0);
    const uint32_t limb = limb_of_event(number);
    if (!is_start_event(number)) {
        swinging_limbs &= ~(1u << (limb & 31));
        return;
    }
    swinging_limbs |= 1u << (limb & 31);
    original::play_voice(guest::ptr<Voice>(guest::to_guest(sounds) + 0x14), guest::to_guest(position()), 0, 0, 1);
}
uint32_t Nightcrawler::receive_message(uint32_t message, const port::addr* arguments) {
    constexpr uint32_t kCreate = 1, kAnswersNo = 0x17b87a9, kIsTeleportingTo = 0x17b87ad, kAnswersYes = 0x17b87c4, kLeavesHealingShadow = 0x4a014e5, kEntersHealingShadow = 0x844e5a5;
    constexpr uint32_t kSwing = 0x55e4cfb, kReset = 0x8fc405b, kInterrupt = 0xf10e67f;
    switch (message) {
    case kCreate: create_parts(); [[fallthrough]];
    case kReset: reset_parts(); return 1;
    case kAnswersNo: return 0;
    case kIsTeleportingTo:                         // without an argument: to anybody
        if (arguments ? guest::to_guest(teleport_target()) == guest::to_guest(arguments) : controls()->teleports() != 0) return 1;
        break;
    case kAnswersYes: return 1;
    case "IGC_Enable"_id:
    case "IGC_disable"_id:
        if (shadow_flags & Vanished) appear();
        break;
    case kLeavesHealingShadow:
        if (--healing_shadows) return 1;
        set_light(this, 1, 1, 1);
        play_scene("Shadow_Healing_Zone_Exit"_id);
        return 1;
    case kEntersHealingShadow:
        if (++healing_shadows != 1) return 1;
        set_light(this, 0.5f, 2, 0.7f);
        play_scene("Shadow_Healing_Zone_Enter"_id);
        return 1;
    case kSwing: swing(arguments); return 1;
    case kInterrupt: combo->flags |= MeleeCombo::Interrupted; break;
    }
    return Hero::receive_message(message, arguments);
}

// ---- every step ------------------------------------------------------------------------------------------------------------------
void Nightcrawler::update(float seconds) {
    const Frame frame = Frame::aligned(0x40);
    shadow_flags &= ~(Heals | WasHurt);
    NightcrawlerCommands* const c = controls();
    const auto aim = [&](const Vector& at) {
        target->direction.x = at.x;
        target->direction.y = at.y;
        target->direction.z = at.z;
        frame.next_call(0);
        port::virtual_call<void>(target.get(), 16);
        return target->found;
    };
    // While he fights on the spot he would teleport upwards first.
    const bool straight_up = c->current == NightcrawlerCommands::Attacking && (c->action == 1 || c->action == 6) && !(mover->velocity.y > kNothing) && c->move_stick[1] == 0 && c->move_stick[0] == 0;
    if (!straight_up || !aim(guest::ref<Vector>(original::kUp))) {
        const StackVector direction{Vector{}};
        frame.next_call(1);
        original::choose_teleport_direction(c, const_cast<Vector*>(direction.get()));
        aim(*direction.get());
    }
    obey(frame, seconds);
    static const float kStands = 1.1920929e-07f;
    if (zge::absolute(float(original::speed_of_time())) <= kStands || !zge::physics_runs()) {
        frame.next_call(1);
        port::virtual_call<void>(this, 80, seconds);
    }

    if (until_healing > kNothing) until_healing = float(x87(until_healing) - seconds);
    else if (mood == Hidden) {
        const float most = float(health.maximum());
        if (!(zge::absolute(float(health.current() - most)) < kNothing)) heal(seconds);
    }
    const bool heals = shadow_flags & Heals;
    if (heals && !(shadow_flags & HealingShown)) original::show_healing(original::hero_panel());
    else if (!heals && shadow_flags & HealingShown) original::hide_healing(original::hero_panel());
    heal_sound_flags = uint8_t((heal_sound_flags & ~1) | heals);

    const float reserve = teleport_reserve();
    frame.next_call(5);
    original::show_health(1, reserve, 0, 0, 0);
    const bool ready = zge::absolute(float(x87(reserve) - kFull)) < kNothing;
    show_mood();
    show_hint(ready);
    if (ready && !(shadow_flags & CanTeleport)) original::show_teleport_ready(original::hero_panel(), 1);
    shadow_flags = (shadow_flags & ~CanTeleport) | (ready ? uint32_t(CanTeleport) : 0u);
    frame.next_call(1);
    port::virtual_call<void>(this, 88, seconds);

    if (ShadowTuning::stiff_tail) stop_tail();
    frame.inside(1, [&] { update_tail(seconds); });
    frame.inside(3, [&] { update_clothes(seconds, clothes[0].get(), &clothes_state[1]); });
    frame.inside(3, [&] { update_clothes(seconds, clothes[1].get(), &clothes_state[0]); });
    if (zge::Cloth* const cloth = trouser_legs[1].get()) {
        if (left_leg_state == zge::Cloth::Starts) {
            if (cloth == trouser_legs[0].get()) frame.inside(0, [&] { restart_cloth(cloth, &right_leg_state); });
            else frame.inside(0, [&] { restart_cloth(cloth, &left_leg_state); });
        }
        if (left_leg_state == zge::Cloth::On) {
            zge::simulate_cloth(cloth, seconds, 0, 0);
        }
    }
    if (zge::Cloth* const cloth = trouser_legs[0].get()) {
        if (right_leg_state == zge::Cloth::Starts) frame.inside(0, [&] { restart_cloth(cloth, &right_leg_state); });
        if (right_leg_state == zge::Cloth::On) {
            zge::simulate_cloth(cloth, seconds, 0, 0);
        }
    }
    if (coat) {
        if (coat_state == zge::Cloth::Starts) restart_coat();
        if (coat_state == zge::Cloth::On) {
            zge::simulate_cloth(coat.get(), seconds, 0, 0);
        }
    }

    static const float kFastestJumpAttack = 11;    // upwards
    if (controls()->begins_jump_attack() && !(mover->velocity.y < kFastestJumpAttack)) mover->velocity.y = kFastestJumpAttack;

    move(frame, 0x20, seconds);

    // ---- sounds
    const Vector* const place = position();
    const uint32_t slides = shadow_flags & SlidesDownPole ? 1 : 0;
    if ((climb_sound_flags & 1u) != slides) {
        const port::addr ground = guest::to_guest(mover.get()) + 0x280;
        frame.next_call(6);
        play_climbing(playing, sounds, slides, place, nullptr, xmn::world::material_of_ground(guest::ref<uint32_t>(ground + 0x74), guest::ref<uint32_t>(ground + 0x70)));
    }
    const bool alive = health.current() > 0;
    const port::addr steps = guest::to_guest(this) + 0x80;
    if (alive) xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x14));
    else {
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x1c));
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(steps + 0x24));
    }
    frame.next_call(12);
    original::update_steps(steps, guest::to_guest(this) + 0x4c, alive, position(), 0, 0, 1, steps + 0x14, steps + 0x1c, steps + 0x24, 0, 1, 0);
    frame.next_call(4);
    original::play_teleport(playing, sounds, shadow_flags & Vanished, place, 0);
    frame.next_call(4);
    original::play_shadow(playing, sounds, shadows != 0, place, 0);
    frame.next_call(4);
    original::play_healing(playing, sounds, seconds, place, 0);
    shadow_flags = (shadow_flags & ~HealingShown) | (shadow_flags & Heals ? uint32_t(HealingShown) : 0u);
}
} // namespace xmn::heroes
