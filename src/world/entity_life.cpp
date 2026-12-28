#include "world/program.h"
#include "zge/animation_player.h"
#include "world/target.h"
#include "zge/physics_world.h"
#include "world/navigation.h"
#include "world/anim_object.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/task_runner.h"
#include "world/teams.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr int kArmor = 2;
constexpr uint32_t kDeath = name_hash(0, "DEATH"), kCreate = name_hash(0, "CREATE");
bool dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
uint32_t task_of(AIEntity* e) { return e->tasks->current; }
const Vec* voice_place(AIEntity* e) { return world::voice_place(e, e->voice_bone); }
void let_go(addr* effect) {
    if (!*effect) return;
    --guest::ref<int32_t>(*effect + 0x10c);
    original::drop_effect(effect);
}
void tell_components(AIEntity* e, News::Kind kind, float dt) {
    port::Temporary<News> news;
    news->kind = kind;
    news->entity = guest::to_guest(e);
    news->dt = dt;
    zge::for_each(e->components->array(), {original::kTellComponent}, &*news);
}

// ---- parts of the update
void update_armor(AIEntity* e) {
    if (!HealthPools::is_used(health_pools(e), kArmor)) return;
    if (!dead(e)) port::virtual_call<void>(&e->pools, 4, float(port::virtual_call<x87>(&e->damage_interface, 1, 0)), kArmor);
    else {
        port::virtual_call<void>(&e->pools, 3, 0, kArmor);
        HealthPools::set_change(health_pools(e), kArmor, 0, 0);
    }
}
void think(AIEntity* e, float dt) {
    e->call<void>(40);
    if (task_of(e) == uint32_t(Task::Unknown1c)) e->time_of_hit = original::milliseconds();
    else if (original::milliseconds() - e->time_of_hit > 2000) e->hits = 0;
    if (e->no_cover_time > 0) e->no_cover_time = e->no_cover_time - x87(dt);
    update_records(e->behavior_records.get(), dt);
    update_tree(e->behaviors.get(), dt);
    if (AIEntity* const ally = e->ally_in_the_way.get()) {
        ally->no_cover_time = 1;
        e->ally_in_the_way = {};
    }
}
// Members of a team do not stand inside each other.
void keep_apart(AIEntity* e) {
    Team* const team = team_of(team_manager(), e);
    for (int32_t i = 0; i < team->count; ++i) {
        const float near = x87(original::ally_distance()) * original::ally_distance();
        AIEntity* const other = team_member(team, i);
        if (other == e || dead(other)) continue;
        const Vec& there = other->position();
        const Vec& here = e->position();
        Local<Vec> way;
        way->x = here.x - x87(there.x);
        way->y = here.y - x87(there.y);
        const x87 z = here.z - x87(there.z);
        way->z = z;
        const x87 sum = z * way->z + way->y * x87(way->y) + way->x * x87(way->x);
        const float squared = sum;
        if (!(sum < near)) continue;
        if (squared > 0) {
            const x87 by = (near - x87(squared)) * (1 / root(absolute(squared)) / near) * original::ally_push();
            way->x = way->x * by, way->y = way->y * by, way->z = way->z * by;
        } else {
            Local<Matrix> at;
            e->transform(&*at);
            const x87 by = original::ally_push();
            way->x = at->forward.x * by, way->y = at->forward.y * by, way->z = at->forward.z * by;
        }
        e->call<void>(98, &*way);
    }
}
void blend_second_animation(AIEntity* e) {
    port::Temporary<float> at;
    if (!(e->flags_510 & 2)) {
        const addr model = e->model();
        port::Temporary<float> start;
        xmn::zge::time_of(guest::ptr<zge::SceneObject>(model), &*at);
        original::start_of_animation(model, &*start);
        *at = *at - x87(*start);
    }
    const float time = *at;
    original::blend_animation(e->model(), e->blended_animation, time, e->blended_animation_run, 0, 0);
}
void update_voice(AIEntity* e, float dt) {
    if (!e->speech) return;
    original::move_speech(e->speech.value, voice_place(e), 0, 0);
    if (!e->tasks) return;
    const uint32_t task = name_of_task(task_of(e));
    if (e->voice) {
        if (e->voice_task == task) port::virtual_call<void>(&e->speaker, 1, e->voice, e->speech.value, dt, voice_place(e), 0, 0);
        else stop_speaking(e);
        return;
    }
    uint32_t detail = 0;
    if (BehaviorTree* const tree = e->behaviors.get())
        if (Behavior* const b = tree->current.get(); b && is_running(e->tasks.get(), b) && b->settings) detail = b->settings->chatter_key;
    void* const target = e->target.get();
    AIEntity* const other = original::cast<AIEntity>(target, original::kAIEntityType);
    speak(e, task, detail, other ? other->definition->name : target ? port::virtual_call<uint32_t>(target, 10) : 0);
}
}
void update_entity(AIEntity* e, float dt) {
    if (e->definition->health_bar != -1) e->call<void>(39);
    if (near_zero(dt)) return;
    update_armor(e);
    original::update_scene_figure(e->model());
    Target::update(reinterpret_cast<Target*>(e), dt);
    e->flags_504 &= ~AIEntity::AttackAnswered;
    if (!dead(e)) think(e, dt);
    update_tasks(e->tasks.get(), dt);
    if (e->flags_508 & AIEntity::UpdatesNow || e->turn_number == original::turn_to_update()) {
        update_physics_orders(e, float(dt + x87(e->time_since_turn)));
        e->time_since_turn = 0;
        e->flags_508 &= ~AIEntity::UpdatesNow;
    } else e->time_since_turn = dt + x87(e->time_since_turn);

    bool moved = false;
    if (!(e->flags_50c & AIEntity::FollowsSpline)
        || (original::level_kind() == 8 && (task_of(e) == uint32_t(Task::Idle) || task_of(e) == uint32_t(Task::PlayAnim)))) keep_apart(e);
    constexpr uint32_t kTurns = AIEntity::TurnsToWanted | 0x2000;
    if ((e->flags_50c & kTurns) == kTurns && task_of(e) != uint32_t(Task::Unknown1c) && task_of(e) != uint32_t(Task::Unknown1b)) {
        turn_step(e, dt);
        moved = true;
    }
    if (e->blended_animation) {
        blend_second_animation(e);
        moved = true;
    }
    e->call<void>(104, dt);
    update_cloth(e, dt);
    if (!is_nowhere(e->moves_by)) moved = true;
    if (e->definition->looks_around && e->flags_510 & AIEntity::AimsAtTarget) {
        e->call<void>(116);
        moved = false;
    }
    if (e->flags_510 & AIEntity::LooksAtTarget) e->call<void>(115);
    else if (moved) original::update_scene_figure(e->model());
    tell_components(e, News::Updated, dt);
    e->call<void>(68);
    // The animation turns the entity with a matrix whose place and fourth words are never set.
    for (Vec* const row : {&e->wanted.right, &e->wanted.up, &e->wanted.forward}) port::garbage(&row->w, 4);
    port::garbage(&e->wanted.position, sizeof(Vec));
    update_voice(e, dt);

    if (e->frozen_effect) {
        if (e->frozen_time > 0.5f) {
            original::end_effect(e->frozen_effect);
            original::hold_effect(&e->frozen_effect, 0);
        } else e->frozen_time = dt + x87(e->frozen_time);
    }
    if (e->blocking == 4) {
        if (e->defence_time > 0) e->defence_time = e->defence_time - x87(dt);
        if (e->defence_time <= 0) e->defence_time = 0, e->blocking = 0;
    }
}
// What a script or an attack told it: to fly somewhere, to fall.
void update_physics_orders(AIEntity* e, float dt) {
    if (!dead(e) && !e->spawner) find_spawner(e);
    if (!e->call<int>(0)) return;
    if (e->flags_50c & AIEntity::RagdollRuns && e->ragdoll) {
        const auto& bodies = guest::ref<Array<addr>>(original::ragdoll_bodies(e->ragdoll.get()));
        if (bodies.count) {
            Local<Vec> place;
            *place = original::middle_of_body(bodies.items.get()[0]);
            if (!zge::is_inside_world(reinterpret_cast<const zge::Vector*>(&*place))) e->flags_50c &= ~AIEntity::Ragdoll;
        }
    }
    if (e->flags_50c & AIEntity::Thrown) {
        if (e->landing_time <= 0 && !is_in_air(e)) {
            e->flags_50c &= ~AIEntity::Thrown;
            add_task(e->tasks.get(), Task::Unknown1d, nullptr);
        } else {
            e->landing_time = e->landing_time - x87(dt);
            const Vec& gravity = original::gravity_of(e->physics_world);
            const float x = gravity.x * x87(dt);
            e->velocity_wanted.x = x + x87(e->velocity_wanted.x);
            e->velocity_wanted.y = gravity.y * x87(dt) + e->velocity_wanted.y;
            e->velocity_wanted.z = gravity.z * x87(dt) + e->velocity_wanted.z;
        }
    }
    if (e->flags_50c & AIEntity::ObeysVelocity) {
        const x87 left = e->ordered_time - x87(dt);
        e->ordered_time = left;
        if (left <= 0) {
            e->flags_50c &= ~(AIEntity::ObeysVelocity | AIEntity::UnknownVelocity);
            e->stop();
        }
    }
}
void next_turn() {
    if (++original::turn_to_update() >= original::update_turns()) original::turn_to_update() = 0;
}

