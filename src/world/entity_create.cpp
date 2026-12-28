#include "zge/geometry.h"
#include "world/sound_slot.h"
#include "world/figure_cloth.h"
#include "zge/physics_world.h"
#include "world/target.h"
#include "world/anim_object.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/sights.h"
#include "world/task_runner.h"
#include "world/teams.h"
#include "world/weapons.h"
#include "world/weapons_melee.h"
#include "world/weapons_ray.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kTables[] = {0, 0x70, 0x74, 0x78, 0x4b0, 0x4b4, 0x4b8, 0x4bc}; // the class has eight: its own and those of the interfaces inside it
void set_tables(AIEntity* e) {
    for (uint32_t i = 0; i < std::size(kTables); ++i) guest::ref<addr>(guest::to_guest(e) + kTables[i]) = original::kAIEntityTables[i];
}
template <class T> T& at(AIEntity* e, uint32_t offset) { return guest::ref<T>(guest::to_guest(e) + offset); }
void* entity_named(uint32_t name) { return guest::ptr(original::find_named(original::named_objects(), name)); }

// ---- weapons
// The structures end where the known fields end; the objects of the original may be larger.
template <class T> T* memory_for(uint32_t bytes) { return guest::ptr<T>(original::allocate(bytes)); }
void add_component(AIEntity* e, WeaponSlot* slot, void* component) {
    slot->component = guest::to_guest(component);
    zge::append(e->components->array(), component);
    port::virtual_call<void>(component, 0, e);
    reinterpret_cast<Array<Ptr<WeaponSlot>>*>(&e->weapons)->push_back(to_ptr(slot));
}
// Where the capsule that hits sits, if it does not sit at the bone itself.
template <class W> void set_offset(W* w, const Vec& offset) {
    if (near_zero(-offset.x) && near_zero(-offset.y) && near_zero(-offset.z)) return;
    Local<Vec> direction;
    *direction = {offset.x, offset.y, offset.z, 0};
    normalize(*direction, root(squared_zyx(offset.x, offset.y, offset.z)));
    Matrix to = w->offset;
    Local<Matrix> along;
    basis_along(&*along, &*direction);
    // The fourth words of the axes are never set.
    to = *along;
    to.position = {offset.x, offset.y, offset.z, 0};
    w->offset = to;
    for (Vec* const row : {&w->offset.right, &w->offset.up, &w->offset.forward}) port::garbage(&row->w, 4);
}
addr create_gun(AIEntity* e, WeaponSlot* slot, const WeaponOfDefinition& item, const WeaponType* type, GunProperties* p) {
    ProjectileWeapon* const w = construct_gun(memory_for<ProjectileWeapon>(0x100), type->figure, type->figure_definition, item.attached_to, guest::ptr<WeaponSounds>(guest::to_guest(p)));
    w->clip = uint32_t(p->clip_size);
    w->most_ammunition = uint32_t(p->most_ammunition);
    w->random_clip = p->random_clip;
    w->reload_time = p->reload_time;
    w->fire_time = p->fire_time;
    w->burst = uint32_t(p->burst_count);
    w->burst_delay = p->burst_delay;
    w->projectile = p->projectile;
    w->muzzle_flash = p->muzzle_flash;
    w->call<void>(19, p->muzzle);
    w->shoots_level = p->aims_sideways_only;
    w->does_not_lead = p->does_not_lead;
    w->damage = std::bit_cast<uint32_t>(item.damage_factor);
    add_component(e, slot, w);
    w->hit_chance = 0.5f;
    w->sure_misses = 0;
    w->next_hits = will_hit(w);
    return w->figure;
}
addr create_melee(AIEntity* e, WeaponSlot* slot, const WeaponOfDefinition& item, const WeaponType* type, WeaponProperties* p) {
    MeleeWeapon* const w = construct_melee(memory_for<MeleeWeapon>(0xe0), type->figure, type->figure_definition, item.attached_to, guest::ptr<WeaponSounds>(guest::to_guest(p)));
    set_offset(w, p->offset);
    w->height = p->height;
    w->radius = p->radius;
    add_component(e, slot, w);
    return w->figure;
}
void create_phantom_melee(AIEntity* e, WeaponSlot* slot, const WeaponOfDefinition& item, WeaponProperties* p) {
    PhantomMeleeWeapon* const w = construct_phantom_melee(memory_for<PhantomMeleeWeapon>(0xc0), item.attached_to, guest::ptr<WeaponSounds>(guest::to_guest(p)));
    set_offset(w, p->offset);
    w->height = p->height;
    w->radius = p->radius;
    add_component(e, slot, w);
}
void create_lights(WeaponSlot* slot, const WeaponProperties* p, addr figure) {
    struct FigureEffect { uint8_t unknown_00[0x3c]; uint32_t stays; uint8_t unknown_40[0x54]; addr figure; };
    if (const addr definition = p->light_effect ? original::find_effect(p->light_effect) : 0) {
        slot->effect = original::construct_effect(original::effect_memory(0xb0), definition, 1);
        guest::ref<FigureEffect>(slot->effect).stays = 1;
        guest::ref<FigureEffect>(slot->effect).figure = figure;
        port::virtual_call<void>(guest::ptr(slot->effect), 3, 0);
    }
    original::hold_effect(&slot->lights[0], effect_at(p->ambient_effect, figure));
    original::hold_effect(&slot->lights[1], effect_at(p->charge_effect, figure));
    if (slot->lights[1]) original::turn_effect(slot->lights[1], 0);
    original::hold_effect(&slot->lights[2], effect_at(p->shot_effect, figure));
    if (slot->lights[2]) original::turn_effect(slot->lights[1], 0); // the third was probably meant
}
}
void create_weapons(AIEntity* e, void* list) {
    const auto& items = *static_cast<const Array<WeaponOfDefinition>*>(list);
    for (int32_t i = 0, count = items.count; i < count; ++i) {
        const WeaponOfDefinition& item = items.items.get()[i];
        WeaponType* const type = guest::ptr<WeaponType>(item.weapon);
        WeaponProperties* const p = guest::ptr<WeaponProperties>(type->properties.value);
        if (item.kind != kRanged && item.kind != kMelee && item.kind != kPhantomMelee && item.kind != kRaycastMelee) continue;
        WeaponSlot* const slot = guest::ptr<WeaponSlot>(original::allocate(sizeof(WeaponSlot)));
        for (addr& light : slot->lights) light = 0;
        addr figure = 0;
        if (item.kind == kRanged) figure = create_gun(e, slot, item, type, static_cast<GunProperties*>(p));
        else if (item.kind == kMelee) figure = create_melee(e, slot, item, type, p);
        else if (item.kind == kPhantomMelee) create_phantom_melee(e, slot, item, p);
        else add_component(e, slot, construct_ray_weapon(memory_for<RayWeapon>(0x2e0), type->figure, item.attached_to, static_cast<RayProperties*>(p)));
        slot->effect = slot->figure = 0;
        if (figure) create_lights(slot, p, figure);
        slot->definition = {item.weapon};
        slot->name = name_hash(0, guest::ptr<const char>(item.weapon));
        slot->place = item.attached_to;
        slot->bone = item.name;
        slot->kind = item.kind;
    }
}

