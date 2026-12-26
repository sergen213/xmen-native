// The bodies of an enemy: the capsule that walks through the physics world ("proxy"), one for each bone, and the ragdoll.
#include "world/definitions.h"
#include "world/entity_life.h"
#include "zge/math.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kMovedByOthers = AIEntity::Fixed | AIEntity::RagdollRuns;
constexpr float kSkin = 0.0399999991f;
constexpr uint32_t kBodies = 0x31;                         // kinds of physics memory
zge::Matrix* engine(Matrix* m) { return reinterpret_cast<zge::Matrix*>(m); }
template <class T> T& at(addr object, uint32_t offset) { return guest::ref<T>(object + offset); }
addr shapes_of(addr look) { return at<addr>(original::part_of_asset(at<addr>(look, 0xc), 0), 0xc); }
void tell_components(AIEntity* e, News::Kind kind) {
    port::Temporary<News> news;
    news->kind = kind;
    news->entity = guest::to_guest(e);
    zge::for_each(e->components->array(), {original::kTellComponent}, &*news);
}
bool is_dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
zge::Angles body_angles(const AIDefinition* d) {
    return {int16_t(int32_t(float(d->body_angles[0] * x87(kStepsPerDegree)))), 0, int16_t(int32_t(float(d->body_angles[1] * x87(kStepsPerDegree))))};
}
}

// ---- bones
void create_bone_bodies(AIEntity* e) {
    struct BodyInfo { uint32_t filter; uint8_t unknown_04[0xb0 - 4], motion; uint8_t unknown_b1[0xb0 - 0xb1 + 0x10]; };
    e->bone_bodies = {};
    e->flags_50c &= ~0x80u;
    const addr look = original::look_of(e);
    if (!look) return;
    const addr shapes = shapes_of(look);
    e->bone_bodies = {original::allocate_array(original::count_shapes(shapes) * 4)};
    addr first = 0;
    for (uint32_t i = 0; i < original::count_shapes(shapes); ++i) {
        Local<BodyInfo> info;
        original::construct_body_info(&*info);
        const addr shape = original::shape_at(shapes, i);
        original::body_info_of_shape(shape, &*info, 0);
        info->motion = 6;
        info->filter = e->collision_group << 16 | 5;
        addr& body = e->bone_bodies.get()[i];
        body = original::construct_body(original::allocate_counted(0xc4, 0x2a), &*info);
        if (first) original::set_body_property(body, 1, first, 0);
        else {
            first = original::construct_body_owner(original::allocate(0xc0), look, body, original::kBodyOwnerPlace);
            original::add_user(body);
        }
        const int32_t bone = original::bone_of_shape(shape);
        original::set_body_property(body, 2, uint32_t(bone), uint32_t(bone >> 31));
        original::add_body(original::physics_world(), body, 1);
    }
    e->flags_50c |= AIEntity::HasBoneBodies;
}
void move_bone_bodies(AIEntity* e, float dt) {
    constexpr uint32_t kWerePlaced = 0x80;
    const addr shapes = shapes_of(original::look_of(e)), model = e->model();
    for (uint32_t i = 0; i < original::count_shapes(shapes); ++i) {
        const addr shape = original::shape_at(shapes, i);
        Local<Matrix> to, bone;
        original::matrix_of_shape(shape, &*to);
        original::matrix_of_bone(model, original::bone_with_number(model, original::bone_of_shape(shape)), &*bone, 0);
        zge::multiply(engine(&*to), *engine(&*to), *engine(&*bone));
        to->right.w = to->up.w = to->forward.w = to->position.w = 0;
        const addr body = e->bone_bodies.get()[i];
        if (e->flags_50c & kWerePlaced) {
            Local<Vec> rotation;
            original::physics_rotation_of(&*rotation, &*to);
            original::pull_body(&to->position, &*rotation, float(1 / x87(dt)), body);
        } else original::set_body_transform(body, &*to);
    }
    e->flags_50c |= kWerePlaced;
}

