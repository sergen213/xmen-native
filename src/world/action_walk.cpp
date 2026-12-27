// Tasks that walk: over the navigation mesh to a place, and along paths of the level.
#include "world/aiming.h"
#include "world/sights.h"
#include "world/actions.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr float kStep = 0.25f;                             // of the test whether a straight way is free
bool may_walk(const Vec& from, const Vec& way, float length) {
    Local<Vec> start, direction;
    *start = from;
    *direction = way;
    return original::is_way_free(&*start, &*direction, length, kStep) != 0;
}
Vec closest_point(addr nav_node, const Vec& from) {
    Local<Vec> to, near;
    *near = from;
    original::closest_point(nav_node, &*to, &*near);
    return *to;
}
const Vec& middle_of_node(addr nav_node) { return guest::ref<Vec>(nav_node); }
bool is_node_at(const Vec& place) {
    Local<Vec> p;
    *p = place;
    return original::find_nav_node(0, &*p, nullptr, 1) != 0;
}
Vec moved_apart(addr nav_node, const Vec& place, addr start_node) {
    Local<Vec> p;
    *p = place;
    place_on_floor(guest::ptr<Vec>(nav_node), &*p, start_node);
    return *p;
}
void copy_xyz(float (&to)[3], const Vec& from) { to[0] = from.x, to[1] = from.y, to[2] = from.z; }
bool arrived(const Vec& way) {                             // on foot: near on the ground, and not on another floor
    const float flat = root(x87(way.x) * way.x + x87(way.z) * way.z);
    return original::arrival_distance() * x87(1.00999999f) >= flat && !(way.y > 1.5f) && !(way.y < -1.5f);
}
}
// A place at `distance` from the target, on the side where the entity is. 1: also if that is where the target stands. 0: no way.
int follow_target(AIEntity* entity, float* distance, Vec* to, addr) {
    void* const target = entity->target.get();
    const Vec here = entity->position();
    Vec there;
    if (void* const character = original::cast<void>(target, original::kCharacterType)) {
        Local<Vec> ground;
        port::virtual_call<void>(character, 31, &*ground);
        there = *ground;
    } else there = position_of(target);
    Vec direction = difference(here, there);
    const float apart = length_zyx(direction);
    if (!is_nowhere(direction)) normalize(direction);
    across(&direction, &entity->up, &direction);
    if (!(apart > 0.100000001f)) return 1;
    Vec place = sum(there, scaled(direction, *distance));
    if (!entity->flies()) place = moved_apart(0, place, 0);
    if (!is_node_at(place)) return 0;
    to->x = place.x, to->y = place.y, to->z = place.z, to->w = 0;
    port::garbage(&to->w, 4);
    if (entity->flies()) return 1;
    const Vec way = difference(place, here);
    const float length = length_zyx(way);
    return near_zero(length) || may_walk(here, way, length);
}