// ---- creation
namespace {
struct Factors { float health = 1, regeneration = 1, armor = 1; };
Factors factors_of(const AIDefinition* d) {
    const uint32_t difficulty = guest::ref<uint32_t>(original::game_settings() + 0x24); // 0: easy, 2: hard
    if (difficulty == 0 || difficulty == 2)
        if (const uint32_t i = difficulty / 2; d->has_factors[i]) return {d->health_factor[i], d->regeneration_factor[i], d->armor_factor[i]};
    return {original::health_factor(original::hero_kind(), difficulty), 1, 1};
}
void create_pools(AIEntity* e) {
    const AIDefinition* const d = e->definition.get();
    const Factors f = factors_of(d);
    for (uint32_t i = 0; i < 8; ++i) {
        port::Temporary<HealthPool> pool;
        std::memcpy(static_cast<void*>(&*pool), &d->pools[i], sizeof(HealthPool));
        if (i == 0 || i == 2) {
            pool->most = pool->most * x87(f.health);
            pool->now = pool->now * x87(f.health);
            pool->change = pool->change * x87(f.regeneration);
        } else if (i == 7) pool->health_change = pool->health_change * x87(f.regeneration);
        HealthPools::set_pool_of(health_pools(e), int32_t(i), &*pool);
    }
    if (HealthPools::is_used(health_pools(e), 2)) port::virtual_call<void>(&e->pools, 4, at<float>(e, 0xc0), 2);
    port::virtual_call<void>(&e->pools, 7);
    for (int32_t i = 0; i < d->filters.count; ++i) {
        DamageFilter filter = d->filters.items.get()[i];
        filter.factor = filter.factor * x87(f.armor);
        HealthPools::add_filter_of(health_pools(e), &filter);
    }
    if (d->invulnerable) HealthPools::protect(health_pools(e), 1, 0);
}
void set_first_values(AIEntity* e, const EntitySource& source) {
    e->definition = source.definition;
    e->target = {}, e->wanted_target = {}, e->wanted_name = 0;
    e->known_target = {}, e->tasks = {}, e->behaviors = {};
    e->no_cover_time = 0, e->ally_in_the_way = {};
    e->weapons = {}, e->weapon_count = 0, e->weapon_room = kForeignMemory;
    e->flags_504 = AIEntity::Unknown80 | AIEntity::MayMove20;
    e->flags_508 = AIEntity::UpdatesNow;
    e->flags_50c = 1 | AIEntity::Gravity | AIEntity::Unknown200 | 0x2000 | 0x20000 | 0x10000;
    e->flags_510 = AIEntity::StartsAnew | 2;
    e->team = source.team, e->path = source.path, e->stance = 0;
    e->grab = AIEntity::Free, e->state = 0;
    e->turn_number = original::next_turn_number()++;
    if (original::next_turn_number() >= original::update_turns()) original::next_turn_number() = 0;
    e->time_since_turn = e->time_dead = 0;
    e->blocking = e->block_key = 0, e->blocked = {}, e->reaction = {};
    e->hits = e->time_of_hit = e->vulnerable = 0;
    e->speaker = original::kSpeakerTable;
    at<uint32_t>(e, 0x56c) = 0;
    xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(e) + 0x570), 0);
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(e) + 0x578));
    at<uint32_t>(e, 0x580) = 0;
    at<uint8_t>(e, 0x584) &= ~1;
    e->frozen_effect = e->ambient_effect = 0;
    e->spawner_name = source.spawner, e->spawner = 0;
    e->ragdoll = {}, e->collision_group = 0;
    e->ordered_time = e->landing_time = 0;
    e->ragdoll_part = e->ragdoll_change = 0;
    e->turning = AIEntity::NotTurning, e->turn_direction = 0, e->speed = 0;
    e->ground = 0, e->ground_part = 0xffffffff;
    e->death_animation = 0;
    e->animation_start = e->root_time = e->animation_time = 0;
    e->stepped_object = e->blended_animation = e->blended_animation_run = 0;
    for (uint32_t& a : e->thrown_animations) a = 0;
    e->from_throw_order = e->animation_for_bones = 0;
    e->ragdoll_listener.table = original::kRagdollListenerTable;
    e->ragdoll_listener.entity = {};
    for (uint8_t& t : e->ragdoll_listener.touches) t = 0;
    e->ragdoll_listener.cleared_1c = 0;
    e->freeze_effect = e->thruster_effect = 0;
    e->effect_count = e->cleared_854 = 0;
}
void create_sounds(AIEntity* e) {
    const addr sounds = e->definition->sounds;
    e->collision_sounds = sounds ? sounds + 0x30 : 0;
    e->sound.sound = sounds ? sounds + 4 : 0;
    e->death_sound = sounds ? sounds + 0x48 : 0;
    const Vec* const where = world::voice_place(e, e->voice_bone);
    if (e->sound.sound) original::start_sound(&e->sound, e->sound.sound, 1, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    e->speech = {original::create_speech(e)};
    e->voice = e->voice_about = e->voice_task = 0;
    speak(e, name_hash(0, "Action_Spawn"), 0, 0);
}
void find_home(AIEntity* e, uint32_t name) {
    if (const zge::ScenePoint* const p = name ? zge::place_of_name(0xea778d4, name) : nullptr) {
        e->home_place.x = p->place.x, e->home_place.y = p->place.y, e->home_place.z = p->place.z;
    } else e->home_place = {};
}
void clear_velocities(AIEntity* e) {
    for (Vec* const v : {&e->velocity_wanted, &e->velocity_pushed, &e->up, &e->cleared_6b0, &e->ragdoll_push, &e->moves_by}) *v = {};
    for (float& c : e->next_corner) c = 0;
    e->cleared_60c[0] = 0;
}
void start_moving(AIEntity* e) {
    TaskRunner* const tasks = e->tasks.get();
    switch (e->definition->movement) {
    case AIDefinition::FollowsSpline: add_mover(tasks, uint32_t(Task::FlyOnSpline), nullptr); break;
    case AIDefinition::FliesToWaypoints:
        e->flags_50c = (e->flags_50c & ~AIEntity::Gravity) | AIEntity::FollowsSpline;
        add_mover(tasks, 0x16, nullptr);
        break;
    case AIDefinition::FollowsSplineVReg:
        e->flags_50c &= ~AIEntity::Gravity;
        add_mover(tasks, uint32_t(Task::FlyOnSplineVReg), nullptr);
        break;
    case AIDefinition::Hovers: e->flags_50c = (e->flags_50c & ~AIEntity::Gravity) | AIEntity::FollowsSpline; break;
    default: break;
    }
}
void collect_bones(AIEntity* e) {
    struct Context { uint32_t count; addr bones; };
    const uint32_t count = original::count_bones(original::skeleton_of(e->model()));
    e->ragdoll_bones = {original::allocate_array(count * 4)};
    e->ragdoll_matrices = {original::allocate_array(count * sizeof(Matrix))};
    std::memset(static_cast<void*>(e->ragdoll_matrices.get()), 0, count * sizeof(Matrix));
    port::Temporary<Context> context;
    context->bones = e->ragdoll_bones.value;
    original::for_each_bone(original::skeleton_of(e->model()), original::kCollectBone, &*context);
}
void create_mind(AIEntity* e) {
    e->behavior_records = to_ptr(construct_records(memory_for<BehaviorRecords>(0xc)));
    port::Temporary<std::array<char, 0x104>> path;
    std::snprintf(path->data(), path->size(), "%s/%s.xml", "Assets/Btrees", e->definition->behaviors);
    e->behaviors = to_ptr(construct_tree(memory_for<BehaviorTree>(0x2ec), path->data(), e));
}
void show_health_bar(AIEntity* e) {
    if (e->definition->health_bar == 0) {
        original::show_ally_bar(1);
        original::set_ally_picture(e->definition->health_icon);
    } else if (e->definition->health_bar == 1) {
        original::show_boss_bar(1);
        original::set_boss_picture(e->definition->health_icon);
    }
}
void start_idle(AIEntity* e) {
    void* const idle = original::find_animation(e->animation_name(text::kIdle));
    const auto pose_of = [](addr model) { return guest::ref<addr>(model + 0x48); };
    addr model = e->model();
    const addr pose = pose_of(model);
    original::play_pose(e->model(), pose, idle, 0);
    model = e->model();
    original::step_pose(model, pose_of(model), 0, 0);
}
void set_camera(AIEntity* e) {
    const AIDefinition* const d = e->definition.get();
    if (!d->boss_camera) return;
    original::camera_angle() = d->boss_camera_angle;
    original::camera_distance() = std::bit_cast<uint32_t>(d->boss_camera_distance);
    guest::ref<float>(original::camera() + 0x124) = d->boss_camera_offset > 0 ? d->boss_camera_offset : 0;
    original::camera_watches(original::camera(), e, d->boss_camera_height);
}
}
AIEntity* construct_entity(AIEntity* e, const char* name, const void* source_at) {
    const auto& source = *static_cast<const EntitySource*>(source_at);
    Target::construct(reinterpret_cast<Target*>(e), name, source_at);
    e->on_radar = (e->on_radar & ~0xffu) | 1;
    port::Temporary<addr> mark;                            // the list copies the address from here
    *mark = guest::to_guest(&e->radar_mark);
    add_radar_mark(original::radar(), &*mark);
    e->since_collision_sound = std::bit_cast<uint32_t>(-1.0f);
    e->collision_sounds = e->death_sound = 0;
    set_tables(e);
    set_first_values(e, source);
    const AIDefinition* const d = e->definition.get();
    create_sounds(e);
    e->root_place = {};
    original::identity_rotation(&e->root_turn);
    e->components = {guest::to_guest(zge::create_array(5))};
    original::identity_rotation(&e->head_turn);
    original::identity_rotation(&e->spine_turn);
    e->physics_state = e->physics_proxy = e->physics_body = 0;
    set_unknown_80(e, d->targetable);
    e->tasks = to_ptr(construct_runner(memory_for<TaskRunner>(0xfc), e));
    create_pools(e);
    create_effects(e);
    if (d->effects) original::start_figure_effect(d->effects, name_hash(0, "CREATE"), e->model(), nullptr, 0);
    guest::ref<uint32_t>(original::look_of(e) + 0x1c) |= 0x10000;
    find_home(e, source.way);
    e->physics_world = guest::to_guest(zge::physics_world());
    e->collision_group = ++guest::ref<uint32_t>(zge::collision_filter() + 0x18);
    clear_velocities(e);
    start_moving(e);
    collect_bones(e);
    List<AIEntity>* const all = original::enemies().get();
    bool known = false;
    for (int32_t i = 0; i < all->count && !known; ++i) known = all->items.get()[i].get() == e;
    if (!known) all->append(e);
    if (d->collides_by_bones) create_bone_bodies(e);
    create_proxy(e);
    create_mind(e);
    create_weapons(e, &e->definition->weapons);
    show_health_bar(e);
    e->call<void>(79, entity_named(source.target));
    e->wanted_name = source.target;
    void* const spawner = original::cast<void>(entity_named(e->spawner_name), original::kSpawnerType);
    e->spawner = guest::to_guest(spawner);
    if (spawner) port::virtual_call<void>(spawner, 27, e);
    join_team(team_manager(), e, uint32_t(Join::Numbered), guest::ptr<uint32_t>(e->target.value));
    e->ragdoll_listener.entity = to_ptr(e);
    start_idle(e);
    e->cloth = {};
    create_cloth(e);
    const uint32_t middle = d->middle_bone ? d->middle_bone : name_hash(0, "torso");
    if (const addr skeleton = original::skeleton_of(e->model())) e->middle_bone = original::find_bone(skeleton, middle);
    set_camera(e);
    e->frozen_time = 0;
    e->frozen_definition = d->effects ? original::figure_effect(d->effects, 0xd348f55) : 0;
    original::hold_effect(&e->ambient_effect, 0);
    if (d->ambient_effect) original::hold_effect(&e->ambient_effect, effect_at(d->ambient_effect, e->model()));
    return e;
}
AIEntity* create_entity(const char* name, const void* source) { return construct_entity(guest::ptr<AIEntity>(original::allocate(0x860)), name, source); }
int collect_bone(addr, addr bone, void* context) {
    struct Context { uint32_t count; Ptr<addr> bones; };
    auto& c = *static_cast<Context*>(context);
    c.bones.get()[c.count++] = bone;
    return 1;
}