// ---- the ragdoll
namespace {
bool create_ragdoll(AIEntity* e) {
    const uint32_t filter = (original::collision_filter(e->physics_body) & 0xffff0000) | 0x11;
    const addr ragdoll = original::construct_ragdoll(original::allocate(0x3c), e->model(), filter);
    e->ragdoll = {ragdoll};
    if (!at<addr>(ragdoll, 0x1c)) {
        port::virtual_call<void>(guest::ptr(ragdoll), 0, 1);
        e->ragdoll = {};
        return false;
    }
    const auto& bodies = guest::ref<Array<addr>>(original::ragdoll_bodies(guest::ptr(ragdoll)));
    for (int32_t i = 0; i < bodies.count; ++i) original::add_contact_listener(bodies.items.get()[i], &e->ragdoll_listener);
    return true;
}
addr body_of(AIEntity* e, addr skeleton, uint32_t bone_name) {
    const addr bone = original::find_bone(skeleton, bone_name);
    return bone ? original::body_of_bone(e->ragdoll.get(), bone) : 0;
}
// Feet collide with other things than the rest of the body.
void change_foot(AIEntity* e, uint32_t bone_name) {
    const addr skeleton = original::skeleton_of(e->model());
    if (!skeleton) return;
    if (const addr body = body_of(e, skeleton, bone_name)) original::collision_filter(body) = (original::collision_filter(body) & 0xffff7fed) | 0xd;
}
void push_with_impulse(AIEntity* e) {
    if (const addr body = original::body_of_bone(e->ragdoll.get(), e->impulse_bone)) {
        const float most = original::ragdoll_most_impulse();
        float x = e->impulse.x, z = e->impulse.z;
        x87 y = e->impulse.y;
        const x87 length = root(squared_xyz(e->impulse.x, e->impulse.y, e->impulse.z));
        if (length > most) {
            const float part = most / length;
            x = part * x87(e->impulse.x), y = part * x87(e->impulse.y), z = part * x87(e->impulse.z);
        }
        if (y > 0) y = 0;                                  // up at most
        Local<Vec> by;
        *by = {x, float(y), z, 0};
        original::wake_body(body);
        original::apply_impulse(body, &*by);
    }
    e->flags_50c &= ~AIEntity::HasImpulse;
}
void go_on_falling(AIEntity* e) {
    Local<Vec> velocity;
    *velocity = {e->ragdoll_push.x, e->ragdoll_push.y, e->ragdoll_push.z, 0};
    const addr skeleton = original::skeleton_of(e->model());
    for (const uint32_t name : {name_hash(0, "Spine1"), name_hash(0, "Spine2"), name_hash(0, "Spine3")}) {
        const addr body = original::body_of_bone(e->ragdoll.get(), original::find_bone(skeleton, name));
        original::wake_body(body);
        original::set_body_velocity(body, &*velocity);
    }
    e->ragdoll_push = {};
}
}
void set_ragdoll(AIEntity* e, uint8_t on) {
    const bool runs = e->flags_50c & AIEntity::RagdollRuns;
    if (!runs && on) {
        if (!e->ragdoll && !create_ragdoll(e)) return;
        change_foot(e, name_hash(0, "Foot_L"));
        change_foot(e, name_hash(0, "Foot_R"));
        original::set_ragdoll_part(e->ragdoll.get(), 0);
        e->ragdoll_part = 0;
        e->flags_50c &= ~AIEntity::Unknown400;
        e->show(0);                                        // the capsule leaves the physics world
        original::pose_ragdoll(e->ragdoll.get(), e->ragdoll_bones.get(), e->ragdoll_matrices.get());
        if (e->flags_50c & AIEntity::HasImpulse) push_with_impulse(e);
        else if (original::ragdoll_keeps_velocity()) go_on_falling(e);
        tell_components(e, News::Unknown7);
        e->flags_50c |= AIEntity::RagdollRuns;
    } else if (runs && !on) {
        if (e->ragdoll) {
            original::set_ragdoll_part(e->ragdoll.get(), 1);
            e->ragdoll_part = 1;
            port::virtual_call<void>(e->ragdoll.get(), 6);
        }
        e->show(1);
        tell_components(e, News::Unknown6);
        e->flags_50c &= ~AIEntity::RagdollRuns;
        Local<Vec> here;
        if (const Vec* const p = e->call<const Vec*>(13)) here->x = p->x, here->y = p->y, here->z = p->z;
        e->set_nearby_position(&*here);
        e->set_velocity(&original::nowhere(), 0, 1);
    }
}