// ---- Walk: straight to a place
WalkAction* construct_walk(WalkAction* self, const Vec* to, uint32_t animation, float speed, addr nav_node) {
    self->table = original::kWalkTable;
    self->plays = 1;
    self->time = 0;
    self->turn = 0;
    self->follows_target = 0;
    copy_xyz(self->to, *to);
    self->animation_speed = absolute(speed);
    self->animation = guest::to_guest(original::find_animation(animation));
    self->follow_distance = 0;
    self->nav_node = nav_node;
    return self;
}
int WalkAction::start(WalkAction* self, AIEntity* entity, TaskData*) {
    if (!self->animation) self->animation = guest::to_guest(entity->animation(text::kWalk));
    original::set_animation_speed(entity->model(), self->animation_speed);
    entity->play(guest::ptr(self->animation), 0.1f, 0x11);
    self->always_2 = 2;
    self->cleared_20 = 0;
    self->plays = 1;
    self->time = 0;
    return 1;
}
int WalkAction::update(WalkAction* self, AIEntity* entity, float dt) {
    const float near = original::arrival_distance();
    const Vec here = entity->position();
    if (self->follows_target) {
        Local<Vec> to;
        *to = {self->to[0], self->to[1], self->to[2], 0};
        const int found = follow_target(entity, &self->follow_distance, &*to, self->nav_node);
        copy_xyz(self->to, *to);
        port::garbage(&self->never_set_1c, 4);
        if (!found) return 1;
    }
    const Vec way{float(self->to[0] - x87(here.x)), float(self->to[1] - x87(here.y)), float(self->to[2] - x87(here.z)), 0};
    const float distance = length_zyx(way);
    static const float one = 1;
    const Vec direction = near_zero(distance) ? Vec{0, 0, 1, 0} : scaled(way, one / x87(distance));
    const Vec& velocity = entity->velocity();
    float step = 1;
    if (!is_nowhere(velocity)) step = root(squared_xyz(velocity.x, velocity.y, velocity.z)) * dt;
    if (entity->flies()) {
        if (near * x87(1.00999999f) > distance) return 1;
        Local<Vec> speed;
        *speed = way;
        if (!is_nowhere(direction)) *speed = direction, normalize(*speed);
        *speed = scaled(*speed, original::flying_walk_speed());
        entity->set_velocity(&*speed, 1, 0);
        look_along(entity, *speed);
        return 0;
    }
    if (way.y < 1.5f && way.y > -1.5f && near * x87(1.00999999f) > root(x87(way.z) * way.z + x87(way.x) * way.x)) return 1;
    self->time = dt + x87(self->time);
    if (self->time >= 0.200000003f && !self->plays) {
        entity->play(guest::ptr(self->animation), 0.1f, 0x11);
        self->plays = 1;
        self->time = 0;
        entity->flags_50c |= AIEntity::Moves;
    }
    self->cleared_20 = 0;
    Vec ahead = scaled(direction, step);
    normalize(ahead);
    across(&ahead, &kDown, &ahead);
    if (is_nowhere(ahead)) return 0;
    if (self->turn) {
        Local<Matrix> m;
        basis_along(&*m, &ahead);
        original::rotate_matrix(&*m, &*m, self->turn);
        turn_to(entity, &*m, 0);
        port::garbage(&entity->wanted.forward.w, 4);
        port::garbage(&entity->wanted.position, sizeof(Vec));
    } else look_along(entity, ahead);
    return 0;
}
int WalkAction::end(WalkAction*, AIEntity* entity) {
    original::set_animation_speed(entity->model(), 1);
    return 1;
}