// ---- the end
void end_entity(AIEntity* e) {
    Target::beaten(reinterpret_cast<Target*>(e));
    const int loud = !(e->flags_508 & AIEntity::GoesAtOnce);
    e->play_flags |= AIEntity::Leaves;
    const Vec* const where = voice_place(e);
    if (e->sound.sound) original::start_sound(&e->sound, e->sound.sound, 0, where, 0, 1, loud, 0, 0, 0, 0, loud, 0);
    const AIDefinition* const d = e->definition.get();
    if (dead(e)) {
        if (const uint32_t effect = director_named(d, kDeath)) e->call<void>(123, effect, 1);
        if (d->effects) {
            const addr model = e->model();
            original::start_figure_effect(d->effects, d->death_record, model, nullptr, 0x10);
            if (d->scene == name_hash(0, "Bruiser") || d->scene == name_hash(0, "Lancer") || d->scene == name_hash(0, "Slicer")) e->call<void>(63, 0, 0);
        }
    }
    for (int32_t i = 0; i < e->weapon_count; ++i)
        for (uint32_t k = 0; k < 3; ++k) let_go(&e->weapons.get()[i]->lights[k]);
    let_go(&e->ambient_effect);
    e->call<void>(62, 0);
}
void despawn_entity(AIEntity* e, int now) {
    if (now) e->flags_508 |= AIEntity::GoesAtOnce;
    else e->flags_508 &= ~AIEntity::GoesAtOnce;
    if (!dead(e)) e->call<void>(22);
    port::virtual_call<void>(port::virtual_call<void*>(&e->damage_interface, 9), 3, 0, 0);
    if (e->spawner) {
        port::virtual_call<void>(guest::ptr(e->spawner), 28, e, now);
        e->spawner = 0;
    }
    if (void* const hero = original::cast<void>(e->target.get(), original::kCharacterType)) original::forget_attacker(hero, e);
    if (original::hides_figures()) original::show_instance(original::look_of(e), 0, 1);
    xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(e->model()));
    original::leave_update_list(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + 4, e);
}

