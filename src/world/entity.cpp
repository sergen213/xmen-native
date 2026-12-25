#include "world/entity.h"
#include "world/behavior_tree.h"
#include "world/behaviors.h"
#include "world/sights.h"
#include "world/task_runner.h"
#include "world/teams.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
template <class R, class... A> R call(addr object, uint32_t slot, A... a) { return port::virtual_call<R>(guest::ptr(object), slot, a...); }
Damageable* damageable(void* entity) { return original::cast<Damageable>(entity, original::kDamageableType); }
AIEntity* find_entity(uint32_t name) { return guest::ptr<AIEntity>(original::find_named(original::named_objects(), name)); }
}
AttackInfo* attack_named(AIDefinition::Attacks* attacks, uint32_t name) {
    for (uint32_t i = 0; attacks->list && i < 32; ++i)
        if (AttackInfo* const a = attacks->list.get()[i].get(); a && a->name == name) return a;
    return nullptr;
}
AttackInfo* find_attack(AIEntity* entity, uint32_t name) { return attack_named(&entity->definition->attacks, name); }
ReactionSet* reactions_named(AIDefinition::Reactions* reactions, uint32_t name) {
    for (const auto& r : reactions->list)
        if (r && r->name == name) return r.get();
    return nullptr;
}
ReactionSet* find_reactions(AIEntity* entity, uint32_t name) { return reactions_named(&entity->definition->reactions, name); }
Reaction* reaction_at(ReactionSet* set, int32_t index) { return set->at(uint32_t(index)); }
Reaction* reaction_against(ReactionSet* set, uint32_t key) {
    Reaction* found = nullptr;
    for (const auto& r : set->list)
        if (r && r->order == key) found = r.get();
    return found;
}

int activate(AIEntity* entity) {
    original::activate_object(entity);
    if (original::scene_runs() && original::scene_hides_enemies()) entity->message(name_hash(0, "IGC_disable"), nullptr);
    return 1;
}

// ---- targets
void target_gone(addr watcher, void* target) {
    AIEntity* const entity = guest::ptr<AIEntity>(watcher - offsetof(AIEntity, watcher));
    if (guest::to_guest(target) == entity->target.value) entity->target = {}, entity->known_target = {};
    if (guest::to_guest(target) == entity->wanted_target.value) entity->wanted_target = {};
}
void set_wanted_target(AIEntity* entity, AIEntity* target) {
    AIEntity* const before = entity->wanted_target.get();
    if (before && entity->target.value != guest::to_guest(before)) original::stop_watching(before, &entity->watcher);
    entity->wanted_target = to_ptr(target);
    if (!target) return;
    original::watch(target, &entity->watcher);
    entity->wanted_name = target->name;
}
void set_wanted_name(AIEntity* entity, uint32_t name) {
    entity->call<void>(79, find_entity(name));
    entity->wanted_name = name;
}
void choose_target(AIEntity* entity) {
    void* found;
    if (entity->definition->chooses_target != 1 && !original::shared_target_list()->targets[7]) found = original::player_character(0);
    else {
        original::shared_target_list()->chooser = to_ptr(entity);
        original::shared_target_list()->before = entity->target;
        original::shared_target_list()->choice = entity->definition->target_choice;
        original::shared_target_list()->order = entity->definition->target_order;
        original::fill_target_list(original::shared_target_list());
        found = original::first_target(&original::shared_target_list()->targets, 0);
    }
    if (void* const before = entity->target.get(); found != before) {
        if (before && before != entity->wanted_target.get()) original::stop_watching(before, &entity->watcher);
        entity->target = {guest::to_guest(found)};
        entity->known_target = {};
        if (found) {
            original::watch(found, &entity->watcher);
            entity->known_target = to_ptr(target_info(target_manager(), entity, entity->target.get()));
        }
        join_team(team_manager(), entity, uint32_t(Join::Numbered), guest::ptr<uint32_t>(entity->target.value));
    }
    if (entity->target) entity->known_target = to_ptr(target_info(target_manager(), entity, entity->target.get()));
}
int is_in_air(AIEntity* entity) { return entity->physics_proxy && guest::ref<uint32_t>(entity->physics_state + 0xc) == 2; }
int target_is_in_air(AIEntity* entity) {
    void* const target = entity->target.get();
    if (target == original::player_character(0)) return port::virtual_call<int>(target, 63) != 0;
    AIEntity* const other = original::cast<AIEntity>(target, original::kAIEntityType);
    return other && is_in_air(other);
}
void find_spawner(AIEntity* entity) {
    void* const spawner = original::cast<void>(find_entity(entity->spawner_name), original::kSpawnerType);
    entity->spawner = guest::to_guest(spawner);
    if (spawner) port::virtual_call<void>(spawner, 27, entity);
}

