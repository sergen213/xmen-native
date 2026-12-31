// Messages of scripts, of animations and of other entities to an enemy.
#include "zge/animation.h"
#include "zge/scene.h"
#include "world/target.h"
#include "world/ai_task.h"
#include "world/anim_object.h"
#include "world/behavior_tree.h"
#include "world/entity_life.h"
#include "world/task_runner.h"

namespace xmn::world {
using zge::name_hash;
namespace {
// Names whose text is not known are numbers here.
constexpr uint32_t kGiveWantedTarget = 1, kStopSpawner = 2, kAskPosition = 0x17b87a9, kThrow = 0x17b87aa, kDrop = 0x17b87af, kObeyVelocity = 0x17b87b0,
    kAttackComes = 0x17b87b3, kFallDown = 0x17b87b5, kVortex = 0x17b87c5, kAskTarget = 0x17b87cb, kAskTeam = 0x17b87cd, kStartTracer = 0x3ded1d4,
    kUnknownMark1 = 0x3e68b24, kTeleportMark = 0x44f6dc4, kWeaponMark = 0x55e4cfb, kGunMark = 0x6041e54, kEndTracer = 0x7a3b074, kStepMark = 0x8eb2e90,
    kWeaponMarkOfType = 0x8fc405a, kVulnerableMark = 0x994246b, kLightMark = 0xbd25294, kIgnored1 = 0xdc2d6b7, kIgnored2 = 0xe0dacb4, kUnknownMark2 = 0xe3d6404,
    kContinueCombo = 0xf10e67f, kVoiceMark = 0xf431a44;
constexpr uint32_t kReactionMessage = 0x463b8bb;
constexpr uint32_t kDefenceBehaviors = 0xe040;

struct Mark { union { float time; addr first; }; addr fields; }; // of an animation
struct ThrowOrder { Vec velocity, unknown_10; uint32_t unknown_20; Ptr<const char> animations[3]; uint32_t kept_by_thrown; };
struct VelocityOrder { Vec velocity; float time; uint32_t sets_extra_flag; };
static_assert(offsetof(ThrowOrder, animations) == 0x24 && offsetof(VelocityOrder, time) == 0x10);

bool dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
const Vec* voice_place(AIEntity* e) { return world::voice_place(e, e->voice_bone); }
uint32_t voice_of(AIEntity* e) { const AIDefinition* const d = e->definition.get(); return d ? d->voice : 0; }
uint8_t field(const Mark* m, uint32_t name) { return *original::mark_field(m->fields, name, 0); }

template <class E> void tell_task(AIEntity* e, addr table, E event) {
    port::Temporary<E> at;
    *at = event;
    at->table = table;
    runner_event(e->tasks.get(), e, &*at);
    end_event(reinterpret_cast<Event*>(&*at));
}
void pause_lights(AIEntity* e, int runs) {
    for (int32_t i = 0; i < e->weapon_count; ++i)
        if (const addr light = e->weapons.get()[i]->lights[0]) original::turn_effect(light, runs);
}
struct Limb { uint32_t bone; uint8_t on, unused[3]; };
template <class F> uint32_t with_limb(AIEntity* e, const Mark* m, F f) {
    const uint8_t part = field(m, name_hash(0, "PART"));
    port::Temporary<Limb> limb;
    if (e->call<int>(47, part, &limb->bone, &limb->on)) f(limb->on, limb->bone);
    return 1;
}
uint32_t thrown(AIEntity* e, const ThrowOrder* order) {
    if (e->tasks->current == uint32_t(Task::Teleport) || dead(e)) return 1;
    const AIDefinition* const d = e->definition.get();
    for (uint32_t i = 0; i < 3; ++i) e->thrown_animations[i] = order->animations[i] ? name_hash(d->animation_set, order->animations[i].get()) : 0;
    e->from_throw_order = order->kept_by_thrown;
    e->set_nearby_position(&order->velocity);
    e->flags_50c |= AIEntity::Thrown;
    e->landing_time = 0.100000001f;
    Ptr<TaskData> task = {original::construct_thrown_task(take(original::task_pool()), order, d->ragdoll_touches)};
    add_task(e->tasks.get(), Task::Unknown1b, task.get());
    release(task);
    return 1;
}
// An attack is on its way: defends itself, or lets the running task answer.
uint32_t message_of_target(AIEntity* e, uint32_t name, void* data) {
    const port::Deeper inner(port::AlignedFrame(16, 0x40).depth(8));
    return uint32_t(Target::message(reinterpret_cast<Target*>(e), name, data));
}
uint32_t attack_comes(AIEntity* e, AttackNotice* attack) {
    if (e->flags_504 & AIEntity::AttackAnswered) return 1;
    e->flags_504 |= AIEntity::AttackAnswered;
    if (e->flags_504 & AIEntity::IgnoresAttacks || e->vulnerable) return 1;
    const uint32_t defence = e->call<uint32_t>(43, attack);
    BehaviorTree* const behaviors = e->behaviors.get();
    if (defence && defence != 4) {
        if (defence <= 3 && e->blocking == defence) return 1;
        if (defence == 5) {                                // probably it was meant to end a running block as well: it is never 1 here
            e->blocking = 0;
            behaviors->mask |= kDefenceBehaviors;
            return 1;
        }
        behaviors->current = {};
        behaviors->mask &= ~e->reaction->mask;
        e->blocking = defence;
        if (const char* const text = e->reaction ? e->reaction->message.get() : nullptr) {
            struct Words { uint32_t name, always_1; addr attack; Message message; };
            port::Temporary<Words> w;
            w->name = name_hash(0, text);
            w->always_1 = 1;
            w->attack = guest::to_guest(attack);
            w->message = {kReactionMessage, guest::to_guest(&w->name)};
            tree_message(behaviors, 0xdc2d6b5, &w->message);
        }
    }
    EntityEvent event{};
    event.other = {attack->other};
    tell_task(e, original::kAboutToBeAttackedEvent, event);
    return message_of_target(e, kAttackComes, attack);
}
uint32_t weapon_mark(AIEntity* e, const Mark* m, uint32_t name) {
    AnimationEvent event{};
    event.kind = field(m, name);
    e->call<void>(46, event.kind, m->time);
    tell_task(e, original::kAttackCheckEvent, event);
    return 1;
}
uint32_t start_tracer(AIEntity* e, const Mark* m) {
    struct Tracer { addr model; uint32_t name, figure; };
    const uint32_t name = xmn::zge::event_number(guest::ptr<const zge::AnimationEvent>(m->fields), name_hash(0, "TracerName")), figure = xmn::zge::event_number(guest::ptr<const zge::AnimationEvent>(m->fields), 0x57a4a0a);
    if (!name || !figure) return 1;
    port::Temporary<Tracer> tracer;
    *tracer = {e->model(), name, figure};
    if (original::find_named(original::named_objects(), figure)) original::start_tracer(&*tracer);
    return 1;
}
uint32_t end_tracer(const Mark* m) {
    struct Tracer { uint32_t unknown_00, name; };
    const uint32_t name = xmn::zge::event_number(guest::ptr<const zge::AnimationEvent>(m->fields), name_hash(0, "TracerName"));
    if (!name) return 1;
    port::Temporary<Tracer> tracer;
    tracer->name = name;
    original::end_tracer(&*tracer);
    return 1;
}
uint32_t step(AIEntity* e, void* data) {
    if (!e->ground || dead(e)) return 1;
    const Vec* const where = voice_place(e);
    const uint32_t ground = world::material_of_ground(e->ground, e->ground_part);
    return world::step_mark(static_cast<const AnimationMark*>(data), where, 0, e->call<uint32_t>(5), ground, 0);
}
}
uint32_t entity_message(AIEntity* e, uint32_t name, void* data) {
    if (tree_message(e->behaviors.get(), name, data)) return 1;
    const auto* const mark = static_cast<const Mark*>(data);
    switch (name) {
    case kGiveWantedTarget: e->call<void>(42, e->wanted_name); return 1;
    case kStopSpawner: e->flags_508 |= AIEntity::Unknown508_4; break;
    case name_hash(0, "SOUND"):
        if (dead(e)) return 1;
        return world::sound_mark(static_cast<const AnimationMark*>(data), voice_place(e), 0, voice_of(e), 0x84a2884, 0);
    case name_hash(0, "EnableRadar"): e->on_radar = 1; break;
    case name_hash(0, "DisableRadar"): e->on_radar = 0; break;
    case kAskPosition: case kIgnored1: case kIgnored2: return 1;
    case kThrow: return thrown(e, static_cast<const ThrowOrder*>(data));
    case kDrop: {
        Local<Vec> middle;
        original::middle_of(e, &*middle);
        e->set_nearby_position(&*middle);
        if (!is_in_air(e)) e->stop();
        return 1;
    }
    case kObeyVelocity: {
        const auto* const order = static_cast<const VelocityOrder*>(data);
        e->ordered_velocity.x = order->velocity.x, e->ordered_velocity.y = order->velocity.y, e->ordered_velocity.z = order->velocity.z;
        e->ordered_time = order->time;
        e->flags_50c = (e->flags_50c & ~AIEntity::UnknownVelocity) | AIEntity::ObeysVelocity;
        if (order->sets_extra_flag) e->flags_50c |= AIEntity::UnknownVelocity;
        e->set_velocity(&order->velocity, 0, 0);
        return 1;
    }
    case kAttackComes: return attack_comes(e, static_cast<AttackNotice*>(data));
    case kFallDown:
        if (!e->definition->has_ragdoll) return 0;
        add_task(e->tasks.get(), Task::Unknown29, nullptr);
        return 1;
    case kVortex:
        if (*static_cast<const uint8_t*>(data)) e->flags_504 |= AIEntity::VortexRequested;
        else e->flags_504 &= ~AIEntity::VortexRequested;
        return 1;
    case kAskTarget: *static_cast<addr*>(data) = e->target.value; return 1;
    case kAskTeam: *static_cast<uint32_t*>(data) = e->team; return 1;
    case name_hash(0, "IGC_Enable"):
        if (e->play_flags & AIEntity::HiddenByScene) {
            e->play_flags &= ~AIEntity::HiddenByScene;
            xmn::zge::hide(guest::ptr<zge::SceneObject>(e->model()), 1);
            pause_lights(e, 1);
            original::switch_effects_of(e->model(), 1);
        }
        break;
    case name_hash(0, "IGC_disable"):
        if (guest::ref<uint32_t>(e->model()) >> 5 & 1) {
            e->play_flags |= AIEntity::HiddenByScene;
            xmn::zge::hide(guest::ptr<zge::SceneObject>(e->model()), 0);
            pause_lights(e, 0);
            original::switch_effects_of(e->model(), 0);
        }
        break;
    case kStartTracer: return start_tracer(e, mark);
    case kEndTracer: return end_tracer(mark);
    case kUnknownMark1: tell_task(e, original::kUnknownEvent1, Event{}); return 1;
    case kTeleportMark: tell_task(e, original::kReadyToTeleportEvent, Event{}); return 1;
    case kContinueCombo: tell_task(e, original::kContinueComboEvent, Event{}); return 1;
    case kWeaponMark: return weapon_mark(e, mark, name_hash(0, "PART"));
    case kWeaponMarkOfType: return weapon_mark(e, mark, name_hash(0, "TYPE"));
    case kVulnerableMark: {
        AnimationEvent event{};
        event.kind = field(mark, 0x12792db);
        tell_task(e, original::kVulnerableCheckEvent, event);
        return 1;
    }
    case kGunMark: return with_limb(e, mark, [e](uint8_t on, uint32_t bone) { e->call<void>(64, on, bone); });
    case kUnknownMark2: return with_limb(e, mark, [e](uint8_t on, uint32_t bone) { e->call<void>(65, on, bone); });
    case kLightMark: return with_limb(e, mark, [e](uint8_t on, uint32_t bone) { e->call<void>(69, uint32_t(on), bone); });
    case kStepMark: return step(e, data);
    case kVoiceMark:
        if (dead(e)) return 1;
        return world::voice_mark(static_cast<const AnimationMark*>(data), voice_place(e), 0, voice_of(e), 0);
    default: break;
    }
    return message_of_target(e, name, data);
}
} // namespace xmn::world