// ---- small ones
void show_health(AIEntity* e) {
    struct Pools { uint8_t unknown_00[0x18]; float most, now; };
    const auto& pools = *port::virtual_call<const Pools*>(&e->damage_interface, 9);
    const float part = pools.now / x87(pools.most);
    const float armor = guest::ref<float>(guest::to_guest(e) + 0x148), most = pools.most;
    const AIDefinition* const d = e->definition.get();
    if (!d->shows_health) return;
    if (d->health_bar == 0) original::show_ally_health(part * x87(100));
    else if (d->health_bar == 1) {
        if (d->health_bar_of_two) original::show_boss_health(armor / x87(most) * 100, part * x87(100));
        else original::show_boss_health(part * x87(100), 0);
    }
}
int may_be_targeted(addr target_interface) {
    AIEntity* const e = guest::ptr<AIEntity>(target_interface - 0x78);
    if (!(e->flags_504 & AIEntity::Unknown80)) return 0;
    if (e->definition->always_targetable && !dead(e)) return 1;
    return e->call<int>(28);
}
void place_weapons(AIEntity* e) {
    Local<Matrix> at;                                      // nobody uses it
    for (int32_t i = 0; i < e->weapon_count; ++i)
        if (const WeaponSlot* const w = e->weapons.get()[i].get(); w->figure) original::place_of_component(w->component, &*at);
}
static void own_place(AIEntity* e, Vec* to) {
    if (const Vec* const p = e->call<const Vec*>(13)) to->x = p->x, to->y = p->y, to->z = p->z;
    const Vec& offset = original::middle_offset();
    to->x = offset.x + x87(to->x), to->y = offset.y + x87(to->y), to->z = offset.z + x87(to->z);
}
void middle_place(AIEntity* e, Vec* to) {
    const addr skeleton = original::skeleton_of(e->model());
    if (skeleton && e->middle_bone) original::bone_place(skeleton, e->middle_bone, &original::nowhere(), to, 0);
    else own_place(e, to);
}
void head_place(AIEntity* e, Vec* to) {
    const uint32_t middle = e->definition->middle_bone;    // head_bone was probably meant
    const uint32_t name = middle ? middle : name_hash(0, "head");
    const addr skeleton = original::skeleton_of(e->model()), bone = original::find_bone(skeleton, name);
    if (skeleton && bone) original::bone_place(skeleton, bone, &original::nowhere(), to, 0);
    else own_place(e, to);
}
uint32_t animation_name(AIEntity* e, const char* suffix) { return name_hash(e->definition->animation_set, suffix); }
void* own_animation(AIEntity* e, const char* suffix) { return suffix ? original::find_animation(e->animation_name(suffix)) : nullptr; }