// ---- the capsule
void create_proxy(AIEntity* e) {
    struct ProxyInfo {                                     // hkCharacterProxyCinfo
        Vec position;
        uint32_t unknown_10[4];
        float dynamic_friction, static_friction;
        uint32_t unknown_28[2];
        Vec up;
        float unknown_40, unknown_44;
        addr phantom;
        float keep_distance;
        uint32_t unknown_50, most_planes, unknown_58[10];
    };
    static_assert(offsetof(ProxyInfo, up) == 0x30 && offsetof(ProxyInfo, phantom) == 0x48 && offsetof(ProxyInfo, most_planes) == 0x54);
    if (!(e->flags_50c & 1)) return;
    const AIDefinition* const d = e->definition.get();
    const Vec here = e->position();
    Local<Vec> up;
    up->y = -e->call<x87>(96);
    Local<Matrix> at_place;
    at_place->right.x = at_place->up.y = at_place->forward.z = 1;
    Local<Vec> place;
    *place = {here.x + up->x, here.y + up->y, here.z + up->z, 0};
    place->y = place->y - x87(kSkin);
    at_place->position = *place;
    if (d->body_angles[0] != 0 || d->body_angles[1] != 0) {
        const zge::Quaternion q = zge::quaternion_of(body_angles(d));
        Local<Vec> rotation;
        *rotation = {q.x, q.y, q.z, q.w};
        original::set_physics_rotation(&*at_place, &*rotation);
        e->flags_50c |= AIEntity::BodyTurned;
    }
    const uint32_t layer = d->blocked_by_player ? 0x13 : 5;
    e->physics_body = original::construct_entity_phantom(original::allocate_counted(0x140, 0x2e), e, d->body_shape, &*at_place, e->collision_group << 16 | layer);
    e->show(1);
    original::add_phantom_listener(e->physics_body, guest::ptr(guest::to_guest(e) + 0x4b4));

    Local<ProxyInfo> info;
    original::construct_proxy_info(&*info);
    info->position = *place;
    info->static_friction = 0;
    info->dynamic_friction = 1;
    info->keep_distance = 0.0199999996f;
    info->unknown_44 = info->unknown_40 = 0;
    info->up = {0, -1, 0, 0};
    info->most_planes = 16;
    info->phantom = e->physics_body;
    e->physics_proxy = original::construct_proxy(original::allocate_counted(0x100, kBodies), &*info, e);
    original::add_proxy_listener(e->physics_proxy, &guest::ref<addr>(guest::to_guest(e) + 0x4b0));
    original::shape_offset_of_proxy(e->physics_proxy) = *up;

    enum : int { OnGround, Jumps, InAir, Climbs };
    const addr states = original::construct_state_manager(original::allocate_counted(0x34, kBodies));
    const addr ground = original::construct_ground_state(original::allocate_counted(0x18, kBodies));
    original::set_state_gain(ground, 1);
    original::set_character_state(states, ground, OnGround);
    original::remove_user(ground);
    const addr air = original::construct_air_state(original::allocate_counted(0x10, kBodies));
    original::set_state_gain(air, 1);
    original::set_air_speed(air, 1);
    original::set_character_state(states, air, InAir);
    original::remove_user(air);
    const addr jump = original::construct_jump_state(original::allocate_counted(0xc, kBodies));
    original::set_character_state(states, jump, Jumps);
    original::remove_user(jump);
    const addr climb = original::allocate_counted(8, kBodies);
    at<uint16_t>(climb, 6) = 1;
    at<addr>(climb, 0) = original::kClimbingStateTable;
    original::set_character_state(states, climb, Climbs);
    original::remove_user(climb);
    e->physics_state = original::construct_state_context(original::allocate_counted(0x10, kBodies), states, OnGround);
    original::remove_user(states);
}
void destroy_physics(AIEntity* e) {
    if (e->ragdoll) {
        port::virtual_call<void>(e->ragdoll.get(), 6);
        if (e->ragdoll) port::virtual_call<void>(e->ragdoll.get(), 0, 1);
        e->ragdoll = {};
    }
    if (e->physics_proxy) {
        if (!(e->flags_50c & kMovedByOthers)) e->show(0);
        original::remove_user(e->physics_proxy);
        original::remove_phantom_listener(e->physics_body, &guest::ref<addr>(guest::to_guest(e) + 0x4b4));
        original::remove_user(e->physics_body);
        e->physics_body = e->physics_proxy = 0;
    }
    if (e->physics_state) {
        original::remove_user(e->physics_state);
        e->physics_state = 0;
    }
}