// ---- MoveToPoint: searches a way and walks it, one part after the other
void MoveToPointAction::prepare() {
    state = 0, at = 0, has_from = has_to = 0;
    way = {0, 0, guest::to_guest(&way_nodes), 32, original::kWayCost, original::kWayCost, -1};
    for (addr& n : way_nodes) n = 0;
    animation = wait_animation = waits = 0;
    turn = 0;
    follows_target = 0;
    follow_distance = 0;
    data = {};
    follows_way = 1;
}
void MoveToPointAction::set_from(MoveToPointAction* self, const Vec* place) {
    copy_xyz(self->from, *place);
    if (self->way.count == -2) original::stop_way_search(&self->way);
    struct Pair { addr first, second; };
    port::Temporary<Pair> nodes;
    if (original::find_nav_node(0, place, &nodes->first, 0x10)) { // between two of them: the one nearer to the end
        const Vec &a = middle_of_node(nodes->first), &b = middle_of_node(nodes->second), &to = self->to;
        const x87 from_a = squared_zyx(a.x - x87(to.x), a.y - x87(to.y), a.z - x87(to.z));
        const x87 from_b = squared_zyx(b.x - x87(to.x), b.y - x87(to.y), b.z - x87(to.z));
        self->has_from = 1;
        self->way.from = !(from_b >= from_a) ? nodes->second : nodes->first; // `to` is still what the block held before, perhaps no number
    } else {
        self->way.from = original::nearest_nav_node(place);
        self->has_from = 1;
    }
}
uint8_t MoveToPointAction::next_is_straight(MoveToPointAction* self, AIEntity* entity) {
    const int32_t next = self->at + 1;
    const Vec here = entity->position();
    const Vec place = next == self->way.count ? self->to : closest_point(guest::ref<addr>(self->way.nodes + next * 4), here);
    if (!entity->flies() && absolute(place.y - x87(here.y)) > 1) return 0;
    const Vec way = difference(place, here);
    const float length = length_zyx(way);
    return !near_zero(length) && may_walk(here, way, length);
}
int MoveToPointAction::start(MoveToPointAction* self, AIEntity* entity, MoveTask* data) {
    self->data = to_ptr(data);
    set_from(self, &data->from);
    self->way.to = original::nearest_nav_node(&data->to);
    self->to.x = data->to.x, self->to.y = data->to.y, self->to.z = data->to.z;
    self->has_to = 1;
    if (!entity->flies()) spread_out(0, self->to, self->way.from);
    self->animation = data->animation;
    self->wait_animation = data->idle_animation;
    self->follow_distance = data->follow_distance;
    self->follows_target = data->follows_target;
    self->turn = int16_t(data->turn);
    entity->flags_50c |= AIEntity::FollowsWay;
    self->follows_way = 1;
    if (entity->flies()) entity->flags_50c |= AIEntity::FollowsSpline;
    if (self->way.count != -2) original::search_way(&self->way, 5000);
    self->state = Starts;
    return 1;
}
// Where to go when the entity stands in `node` and wants to `next`: 1 when that way is free.
int cut_corner(const Vec* here, const Vec* node, const Vec* next, Vec* to) {
    const Vec middle = *node;
    const Vec back = difference(middle, *next), from_here = difference(middle, *here);
    const float next_to_here = length_zyx(difference(*next, *here)), here_to_middle = length_zyx(from_here);
    const x87 middle_to_next = root(squared_zyx(back.x, back.y, back.z));
    uint32_t& kind = original::corner_kind();              // for developers
    if (middle_to_next < next_to_here) {
        original::closest_point(guest::to_guest(node), to, here);
        if (here->x == to->x && here->z == to->z) {
            copy_place(*to, middle);
            kind = 1;
        }
        if (!may_walk(*here, from_here, here_to_middle)) return 0;
        kind = 2;
        return 1;
    }
    Vec part = back;
    normalize(part);
    const auto try_part = [&](x87 share) {
        part = scaled(part, next_to_here * share);
        to->x = part.x + x87(next->x), to->y = part.y + x87(next->y), to->z = part.z + x87(next->z);
        return difference(*here, *to);
    };
    Vec way = try_part(0.75f);
    float length = length_zyx(way);
    bool free = may_walk(*to, way, length);
    kind = 3;
    if (!free) {
        normalize(part);
        way = try_part(0.899999976f);
        length = length_zyx(way);
        free = may_walk(*to, way, length);
        kind = 4;
        if (!free) {
            copy_place(*to, middle);
            free = may_walk(*here, from_here, here_to_middle);
            way = difference(*here, *to);
            length = length_zyx(way);
            if (!free) return 0;
        }
    }
    if (length > 1.5f) {                                   // not further than one step at once
        normalize(way);
        const x87 step = -(length - x87(1));
        const float y = way.y * step, z = way.z * step;
        to->x = way.x * step + here->x;
        to->y = y + x87(here->y);
        to->z = z + x87(here->z);
    }
    kind += 10;
    return 1;
}
namespace {
void walk_to(MoveToPointAction* self, AIEntity* entity, TaskRunner* tasks, const Vec& place) {
    Local<Vec> to;
    *to = place;
    WalkAction* const walk = construct_walk(static_cast<WalkAction*>(take(original::walk_pool())), &*to, self->animation, 1, self->way.from);
    walk->turn = self->turn;
    if (self->at == self->way.count) {
        walk->follow_distance = self->follow_distance;
        walk->follows_target = self->follows_target;
    }
    WalkAction::start(walk, entity, nullptr);
    tasks->push(walk);
    entity->flags_50c |= AIEntity::Moves;
}
int wait_for_way(MoveToPointAction* self, AIEntity* entity) {
    void* idle = original::find_animation(entity->animation_name(text::kCombatIdle));
    if (!idle) idle = original::find_animation(entity->animation_name(text::kIdle));
    if (!idle) return 0;
    entity->play(idle, 0.15f, 4);
    self->waits = 1;
    return 0;
}
void skip_straight_parts(MoveToPointAction* self, AIEntity* entity, bool straight) {
    while (self->at < self->way.count && straight) {
        straight = MoveToPointAction::next_is_straight(self, entity);
        if (straight) ++self->at;
    }
}
bool still_reachable(MoveToPointAction* self, AIEntity* entity) {
    if (!self->follows_target) return true;
    return follow_target(entity, &self->follow_distance, &self->to, self->way.from) || self->at != self->way.count;
}
}
int MoveToPointAction::update(MoveToPointAction* self, AIEntity* entity, float) {
    TaskRunner* const tasks = entity->tasks.get();
    if (tasks->mover_count > 1) {                          // walks
        if (self->at == self->way.count || !next_is_straight(self, entity)) return 0;
        tasks->pop();
    }
    if (self->way.count == -2) return 0;
    if (self->way.count == -1) {
        if (self->state != NoWay) {
            entity->stop();
            entity->call<void>(18, original::find_animation(entity->animation_name(text::kIdle)), 0.1f, 1, 0, 0);
            self->state = NoWay;
        }
        return 1;
    }
    const bool flies = entity->flies();
    const auto apart = [&](addr node, const Vec& p) { return flies ? p : moved_apart(node, p, self->way.from); };
    const auto node = [&](int32_t i) { return guest::ref<addr>(self->way.nodes + i * 4); };
    uint32_t nearly = 1;                                        // also: the way around a corner is free
    const Vec here = entity->position();
    if (self->state == Starts) {
        self->state = Turns;
        self->at = -1;
        if (!still_reachable(self, entity)) return 1;
        const bool straight = next_is_straight(self, entity);
        if (straight) ++self->at;
        skip_straight_parts(self, entity, straight);
        uint32_t& found = original::way_kind();            // for developers
        original::corner_kind() = found = 99;
        Local<Vec> place;
        if (self->at == self->way.count) *place = apart(0, self->to);
        else if (self->at != -1) *place = apart(node(self->at), closest_point(node(self->at), here));
        else if (!is_node_at(here)) {
            ++self->at;
            if (self->way.count) {
                *place = apart(node(0), closest_point(node(0), here));
                found = 1;
            } else {
                *place = apart(self->way.to, closest_point(self->way.to, self->to));
                found = 2;
            }
        } else if (!self->way.count) {
            ++self->at;
            *place = apart(self->way.from, closest_point(self->way.from, self->to));
            found = 3;
        } else {
            Local<Vec> next, from;
            *next = middle_of_node(node(0));
            *from = here;
            nearly = uint32_t(cut_corner(&*from, &middle_of_node(self->way.from), &*next, &*place));
            found = 4;
        }
        if (arrived(difference(self->to, here))) self->state = Arrived;
        else {
            if (!nearly) return 1;
            const bool there = here.x == place->x && here.z == place->z;
            const int ready = there ? 1 : turn_toward_place(entity, &*place, 10, self->wait_animation, &nearly);
            copy_place(self->next, *place);
            if (ready) {
                self->state = Walks;
                walk_to(self, entity, tasks, *place);
                copy_xyz(entity->next_corner, *place);
                return 0;
            }
            if (nearly) return 0;
            if (self->wait_animation) original::find_animation(self->wait_animation);
            else wait_for_way(self, entity);
            return 0;
        }
    }
    if (self->state == Turns) {
        if (turn_toward_place(entity, &self->next, 10, 0, &nearly)) {
            self->state = Walks;
            walk_to(self, entity, tasks, self->next);
            for (float& f : entity->next_corner) f = 0;    // the original forgot to set the place it copies
            port::garbage(entity->next_corner, sizeof entity->next_corner);
            return 0;
        }
        if (self->waits || nearly) return 0;
        if (self->wait_animation) original::find_animation(self->wait_animation);
        else wait_for_way(self, entity);
        return 0;
    }
    if (self->state == Walks) {
        if (self->at < self->way.count) ++self->at;
        if (!still_reachable(self, entity)) return 1;
        skip_straight_parts(self, entity, true);
        Vec place = self->to;
        if (self->at != self->way.count) {
            Vec ahead = entity->velocity();
            if (!is_nowhere(ahead)) {
                normalize(ahead);
                ahead = scaled(ahead, 1.5f);
            }
            place = apart(node(self->at), closest_point(node(self->at), sum(ahead, here)));
        }
        if (!arrived(difference(self->to, here))) {
            walk_to(self, entity, tasks, place);
            copy_xyz(entity->next_corner, place);
            return 0;
        }
        self->state = Arrived;
    }
    if (self->state != Arrived) return 0;
    entity->flags_50c &= ~AIEntity::Moves;
    return 1;
}
int MoveToPointAction::end(MoveToPointAction* self, AIEntity* entity) {
    entity->flags_50c &= ~AIEntity::Moves;
    if (self->way.count == -2) original::stop_way_search(&self->way);
    if (self->follows_way) entity->flags_50c &= ~AIEntity::FollowsWay;
    entity->flags_50c &= ~AIEntity::FollowsSpline;
    entity->tasks->clear_movers();
    return 1;
}
// Pushes another enemy that stands in the way to a random side.
int MoveToPointAction::event(MoveToPointAction*, AIEntity* entity, Event* e) {
    if (e->name() != name_hash(0, "Collision")) return 0;
    Entity* const other = static_cast<CollisionEvent*>(e)->other.get();
    AIEntity* const enemy = other ? original::cast<AIEntity>(other, original::kAIEntityType) : nullptr;
    if (!enemy) return 0;
    Local<Matrix> m;
    entity->transform(&*m);
    original::rotate_matrix(&*m, &*m, random_part() < 0.5f ? 0x4000 : -0x4000);
    Local<Vec> push;
    *push = m->forward;
    const float length = length_xyz(*push);
    static const float one = 1;
    if (near_zero(length)) push->x = 0, push->y = 0, push->z = 1;
    else {
        const float factor = one / x87(length);
        push->x = push->x * x87(factor), push->y = push->y * x87(factor), push->z = push->z * x87(factor);
    }
    push->x = push->x * x87(0.5f), push->y = push->y * x87(0.5f), push->z = push->z * x87(0.5f);
    enemy->call<void>(98, &*push);
    return 1;
}

