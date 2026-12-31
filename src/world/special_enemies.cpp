#include "world/special_enemies.h"
#include "zge/physics_world.h"
#include "world/behavior_tree.h"
#include "world/bosses.h"
#include "world/destructible.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/level_things.h"
#include "world/physics_original.h"
#include "world/sights.h"
#include "world/task_runner.h"
#include "zge/animation_player.h"
#include "zge/bodies.h"
#include "zge/math.h"
#include "zge/renderer.h"
#include "zge/scene.h"
#include "zge/runtime_types.h"

namespace xmn::world {
using zge::name_hash;
struct NamedPart { addr found; uint32_t name; };
namespace {
namespace old = original;
zge::SceneObject* figure(AIEntity* e) { return guest::ptr<zge::SceneObject>(e->model()); }
x87 health_of(AIEntity* e) { return port::virtual_call<x87>(&e->damage_interface, 1, 0); }
void set_phase(AIEntity* e, int32_t phase) { HealthPools::set_phase(port::virtual_call<HealthPools*>(&e->damage_interface, 9), phase, 7); }
template <class T> T* create_enemy(const char* name, const void* source) {
    T* const e = guest::ptr<T>(old::allocate(sizeof(T)));
    return e ? T::construct(e, name, source) : nullptr;
}
}
template <class T> T* destroy_enemy(T* e, const addr (&tables)[8], uint32_t with_memory) {
    set_enemy_tables(e, tables);
    destruct_entity(e);
    if (with_memory & 1) zge::operator_delete(e);
    return e;
}

// ---- Silver Samurai: fights in modes, which his behaviours and the limits of his health pool choose
namespace {
constexpr uint32_t kMode1a = 0x5238851, kMode1b = 0x5238852, kMode2 = 0x523882, kMode3 = 0x523883, kKatana = 0x4f68621, kAttacks = 0xa9b198b;
static_assert(name_hash(0, "Mode1a") == kMode1a && name_hash(0, "Mode3") == kMode3 && name_hash(0, "Katana") == kKatana);
void set_state_of(AIEntity* e, uint32_t state) { e->call<void>(84, state); }
}
SilverSamurai* SilverSamurai::construct(SilverSamurai* e, const char* name, const void* source) {
    construct_entity(e, name, source);
    set_enemy_tables(e, old::kSilverSamuraiTables);
    e->state_time = 0;
    e->behaviors->mask |= 0x80;
    if (const Setting* const s = e->setting(name_hash(0, "AISilvSam_DebugMode"))) e->debugs = s->integer == 1;
    if (const Setting* const s = e->setting(name_hash(0, "AISilvSam_Wounded_HealthCheckInterval"))) e->wound_step = s->number;
    if (const Setting* const s = e->setting(name_hash(0, "AISilvSam_Wounded_StartHealthCheckValue"))) e->wounded_below = s->number;
    light_weapons(e, 0, kKatana);
    return e;
}
SilverSamurai* SilverSamurai::create(const char* name, const void* source) { return create_enemy<SilverSamurai>(name, source); }
SilverSamurai* SilverSamurai::destroy(SilverSamurai* e, uint32_t with_memory) { return destroy_enemy(e, old::kSilverSamuraiTables, with_memory); }
uint32_t SilverSamurai::type(SilverSamurai*) { return old::silver_samurai_type(); }
uint32_t SilverSamurai::message(SilverSamurai* e, uint32_t name, void* data) {
    constexpr uint32_t kEndsMode3 = 0x17b87c7;
    if (e->state != kMode3 || name != kEndsMode3) return entity_message(e, name, data);
    set_state_of(e, name_hash(0, "Mode3Ended"));
    return 1;
}
int SilverSamurai::hurt(addr interface, Damage* damage, uint32_t result) {
    auto* const e = guest::ptr<SilverSamurai>(interface - offsetof(AIEntity, damage_interface));
    if (e->state == kMode2) set_state_of(e, kMode1a);
    return damage_entity(interface, damage, result);
}
int SilverSamurai::react(SilverSamurai* e, ReactionSet* set, const Damage* damage, uint32_t shown) {
    if (e->state >= kMode1a && e->state <= kMode1b && health_of(e) < e->wounded_below) {
        set = find_reactions(e, name_hash(0, "Wounded"));
        set_state_of(e, name_hash(0, "Wounded"));
    }
    const int reacts = react_to_damage(e, set, damage, shown);
    if (reacts) e->behaviors->mask &= ~0x400u;
    return reacts;
}
void SilverSamurai::update(SilverSamurai* e, float dt) {
    e->state_time = dt + x87(e->state_time);
    if (e->state == kMode3) e->flags_50c &= ~AIEntity::Gravity;
    update_entity(e, dt);
}
void SilverSamurai::become_untouchable(SilverSamurai* e) {
    e->flags_504 |= AIEntity::Counters;
    set_phase(e, 1);
}
void SilverSamurai::end_charge(SilverSamurai* e) {
    if (const BehaviorNode* const node = node_with_key(e->behaviors->nodes.get(), 0, name_hash(0, "TachyonChargeUp")))
        forget_uses(e->behaviors->nodes.get(), e->behaviors->owner.get(), int32_t(node->index));
    e->flags_504 &= ~AIEntity::Counters;
    e->call<void>(71, 0, kKatana);
}
void SilverSamurai::set_state(SilverSamurai* e, uint32_t state) {
    constexpr uint32_t kAfterWounded = name_hash(0, "AfterWounded"), kWounded = name_hash(0, "Wounded"), kRampage = name_hash(0, "RampageAttack");
    if (e->state == state) return;
    switch (e->state) {                                    // the one that ends
    case name_hash(0, "Mode3Ended"):
        e->flags_504 = (e->flags_504 & ~AIEntity::IgnoresAttacks) | AIEntity::MayMove20;
        e->flags_50c |= AIEntity::Gravity;
        old::camera_watches(old::camera(), e, 0);
        break;
    case kAfterWounded: e->flags_504 &= ~AIEntity::Counters; break;
    case kMode1b: end_charge(e); break;
    case kWounded: e->wounded_below = health_of(e) - e->wound_step; break;
    default: break;
    }
    e->state = state;
    switch (state) {
    case kAttacks: return;
    case kAfterWounded:
        set_phase(e, 1);
        e->tasks->finish();
        e->flags_504 |= AIEntity::Counters;
        break;
    case kMode3:
        e->behaviors->mask |= 0xe040;
        e->tasks->finish();
        e->flags_504 = (e->flags_504 & ~AIEntity::MayMove20) | AIEntity::IgnoresAttacks;
        e->flags_50c &= ~AIEntity::Gravity;
        old::camera_forgets(old::camera(), e);
        send_script_message(0x2c24fde, e);
        break;
    case kMode1b: become_untouchable(e); break;
    case kRampage: return;
    case kWounded: {
        e->vulnerable = 0;
        e->flags_504 &= ~AIEntity::Counters;
        e->hits = 0;
        e->time_of_hit = zge::clock_time();
        struct Words { uint32_t name, two; struct { uint32_t kind; addr name; } message; };
        port::Temporary<Words> w;
        *w = {name_hash(0, "ExitWoundedTimer"), 2, {0x232e095, guest::to_guest(&w->name)}};
        tree_message(e->behaviors.get(), 0xdc2d6b5, &w->message);
        set_phase(e, 2);
        break;
    }
    default: set_phase(e, 0); break;
    }
    e->state_time = 0;
}
void SilverSamurai::pool_event(void* damageable, uint32_t, uint32_t phase) {
    auto* const e = static_cast<SilverSamurai*>(zge::dynamic_cast_to(damageable, old::kDamageableType, old::kSilverSamuraiType));
    switch (phase) {
    case 1: {
        Behavior* const timer = behavior_with_key(e->behaviors->nodes.get(), name_hash(0, "Mode1bTimer"), e->behaviors.get());
        const void* const its = zge::dynamic_cast_to(timer, old::kBehaviorType, old::kTimerBehaviorType);
        guest::ref<uint32_t>(static_cast<const Behavior*>(its)->record.value + 0x1c) = 0;
        e->behaviors->mask &= ~0x80u;
        e->behaviors->mask |= 0x100;
        break;
    }
    case 2: set_state_of(e, kMode3); break;
    case 3:
        e->behaviors->mask &= ~0x100u;
        e->behaviors->mask |= 0x200;
        set_state_of(e, kMode3);
        break;
    default: break;
    }
}

// ---- giant Sentinel
namespace {
constexpr uint32_t kUpperBody = name_hash(0, "UpperBody"), kHitPose = 0xa649c82;
void blend(zge::SceneObject* model, BlendStep* s, uint32_t while_plays) {
    x87 weight;
    if (zge::has_ended(model, while_plays)) {
        weight = s->weight - x87(old::sentinel_blend_step());
        if (!(0 <= weight)) weight = 0;
    } else {
        weight = old::sentinel_blend_step() + x87(s->weight);
        if (1 < weight) weight = 1;
    }
    s->weight = weight;
    s->first->weight = 1 - x87(s->weight);
    s->second->weight = s->weight;
    zge::mix(model, s->to.get(), s->first.get(), s->second.get());
}
BlendStep* new_blend(AIEntity* e, addr run, zge::Pose* base, zge::Pose* pose, addr next) {
    BlendStep* const s = guest::ptr<BlendStep>(old::allocate_block(sizeof(BlendStep)));
    s->name = name_hash(0, "RootMerge");
    s->first = s->to = to_ptr(base);
    s->second = to_ptr(pose);
    s->next = next;
    s->run = run;
    s->release = old::kReleaseBlend;
    s->weight = 0;
    s->owner = to_ptr(e);
    return s;
}
}
void release_blend(zge::SceneObject*, BlendStep* s) { old::release_block(s, sizeof(BlendStep)); }
void blend_upper_body(zge::SceneObject* model, BlendStep* s) { blend(model, s, kUpperBody); }
void blend_hit(zge::SceneObject* model, BlendStep* s) { blend(model, s, kHitPose); }
int set_body_group(zge::SceneObject* object, AIEntity* e) {
    const uint32_t group = e->collision_group;
    if (const addr body = old::body_of_figure(guest::to_guest(object))) {
        uint32_t& filter = guest::ref<uint32_t>(body + 0x30);
        filter = (filter & 0xffff) | group << 16;
    }
    return 1;
}
int is_sentinel_part(zge::SceneObject* object, NamedPart* search) {
    const addr at = guest::to_guest(object);
    if ((guest::ref<uint8_t>(at) & 0x1f) != 1) return 1;
    const addr mesh = old::mesh_of_skeleton(old::skeleton_of(at));
    if (!mesh || guest::ref<uint32_t>(guest::ref<addr>(mesh + 0xc) + 0x54) != search->name) return 1;
    search->found = guest::to_guest(zge::owner(guest::ptr<zge::GraphicObject>(mesh)));
    return 0;
}
GiantSentinel* GiantSentinel::construct(GiantSentinel* e, const char* name, const void* source) {
    construct_entity(e, name, source);
    set_enemy_tables(e, old::kGiantSentinelTables);
    e->listener = {old::kPartListenerTable, to_ptr(e)};
    e->parts_destroyed = 0;
    e->sees_all = 0;
    set_up(e);
    return e;
}
GiantSentinel* GiantSentinel::create(const char* name, const void* source) { return create_enemy<GiantSentinel>(name, source); }
void GiantSentinel::destruct(GiantSentinel* e) {
    set_enemy_tables(e, old::kGiantSentinelTables);
    e->listener.table = old::kDamageListenerTable;
    destruct_entity(e);
}
GiantSentinel* GiantSentinel::destroy(GiantSentinel* e, uint32_t with_memory) {
    destruct(e);
    if (with_memory & 1) zge::operator_delete(e);
    return e;
}
uint32_t GiantSentinel::type(GiantSentinel*) { return old::giant_sentinel_type(); }
GiantSentinel::PartListener* GiantSentinel::destroy_listener(PartListener* l, uint32_t with_memory) {
    l->table = old::kDamageListenerTable;
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
void GiantSentinel::update(GiantSentinel* e, float dt) {
    zge::Pose* const pose = zge::find_pose(figure(e), zge::Pose::kMain);
    for (uint32_t i = 0; i < pose->bone_count; ++i) pose->bones.get()[i].set |= zge::BonePose::Turned;
    zge::mark_changed(figure(e));
    zge::mix_poses(figure(e));
    update_entity(e, dt);
    if (e->sees_all) return;
    set_sight_test(target_manager(), e, old::kEndlessSight);
    e->sees_all = 1;
}
int GiantSentinel::hurt(addr interface, Damage* damage, uint32_t) { return damage_entity(interface, damage, 0); }
int GiantSentinel::is_on_radar(addr mark) {
    auto* const e = guest::ptr<GiantSentinel>(mark - offsetof(AIEntity, radar_mark));
    return uint8_t(e->on_radar) && health_of(e) > 0;
}
void GiantSentinel::set_up(GiantSentinel* e) {
    old::visit_children(e->model(), old::kSetBodyGroup, e);
    constexpr uint32_t kPelvis = name_hash(0, "Pelvis");
    zge::Pose* const upper = zge::add_pose(figure(e), kUpperBody);
    zge::set_bone_weight(figure(e), kUpperBody, kPelvis, 0);
    zge::Pose* const hit = zge::add_pose(figure(e), kHitPose);
    zge::set_bone_weight(figure(e), kHitPose, kPelvis, 0);
    zge::Pose* const base = guest::ptr<zge::Pose>(guest::ref<addr>(e->model() + 0x48));
    zge::Pose* const main = zge::find_pose(figure(e), zge::Pose::kMain);
    BlendStep* const second = new_blend(e, old::kBlendHit, base, hit, main->steps.value);
    BlendStep* const first = new_blend(e, old::kBlendUpperBody, base, upper, guest::to_guest(second));
    main->steps = {guest::to_guest(first)};
    main->mode = zge::Pose::BySteps;
    for (const uint32_t name : {name_hash(0, "TDestructibleDef_TargetPointA"), name_hash(0, "TDestructibleDef_TargetPointB"), name_hash(0, "TDestructibleDef_TargetPointC"),
             name_hash(0, "TDestructibleDef_TargetPointD"), name_hash(0, "TDestructibleDef_TargetPointE"), name_hash(0, "TDestructibleDef_TargetPointF")}) arm(e, name);
    guest::ref<uint32_t>(e->physics_body + 0x30) = 0x12;
    old::refilter_body(zge::physics_world(), e->physics_body, 0);
}
void GiantSentinel::arm(GiantSentinel* e, uint32_t part) {
    const float factor = old::sentinel_part_health(difficulty());
    port::Temporary<NamedPart> search;
    *search = {0, part};
    old::visit_children(e->model(), old::kIsSentinelPart, &*search);
    if (!search->found) return;
    auto* const d = old::cast<TargetableDestructible>(guest::ptr(search->found), old::kTargetableDestructibleType);
    if (!d) return;
    port::virtual_call<void>(&d->damage_interface, 6, &e->listener);
    const float health = port::virtual_call<x87>(&d->damage_interface, 2, 0) * factor;
    port::virtual_call<void>(&d->pools, 4, health, 0);
    port::virtual_call<void>(&d->pools, 3, health, 0);
}
void GiantSentinel::part_was_hit(GiantSentinel* e, void* part, const Damage* damage) {
    if (!port::virtual_call<int>(part, 5)) return;
    ++e->parts_destroyed;
    port::virtual_call<void>(part, 7, &e->listener);
    if (e->parts_destroyed == 6) {
        const float all = port::virtual_call<x87>(&e->damage_interface, 2, 0);
        Local<Damage> deadly;
        Local<Impact> impact;
        deadly->amount = all;
        deadly->type = 5;
        deadly->impact = to_ptr(&*impact);
        impact->animation = {text::kImpactLight.at};
        impact->death_animation = {text::kDeathLight.at};
        impact->always_3 = 3;
        impact->always_1 = 1;
        port::virtual_call<int>(&e->damage_interface, 0, &*deadly, 0);
        return;
    }
    const auto* const entity = static_cast<const AIEntity*>(zge::dynamic_cast_to(part, old::kDamageableType, old::kGameEntityType));
    const uint32_t name = entity->name;
    const bool in_front = name == name_hash(0, "TDestructibleDef_TargetPointA") || name == name_hash(0, "TDestructibleDef_TargetPointB") || name == name_hash(0, "TDestructibleDef_TargetPointC");
    e->call<void>(108, zge::find_animation(in_front ? name_hash(0, "GiaSent.hit.front") : name_hash(0, "GiaSent.hit.back")), 0.1f, 4, 0, 0, kHitPose);
    if (e->frozen_definition && guest::ref<addr>(e->frozen_definition + 0x10)) show_ice(e, damage);
}
void GiantSentinel::tell_part_was_hit(PartListener* l, void* part, const Damage* damage) { part_was_hit(l->owner.get(), part, damage); }

// ---- fire serpent: shoots volleys, then opens for a while
namespace {
constexpr uint32_t kOpens = name_hash(0, "OpeningState"), kShoots = name_hash(0, "FireVolleyState"), kPauses = name_hash(0, "FireVolleyPauseState");
constexpr uint32_t kStill = name_hash(0, "NormalState"), kBeginsToShake = 0xd3ef184, kShakes = 0xd2669c5;
}
FireSerpent* FireSerpent::construct(FireSerpent* e, const char* name, const void* source) {
    const port::AlignedFrame frame(16, 0x20);
    {
        const port::Deeper deeper(frame.depth(8));         // the bodies of its bones keep words from the stack
        construct_entity(e, name, source);
    }
    set_enemy_tables(e, old::kSerpentTables);
    e->shake_time = 0;
    e->skeleton = old::skeleton_of(guest::to_guest(reinterpret_cast<zge::Entity*>(e)->get_scene_object()));
    e->bone = old::find_bone(e->skeleton, e->definition->head_bone);
    e->state_time = 0;
    e->volleys = 0;
    e->health_when_opened = health_pools(e)->pools[0].now;
    e->shield = 0;
    e->has_shield = 0;
    e->age = e->slow_time = 0;
    e->is_slow = 0;
    e->shake_wait = 0;
    const auto setting = [&](uint32_t setting_name) { return e->setting(setting_name)->number; };
    e->debugs = e->setting(name_hash(0, "AIFSerpent_DebugMode"))->integer == 1;
    e->shake_duration = setting(name_hash(0, "AIFSerpent_DamageReact_ShakeDuration"));
    e->most_open_time = setting(name_hash(0, "AIFSerpent_OpeningState_MaxDuration"));
    e->open_health = setting(name_hash(0, "AIFSerpent_OpeningState_HealthStateChangeInterval"));
    e->most_volleys = std::bit_cast<uint32_t>(setting(name_hash(0, "AIFSerpent_MaxNumOfVolley_BeforeOpening")));
    e->volley_pause = setting(name_hash(0, "AIFSerpent_VolleyPause_MaxDuration"));
    e->shield_delay = setting(name_hash(0, "AIFSerpent_FireEffect_CreateDelayTime"));
    e->shake_speed = setting(name_hash(0, "AIFSerpent_DamageReact_ShakeSpeed"));
    e->shake_delay = setting(name_hash(0, "AIFSerpent_DamageReact_DelayTime"));
    e->slow_duration = setting(name_hash(0, "AIFSerpent_SpawnPause_Duration"));
    e->slow_factor = setting(name_hash(0, "AIFSerpent_SpawnPause_SlowDownFactor"));
    e->shake_state = kStill;
    e->state = kOpens;
    Local<Vec> size;
    size->x = size->y = size->z = 2;
    port::call_at_depth(frame.depth(12));                  // so do the fourth words of the box
    old::follow_with_box(e->skeleton, &*size, 0x1e);
    return e;
}
FireSerpent* FireSerpent::create(const char* name, const void* source) { return create_enemy<FireSerpent>(name, source); }
FireSerpent* FireSerpent::destroy(FireSerpent* e, uint32_t with_memory) { return destroy_enemy(e, old::kSerpentTables, with_memory); }
uint32_t FireSerpent::type(FireSerpent*) { return old::serpent_type(); }
uint32_t FireSerpent::message(FireSerpent* e, uint32_t name, void* data) {
    constexpr uint32_t kSpawned = 0x17b87ca;
    if (name == kSpawned) {
        const float factor = e->slow_factor;
        e->is_slow = 1;
        old::set_animation_speed(e->model(), factor);
    }
    return entity_message(e, name, data);
}
void FireSerpent::set_state(FireSerpent* e, uint32_t state) {
    if (e->state == state) return;
    if (state == kOpens) {
        e->health_when_opened = health_of(e);
        send_script_message(0xbe29f95, nullptr);
    }
    e->state_time = 0;
    e->state = state;
}
void FireSerpent::update(FireSerpent* e, float dt) {
    const x87 age = dt + x87(e->age);
    e->age = age;
    if (!e->has_shield && age > e->shield_delay) {
        if (const addr definition = old::find_effect(name_hash(0, "Serpent_Invincible_CREATE"))) {
            const addr memory = old::effect_memory(0xb0);
            e->shield = memory ? old::construct_effect(memory, definition, 1) : 0;
            const addr model = e->model();
            guest::ref<addr>(e->shield + 0x94) = model;
            guest::ref<uint32_t>(e->shield + 0x3c) = 0;
            port::virtual_call<void>(guest::ptr(e->shield), 3, 0);
        }
        e->has_shield = 1;
    }
    if (e->is_slow) {
        const x87 time = dt + x87(e->slow_time);
        e->slow_time = time;
        if (time > e->slow_duration) {
            e->slow_time = 0;
            e->is_slow = 0;
            old::set_animation_speed(e->model(), 1);
        }
    }
    update_state(e, dt);
    update_entity(e, dt);
    update_shake(e, dt);
}
void FireSerpent::update_state(FireSerpent* e, float dt) {
    if (e->state != kOpens && e->state != kPauses && e->state != kShoots) return;
    const x87 time = dt + x87(e->state_time);
    e->state_time = time;
    if (e->state == kPauses && time > e->volley_pause) {
        if (++e->volleys > e->most_volleys) {
            e->volleys = 0;
            e->call<void>(84, kOpens);
        } else e->call<void>(84, kShoots);
    } else if (e->state == kOpens) {
        if (!(time > e->most_open_time)) {
            const x87 health = health_of(e);
            if (!(e->health_when_opened - x87(e->open_health) > health)) return;
        }
        e->call<void>(84, kShoots);
    }
}
void FireSerpent::update_shake(FireSerpent* e, float dt) {
    Vec& way = e->shake;
    switch (e->shake_state) {
    case kStill:
        if (e->shake_wait > 0) e->shake_wait = e->shake_wait - x87(dt);
        break;
    case kBeginsToShake: {
        e->shake_wait = e->shake_delay;
        for (uint32_t i = 0; i < 3; ++i) {
            const x87 part = random_part();
            way[i] = part + part - 1;
        }
        const x87 x = way.x, y = way.y, z = way.z, length = root(y * y + z * z + x * x);
        if (length == 0) {
            const Vec diagonal{1, 1, 1, 1};
            zge::normalize(reinterpret_cast<zge::Vector*>(&way), reinterpret_cast<const zge::Vector*>(&diagonal));
        } else {
            const x87 factor = 1 / length;
            for (uint32_t i = 0; i < 3; ++i) way[i] = factor * way[i];
        }
        zge::mark_moved(figure(e));
        e->shake_state = kShakes;
        break;
    }
    case kShakes: {
        if (!(e->shake_time < e->shake_duration)) {
            e->shake_time = 0;
            e->shake_state = kStill;
            break;
        }
        const x87 by = dt * x87(e->shake_speed);           // all three alike: only the first jump was in the random direction
        const uint32_t bone = e->definition->head_bone;
        for (uint32_t i = 0; i < 3; ++i) way[i] = by + way[i];
        auto* const pose = guest::ptr<zge::Pose>(guest::ref<addr>(e->model() + 0x48));
        zge::set_place(zge::find_bone(pose, bone), reinterpret_cast<const zge::Vector*>(&way));
        zge::mark_moved(figure(e));
        e->shake_time = dt + x87(e->shake_time);
        break;
    }
    default: break;
    }
}
int FireSerpent::react(FireSerpent* e, ReactionSet* set, const Damage* damage, uint32_t shown) {
    // The body of a bone carries the name of the bone among its properties.
    constexpr uint32_t kIsBody = 1, kBoneName = 2;
    struct Property { uint32_t key, unknown_04, value[2]; };
    const addr hit = guest::ref<addr>(damage->push + 0x20);
    const addr body = guest::ref<uint8_t>(hit + 0x18) == kIsBody ? hit + guest::ref<uint32_t>(hit + 0x10) : 0;
    uint32_t bone = 0;
    if (body) {
        const auto* const list = guest::ptr<const Property>(guest::ref<addr>(body + 0x44));
        for (int32_t i = 0; i < guest::ref<int32_t>(body + 0x48); ++i) {
            if (list[i].key != kBoneName) continue;
            bone = list[i].value[0];
            break;
        }
    }
    if (bone == e->definition->head_bone && e->shake_state == kStill && e->shake_wait <= 0) e->shake_state = kBeginsToShake;
    return react_to_damage(e, set, damage, shown);
}
} // namespace xmn::world