namespace {
const Vec* floor_under(addr proxy) {
    const original::PlaneOfProxy* const planes = original::planes_of_proxy(proxy);
    for (int32_t i = 0; i < original::plane_count(proxy); ++i)
        if (planes[i].normal.y < -0.707099974f) return &planes[i].normal;
    return nullptr;
}
}
void step_proxy(AIEntity* e, float dt) {
    struct Input {                                         // hkCharacterInput
        float x, z;
        uint8_t jumps, unknown_09[7];
        Vec up, forward;
        uint8_t at_ladder, supported, unknown_32[14];
        Vec unknown_40, ground_velocity;
        uint32_t unknown_60[2];
        float dt, per_second;
        Vec position, velocity, gravity;
        addr user;
        uint32_t unknown_a4[3];
    };
    static_assert(offsetof(Input, dt) == 0x68 && offsetof(Input, user) == 0xa0);
    Vec& wanted = e->velocity_wanted;
    Local<Vec> velocity;
    if (is_dead(e)) *velocity = {};
    else if (e->flags_50c & AIEntity::Pushed) {
        *velocity = sum(e->velocity_pushed, wanted);
        e->velocity_pushed = {};
        e->flags_50c &= ~AIEntity::Pushed;
    } else *velocity = {wanted.x, wanted.y, wanted.z, 0};
    const addr proxy = e->physics_proxy;
    Local<Input> input;
    input->x = velocity->x;
    input->z = velocity->z;
    input->jumps = (e->flags_50c & 0x1000) != 0;
    input->up = {0, -1, 0, 0};
    input->forward = {0, 0, 1, 0};
    input->dt = dt;
    input->per_second = 1 / x87(dt);
    input->gravity = original::gravity_of(e->physics_world);
    input->user = guest::to_guest(&velocity->y);
    input->velocity = *original::velocity_of_proxy(proxy);
    input->position = *original::place_of_body(proxy);
    const Vec* const floor = floor_under(proxy);
    input->supported = floor != nullptr;
    if (floor) e->up.x = floor->x, e->up.y = floor->y, e->up.z = floor->z;
    else e->up = original::nowhere();

    Local<Vec> to;
    original::update_state(e->physics_state, &*input, &*to);
    const auto falls = [e] { return is_in_air(e) && e->flags_50c & AIEntity::Gravity; };
    if (falls()) to->y = velocity->y, to->w = 0;
    const float gravity = floor ? 9.80000019f : original::gravity_of_enemies();
    const float down[4] = {gravity * -0.0f, gravity * 1.0f, gravity * -0.0f, gravity * -0.0f};
    if (e->flags_50c & AIEntity::Gravity) for (uint32_t i = 0; i < 4; ++i) (*to)[i] = (*to)[i] + dt * down[i];
    if (falls()) {
        const float z = down[2] * x87(dt);
        const x87 x = down[0] * x87(dt), y = down[1] * x87(dt);
        wanted.x = x + wanted.x;
        wanted.y = y + wanted.y;
        wanted.z = z + x87(wanted.z);
    }
    original::set_velocity_of_body(e->physics_proxy, &*to);
}
namespace {
// Lying bodies, like those of crawling enemies, turn with the figure.
void turn_body(AIEntity* e) {
    const zge::Quaternion q = zge::quaternion_of(body_angles(e->definition.get()));
    Local<Vec> lying, rotation;
    *lying = {q.x, q.y, q.z, q.w};
    e->rotation(&*rotation);
    original::multiply_rotations(&*rotation, &*rotation, &*lying);
    Local<Matrix> to;
    *to = original::transform_of_phantom(e->physics_body);
    original::set_physics_rotation(&*to, &*rotation);
    original::move_phantom(e->physics_body, &*to);
}
void move_proxy(AIEntity* e, float dt) {
    struct StepInfo { float start, end, dt, per_second; }; // the first two are never set
    Local<StepInfo> info;
    *info = {0, 0, dt, float(1 / x87(dt))};
    original::step_proxy(e->physics_proxy, &*info, &original::gravity_of(e->physics_world));
    const Vec* const place = original::place_of_body(e->physics_proxy);
    Local<Vec> to;
    *to = {place->x, place->y, place->z, 0};
    to->y = e->call<x87>(96) + kSkin + to->y;
    e->set_position(&*to);
}
}
void update_physics(AIEntity* e, float dt) {
    const bool wants_ragdoll = e->flags_50c & AIEntity::Ragdoll;
    if (wants_ragdoll != bool(e->flags_50c & AIEntity::RagdollRuns)) set_ragdoll(e, wants_ragdoll);
    if (e->flags_50c & AIEntity::RagdollRuns) change_ragdoll_part(e, dt);
    if (e->flags_50c & AIEntity::HasBoneBodies && !near_zero(dt)) move_bone_bodies(e, dt);
    if (!(e->flags_50c & 1)) return move_by_hand(e, dt);
    if (!(e->flags_50c & AIEntity::Fixed)) {
        step_proxy(e, dt);
        if (e->flags_50c & AIEntity::BodyTurned) turn_body(e);
    }
    if (!(e->flags_50c & kMovedByOthers)) move_proxy(e, dt);
    if (!e->physics_proxy) return;
    const Vec& velocity = *original::velocity_of_proxy(e->physics_proxy);
    e->moves_by.x = velocity.x, e->moves_by.y = velocity.y, e->moves_by.z = velocity.z;
    const auto& lowest = original::end_of_world(guest::to_guest(original::physics_world()));
    if (lowest.y - x87(0.5f) <= original::place_of_body(e->physics_proxy)->y) return e->despawn(0); // y points down: it fell out of the world
    original::find_ground(e->physics_proxy, &e->ground, &e->ground_part, &original::middle_offset(), 0.800000012f);
}

