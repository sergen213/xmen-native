#include "movement/states.h"
#include "movement/original.h"
#include "movement/rotations.h"

namespace xmn::movement {
using namespace original;
namespace {
constexpr uint32_t kObjects = 0x31;                // kind of memory
template <class T> T* begin(T* object, addr table) {
    object->users = 1;
    object->table = table;
    return object;
}
}
JumpingState* JumpingState::construct() {
    height = 1.5f;
    return begin(this, kJumpingTable);
}
InAirState* InAirState::construct() {
    gain = 0.0500000007f;
    most_acceleration = 10;
    return begin(this, kInAirTable);
}
OnGroundState* OnGroundState::construct() {
    gain = 1;
    most_acceleration = 10;
    follows_ground = 1;
    unknown_11 = unknown_12 = 0;
    return begin(this, kOnGroundTable);
}
void set_number(void* object, float v) { guest::ref<float>(guest::to_guest(object) + 0xc) = v; }

States* States::construct() {
    for (auto& s : all) s = {};
    return begin(this, kStatesTable);
}
void States::destruct() {
    table = kStatesTable;
    for (auto& s : all) {
        if (!s) continue;
        s->remove_user();
        s = {};
    }
    table = kCountedTable;
}
States* States::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) free_block(this, bytes, kObjects);
    return this;
}
void States::set(State* s, uint32_t which) {
    s->add_user();
    if (all[which]) all[which]->remove_user();
    all[which] = {guest::to_guest(s)};
}
Context* Context::construct(States* s, uint32_t first) {
    states = {guest::to_guest(s)};
    state = first;
    s->add_user();
    return begin(this, kContextTable);
}
Context* Context::destroy(uint32_t with_memory) {
    table = kContextTable;
    states->remove_user();
    table = kCountedTable;
    if (with_memory & 1) free_block(this, bytes, kObjects);
    return this;
}
void Context::change(uint32_t to, const CharacterInput* in, Vector* speed) {
    const uint32_t before = state;
    states->get(before)->leave(this, to, in, speed);
    state = to;
    states->get(to)->enter(this, before, in, speed);
}
void Context::update(const CharacterInput* in, Vector* speed) {
    constexpr uint32_t kSpeed = 0x80;
    *speed = guest::ref<Vector>(guest::to_guest(in) + kSpeed);
    states->get(state)->update(this, in, speed);
}

uint32_t mass_of_sphere(float radius, float mass, MassOfShape* to) {
    static const float kSphere = 0.400000006f, kVolume = 4.18879032f;
    if (mass <= 0 || radius <= 0) return 1;
    const x87 square = x87(radius) * radius;
    const float inertia = float(mass * square * kSphere);
    to->inertia[0] = {inertia, 0, 0, 0};
    to->inertia[1] = {0, inertia, 0, 0};
    to->inertia[2] = {0, 0, inertia, 0};
    to->centre = {};
    to->mass = mass;
    to->volume = float(square * radius * kVolume);
    return 0;
}
void pull_body(const Vector* place, const Quaternion* turn, float per_second, Body* b) {
    static const float kOne = 1, kNoTurn = 0.00100000005f, kHalfTurn = 3.14159274f;
    const Turned t = turned(*turn, world::own_centre(b));
    const Vector& centre = world::centre(b);
    const float z = float(x87(t.z) + place->z), w = float(x87(t.w) + place->w);
    const float way_x = float(t.x + place->x - centre.x), way_y = float(x87(t.y) + place->y - centre.y), way_z = float(x87(z) - centre.z);
    const x87 way_w = x87(w) - centre.w;
    const Shared<Vector> speed;
    *speed = {float(x87(way_x) * per_second), float(x87(way_y) * per_second), float(x87(way_z) * per_second), float(way_w * per_second)};
    world::wake(b);
    world::set_linear_speed(b, speed.get());

    Quaternion rest;
    difference(&rest, turn, &world::turn(b));
    normalize(&rest);
    const x87 cosine = zge::absolute(rest.w);
    const float cosine_ = float(cosine);
    const x87 half = zge::absolute(cosine) >= kOne ? (cosine_ > 0 ? x87(0) : x87(kHalfTurn)) : arc_cosine(cosine_);
    const float angle = float(half + half);
    if (angle < kNoTurn) *speed = {};
    else {
        Vector axis;
        axis_of(&rest, &axis);
        const x87 k = x87(angle) * per_second;
        *speed = {float(axis.x * k), float(axis.y * k), float(axis.z * k), float(axis.w * k)};
    }
    world::wake(b);
    world::set_angular_speed(b, speed.get());
}
} // namespace xmn::movement