// ---- small ones
void push(AIEntity* entity, const Vec* by) {
    Vec& v = entity->velocity_pushed;
    v.x = v.x + x87(by->x), v.y = v.y + x87(by->y), v.z = v.z + x87(by->z);
    entity->flags_50c |= AIEntity::Pushed;
}
void set_impulse(AIEntity* entity, addr bone, const Vec* impulse) {
    entity->impulse_bone = bone;
    entity->impulse = *impulse;
    entity->flags_50c |= AIEntity::HasImpulse;
}
void set_unknown_80(AIEntity* entity, uint32_t on) {
    if (on) entity->flags_504 |= AIEntity::Unknown80;
    else entity->flags_504 &= ~AIEntity::Unknown80;
}
uint32_t name_of_class(AIEntity* entity) { return entity->definition->name; }
uint32_t body_kind(AIEntity* entity) { return entity->definition->body; }
Vec* home(AIEntity* entity) { return &entity->home_place; }
void set_home(AIEntity* entity, const Vec* place) { entity->home_place = *place; }
float circle_time(AIEntity* entity) { return entity->definition->circle_time; }
void set_state(AIEntity* entity, uint32_t state) { entity->state = state; }
Vec* moves_by(AIEntity* entity) { return &entity->moves_by; }

void drop_effects(AIEntity* entity) {
    for (uint32_t i = 0; i < entity->effect_count; ++i) {
        if (entity->effects[i]) original::delete_effect(entity->effects[i]);
        entity->effects[i] = 0;
    }
    if (entity->freeze_effect) original::delete_effect(entity->freeze_effect), entity->freeze_effect = 0;
    if (entity->thruster_effect) original::delete_effect(entity->thruster_effect), entity->thruster_effect = 0;
}
void update_cloth(AIEntity* entity, float dt) {
    if (!entity->cloth) return;
    for (int32_t i = 0; i < entity->cloth->room; ++i) original::update_cloth(entity->cloth->at(i), dt); // takes the room for the count
}
void change_ragdoll_part(AIEntity* entity, float) {
    x87 part = entity->ragdoll_change + x87(entity->ragdoll_part);
    if (part <= 0) part = 0;
    else if (part >= 1) part = 1;
    entity->ragdoll_part = part;
    if (entity->ragdoll) original::set_ragdoll_part(entity->ragdoll.get(), float(part));
}
// What a component of an entity hears.
struct News {
    enum Kind : uint32_t { Added, Updated, Animated, Unknown3, Removed, Collides, Unknown6, Unknown7 };
    uint32_t kind;
    addr entity;
    float dt;
    uint32_t animation[5], unknown_20[2], collides;
};
int tell_component(void* component, const void* what) {
    const News& n = *static_cast<const News*>(what);
    const addr c = guest::to_guest(component);
    switch (n.kind) {
    case News::Added: call<void>(c, 0, n.entity); break;
    case News::Updated: call<void>(c, 2, n.dt); break;
    case News::Animated: call<void>(c, 3, n.animation[0], n.animation[1], n.animation[2], n.animation[3], n.animation[4]); break;
    case News::Unknown3: call<void>(c, 4, n.unknown_20[0], n.unknown_20[1]); break;
    case News::Removed: call<void>(c, 1); break;
    case News::Collides: call<void>(c, 5, n.collides); break;
    case News::Unknown6: call<void>(c, 6); break;
    case News::Unknown7: call<void>(c, 7); break;
    default: break;
    }
    return 1;
}

