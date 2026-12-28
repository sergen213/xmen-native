#include "world/ai_entity.h"
#include "world/navigation.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include "zge/text.h"

namespace xmn::world {
TargetInfo* AIEntity::sight() {
    if (!target) known_target = {};
    else if (!known_target || known_target->target.value != target.value)
        known_target = to_ptr(target_info(target_manager(), this, target.get()));
    return known_target.get();
}

addr has_room(AIEntity* entity, float degrees, float distance, addr start_node) {
    Local<Vec> ahead, step, rotation;
    ahead->z = distance;
    original::rotate_about_y(&*step, &*ahead, int32_t(float(degrees * x87(kStepsPerDegree))));
    Vec& start = original::room_start();
    Vec& end = original::room_end();
    const Vec& here = entity->position();
    start.x = here.x, start.y = here.y, start.z = here.z;
    entity->rotation(&*rotation);
    original::rotate_by(&*step, &*rotation, &*step);
    end.x = start.x + x87(step->x);
    end.z = start.z + x87(step->z);
    end.y = start.y + x87(step->y) - 1;
    start.y = start.y - x87(1);
    const addr found = find_nav_node(start_node, &end, nullptr, 4);
    if (!found) original::last_free_place() = end;
    return found;
}

void turn_to(AIEntity* entity, const Matrix* to, uint8_t at_once) {
    if (at_once) {
        entity->set_matrix(to);
        entity->flags_50c &= ~AIEntity::TurnsToWanted;
        return;
    }
    entity->wanted = *to;
    entity->flags_50c |= AIEntity::TurnsToWanted;
}
void look_along(AIEntity* entity, const Vec& direction, bool at_once) {
    Local<Matrix> m;
    basis_along(&*m, &direction);
    turn_to(entity, &*m, at_once);
    if (at_once) return;
    port::garbage(&entity->wanted.forward.w, 4);
    port::garbage(&entity->wanted.position, sizeof(Vec));
}
void look_flat_along(AIEntity* entity, Vec direction) {
    across(&direction, &kDown, &direction);
    look_along(entity, direction);
}
void face_target(AIEntity* entity, int at_once) {
    const Vec here = entity->position();
    const Vec& there = position_of(entity->target.get());
    const Vec direction{float(there.x - x87(here.x)), 0, float(there.z - x87(here.z)), 0};
    if (!is_nowhere(direction)) look_along(entity, direction, at_once != 0);
}
static bool within(float angle, float tolerance) { return angle < tolerance && -x87(tolerance) < angle; }
int turn_toward_target(AIEntity* entity, uint32_t* state, float tolerance, int animate, float dt) {
    void* const target = entity->target.get();
    Local<Vec> local;
    Vec direction = *target_direction(target_manager(), &*local, entity, target);
    if (is_nowhere(direction)) return 0;
    across(&direction, &kDown, &direction);
    if (is_nowhere(direction)) return 0;
    look_along(entity, direction);
    const Vec seen = *target_local_direction(target_manager(), &*local, entity, target);
    const float angle = degrees_between(seen.x, seen.z);
    if (within(angle, tolerance)) {
        *state = AIEntity::NotTurning;
        return 1;
    }
    const uint32_t turning = entity->turning;
    if (turning != *state) {
        if (animate && turning <= AIEntity::NotTurning) {
            const auto& name = turning == AIEntity::TurningLeft ? text::kTurnLeft : turning == AIEntity::TurningRight ? text::kTurnRight : text::kIdle;
            entity->play(entity->animation(name), 0.1f, 0x11);
        }
        *state = turning;
    }
    const float step = dt * x87(entity->definition->turn_speed);
    return step + x87(tolerance) > absolute(angle);
}
int turn_toward_place(AIEntity* entity, const Vec* place, float tolerance, uint32_t animation, uint32_t* nearly) {
    const Vec here = entity->position();
    Local<Vec> rotation, direction, seen;
    entity->rotation(&*rotation);
    *direction = difference(*place, here);
    across(&*direction, &kDown, &*direction);
    look_along(entity, *direction);
    to_local(&*seen, &*rotation, &*direction);
    const float angle = degrees_between(seen->x, seen->z);
    *nearly = 1;
    if (within(angle, tolerance)) return 1;
    if (seen->z < 1 && (angle > 60 || angle < -60)) *nearly = 0;
    if (animation) entity->play(original::find_animation(animation), 0.1f, 0x11);
    return 0;
}
int set_direction(AIEntity* entity, uint32_t name) {
    Direction d = Direction::None;
    const bool known = direction_named(name, d);
    entity->turn_direction = uint32_t(d);
    return known;
}
bool direction_named(uint32_t name, Direction& d) {
    switch (name) {
    case zge::name_hash(0, "dir_nomove"): d = Direction::None; return true;
    case zge::name_hash(0, "dir_left"): d = Direction::Left; return true;
    case zge::name_hash(0, "dir_right"): d = Direction::Right; return true;
    case zge::name_hash(0, "dir_back"): d = Direction::Back; return true;
    case zge::name_hash(0, "dir_forward"): d = Direction::Forward; return true;
    case zge::name_hash(0, "dir_up"): d = Direction::Up; return true;
    case zge::name_hash(0, "dir_down"): d = Direction::Down; return true;
    default: return false;
    }
}
int step_is_free(AIEntity* entity, float dt) {
    if (!entity->turn_direction) return 1;
    const Vec step = scaled(entity->velocity(), dt);
    if (near_zero(float(x87(step.y) * step.y + x87(step.z) * step.z + x87(step.x) * step.x))) return 1;
    Local<Vec> place;
    *place = sum(entity->position(), step);
    return can_stand(&*place);
}
void spread_out(addr nav_node, Vec& place, addr start_node) {
    place_on_floor(guest::ptr<Vec>(nav_node), &place, start_node);
}
} // namespace xmn::world