// Havok asks before the capsule slides along these planes. Slopes that are not quite flat get a second, upright plane against sliding.
void limit_slopes(addr listener, addr, void* input_at) {
    struct Constraint { float plane[4]; Vec velocity; float friction, unknown_24; uint32_t unknown_28, priority; uint32_t unknown_30, unknown_34[3]; };
    struct Input { uint32_t unknown_00[18]; Ptr<Constraint> list; int32_t count; };
    static_assert(sizeof(Constraint) == 0x40 && offsetof(Input, list) == 0x48);
    AIEntity* const e = guest::ptr<AIEntity>(listener - 0x4b0);
    auto& input = *static_cast<Input*>(input_at);
    const addr proxy = e->physics_proxy;
    const int32_t room = original::plane_count(proxy) + original::spare_planes(proxy) - input.count;
    int32_t added = 0;
    for (int32_t i = 0; i < input.count; ++i) {
        Local<Matrix> looks;
        e->transform(&*looks);
        const float up[4] = {-looks->up.x, -looks->up.y, -looks->up.z, 0};
        Constraint& c = input.list.get()[i];
        const float along = c.plane[2] * up[2] + (c.plane[1] * up[1] + c.plane[0] * up[0]);
        if (!(along > 0.00999999978f)) continue;
        if (!(along < 0.600000024f)) {
            c.unknown_28 = std::bit_cast<uint32_t>(1.0f);
            continue;
        }
        if (added < room) {
            Constraint& wall = input.list.get()[input.count];
            const uint32_t kept[3] = {wall.unknown_34[0], wall.unknown_34[1], wall.unknown_34[2]};
            wall = c;
            for (uint32_t k = 0; k < 3; ++k) wall.unknown_34[k] = kept[k];
            wall.velocity = {};
            const float back = -along;
            float p[4];
            for (uint32_t k = 0; k < 4; ++k) p[k] = c.plane[k] + back * up[k];
            float squared = p[2] * p[2] + (p[1] * p[1] + p[0] * p[0]);
            const float estimate = zge::inverse_root_estimate(squared);
            squared = squared * estimate * estimate;
            const float part = 0.5f * estimate * (3.0f - squared);
            for (uint32_t k = 0; k < 4; ++k) wall.plane[k] = part * p[k];
            ++input.count;
            ++added;
        }
        c.unknown_28 = 0;
        c.friction = 0;
        c.priority = 0;
    }
}
} // namespace xmn::world