// Turns towards the wanted rotation, faster when it is far away.
void turn_step(AIEntity* entity, float dt) {
    entity->position();
    const Vec wanted = entity->wanted.forward;
    Local<Matrix> now, inverse, next;
    entity->transform(&*now);
    original::invert(&*inverse, &*now);
    const Matrix& m = *inverse;
    const x87 across_it = m.up.x * x87(wanted.y) + m.forward.x * x87(wanted.z) + m.right.x * x87(wanted.x);
    const x87 along_it = m.up.z * x87(wanted.y) + m.forward.z * x87(wanted.z) + m.right.z * x87(wanted.x);
    x87 angle = angle_steps(zge::arc_tangent(across_it, along_it) * kStepsPerRadian) * x87(kDegreesPerStep);
    if (angle < 0) angle += 360;
    float turn = angle;
    entity->turning = AIEntity::TurningRight;
    if (180 < angle) {
        entity->turning = AIEntity::TurningLeft;
        turn = 360 - angle;
        turn = -x87(turn);
    }
    const float speed = entity->call<x87>(106);
    const x87 size = absolute(turn);
    const float step = (size > 80 ? ((size - 80) * x87(0.00999999978f) + 1) * speed : x87(speed)) * dt;
    x87 now_by = step;
    if (!(absolute(turn) > step)) {
        entity->flags_50c &= ~AIEntity::TurnsToWanted;
        entity->turning = AIEntity::NotTurning;
        now_by = turn;
    } else if (turn < 0) now_by = -now_by;
    original::rotate_matrix(&*now, &*now, int32_t(float(now_by * kStepsPerDegree)));
    Vec& forward = now->forward;
    normalize(forward, root(squared_xyz(forward.x, forward.y, forward.z)));
    across(&forward, &kDown, &forward);
    basis_along(&*next, &forward);
    entity->set_matrix(&*next);
}

void reach_of(uint32_t, uint32_t direction, float* degrees, float* distance) {
    const auto& r = original::reach(direction);
    *degrees = r.degrees;
    *distance = r.distance;
}