// ---- arriving by teleport
int occupy_place(AIEntity* e, Vec* to, uint32_t place) {
    constexpr uint32_t kAhead = 0x7b00204, kRight = 0x75249e4, kBeside = 0x37b4094, kBehind = 0x3752042; // hash values; the names are made up
    enum Side : int { Ahead, Right, Left, Behind };
    AIEntity* const target = guest::ptr<AIEntity>(e->target.value);
    const auto stay = [&] {
        const Vec& p = e->position();
        to->x = p.x, to->y = p.y, to->z = p.z;
    };
    if (!target) {
        stay();
        return 0;
    }
    Local<Matrix> looks;
    target->transform(&*looks);
    const Setting* setting = e->setting(name_hash(0, "TeleportToTargetTestFixed"));
    const uint32_t by_shape = setting && setting->integer;
    setting = e->setting(name_hash(0, "TeleportToTargetDist"));
    const float distance = setting ? setting->number : 1;
    const Setting* const offset = e->setting(name_hash(0, "TeleportToTargetYOffset"));
    int side = Ahead;
    bool any_side = true;
    switch (place) {
    case kAhead: side = Ahead; break;
    case kRight: side = Right; break;
    case kBeside: side = Left; break;
    case kBehind: side = Behind; break;
    case name_hash(0, "TeleportAttackPosOtherSide"): {
        Local<Vec> there, here;
        original::middle_of(target, &*there);
        original::middle_of(e, &*here);
        switch (direction_from(&*there, &*looks, &*here)) {
        case 1: side = Behind; break;
        case 4: side = Left, any_side = false; break;
        case 8: side = Right, any_side = false; break;
        default: break;
        }
        break;
    }
    default: break;
    }
    float sign = 1;
    for (int32_t tries = 0;;) {
        const Vec* way = &looks->forward;
        float by = distance;
        const Vec* from;
        switch (side) {
        case Right:
            if (any_side) {
                sign = next_random() & 1 ? -1 : 1;
                by = sign * x87(distance);
            }
            way = &looks->right;
            break;
        case Left:
            if (any_side) {                                // the side that was not tried yet
                sign = -sign;
                by = sign * x87(distance);
            } else by = -distance;
            way = &looks->right;
            break;
        case Behind: by = -distance; break;
        default: break;
        }
        from = target->call<const Vec*>(13);
        original::add_scaled(to, from, way, by);
        if (offset) to->y = to->y - x87(offset->number);
        ++tries;
        if (++side >= 4) side = 0;
        if (tries >= 4) break;
        if (!find_nav_node(0, to, nullptr, 1) || !has_place(e, to, by_shape, target)) continue;
        to->w = 0;
        return 1;
    }
    stay();
    to->w = 0;
    return 0;
}

