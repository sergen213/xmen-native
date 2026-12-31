// Tasks that fly: up and down, along splines of the level, and in a circle around the target.
#include "zge/bodies.h"
#include "world/aiming.h"
#include "world/navigation.h"
#include "world/paths.h"
#include "world/actions.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include "core/c_library.h"

namespace xmn::world {
namespace {
bool finished(AIEntity* entity) { return original::animation_finished(entity->model()); }
void set_velocity(AIEntity* entity, const Vec& v) {
    Local<Vec> to;
    *to = v;
    entity->set_velocity(&*to, 1, 0);
}
// To the end of a path: nothing to do any more.
int end_of_path(AIEntity* entity) {
    entity->stop(1);
    add_task(entity->tasks.get(), Task::FlownToEnd, nullptr);
    return 1;
}
void begin_spline(AIEntity* entity) {
    entity->tasks->forget_target();
    entity->flags_510 &= ~AIEntity::LooksAtTarget;
    entity->flags_50c = (entity->flags_50c & ~(AIEntity::Gravity | AIEntity::Moves | AIEntity::TurnsToWanted)) | AIEntity::FollowsSpline;
}
void* walk_animation(AIEntity* entity) { return original::find_animation(entity->animation_name(text::kWalk)); }
void go_along(AIEntity* entity, const Vec& here, const Vec& place, float speed) {
    Vec way = difference(place, here);
    if (!is_nowhere(way)) normalize(way);
    set_velocity(entity, scaled(way, speed));
}
// Flies straight to the path before it follows it.
void approach_path(AIEntity* entity, addr path, float t, const Vec& here, float step) {
    Local<Vec> way, forward, rotation;
    Local<Matrix> m;
    *way = difference(path_place(path, t), here);
    original::matrix_along(&*m, &*way);
    basis_along(&*m, &*way);
    entity->set_matrix(&*m);
    forward->z = step;
    entity->rotation(&*rotation);
    original::rotate_by(&*way, &*rotation, &*forward);
    *way = sum(*way, here);
    entity->set_nearby_position(&*way);
    entity->set_position(&*way);
}
void look_along_path(AIEntity* entity, Vec* direction) {
    Local<Matrix> m;
    original::matrix_along(&*m, direction);
    entity->set_matrix(&*m);
}
}

// ---- FlyVertical
int FlyVerticalAction::start(FlyVerticalAction* self, AIEntity* entity, AttackTask* data) {
    self->height = data->number_1c;
    self->wanted_speed = data->number_20;
    self->up = self->wanted_speed > 1e-5f ? 1 : self->wanted_speed < -1e-5f ? -1 : 0;
    self->acceleration = data->number_24;
    self->brakes_at_end = data->number_28 != 0;
    self->brakes = 0;
    if (self->brakes_at_end) {
        const float speed = absolute(self->wanted_speed);
        const float time = speed / absolute(self->acceleration);
        self->speed = self->wanted_speed;
        self->brake_distance = absolute(self->acceleration) * time * time * 0.5f;
    } else self->speed = entity->velocity().y;
    while (entity->tasks->mover_count) entity->tasks->pop();
    return 1;
}
int FlyVerticalAction::update(FlyVerticalAction* self, AIEntity* entity, float dt) {
    const float y = entity->position().y;
    Vec velocity = entity->velocity();
    const float left = (self->height - x87(y)) * self->up;
    if (left <= 1e-5f) return 1;
    if (self->brakes_at_end && !self->brakes && left <= self->brake_distance) {
        const float twice = x87(left) + left;
        self->brakes = 1;
        self->acceleration = self->speed / (twice / absolute(self->speed));
    }
    float gain = dt * x87(self->acceleration);
    gain = absolute(gain);
    x87 change;
    if (self->brakes) {
        if (const x87 most = absolute(self->speed); gain > most) gain = most;
        const int32_t sign = self->speed > 1e-5f ? -1 : self->speed < -1e-5f ? 1 : 0;
        change = x87(sign) * gain;
    } else {
        const float missing = self->wanted_speed - x87(self->speed);
        if (const x87 most = absolute(missing); gain > most) gain = most;
        change = gain * x87(self->up);
    }
    self->speed = change + self->speed;
    set_velocity(entity, {float(velocity.x * x87(0.75f)), self->speed, float(velocity.z * x87(0.75f)), 0});
    uint32_t turning = AIEntity::NotTurning;
    turn_toward_target(entity, &turning, 2, 0, dt);
    if (!self->brakes || !near_zero(self->speed)) return 0;
    entity->stop();
    return 1;
}
int FlyVerticalAction::end(FlyVerticalAction* self, AIEntity* entity) {
    if (self->brakes_at_end) entity->stop();
    return 1;
}

// ---- FlyOnSpline: follows a path and keeps a distance from the target
void FlyOnSplineAction::prepare() {
    on_path = 0;
    at = 0;
    segment = stance = animation = 0;
    distance = most_speed = least_speed = 0;
    plays_new = 0;
    last_path_place[0] = last_path_place[1] = last_path_place[2] = 0;
    cleared_3c = 0;
}
int FlyOnSplineAction::start(FlyOnSplineAction* self, AIEntity* entity, AttackTask* data) {
    if (data) {
        self->stance = data->stance;
        self->animation = data->kind;
        self->most_speed = data->number_1c;
        self->distance = data->number_20;
        self->least_speed = data->number_24;
    }
    if (self->most_speed == 0) self->most_speed = 60;
    if (self->distance == 0) self->distance = 45;
    void* animation = self->animation ? original::find_animation(self->animation) : nullptr;
    if (Action* const running = entity->tasks->own_mover(); running != self) { // only changes the one that flies
        if (FlyOnSplineAction* const other = static_cast<FlyOnSplineAction*>(running)) {
            other->stance = self->stance;
            if (self->animation) other->animation = self->animation, other->plays_new = 1;
            other->most_speed = self->most_speed;
            other->distance = self->distance;
        }
        return 0;
    }
    begin_spline(entity);
    self->on_path = 0;
    self->at = 0;
    self->path = guest::to_guest(zge::find_path(entity->path));
    if (self->path) self->segment = nearest_segment(path_at(self->path), &entity->position());
    if (!self->animation) animation = walk_animation(entity);
    entity->play(animation, 0.5f, 0x11, 0);
    return 1;
}
namespace {
// How fast the target comes nearer along a direction, compared with the entity itself.
x87 speed_of_target(Entity* target, const Vec& direction, float own_speed) {
    if (void* const character = original::cast<void>(target, original::kCharacterType)) {
        Vec velocity = original::character_velocity(character);
        if (!is_nowhere(velocity)) {
            const x87 speed = normalize(velocity);
            if (!(speed < 0.100000001f)) {
                const x87 along = (velocity.z * x87(direction.z) + velocity.y * x87(direction.y) + velocity.x * x87(direction.x)) * speed;
                return own_speed == 0 ? along : along - own_speed;
            }
        }
    }
    return own_speed == 0 ? x87(0) : -x87(own_speed);
}
x87 limited(x87 v, float most) { return v > most ? x87(most) : v < -most ? x87(-most) : v; }
}
int FlyOnSplineAction::update(FlyOnSplineAction* self, AIEntity* entity, float dt) {
    if (entity->tasks->own_mover() != self) return 0;
    if (finished(entity) || self->plays_new) {  // NOLINT(clang-analyzer-core.NullDereference): self is the object this was called on
        entity->play(self->animation ? original::find_animation(self->animation) : walk_animation(entity), 0.5f, 0x11, 0);  // NOLINT(clang-analyzer-core.NullDereference): self is the object this was called on
        entity->stance = self->stance;
        self->plays_new = 0;
    }
    if (!self->path) return 0;
    Local<Vec> here;
    *here = entity->position();
    const float t = follow_path(self->path, &*here, &self->segment, reinterpret_cast<Vec*>(self->last_path_place), 10);
    const Vec way = difference(path_place(self->path, t), *here);
    if (!self->on_path) {
        if (!(squared_zyx(way.x, way.y, way.z) <= 1)) {
            approach_path(entity, self->path, t, *here, original::spline_approach_speed() * x87(dt));
            return 0;
        }
        self->on_path = 1;
        self->at = t;
    }
    Vec& direction = path_direction(self->path, t);
    look_along_path(entity, &direction);
    Entity* const target = entity->target.get();
    const float apart = target_distance(target_manager(), entity, target);
    Local<Vec> local;
    target_local_direction(target_manager(), &*local, entity, target);
    const float length = zge::length_of_path(path_at(self->path));
    const float too_far = local->z < 0 ? self->distance - x87(apart) : x87(apart) + self->distance;
    const Vec& velocity = entity->velocity();
    float speed = root(squared_xyz(velocity.x, velocity.y, velocity.z));

    x87 change = limited(speed_of_target(target, direction, speed) * 0.0166666675f, 0.600000024f);
    original::spline_speed_part() = change;
    x87 from_distance = too_far / x87(self->distance);
    from_distance = limited(from_distance + from_distance, 1);
    original::spline_distance_part() = from_distance;
    change = limited(change + from_distance, 1);
    if (change < 0) {
        speed = change * original::spline_braking() * dt + speed;
        if (speed < self->least_speed) speed = self->least_speed;
    } else {
        speed = change * original::spline_acceleration() * dt + speed;
        const float most = self->most_speed;
        if (port::virtual_call<int>(&entity->damage_interface, 11) && local->z < 3) {
            if (const x87 half = most * x87(0.5f); speed > half) speed = half;
        } else if (speed > most) speed = most;
    }
    self->at = speed * x87(dt) / length + self->at;
    if (self->at >= 0.999000013f) return end_of_path(entity);
    go_along(entity, *here, path_place(self->path, self->at), speed);
    return 0;
}
int fly_on_spline_end(Action*, AIEntity* entity) {
    entity->flags_50c &= ~AIEntity::FollowsSpline;
    return 1;
}

// ---- FlyOnSplineVReg: like that, but the distance to the target gives the speed
void FlyOnSplineVRegAction::prepare() {
    time_off_path = 3.40282347e+38f;
    at = 0;
    segment = stance = animation = 0;
    first_way = near_distance = far_distance = first_speed = near_speed = far_speed = 0;
    plays_new = 0;
    last_path_place[0] = last_path_place[1] = last_path_place[2] = 0;
    cleared_2c = 0;
}
int FlyOnSplineVRegAction::start(FlyOnSplineVRegAction* self, AIEntity* entity, AttackTask* data) {
    if (data) {
        self->stance = data->stance;
        self->animation = data->kind;
        self->near_speed = data->number_1c;
        self->far_speed = data->number_20;
        self->near_distance = data->number_24;
        self->far_distance = data->number_28;
        self->first_speed = data->number_2c;
        self->first_way = data->number_30;
    }
    void* animation = self->animation ? original::find_animation(self->animation) : nullptr;
    if (Action* const running = entity->tasks->own_mover(); running != self) {
        if (FlyOnSplineVRegAction* const other = static_cast<FlyOnSplineVRegAction*>(running)) {
            other->stance = self->stance;
            if (self->animation) other->animation = self->animation, other->plays_new = 1;
            other->near_speed = self->near_speed;
            other->far_speed = self->far_speed;
            other->first_speed = self->first_speed;
            other->near_distance = self->near_distance;
            other->far_distance = self->far_distance;
            other->first_way = self->first_way;
        }
        return 0;
    }
    begin_spline(entity);
    self->time_off_path = 3.40282347e+38f;
    self->at = 0;
    const Vec& here = entity->position();
    self->start_place[0] = here.x, self->start_place[1] = here.y, self->start_place[2] = here.z;
    self->path = guest::to_guest(zge::find_path(entity->path));
    if (self->path) self->segment = nearest_segment(path_at(self->path), &entity->position());
    if (!self->animation) animation = walk_animation(entity);
    entity->play(animation, 0.5f, 0x11, 0);
    return 1;
}
int FlyOnSplineVRegAction::update(FlyOnSplineVRegAction* self, AIEntity* entity, float dt) {
    if (entity->tasks->own_mover() != self) return 0;
    if (finished(entity) || self->plays_new) {  // NOLINT(clang-analyzer-core.NullDereference): self is the object this was called on
        entity->play(self->animation ? original::find_animation(self->animation) : walk_animation(entity), 0.5f, 0x11, 0);  // NOLINT(clang-analyzer-core.NullDereference): self is the object this was called on
        entity->stance = self->stance;
        self->plays_new = 0;
    }
    if (!self->path) return 0;
    Local<Vec> here;
    *here = entity->position();
    const float t = follow_path(self->path, &*here, &self->segment, reinterpret_cast<Vec*>(self->last_path_place), 10);
    const Vec way = difference(path_place(self->path, t), *here);
    const float off = length_zyx(way);
    const bool near = off <= original::spline_near();
    if (!near) self->time_off_path = dt + x87(self->time_off_path);
    self->at = t;
    if (self->time_off_path > original::spline_patience()) {
        if (!near) {
            const float speed = original::spline_vreg_approach_speed() > self->first_speed ? original::spline_vreg_approach_speed() : self->first_speed;
            const x87 step = speed * x87(dt);
            approach_path(entity, self->path, t, *here, step < off ? float(step) : off);
            return 0;
        }
        self->time_off_path = 0;
        self->at = t;
    }
    look_along_path(entity, &path_direction(self->path, t));
    const float apart = target_distance(target_manager(), entity, entity->target.get());
    const x87 length = zge::length_of_path(path_at(self->path));
    const x87 flown = root(squared_zyx(here->x - x87(self->start_place[0]), here->y - x87(self->start_place[1]), here->z - x87(self->start_place[2])));
    float speed;
    if (apart < self->near_distance) speed = self->near_speed;
    else if (apart > self->far_distance) speed = self->far_speed;
    else {
        const x87 part = (apart - x87(self->far_distance)) / (self->near_distance - x87(self->far_distance));
        speed = part * (self->near_speed - x87(self->far_speed)) + self->far_speed;
    }
    if (flown < self->first_way) speed = (speed - x87(self->first_speed)) / self->first_way * flown + self->first_speed;
    self->at = speed * x87(dt) / length + self->at;
    if (self->at >= 0.999000013f) return end_of_path(entity);
    const Vec* const next = &path_place(self->path, self->at);
    if (entity->flags_50c & 0x10000) {                     // moved by hand and not by the physics
        entity->set_position(next);
        xmn::zge::bodies_follow(guest::ptr<zge::SceneObject>(entity->model()), 1, 1);
    } else go_along(entity, *here, *next, speed);
    return 0;
}

// ---- FlyWaypoints
// Is there room where the entity will soon be?
int can_fly(AIEntity* entity, const Vec* velocity, float) {
    const float length = length_xyz(*velocity);
    if (near_zero(length)) return 1;
    Local<Vec> place;
    *place = sum(entity->position(), scaled(*velocity, length * x87(0.15384616f)));
    return can_stand(&*place);
}
int FlyWaypointsAction::update(FlyWaypointsAction* self, AIEntity* entity, float dt) {
    if (entity->tasks->own_mover() != self) return 0;
    Entity* const target = entity->target.get();
    if (!target || port::virtual_call<int>(target, 8, 0x17b87ad, entity) == 1) return 0; // without a target the original crashes below
    const auto& reach = original::reach(entity->turn_direction);
    Local<Vec> step, velocity, rotation;
    *step = {0, reach.up, reach.ahead, 0};
    if (entity->speed != 0 && entity->turn_direction) {
        normalize(*step);
        *step = scaled(*step, entity->speed);
    }
    original::rotate_about_y(&*velocity, &*step, int32_t(float(reach.degrees * x87(kStepsPerDegree))));
    const float apart = target_distance(target_manager(), entity, target);
    const float up = position_of(target).y - x87(entity->position().y);
    float slope = -(up / x87(apart));
    if (!(slope > -1)) slope = -1;
    else if (!(slope < 1)) slope = 1;
    const int32_t climb = int32_t(float(c_library::arc_sine(slope) * kStepsPerRadian));
    const bool too_high_or_low = up < -5 || up > 1;
    if (is_nowhere(*velocity) && too_high_or_low && step->y == 0) {
        velocity->y = original::reach(uint32_t(Direction::Back)).ahead;
        if (up < 0) velocity->y = -velocity->y;
    } else if (too_high_or_low && step->y == 0) original::rotate_about_x(&*velocity, &*velocity, climb);
    entity->rotation(&*rotation);
    original::rotate_by(&*velocity, &*rotation, &*velocity);
    const auto stop_before_wall = [&] {
        if (can_fly(entity, &*velocity, dt)) return;
        const Vec& none = original::nowhere();
        velocity->x = none.x, velocity->y = none.y, velocity->z = none.z;
    };
    stop_before_wall();
    const Vec change = difference(*velocity, entity->velocity());
    const float much = squared_zyx(change.x, change.y, change.z);
    if (!near_zero(much)) {                                // not faster than its acceleration allows
        const x87 length = root(absolute(much));
        const x87 factor = (length > 6.5f ? x87(6.5f) : length) * dt / length;
        *velocity = sum(scaled(change, factor), entity->velocity());
    }
    stop_before_wall();
    entity->set_velocity(&*velocity, 1, 0);
    uint32_t turning = AIEntity::NotTurning;
    turn_toward_target(entity, &turning, 2, 0, dt);
    return 0;
}
} // namespace xmn::world