// ---- questions and orders of the behaviours
constexpr uint32_t kIsFree = 0x564a2eb, kIsNotGrabbed = 0x233e295, kIsThrownForward = 0x19a6734, kIsThrownBack = 0xe57a285, kIsFrozen = 0x7b74a7e, kIsMovingAhead = 0xdcf1f74; // hash values; the names are made up
constexpr uint32_t kIsGrabbedQuestion = 0x17b87ad;
int ask(AIEntity* entity, uint32_t question) {
    const auto grabs = [&](AIEntity* whom) {
        void* const target = entity->target.get();
        return target && port::virtual_call<int>(target, 8, kIsGrabbedQuestion, whom) == 1;
    };
    const auto victim = [&] { return damageable(entity->target.get()); };
    switch (question) {
    case kIsNotGrabbed: return entity->grab == AIEntity::NoGrab;
    case kIsFree: return entity->grab == AIEntity::Free;
    case kIsThrownBack: return entity->grab == AIEntity::ThrownBack;
    case kIsThrownForward: return entity->grab == AIEntity::ThrownForward;
    case kIsFrozen: return port::virtual_call<int>(&entity->damage_interface, 11);
    case kIsMovingAhead: return entity->turn_direction == 4 || entity->turn_direction == 3;
    case name_hash(0, "IsMovingLeft"): return entity->turn_direction == 1;
    case name_hash(0, "IsMovingRight"): return entity->turn_direction == 2;
    case name_hash(0, "ShouldCounter"): return entity->hits >= entity->definition->hits_to_counter;
    case name_hash(0, "InVortex"): return (entity->flags_504 & AIEntity::VortexRequested) != 0;
    case name_hash(0, "IsGrabbed"): return grabs(entity);
    case name_hash(0, "AreAnyGrabbed"): return grabs(nullptr);
    case name_hash(0, "IsTargetFrozen"): { void* const v = victim(); return v && port::virtual_call<int>(v, 11); }
    case name_hash(0, "IsTargetDead"): { void* const v = victim(); return v && port::virtual_call<int>(v, 5); }
    case name_hash(0, "IsTargetConcealed"): {
        void* const nightcrawler = original::cast<void>(entity->target.get(), original::kNightcrawlerType);
        return nightcrawler && original::is_teleporting(nightcrawler) & 0xff;
    }
    case name_hash(0, "IsFoeAhead"): {
        if (!entity->target) return 0;
        Local<Vec> local;
        return target_local_direction(target_manager(), &*local, entity, entity->target.get())->z > 0;
    }
    case name_hash(0, "HasLOS"): { const TargetInfo* const i = entity->sight(); return i && i->flags & TargetInfo::LineOfSight; }
    case name_hash(0, "IsSafe"): {
        struct Step { float distance, degrees; };
        port::Temporary<Step> step;
        reach_of(0, 4, &step->degrees, &step->distance);
        return has_room(entity, step->degrees, step->distance, 0) != 0;
    }
    default: return 0;
    }
}
void obey(AIEntity* entity, uint32_t order) {
    const auto throw_target = [&](uint32_t grab) {
        void* const target = entity->target.get();
        void* const hero = target ? original::cast<void>(target, original::kCharacterType) : nullptr;
        if (hero && port::virtual_call<int>(hero, 56, 0, 0)) entity->grab = grab;
    };
    const auto protect = [&](int open) { original::open_pool(port::virtual_call<void*>(&entity->damage_interface, 9), open, 0); };
    switch (order) {
    case 0x1f6c945: protect(1); entity->flags_504 &= ~AIEntity::MayMove20; break;
    case 0xf5fcc65: protect(0); entity->flags_504 |= AIEntity::MayMove20; break;
    case 0x19a6734: throw_target(AIEntity::ThrownForward); break;
    case 0xe57a285: throw_target(AIEntity::ThrownBack); break;
    case 0x233e295: entity->grab = AIEntity::NoGrab; break;
    case 0x564a2eb: entity->grab = AIEntity::Free; break;
    case 0x4b79015: entity->call<void>(36, 0); break;
    case 0x6484a85: entity->call<void>(36, 1); break;
    case 0xfa734b: entity->flags_504 |= AIEntity::IgnoresAttacks; break;
    case 0xd80bf05: entity->flags_504 |= AIEntity::Counters; break;
    case 0x838e8a5: entity->flags_504 &= ~AIEntity::Counters; break;
    case 0xb7bd175: entity->vulnerable = 1; break;
    default: break;
    }
}