// ---- effects that belong to the figure
namespace {
struct FigureEffect { uint8_t unknown_00[0x3c]; uint32_t stays; uint8_t unknown_40[0xc]; uint32_t sets_effect_flag; uint8_t unknown_50[0x44]; addr figure; };
static_assert(offsetof(FigureEffect, figure) == 0x94);
addr new_effect(addr definition) { return original::construct_effect(original::effect_memory(0xb0), definition, 1); }
addr new_ending_effect(addr definition) { return original::construct_ending_effect(original::ending_effect_memory(0xc0), definition, 1); }
void run(addr effect) { port::virtual_call<void>(guest::ptr(effect), 3, 0); }
void end_with(addr effect, addr other) { port::virtual_call<void>(guest::ptr(effect), 19, other); }
void attach(AIEntity* e, addr* place, addr effect) {
    *place = effect;
    guest::ref<FigureEffect>(effect).stays = 1;
    guest::ref<FigureEffect>(effect).figure = e->model();
}
const Director* director_with_key(const AIDefinition* d, uint32_t name, uint32_t* index) {
    for (int32_t i = 0; i < d->directors.count; ++i)
        if (d->directors.items.get()[i].name == name) return *index = uint32_t(i), &d->directors.items.get()[i];
    return nullptr;
}
}
addr start_effect(AIEntity* e, uint32_t name, uint32_t follows) {
    const addr definition = original::find_effect(name);
    if (!definition) return 0;
    const addr effect = new_effect(definition);
    guest::ref<FigureEffect>(effect).stays = !follows;
    guest::ref<FigureEffect>(effect).figure = e->model();
    run(effect);
    return definition;
}
void create_effects(AIEntity* e) {
    enum : uint32_t { Unknown1 = 1, IsMaster = 2, IsSlave = 4 }; // a slave ends its master
    AIDefinition* const d = e->definition.get();
    e->effect_count = e->cleared_854 = 0;
    for (uint32_t& f : e->effect_flags) f = 0;
    uint32_t master = 0;
    for (const Director* a = first_director(d); a; a = next_director(d)) {
        const uint32_t n = e->effect_count;
        e->effect_definitions[n] = original::find_effect(a->name);
        if (a->slave_to && director_with_key(d, a->slave_to, &master)) {
            e->effect_flags[master] |= IsMaster;
            e->effect_flags[n] |= IsSlave;
        }
        e->effects[n] = 0;
        ++e->effect_count;
    }
    uint32_t n = 0;
    for (const Director* a = first_director(d); a; a = next_director(d), ++n) {
        if (!e->effect_definitions[n]) continue;
        attach(e, &e->effects[n], e->effect_flags[n] & IsSlave ? new_ending_effect(e->effect_definitions[n]) : new_effect(e->effect_definitions[n]));
        if (guest::ref<FigureEffect>(e->effects[n]).sets_effect_flag) e->effect_flags[n] |= Unknown1;
        if (a->key == kCreate) run(e->effects[n]);
    }
    n = 0;
    for (const Director* a = first_director(d); a; a = next_director(d), ++n) {
        if (!(e->effect_flags[n] & IsSlave)) continue;
        director_with_key(d, a->slave_to, &master);
        end_with(e->effects[n], e->effects[master]);
    }

    const uint32_t name = d->name;
    const bool flies = name == name_hash(0, "FlySent");
    if (!flies && name != name_hash(0, "HovSentD") && name != name_hash(0, "DefSent") && name != name_hash(0, "HovSent") && name != name_hash(0, "HrvSent")) return;
    if (flies && d->freezable) {
        if (const addr freezes = original::find_effect(name_hash(0, "FSentinel_FreezeCreate"))) {
            attach(e, &e->freeze_effect, new_effect(freezes));
            run(e->freeze_effect);
        }
        if (const addr thaws = original::find_effect(name_hash(0, "FSentinel_Thaw"))) {
            const addr effect = new_ending_effect(thaws);
            end_with(effect, e->freeze_effect);
            guest::ref<FigureEffect>(effect).stays = 0;
            run(effect);
        }
    }
    if (const addr thrusters = original::find_effect(name_hash(0, "FSentinel_Thrusters"))) {
        attach(e, &e->thruster_effect, new_effect(thrusters));
        run(e->thruster_effect);
    }
}
} // namespace xmn::world