// ---- the end
namespace {
void let_go(addr* effect) {
    if (!*effect) return;
    --guest::ref<int32_t>(*effect + 0x10c);
    original::drop_effect(effect);
}
void delete_bone_bodies(AIEntity* e) {
    const addr look = original::look_of(e);
    const addr shapes = guest::ref<addr>(guest::to_guest(xmn::zge::detail_of(guest::ptr<const zge::Geometry>(guest::ref<addr>(look + 0xc)), 0)) + 0xc);
    const addr* const bodies = e->bone_bodies.get();
    for (uint32_t i = 0; i < original::count_shapes(shapes); ++i) {
        port::Temporary<uint32_t> result;
        if (original::is_in_world(bodies[i])) original::remove_body(zge::physics_world(), &*result, bodies[i]);
    }
    zge::destroy_body_of(guest::ptr<zge::GraphicObject>(look));
    for (uint32_t i = 0; i < original::count_shapes(shapes); ++i) {
        struct Property { uint32_t key, unknown_04[3]; };
        const auto& properties = guest::ref<Array<Property>>(bodies[i] + 0x44);
        for (const uint32_t key : {1u, 2u})
            for (int32_t k = 0; k < properties.count; ++k) {
                if (properties.items.get()[k].key != key) continue;
                port::Temporary<std::array<uint32_t, 2>> value;
                original::take_body_property(bodies[i], &*value, key);
                break;
            }
        original::remove_user(bodies[i]);
    }
    zge::operator_delete(e->bone_bodies.get());
    e->bone_bodies = {};
    e->flags_50c &= ~(AIEntity::HasBoneBodies | 0x80u);
}
template <class T, class F> void destroy(Ptr<T> p, F destruct) {
    if (!p) return;
    destruct(p.get());
    zge::operator_delete(p.get());
}
}
void leave_radar(addr* mark) {
    original::Radar* const radar = original::radar();
    *mark = original::kNoRadarMarkTable;
    for (uint32_t i = 0; i < radar->count; ++i)
        if (radar->marks[i].value == guest::to_guest(mark)) {
            radar->marks[i] = radar->marks[radar->count - 1];
            --radar->count;
            return;
        }
}
void destruct_entity(AIEntity* e) {
    set_tables(e);
    const AIDefinition* const d = e->definition.get();
    for (int32_t i = 0; i < e->weapon_count; ++i)
        if (e->weapons.get()[i]->kind == kRanged) { original::forget_projectiles(e); break; }
    if (d->body == AIDefinition::Boss) original::camera_forgets(original::camera(), e);
    leave_teams(team_manager(), e);
    destroy(e->behaviors, &destruct_tree);
    destroy(e->behavior_records, &destruct_records);
    if (d->health_bar == 0) original::show_ally_bar(0);
    else if (d->health_bar == 1) original::show_boss_bar(0);
    while (e->weapon_count) remove_weapon(e, 0);
    if (e->target) original::stop_watching(e->target.get(), &e->watcher);
    if (e->wanted_target) original::stop_watching(e->wanted_target.get(), &e->watcher);
    if (e->flags_50c & AIEntity::HasBoneBodies) delete_bone_bodies(e);
    remove_member(target_manager(), e);
    List<AIEntity>* const all = original::enemies().get();
    for (int32_t i = 0; i < all->count; ++i)
        if (all->items.get()[i].get() == e) { all->remove(e); break; }
    zge::operator_delete(e->ragdoll_matrices.get());
    e->ragdoll_matrices = {};
    zge::operator_delete(e->ragdoll_bones.get());
    e->ragdoll_bones = {};
    original::leave_objects(original::named_objects(), e);
    if (!(e->flags_508 & AIEntity::Unknown508_4) && e->spawner) {
        port::virtual_call<void>(guest::ptr(e->spawner), 28, e, 0);
        e->spawner = 0;
    }
    {
        port::Temporary<News> news;
        news->kind = News::Removed;
        news->entity = guest::to_guest(e);
        zge::for_each(e->components->array(), {original::kTellComponent}, &*news);
    }
    zge::destroy(e->components->array());
    if (!(e->flags_508 & AIEntity::Unknown508_4)) drop_effects(e);
    destroy_physics(e);
    destroy(e->tasks, &destruct_runner);
    if (e->cloth) {
        for (int32_t i = 0; i < e->cloth->room; ++i)
            if (Cloth* const c = e->cloth->at(i)) {
                Cloth::destruct(c);
                zge::operator_delete(c);
            }
        zge::destroy(e->cloth->array());
    }
    xmn::world::delete_speech(guest::ptr<world::VoiceSlot>(e->speech.value));
    let_go(&e->frozen_effect);
    let_go(&e->ambient_effect);
    e->ragdoll_listener.table = original::kNoRagdollListenerTable;
    original::drop_effect(&e->ambient_effect);
    original::drop_effect(&e->frozen_effect);
    e->speaker = original::kSpeakerTable;
    xmn::world::delete_speech(guest::ptr<world::VoiceSlot>(at<addr>(e, 0x56c)));
    xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(guest::to_guest(e) + 0x578));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(e) + 0x578));
    xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(e) + 0x570));
    if (!(e->weapon_room & kForeignMemory)) original::release_physics(e->weapons.value, (e->weapon_room & 0x3fffffff) * 4);
    leave_radar(&e->radar_mark);
    e->watcher = original::kNoWatcherTable;
    at<addr>(e, 0x4b4) = original::kNoPhantomListenerTable;
    at<addr>(e, 0x4b0) = original::kNoProxyListenerTable;
    Target::destruct(reinterpret_cast<Target*>(e));
}
} // namespace xmn::world