// ---- Patrol: walks along a path of the level, to and fro or in a circle
void PatrolAction::prepare() {
    on_path = 0;
    at = 0;
    segment = 0;
    forward = 1;
    pause = 2;
    loops = 0;
    const int32_t level = original::alarm_level();
    original::watch_player();
    alarm = level;
    last_path_place[0] = last_path_place[1] = last_path_place[2] = 0;
    cleared_2c = 0;
}
static void* patrol_animation(const PatrolAction* self, AIEntity* entity) {
    if (self->alarm >= 1) return original::find_animation(name_hash(entity->definition->animation_set, ".search.moveForward"));
    return original::find_animation(entity->animation_name(text::kWalk));
}
int PatrolAction::start(PatrolAction* self, AIEntity* entity, PlayTask* data) {
    entity->tasks->forget_target();
    entity->turn_direction = uint32_t(Direction::Forward);
    entity->flags_510 &= ~AIEntity::LooksAtTarget;
    self->on_path = 0;
    self->at = 0;
    self->forward = 1;
    self->pause = 2;
    self->path = guest::to_guest(original::find_path(std::bit_cast<uint32_t>(data->duration)));
    if (self->path) self->loops = original::path_flags(self->path) & 1;
    if (self->path) self->segment = original::nearest_segment(self->path, &entity->position());
    if (void* const animation = patrol_animation(self, entity)) entity->play(animation, 0.15f, 0x11);
    const addr model = entity->model();                    // not all of them in step
    const x87 length = original::playing_length(model);
    const float later = random_part() * length;
    port::Temporary<float> time;
    original::playing_time(model, &*time);
    original::set_playing_time(model, float(*time + x87(later)));
    return 1;
}
int PatrolAction::update(PatrolAction* self, AIEntity* entity, float dt) {
    if (original::animation_finished(entity->model())) {
        const int32_t level = original::alarm_level();
        original::watch_player();
        if (level != self->alarm) {
            self->alarm = level;
            void* const animation = patrol_animation(self, entity);
            if (animation || level < 1) entity->play(animation, 0.15f, 0x11);
        }
    }
    if (!self->path) return 0;
    self->pause = self->pause - x87(dt);
    Local<Vec> here;
    *here = entity->position();
    const float t = follow_path(self->path, &*here, &self->segment, reinterpret_cast<Vec*>(self->last_path_place), 10);
    const Vec way = difference(*original::last_path_place(self->path, t), *here);
    const bool near = squared_zyx(way.x, way.y, way.z) <= 1;
    if (!self->on_path && near) {
        self->on_path = 1;
        self->at = t;
    } else if (!self->on_path) {
        float to = t;
        if (self->at_before == to) {                       // stands where it left the path: aims a little ahead
            if (self->forward) {
                to = to + x87(0.100000001f);
                if (to > 1) to = self->at_before - x87(0.100000001f);
            } else {
                to = to - x87(0.100000001f);
                if (to < 0) to = self->at_before + x87(0.100000001f);
            }
        }
        Vec direction = difference(*original::last_path_place(self->path, to), *here);
        across(&direction, &entity->up, &direction);
        look_along(entity, direction);
        return 0;
    }
    if (!near) {
        self->on_path = 0;
        self->at = 0;
        return 0;
    }
    self->at = t;
    self->at_before = t;
    if (self->loops) {
        if (self->forward) {
            if (t >= 1) self->at = 0, self->segment = 0;
        } else if (t <= 0) {
            self->at = 1;
            self->segment = guest::ref<uint32_t>(self->path + 8) - 1;
        }
    } else {
        if (t <= 0.00999999978f && self->pause <= 0) self->forward = !self->forward, self->pause = 2;
        if (t >= 0.99000001f && self->pause <= 0) self->forward = !self->forward, self->pause = 2;
    }
    Vec* const direction = original::path_direction(self->path, self->at);
    if (!self->forward) original::rotate_about_y(direction, direction, -0x8000);
    look_along(entity, *direction);
    return 0;
}
} // namespace xmn::world
