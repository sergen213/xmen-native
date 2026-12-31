// Tasks that mostly play an animation: waiting, blocking, circling, spawning, teleporting, being hurt, dying.
#include "zge/animation_player.h"
#include "zge/graphic_object.h"
#include "zge/scene.h"
#include "world/level_things.h"
#include "world/ai_task.h"
#include "world/entity_life.h"
#include "world/actions.h"
#include "world/bosses.h"
#include "world/definitions.h"
#include "world/entity.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include "zge/runtime_types.h"

namespace xmn::world {
using zge::name_hash;
namespace {
void* set_animation(AIEntity* entity, const char* suffix) { return original::find_animation(name_hash(entity->definition->animation_set, suffix)); }
bool finished(AIEntity* entity) { return original::animation_finished(entity->model()); }
float count_down(float& time, float dt) { return time = time - x87(dt); }

// Tells the running task of the entity that something is done.
void send_event(AIEntity* entity, addr table) {
    Local<Event> e;
    e->table = table;
    runner_event(entity->tasks.get(), entity, &*e);
    end_event(reinterpret_cast<Event*>(&*e));
}
// Visual effect that has a name.
struct Effect {
    addr table;
    uint8_t unknown_04[0x3c - 4];
    uint32_t stays;
    uint8_t unknown_40[0x94 - 0x40];
    addr model;
    void start() { port::virtual_call<void>(this, 3, 0); }
};
Effect* new_effect(uint32_t name) {
    const addr definition = name ? original::find_effect(name) : 0;
    return definition ? guest::ptr<Effect>(original::construct_effect(original::effect_memory(0xb0), definition, 1)) : nullptr;
}
// Another effect takes over from the running one and ends it.
void play_ending(uint32_t name, addr running) {
    const addr definition = name ? original::find_effect(name) : 0;
    if (!definition) return;
    Effect* const e = guest::ptr<Effect>(original::construct_ending_effect(original::ending_effect_memory(0xc0), definition, 1));
    port::virtual_call<void>(e, 19, running);
    e->stays = 0;
    e->start();
}
// To a place further away than it can reach with one step, it walks before anything else.
void walk_there(AIEntity* entity, MoveTask* data) {
    TaskRunner* const tasks = entity->tasks.get();
    tasks->forget_target();
    entity->flags_510 &= ~AIEntity::LooksAtTarget;
    entity->turn_direction = uint32_t(Direction::None);
    const Vec& here = entity->position();
    const x87 distance = root(squared_zyx(here.x - x87(data->to.x), here.y - x87(data->to.y), here.z - x87(data->to.z)));
    if (!(original::arrival_distance() * x87(1.00999999f) < distance)) return;
    Action* const move = new_move_to_point();
    move->start(entity, data);
    entity->tasks->push(move);
}
}
int clear_movers_at_end(Action*, AIEntity* entity) {
    entity->tasks->clear_movers();
    return 1;
}

// ---- Fallback
int FallbackAction::start(FallbackAction*, AIEntity* entity, MoveTask* data) {
    Action* const move = new_move_to_point();
    move->start(entity, data);
    entity->tasks->push(move);
    entity->turn_direction = uint32_t(Direction::Back);
    return 1;
}
int FallbackAction::update(FallbackAction*, AIEntity* entity, float) { return entity->tasks->mover_count == 0; }

// ---- JumpToPoint: turns away from the place, takes off backwards and flies to it on a parabola
namespace {
void play_of_set(AIEntity* entity, const char* part) {
    entity->play(original::find_animation(name_hash(entity->definition->animation_set, part)), 0.15f, 4);
}
}
int JumpToPointAction::start(JumpToPointAction* self, AIEntity* entity, MoveTask* data) {
    entity->tasks->forget_target();
    entity->flags_510 &= ~uint32_t(AIEntity::MayMove20);
    entity->turn_direction = uint32_t(Direction::None);
    self->place = data->to;
    return 1;
}
int JumpToPointAction::update(JumpToPointAction* self, AIEntity* entity, float dt) {
    constexpr uint32_t kInAir = 0x1000;                    // flag of the entity
    if (self->state == Turns) {
        Vec away = difference(entity->position(), self->place);
        across(&away, &kDown, &away);
        look_along(entity, away);
        self->state = TakesOff;
    }
    if (self->state == TakesOff) {
        Local<Matrix> now;
        struct Angles { float yaw, pitch, roll; };
        port::Temporary<Angles> angles;
        entity->transform(&*now);
        euler_angles(&angles->yaw, &angles->pitch, &angles->roll, &*now);
        Vec toward = difference(self->place, entity->position());
        across(&toward, &kDown, &toward);
        look_along(entity, toward);
        x87 angle = degrees_between(toward.x, toward.z) - x87(angles->yaw);
        while (angle < -180) angle += 360;
        while (angle > 180) angle -= 360;
        const bool faces = angle < 2 && angle > -2;
        play_of_set(entity, faces ? ".takeoff" : ".idle");
        if (faces) self->state = Crouches;
    }
    if (self->state == Crouches) {
        if (!finished(entity)) return 0;
        entity->flags_50c &= ~uint32_t(AIEntity::Gravity);
        const Vec& here = entity->position();
        const float x = self->place.x - x87(here.x), y = self->place.y - x87(here.y), z = self->place.z - x87(here.z);
        const float half_y = y * x87(0.5f);
        Vec way{x, 0, z, 0};
        const x87 length = normalize(way, root(squared_zyx(way.x, way.y, way.z)));
        self->length = float(length);
        self->bottom = float(half_y) - x87(5.0f);
        self->zero = 0;
        const x87 half = length * x87(0.5f);
        self->half_length = float(half);
        self->curve = float(half / x87(self->bottom) * half);
        entity->flags_50c |= AIEntity::FollowsSpline;
        self->velocity.x = way.x * x87(4.0f);
        self->velocity.y = way.y * x87(0.0f);
        self->velocity.z = way.z * x87(4.0f);
        play_of_set(entity, ".inair");
        entity->flags_50c |= kInAir;
        self->state = Flies;
        return 0;
    }
    if (self->state == Flies) {
        const Vec& here = entity->position();
        Vec left{float(here.x - x87(self->place.x)), 0, float(here.z - x87(self->place.z)), 0};
        const x87 far = normalize(left, root(squared_zyx(left.x, left.y, left.z)));
        if (far < 0.5f) {
            entity->flags_50c = (entity->flags_50c & ~(uint32_t(AIEntity::FollowsSpline) | kInAir)) | AIEntity::Gravity;
            play_of_set(entity, ".landing");
            self->state = Lands;
            return 0;
        }
        const float gone = float(x87(self->length) - far + x87(dt) * x87(4.0f));
        const x87 from_middle = x87(gone) - x87(self->half_length);
        x87 rise = from_middle * (from_middle / x87(self->curve));
        if (gone > self->half_length) rise = -rise;
        Local<Vec> velocity;
        *velocity = {self->velocity.x, float(rise), self->velocity.z, self->velocity.w};
        entity->set_velocity(&*velocity, 1, 0);
        return 0;
    }
    if (self->state == Lands && finished(entity)) {
        self->state = Done;
        return 1;
    }
    return 0;
}

// ---- Advance: walks to a place and looks at the target
int AdvanceAction::start(AdvanceAction*, AIEntity* entity, MoveTask* data) {
    Action* const move = new_move_to_point();
    move->start(entity, data);
    entity->tasks->push(move);
    entity->tasks->look_at_target(1);
    entity->tasks->follow_with_eyes(entity);
    entity->turn_direction = uint32_t(Direction::Forward);
    return 1;
}
int AdvanceAction::update(AdvanceAction*, AIEntity* entity, float) {
    entity->tasks->follow_with_eyes(entity);
    return entity->tasks->mover_count == 0;
}
int AdvanceAction::end(AdvanceAction*, AIEntity* entity) {
    entity->tasks->clear_movers();
    entity->tasks->stop_looking(0.1f);
    return 1;
}

// ---- Ambush: waits at a place
int AmbushAction::start(AmbushAction* self, AIEntity* entity, MoveTask* data) {
    walk_there(entity, data);
    self->state = Walks;
    self->animation = data->animation;
    self->idle = data->idle_animation;
    return 1;
}
int AmbushAction::update(AmbushAction* self, AIEntity* entity, float dt) {
    if (entity->tasks->mover_count) return 0;
    if (self->state == Walks) {
        self->state = Waits;
        entity->play(original::find_animation(self->idle), 0.15f, 1);
    } else if (self->state == Waits) turn_toward_target(entity, &self->turning, 2, 0, dt);
    return 0;
}
int AmbushAction::end(AmbushAction* self, AIEntity* entity) {
    entity->tasks->clear_movers();
    if (entity->no_cover_time > 0 || self->state != Waits) return 1;
    void* const target = entity->target.get();
    const bool surprised = target && target_info(target_manager(), entity, target)->flags & TargetInfo::Unknown2;
    PlayTask* const t = new_play_task(0, surprised ? 0.5f : 1.0f, 1);
    add_task(entity->tasks.get(), Task::Delay, t);
    release_task(t);
    return 1;
}

// ---- Search: goes to a place and looks around there
int SearchAction::start(SearchAction* self, AIEntity* entity, MoveTask* data) {
    walk_there(entity, data);
    self->state = Walks;
    self->animation = data->animation;
    return 1;
}
int SearchAction::update(SearchAction* self, AIEntity* entity, float) {
    if (entity->tasks->mover_count) return 0;
    bool left;
    if (self->state == Walks) {
        left = int32_t(next_random()) < 0;
        self->state = left ? LooksLeft : LooksRight;
        self->looks = 0;
    } else {
        if (!finished(entity)) return 0;
        if (++self->looks >= 3) return 1;
        left = self->state != LooksLeft;                   // the state never changes: from the second look on always the other side
    }
    void* look = set_animation(entity, left ? ".search.left" : ".search.right");
    if (!look) look = set_animation(entity, ".idle");
    entity->play(look, 0.15f, 4);
    return 0;
}

// ---- Block
void BlockAction::show(BlockAction* self, AIEntity* entity, Reaction* r) {
    self->animation_time = 0;
    const char* const name = r->block_animation.get();
    if (!name) return;
    void* animation = entity->animation(name);
    if (!animation) animation = entity->animation(find_reactions(entity, name_hash(0, "Default"))->at(0)->animation.get());
    self->shown = entity->animation_name(name);
    entity->blocking = 1;
    entity->play(animation, 0.15f, 4);
    if (r->gravity) entity->flags_50c |= AIEntity::Gravity;
    else entity->flags_50c &= ~AIEntity::Gravity;
    self->animation_time = original::animation_length(animation);
}
int BlockAction::start(BlockAction* self, AIEntity* entity, BlockTask* data) {
    self->reactions = data->reactions;
    self->animation = self->shown = data->animation;
    entity->turn_direction = uint32_t(Direction::None);
    entity->blocking = 1;
    if (self->animation) {
        void* const animation = original::find_animation(self->animation);
        entity->play(animation, 0.15f, 4);
        self->animation_time = original::animation_length(animation);
    } else {
        self->next = 0;
        if (Reaction* const r = self->reactions->at(0)) {
            show(self, entity, r);
            ++self->next;
        }
    }
    self->least_time = entity->call<float>(90);
    return 1;
}
int BlockAction::update(BlockAction* self, AIEntity* entity, float dt) {
    face_target(entity, 0);
    count_down(self->animation_time, dt);
    count_down(self->least_time, dt);
    if (!(self->animation_time <= 0) || !(self->least_time <= 0)) return 0;
    if (self->animation) return 1;
    Reaction* r = self->reactions->at(self->next);
    while (r && r->order) r = self->reactions->at(++self->next);
    if (!r) return 1;
    show(self, entity, r);
    ++self->next;
    return 0;
}
int BlockAction::end(BlockAction*, AIEntity* entity) {
    entity->reaction = {};
    return 1;
}
int BlockAction::event(BlockAction* self, AIEntity* entity, Event* e) {
    const uint32_t name = e->name();
    if (name == name_hash(0, "AnimAttackCheck")) {
        const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
        if (kind <= 9) self->open = !(kind & 1);
    } else if (name == name_hash(0, "AttackCollision") && self->open) {
        Entity* const attacker = static_cast<EntityEvent*>(e)->other.get();
        void* const character = original::cast<void>(attacker, original::kCharacterType);
        void* const victim = original::cast<void>(attacker, original::kDamageableType);
        if (!victim || (character && port::virtual_call<int>(character, 60, entity))) return 0;
        Local<Impact> impact;
        Local<Damage> damage;
        impact->animation = {text::kImpactLight.at};
        impact->death_animation = {text::kDeathLight.at};
        impact->always_3 = 3;
        impact->always_1 = 1;
        damage->amount = 1;
        damage->type = 1;
        damage->from = to_ptr(entity);
        damage->impact = to_ptr(&*impact);
        port::virtual_call<void>(victim, 0, &*damage, 0);
        self->open = 0;
    }
    return 0;
}

// ---- walking around the target. The entity ends it when something is in the way.
namespace {
int met_something(Event* event, uint32_t& ally, uint32_t& wall) {
    if (event->name() != name_hash(0, "Collision")) return 0;
    const CollisionEvent* const e = static_cast<CollisionEvent*>(event);
    Entity* const other = e->other.get();
    if (original::cast<void>(other, original::kAIEntityType) || original::cast<void>(other, original::kCharacterType)) ally = 1;
    else if (absolute(e->normal[1]) <= 0.600000024f) wall = 1;
    return 1;
}
// -1: no end
bool time_over(float& time, float dt) { return time != -1 && count_down(time, dt) <= 0; }
int go_on(AIEntity* entity, float dt) {
    face_target(entity, 0);
    return !step_is_free(entity, dt);
}
int circle(CircleAction* self, AIEntity* entity, Direction d) {
    self->started = 0;
    if (self->time == -2) self->time = entity->call<float>(73);
    entity->turn_direction = uint32_t(d);
    return 1;
}
int circle_on(CircleAction* self, AIEntity* entity, float dt, const char* animation) {
    if (!self->started) {
        entity->play(set_animation(entity, animation), 0.1f, 0x11);
        self->started = 1;
    } else if (time_over(self->time, dt)) return 1;
    return go_on(entity, dt);
}
}
int CombatAdjustAction::start(CombatAdjustAction* self, AIEntity* entity, AttackTask* data) {
    entity->turn_direction = uint32_t(Direction::None);
    self->animation = data->kind;
    self->time = std::bit_cast<float>(data->detail);
    self->started = 0;
    return 1;
}
int CombatAdjustAction::update(CombatAdjustAction* self, AIEntity* entity, float dt) {
    if (!self->started) {
        void* const animation = original::find_animation(self->animation);
        entity->play(animation, 0.1f, 0x11);
        if (self->time == 0) self->time = original::animation_length(animation);
        self->started = 1;
    } else if (time_over(self->time, dt)) return 1;
    return go_on(entity, dt);
}
int CombatAdjustAction::event(CombatAdjustAction* self, AIEntity*, Event* e) { return met_something(e, self->met_ally, self->met_wall); }
int CombatMoveAction::start(CombatMoveAction* self, AIEntity* entity, CombatMoveTask* data) {
    entity->tasks->look_at_target(0);
    self->looked = 0;
    entity->flags_510 &= ~2u;
    self->task = to_ptr(data);
    self->attack = data->attack;
    AttackInfo* const attack = find_attack(entity, data->attack);
    set_direction(entity, attack->direction);
    entity->speed = std::bit_cast<float>(attack->forward_speed);
    if (entity->flies()) self->time = 1;
    return 1;
}
int CombatMoveAction::update(CombatMoveAction* self, AIEntity* entity, float dt) {
    constexpr float kFacesWell = 2;                        // degrees
    const bool walking = entity->tasks->own_mover() != nullptr;
    if (!self->started) {
        self->started = 1;
        if (!walking) {
            self->started = uint32_t(turn_toward_target(entity, &self->turn, kFacesWell, 1, dt));
            if (!self->started) return 0;
        }
        entity->play(original::find_animation(self->task->animation), 0.1f, 4, walking ? 0 : original::kAnimationEvent);
        return 0;
    }
    entity->call<const Vec*>(zge::Entity::GetPlace);
    if (!walking) turn_toward_target(entity, &self->turn, kFacesWell, 0, dt);
    if (!self->looked) self->looked = 1;
    else if (zge::has_ended(entity->call<zge::SceneObject*>(zge::Entity::GetSceneObject))) return 1;
    if (entity->flies()) {
        const x87 left = self->time - x87(dt);
        self->time = left;
        if (left < 0) return 1;
    }
    return !step_is_free(entity, dt);
}
int CombatMoveAction::end(CombatMoveAction*, AIEntity* entity) {
    entity->flags_510 |= 2;
    entity->blended_animation = 0;
    entity->tasks->stop_looking(0.1f);
    return 1;
}
int CircleAction::start_left(CircleAction* self, AIEntity* entity, TaskData*) { return circle(self, entity, Direction::Left); }
int CircleAction::start_right(CircleAction* self, AIEntity* entity, TaskData*) { return circle(self, entity, Direction::Right); }
int CircleAction::update_left(CircleAction* self, AIEntity* entity, float dt) { return circle_on(self, entity, dt, ".strafe.left"); }
int CircleAction::update_right(CircleAction* self, AIEntity* entity, float dt) { return circle_on(self, entity, dt, ".strafe.right"); }
int CircleAction::event(CircleAction* self, AIEntity*, Event* e) { return met_something(e, self->met_ally, self->met_wall); }

// ---- waiting
static bool look_at_target_flat(AIEntity* entity) {
    Local<Vec> direction;
    target_direction(target_manager(), &*direction, entity, entity->target.get());
    if (is_nowhere(*direction)) return false;
    look_flat_along(entity, *direction);
    return true;
}
static void call_done(addr done, AIEntity* entity) { if (done) port::Original<void(AIEntity*)>::call(done, port::Convention::Cdecl, entity); }
int DelayAction::start(DelayAction* self, AIEntity*, PlayTask* data) {
    self->time = data->duration;
    self->done = data->is_done;
    return 1;
}
int DelayAction::update(DelayAction* self, AIEntity* entity, float dt) {
    if (count_down(self->time, dt) < 0) return 1;
    if (!entity->definition->movement && entity->target) look_at_target_flat(entity);
    return 0;
}
int DelayAction::end(DelayAction* self, AIEntity* entity) {
    call_done(self->done, entity);
    return 1;
}
int DespawnAction::start(DespawnAction*, AIEntity* entity, TaskData*) {
    entity->despawn(1);
    return 1;
}
int IdleAction::start(IdleAction* self, AIEntity* entity, PlayTask* data) {
    entity->turn_direction = uint32_t(Direction::None);
    if (!self->limited && data->duration != 0) {
        self->time = data->duration;
        self->limited = 1;
    }
    self->faces_target = data->face_target;
    entity->play(original::find_animation(data->animation), 0.1f, 0x11);
    if (entity->flies()) entity->stop();
    return 1;
}
int IdleAction::update(IdleAction* self, AIEntity* entity, float dt) {
    if (self->faces_target && entity->target) {
        uint32_t nearly;
        const Vec there = position_of(entity->target.get());
        turn_toward_place(entity, &there, 10, 0, &nearly);
    }
    return self->limited && count_down(self->time, dt) <= 0;
}

// ---- Spawn
int SpawnAction::start(SpawnAction* self, AIEntity* entity, PlayTask* data) {
    self->animation = guest::to_guest(original::find_animation(data->animation));
    self->started = 0;
    entity->flags_50c &= ~1u;
    self->shown = 0;
    self->moved = (entity->flags_504 & AIEntity::MayMove20) != 0;
    entity->flags_504 &= ~AIEntity::MayMove20;
    return 1;
}
int SpawnAction::update(SpawnAction* self, AIEntity* entity, float dt) {
    if (!self->started) {
        if (!self->animation) self->animation = guest::to_guest(set_animation(entity, ".spawn"));
        self->started = 1;
        if (void* const animation = guest::ptr(self->animation)) {
            entity->play(animation, 0, 0x10);
            self->time = original::animation_length(animation);
        } else self->time = 0;
        return 0;
    }
    if (!self->shown) {
        xmn::zge::hide(guest::ptr<zge::SceneObject>(entity->model()), 1);
        self->shown = 1;
    }
    return count_down(self->time, dt) <= 0;
}
int SpawnAction::end(SpawnAction* self, AIEntity* entity) {
    after_spawn(entity);
    if (self->moved) entity->flags_504 |= AIEntity::MayMove20;
    else entity->flags_504 &= ~AIEntity::MayMove20;
    return 1;
}

// ---- Reload
int ReloadAction::start(ReloadAction* self, AIEntity* entity, TaskData*) {
    entity->turn_direction = uint32_t(Direction::None);
    self->started = 0;
    return 1;
}
int ReloadAction::update(ReloadAction* self, AIEntity* entity, float) {
    if (!self->started) {
        if (!self->weapon) self->weapon = entity->weapon(0);
        guest::ptr<Weapon>(self->weapon)->reload();
        const auto& name = entity->stance == 1 ? text::kReloadKneeling : text::kReload;
        if (void* const animation = entity->animation(name)) entity->play(animation, 0.170000002f, 4);
        self->started = 1;
        return 0;
    }
    if (guest::ptr<Weapon>(self->weapon)->kind == 1 && finished(entity)) return 1;
    if (!entity->definition->movement) look_at_target_flat(entity);
    return 0;
}

// ---- PlayAnim
int PlayAnimAction::start(PlayAnimAction* self, AIEntity* entity, PlayTask* data) {
    entity->tasks->forget_target();
    entity->turn_direction = uint32_t(Direction::None);
    self->animation = data->animation;
    self->time = data->duration;
    self->done = data->is_done;
    self->faces_target = data->face_target;
    if (data->has_place) {
        self->place[0] = data->place.x, self->place[1] = data->place.y, self->place[2] = data->place.z;
        self->has_place = 1;
        self->faces = 0;
    }
    uint32_t flags = self->time > 0 ? 1 : 4;
    if (!finished(entity)) flags |= 0x10;
    entity->play(original::find_animation(self->animation), data->blend, flags);
    return 1;
}
int PlayAnimAction::update(PlayAnimAction* self, AIEntity* entity, float dt) {
    entity->tasks->forget_target();
    self->faces = 0;
    if (self->faces_target && self->has_place) {
        Local<Matrix> now;
        struct Angles { float yaw, pitch, roll; };
        port::Temporary<Angles> angles;
        entity->transform(&*now);
        euler_angles(&angles->yaw, &angles->pitch, &angles->roll, &*now);
        const Vec& here = entity->position();
        Vec direction{float(self->place[0] - x87(here.x)), float(self->place[1] - x87(here.y)), float(self->place[2] - x87(here.z)), 0};
        across(&direction, &kDown, &direction);
        look_along(entity, direction);
        x87 angle = degrees_between(direction.x, direction.z) - x87(angles->yaw);
        while (angle < -180) angle += 360;
        while (angle > 180) angle -= 360;
        self->faces = angle < 2 && angle > -2;
    } else if (self->faces_target) self->faces = look_at_target_flat(entity);
    if (self->time > 0 && count_down(self->time, dt) <= 0) return 1;
    return finished(entity) && self->time <= 0;
}
int PlayAnimAction::end(PlayAnimAction* self, AIEntity* entity) {
    call_done(self->done, entity);
    return 1;
}
static void send_script_command(uint32_t message) {
    void* const manager = find_object(name_hash(0, "ScriptMessageManager"), 0);
    if (!manager) return;
    struct Command { uint32_t message, unknown_4; };
    port::Temporary<Command> command;
    command->message = message;
    port::virtual_call<void>(manager, 8, name_hash(0, "execute"), &*command);
}
int PlayAnimAction::event(PlayAnimAction*, AIEntity* entity, Event* e) {
    if (e->name() != name_hash(0, "AnimAttackCheck")) return 0;
    switch (static_cast<AnimationEvent*>(e)->kind) {       // marks in cut scenes of single missions
    case 6:
        send_script_command(0x2c24fde);
        entity->message(0x17b87ca, nullptr);
        break;
    case 7: send_script_command(0x3f12395); break;
    case 8:
        if (Effect* const effect = new_effect(0xa35bef5)) {
            effect->model = entity->model();
            effect->stays = 0;
            effect->start();
        }
        break;
    case 9: send_script_command(0xbe29f95); break;
    default: break;
    }
    return 0;
}

// ---- MagicAttack: an animation with one of the attacks of Silver Samurai
namespace {
constexpr uint32_t kLightning = name_hash(0, "SilvSamLightingAttack"), kQuake = name_hash(0, "SilvSamQuakeAttack");
void* power_of(MagicAttackAction* self) { return guest::ptr(self->power); } // functions: 0 delete, 1 start, 2 strike, 3 end, 4 update
}
int MagicAttackAction::start(MagicAttackAction* self, AIEntity* entity, PlayTask* data) {
    original::magic_time() = 0;
    original::magic_started() = 0;
    entity->tasks->forget_target();
    entity->turn_direction = uint32_t(Direction::None);
    const AttackInfo* const info = find_attack(entity, data->attack);
    self->animation = info->move;
    self->time = data->duration;
    self->director = info->director;
    self->first_director = info->first_director;
    self->last_director = info->last_director;
    self->attack = data->attack;
    if (info->power == kLightning) self->power = guest::to_guest(construct_lightning(guest::ptr<LightningAttack>(original::allocate(sizeof(LightningAttack))), entity, self->attack, self->director, self->first_director));
    else if (info->power == kQuake) self->power = original::construct_quake(original::allocate(0x50), entity, self->attack, self->director);
    self->faces_target = data->face_target;
    if (data->has_place) {
        self->place[0] = data->place.x, self->place[1] = data->place.y, self->place[2] = data->place.z;
        self->has_place = 1;
        self->faces = 0;
    }
    entity->play(original::find_animation(self->animation), data->blend, 4);
    return 1;
}
int MagicAttackAction::update(MagicAttackAction* self, AIEntity* entity, float dt) {
    if (zge::dynamic_cast_to(entity, original::kAIEntityType, original::kSilvSamType)) {
        original::magic_time() = original::magic_time() + x87(dt);
        if (original::magic_time() > 0.5f && !original::magic_started()) {
            port::virtual_call<void>(power_of(self), 2);
            original::magic_started() = 1;
        }
    }
    port::virtual_call<void>(power_of(self), 4, dt);
    return PlayAnimAction::update(self, entity, dt);
}
int MagicAttackAction::end(MagicAttackAction* self, AIEntity* entity) {
    port::virtual_call<void>(power_of(self), 3);
    if (self->power) port::virtual_call<void>(power_of(self), 0, 1);
    self->power = 0;
    return PlayAnimAction::end(self, entity);
}
int MagicAttackAction::event(MagicAttackAction* self, AIEntity* entity, Event* e) {
    if (e->name() == name_hash(0, "AnimAttackCheck")) {
        const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
        if (kind == 10 || kind == 11) {
            port::virtual_call<void>(power_of(self), kind - 9);
            return 1;
        }
    }
    return PlayAnimAction::event(self, entity, e);
}

// ---- Teleport
namespace {
void set_vulnerable(AIEntity* entity, Event* e) {
    const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
    if (kind <= 1) entity->vulnerable = kind + 1;
}
void teleport_sound(AIEntity* entity, uint32_t name) {
    if (const addr sound = director_named(entity->definition.get(), name)) entity->call<void>(123, sound, 1);
}
}
void TeleportAction::leave(TeleportAction* self, AIEntity* entity) {
    teleport_sound(entity, name_hash(0, "TeleportStart"));
    if (entity->definition->effects) {
        port::Temporary<addr> smoke;
        original::start_figure_effect(entity->definition->effects, 0x39c3b6c, entity->model(), &*smoke, 0);
        original::hold_effect(&self->smoke, *smoke);
        const addr trail = original::figure_effect(entity->definition->effects, 0x4cf6725);
        if (trail && guest::ref<addr>(trail + 0x10)) {
            const char* const figure = original::name_of_figure(entity->model());
            original::hold_effect(&self->trail, original::effect_of_name(name_hash(name_hash(guest::ref<uint32_t>(trail + 0x10), text::kDot), figure)));
        }
    }
    if (self->trail) original::turn_effect(self->trail, 0);
    self->away = 1;
    xmn::zge::hide(guest::ptr<zge::SceneObject>(entity->model()), 0);
    original::hide_parts(entity->model());
    entity->show(0);
}
void TeleportAction::arrive(TeleportAction* self, AIEntity* entity) {
    if (self->near_target && !occupy_place(entity, &self->to, self->place)) self->data->status = Status::Failed;
    entity->show(1);
    if (self->smoke) original::end_effect(self->smoke);
    if (self->trail) original::turn_effect(self->trail, 1);
    entity->set_nearby_position(&self->to);
    entity->set_position(&self->to);
    face_target(entity, 1);
    xmn::zge::hide(guest::ptr<zge::SceneObject>(entity->model()), 1);
    original::show_parts(entity->model());
    teleport_sound(entity, name_hash(0, "TeleportEnd"));
}
int TeleportAction::start(TeleportAction* self, AIEntity* entity, TeleportTask* data) {
    self->data = to_ptr(data);
    self->time = data->time;
    self->to = data->to;
    self->place = data->extra;
    self->animation = data->animation;
    self->near_target = data->near_target;
    if (self->animation) entity->play(original::find_animation(self->animation), 0.1f, 4);
    else leave(self, entity);
    return 1;
}
int TeleportAction::update(TeleportAction* self, AIEntity* entity, float dt) {
    if (!self->away || !(count_down(self->time, dt) <= 0)) return 0;
    if (self->near_target) {
        const Setting* const s = entity->setting(name_hash(0, "TeleportToAirborneTargets"));
        if (s && !s->integer && target_is_in_air(entity)) return 0;
    }
    arrive(self, entity);
    return 1;
}
int TeleportAction::end(TeleportAction* self, AIEntity* entity) {
    if (self->away && self->time > 0) arrive(self, entity);
    return 1;
}
int TeleportAction::event(TeleportAction* self, AIEntity* entity, Event* e) {
    const uint32_t name = e->name();
    if (name == name_hash(0, "ReadyToTeleport")) {
        leave(self, entity);
        return 1;
    }
    if (name == name_hash(0, "AnimVulnerableCheck")) set_vulnerable(entity, e);
    return 0;
}
void TeleportAction::release_effects(TeleportAction* self) {
    if (self->smoke) {
        --guest::ref<uint32_t>(self->smoke + 0x10c);
        original::drop_effect(&self->smoke);
    }
    original::drop_effect(&self->trail);
    original::drop_effect(&self->smoke);
}

// ---- TakeDamage
namespace {
// Lightning and the like around a victim, until the entity is free of it.
void end_shock(TakeDamageAction* self) {
    AIEntity* const entity = self->entity.get();
    if (!self->effect) return;
    play_ending(entity->call<uint32_t>(122), self->effect);
    if (entity->flags_508 & AIEntity::Unknown508_4 || !self->effect) return;
    original::release_object(self->effect);
    self->effect = 0;
    entity->call<void>(119, 0);
}
}
void TakeDamageAction::show(TakeDamageAction* self, AIEntity* entity, Reaction* r) {
    const auto find = [&](Ptr<const char> Reaction::* name) {
        void* const animation = entity->animation((r->*name).get());
        return animation ? animation : entity->animation((find_reactions(entity, name_hash(0, "Default"))->at(0)->*name).get());
    };
    entity->death_animation = r->death_animation ? guest::to_guest(find(&Reaction::death_animation)) : 0;
    void* animation = nullptr;
    if (r->animation) {
        animation = find(&Reaction::animation);
        entity->play(animation, r->blend, r->loops ? 1 : 4);
    }
    switch (r->time_kind) {
    case Reaction::NoTime: self->time = 0; break;
    case Reaction::FixedTime: self->time = r->time; break;
    case Reaction::Forever: self->time = -1; break;
    case Reaction::WholeAnimation: self->time = original::animation_length(animation); break;
    default: break;
    }
    if (Effect* const effect = new_effect(r->effect)) {
        effect->model = entity->model();
        effect->stays = r->effect_does_not_stay == 0;
        effect->start();
        original::attach_effect(guest::to_guest(effect), entity->model(), 0);
    }
    self->until_next = entity->call<float>(87);
    if (r->gravity) entity->flags_50c |= AIEntity::Gravity;
    else entity->flags_50c &= ~AIEntity::Gravity;
    if (r->shocked) {
        entity->flags_504 |= AIEntity::Unknown10;
        if (Effect* const effect = new_effect(entity->call<uint32_t>(120))) {
            self->effect = guest::to_guest(effect);
            effect->stays = 1;
            effect->model = entity->model();
            effect->start();
            entity->call<void>(119, self->effect);
        }
        play_ending(entity->call<uint32_t>(121), self->effect);
    } else {
        entity->flags_504 &= ~AIEntity::Unknown10;
        end_shock(self);
    }
    self->moved = (entity->flags_50c & AIEntity::Moves) != 0;
}
int TakeDamageAction::start(TakeDamageAction* self, AIEntity* entity, BlockTask* data) {
    self->entity = to_ptr(entity);
    entity->tasks->forget_target();
    entity->flags_510 &= ~AIEntity::LooksAtTarget;
    entity->call<void>(62, 0);
    entity->turn_direction = uint32_t(Direction::None);
    self->reactions = data->reactions;
    after_spawn(entity);
    self->next = 0;
    const bool random = self->reactions->random;
    if (random) self->next = uint8_t(next_random() % self->reactions->count);
    if (Reaction* const r = self->reactions->at(self->next)) {
        show(self, entity, r);
        if (!random) ++self->next;
    }
    return 1;
}
int TakeDamageAction::update(TakeDamageAction* self, AIEntity*, float dt) {
    if (self->time < 0) return 0;
    AIEntity* const entity = self->entity.get();
    count_down(self->time, dt);
    count_down(self->until_next, dt);
    if (self->time <= 0) {
        self->time = 0;
        Reaction* const r = self->reactions->at(self->next);
        if (r && !self->reactions->random) {
            show(self, entity, r);
            ++self->next;
        }
    }
    if (self->hits < entity->call<uint32_t>(88) && !(self->time <= 0 && self->until_next <= 0)) return 0;
    send_event(entity, original::kDamageDoneEvent);
    return 1;
}
int TakeDamageAction::end(TakeDamageAction* self, AIEntity*) {
    AIEntity* const entity = self->entity.get();
    entity->stop(1);
    if (self->moved) entity->flags_50c |= AIEntity::Moves;
    else entity->flags_50c &= ~AIEntity::Moves;
    const uint32_t movement = entity->definition->movement;
    if (movement >= 1 && movement <= 4) entity->flags_50c &= ~AIEntity::Gravity;
    else entity->flags_50c |= AIEntity::Gravity;
    entity->flags_504 &= ~AIEntity::Unknown10;
    entity->vulnerable = 0;
    end_shock(self);
    return 1;
}
int TakeDamageAction::event(TakeDamageAction* self, AIEntity*, Event* e) {
    const uint32_t name = e->name();
    if (name == name_hash(0, "AnimVulnerableCheck")) set_vulnerable(self->entity.get(), e);
    return name == 0x2c74d64;
}

// ---- Death
int DeathAction::start(DeathAction* self, AIEntity* entity, TaskData*) {
    self->started = 0;
    self->had_flag_2 = (entity->flags_508 & 2) != 0;
    self->stay_time = entity->time_dead;
    self->fades = 0;
    if (entity->definition->name == name_hash(0, "GiaSent"))
        while (entity->tasks->mover_count) entity->tasks->pop();
    entity->call<void>(62, 0);
    entity->show(0);
    return 1;
}
int DeathAction::update(DeathAction* self, AIEntity* entity, float dt) {
    if (!self->started) {
        self->time = 0;
        if (void* const animation = guest::ptr(entity->death_animation)) {
            self->time = original::animation_length(animation);
            entity->play(animation, 0.1f, 0);
        }
        self->started = 1;
        self->look = original::look_of(entity);
        if (entity->definition->body == 2) send_script_message(0x878d1c8, nullptr);
        return 0;
    }
    if (self->fades) {
        const x87 left = count_down(self->fade_time, dt);
        if (!(left <= 0)) {
            zge::set_opacity(guest::ptr<zge::GraphicObject>(self->look), uint32_t(int32_t(float(left / original::death_fade_time() * 255))));
            return 0;
        }
    } else if (self->leaves) {
        if (!(count_down(self->stay_time, dt) <= 0)) return 0;
    } else {
        if (!(count_down(self->time, dt) <= 0)) return 0;
        if (original::bodies_hide()) entity->show(0);
        self->fades = 1;
        self->fade_time = original::death_fade_time();
        return 0;
    }
    entity->despawn(0);
    return 1;
}
int RagdollDeathAction::start(RagdollDeathAction* self, AIEntity* entity, TaskData* data) {
    if (const auto* const task = reinterpret_cast<const RagdollDeathTask*>(data)) {
        self->part = task->part;
        self->push = task->push;
    } else {
        self->part = original::parts_of_model(original::skeleton_of(entity->model()));
        self->push.x = 0, self->push.y = 1, self->push.z = 0;
    }
    return DeathAction::start(self, entity, data);
}
// Left out: with the switch "Debug.Ragdoll.HackTestGetup" the original tried to let him stand up, with places that it never set.
int RagdollDeathAction::update(RagdollDeathAction* self, AIEntity* entity, float dt) {
    if (!self->started) {
        self->time = original::ragdoll_duration();
        entity->flags_50c |= 0x20;
        set_impulse(entity, self->part, &self->push);
        self->started = 1;
        self->figure = original::look_of(entity);
    } else if (self->disappears) {
        const x87 left = count_down(self->left, dt);
        if (left <= 0) entity->despawn(0);
        else zge::set_opacity(guest::ptr<zge::GraphicObject>(self->figure), uint32_t(int32_t(float(left / original::ragdoll_fade_time() * 255))));
    } else if (count_down(self->time, dt) <= 0) {
        self->left = original::ragdoll_fade_time();
        self->disappears = 1;
    }
    return 0;
}
} // namespace xmn::world