// ---- defence
int direction_from(const Vec* here, const Matrix* looks, const Vec* there) {
    Vec forward = looks->forward, right = looks->right;
    normalize(forward, root(squared_xyz(forward.x, forward.y, forward.z)));
    normalize(right, root(squared_xyz(right.x, right.y, right.z)));
    Vec to = difference(*there, *here);
    if (is_nowhere(to)) return 1;
    normalize(to);
    const x87 ahead = forward.z * x87(to.z) + forward.y * x87(to.y) + forward.x * x87(to.x);
    const x87 aside = right.z * x87(to.z) + right.y * x87(to.y) + right.x * x87(to.x);
    if (ahead < 0) return aside < 0 ? (-aside < -ahead ? 2 : 4) : -ahead > aside ? 2 : 8;
    return aside < 0 ? (ahead > -aside ? 1 : 4) : ahead > aside ? 1 : 8;
}
int choose_defence(AIEntity* entity, const AttackNotice* attack) {
    float chance = 0, time = 0;
    uint32_t defence = 0;
    const Vec here = entity->position();
    Local<Matrix> looks;
    entity->transform(&*looks);
    const Vec there = position_of(attack->attacker.get());
    ReactionSet* const set = find_reactions(entity, attack->hit_name);
    ReactionSet* const usual = find_reactions(entity, name_hash(0, "Default"));
    if (!set) return 0;
    entity->blocked = to_ptr(set);
    Reaction* r = reaction_at(set, 0);
    if (const uint32_t key = entity->block_key) {
        r = reaction_against(set, key);
        if (!r) r = reaction_against(usual, key);
        if (!r) r = reaction_at(usual, 0);
    }
    if (r) {
        defence = r->defence;
        if (!defence) return 0;
        chance = r->defence_chance;
        if (chance == 0) return 5;
        time = r->defence_time;
        entity->reaction = to_ptr(r);
        Local<Vec> from, to;
        *from = here, *to = there;
        const int side = direction_from(&*from, &*looks, &*to);
        const x87 distance = root(squared_zyx(here.x - x87(there.x), here.y - x87(there.y), here.z - x87(there.z)));
        if (distance > r->defence_distance || side == 2) return 0;
    }
    if (attack->certain) return 1;
    if (random_part() * 100 <= chance) return int(defence);
    if (defence != 1) return 0;
    // Just after a block it blocks once more.
    ActionTimes* const times = entity->behaviors->times.get();
    if (!times || !(times_of(times, 0)->since < 0.25f) || !entity->reaction->may_go_on) return 0;
    entity->defence_time = time;
    return 1;
}
int blocks_again(AIEntity* entity) {
    ReactionSet* const set = entity->blocked.get();
    const Reaction* r = reaction_against(set, entity->block_key);
    if (!r) r = reaction_at(set, 0);
    uint32_t& blocking = original::name_of_blocking();     // the original computes the number at the first call
    if (!(original::names_known() & 1)) original::names_known() |= 1, blocking = name_hash(0, "BlockingBehavior");
    return r->blocks_again && entity->behaviors->current->name == blocking;
}
int may_be_countered(AIEntity* entity) {
    const Behavior* const current = entity->behaviors->current.get();
    if (!current) return 0;
    if (current->name == name_hash(0, "EvadeBehavior")) return 1;
    if (current->name != name_hash(0, "TeleportAttackBehavior")) return 0;
    if (!(entity->flags_504 & AIEntity::MayMove20)) return 1;
    return original::pool_is_open(port::virtual_call<void*>(&entity->damage_interface, 9), 0) || entity->vulnerable == 1;
}

// ---- radar
static AIEntity* marked(addr mark) { return guest::ptr<AIEntity>(mark - offsetof(AIEntity, radar_mark)); }
int is_on_radar(addr mark) {
    AIEntity* const entity = marked(mark);
    if (!(entity->on_radar & 0xff) || !(guest::ref<uint8_t>(entity->model()) & 0x20)) return 0;
    return port::virtual_call<x87>(&entity->damage_interface, 1, 0) > 0;
}
void radar_place(addr mark, float* to) {
    const Vec& p = marked(mark)->position();
    to[0] = p.x, to[1] = p.y, to[2] = p.z;
}
int radar_kind(addr mark) {
    AIEntity* const entity = marked(mark);
    void* const grabbed = port::virtual_call<void*>(original::player_character(0), 51);
    if (grabbed && entity->definition->radar_kind == 1) return grabbed == entity ? 2 : 1;
    if (entity->team == 1) return 5;
    const uint32_t name = entity->definition->name;
    const bool hovers = name == name_hash(0, "HovSent") || name == name_hash(0, "HovSentD");
    return hovers && original::level_kind() == 3 ? 3 : int(entity->definition->radar_kind);
}
int radar_angle(addr mark) {
    Local<Matrix> m;
    marked(mark)->transform(&*m);
    return int32_t(float(zge::arc_tangent(m->forward.x, m->forward.z) * kStepsPerRadian));
}
} // namespace xmn::world
