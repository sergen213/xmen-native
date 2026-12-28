// A step of a cloth. All numbers are computed in the order of the original: it decides the last bit.
#include "zge/animation.h"
#include "zge/cloth.h"
#include "zge/entity.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/ragdoll.h"
#include "zge/scene.h"
#include <cmath>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Cloth& in_step() { return *ptr<Cloth>(ref<addr>(original::kClothInStep)); }
float step_seconds() { return ref<float>(original::kClothSeconds); }
const ModelInstance* model_of(const SceneObject* o) { return static_cast<const ModelInstance*>(o->target.get()); }

// point * matrix, all four numbers, added up as the original's vector instructions do
Vector transformed(const Matrix& m, float x, float y, float z) {
    const Vector* const r = m.row;
    const auto part = [&](float Vector::*c) { return (x * r[0].*c + y * r[1].*c) + (z * r[2].*c + r[3].*c); };
    return {part(&Vector::x), part(&Vector::y), part(&Vector::z), part(&Vector::w)};
}
// (x, y, z) with the length 1; `length` is its length. A vector without one becomes the direction (1, 1, 1).
Vector unit(float x, float y, float z, x87 length) {
    Vector v{};
    if (0 >= length) {
        const Vector ones{1.0f, 1.0f, 1.0f, 1.0f};
        normalize(&v, &ones);
    } else {
        const float inverse = 1.0f / float(length);
        v = {inverse * x, y * inverse, z * inverse, 0};
    }
    return v;
}
// The turn `first` and then `then`, in the order of sums that the original has for the bones of cloth.
Quaternion followed_by(const Quaternion& t, const Quaternion& q) {
    return {q.w * t.x + t.w * q.x + t.z * q.y - t.y * q.z, t.y * q.w - t.z * q.x + q.z * t.x + t.w * q.y,
            t.y * q.x + t.z * q.w - q.y * t.x + t.w * q.z, t.w * q.w - t.x * q.x - t.y * q.y - t.z * q.z};
}
// The same, in the order of sums of the kinds with three points.
Quaternion offset_turn(const Quaternion& l, const Quaternion& p) {
    return {l.w * p.x + l.z * p.y + l.x * p.w - l.y * p.z, l.y * p.w - l.z * p.x + l.x * p.z + l.w * p.y,
            l.y * p.x + l.z * p.w - l.x * p.y + l.w * p.z, l.w * p.w - l.x * p.x - l.y * p.y - l.z * p.z};
}
void set_turn(BonePose* pose, const Quaternion& turn) {
    pose->turn = turn;
    pose->set |= BonePose::Turned;
    if (pose->owner) mark_changed(pose->owner.get());
}

// Gravity and speed move the free points, before the constraints hold them.
void fall(Cloth& cloth) {
    static const float kDrag = 0.95f, kHalf = 0.5f;
    const float dt = step_seconds();
    for (ClothPoint* p = cloth.points.get(); p; p = p->next.get()) {
        if (p->fixed == 1) continue;
        Vector& v = p->velocity;
        if (std::isnan(v.x)) v.x = 0, v.y = 0, v.z = 0;   // the original asks x three times
        const float ax = p->force.x * p->inverse_mass, ay = p->force.y * p->inverse_mass, az = p->force.z * p->inverse_mass;
        const float gained_x = ax * dt, gained_y = ay * dt, gained_z = az * dt;
        p->place.x = p->place.x + v.x * dt;
        p->place.y = p->place.y + v.y * dt;
        p->place.z = p->place.z + v.z * dt;
        v.x = v.x + gained_x;
        v.y = v.y + gained_y;
        v.z = v.z + gained_z;
        v.x *= kDrag;
        v.y *= kDrag;
        v.z *= kDrag;
        const float half = dt * kHalf;
        p->place.x = p->place.x + half * ax;
        p->place.y = p->place.y + ay * half;
        p->place.z = p->place.z + az * half;
    }
}
void add_pull(ClothPoint& p, float x, float y, float z, float weight) {
    p.pulled.x = p.pulled.x + x;
    p.pulled.y = p.pulled.y + y;
    p.pulled.z = p.pulled.z + z;
    p.weight = p.weight + weight;
}
// One constraint says where it wants its points and how much it weighs.
void pull(ClothConstraint& c) {
    static const float kTooShort = 0.001f, kTwo = 2.0f;
    switch (c.kind) {
    case ClothConstraint::Distance: {
        ClothPoint &a = *c.a, &b = *c.b;
        const float dx = a.target.x - b.target.x, dy = a.target.y - b.target.y, dz = a.target.z - b.target.z;
        const float square = dx * dx + dz * dz + dy * dy;
        if (kTooShort > square) return;
        const Vector along = unit(dx, dy, dz, square_root(square));
        const float rest = in_step().scale * c.rest;
        const float x = along.x * rest, y = along.y * rest, z = along.z * rest;
        const float weight_b = c.stiffness * a.mass / (b.mass + a.mass);
        const float weight_a = b.mass * c.stiffness / (b.mass * kTwo);
        const float to_a_x = (b.target.x + x) * weight_a, to_a_y = (b.target.y + y) * weight_a, to_a_z = (b.target.z + z) * weight_a;
        const float to_b_x = a.target.x - x, to_b_y = a.target.y - y, to_b_z = a.target.z - z;
        add_pull(a, to_a_x, to_a_y, to_a_z, weight_a);
        add_pull(b, to_b_x * weight_b, to_b_y * weight_b, to_b_z * weight_b, weight_b);
        return;
    }
    case ClothConstraint::Fixed: {
        const float k = c.stiffness;
        add_pull(*c.a, k * c.place[0], c.place[1] * k, c.place[2] * k, k);
        return;
    }
    case ClothConstraint::ToBone: {
        const float scale = in_step().scale;
        const float x = scale * c.place[0], y = c.place[1] * scale, z = c.place[2] * scale;
        Matrix m;
        bone_matrix(model_of(c.object.get()), c.bone.get(), &m, 0);
        const Vector at = transformed(m, x, y, z);
        ClothPoint& a = *c.a;
        a.place.y = at.y, a.place.z = at.z, a.place.x = at.x;
        a.target.y = at.y, a.target.z = at.z, a.target.x = at.x;
        const float k = c.stiffness;
        add_pull(a, k * at.x, at.y * k, at.z * k, k);
        return;
    }
    case ClothConstraint::Offset: apply_offset_constraint(&c); return;
    default: return;
    }
}
// The constraints, several times over: each free point goes to the weighted middle of where they want it.
void hold(Cloth& cloth) {
    for (ClothPoint* p = cloth.points.get(); p; p = p->next.get()) {
        p->target.x = p->place.x, p->target.y = p->place.y, p->target.z = p->place.z;
        p->pulled.x = p->place.x * p->mass;
        p->pulled.y = p->place.y * p->mass;
        p->pulled.z = p->place.z * p->mass;
        p->weight = p->mass;
    }
    for (uint32_t pass = uint32_t(whole_towards_zero(x87(ref<int32_t>(original::kClothPasses)) * cloth.iterations)); pass; --pass) {
        for (ClothConstraint* c = cloth.constraints.get(); c; c = c->next.get()) pull(*c);
        for (ClothPoint* p = cloth.points.get(); p; p = p->next.get()) {
            if (p->fixed == 1) continue;
            const float inverse = 1.0f / p->weight;
            p->target.x = p->pulled.x * inverse;
            p->target.y = p->pulled.y * inverse;
            p->target.z = p->pulled.z * inverse;
        }
    }
}
// What the constraints have changed goes into the speed; the points move there.
void settle_on_targets(Cloth& cloth) {
    static const float kHalf = 0.5f;
    const float dt = step_seconds();
    for (ClothPoint* p = cloth.points.get(); p; p = p->next.get()) {
        if (p->fixed == 1) {
            p->velocity.z = 0, p->velocity.y = 0, p->velocity.x = 0, p->velocity.w = 0;
            continue;
        }
        float x = p->target.x - p->place.x, y = p->target.y - p->place.y, z = p->target.z - p->place.z;
        if (dt > 0.0f) {
            const float per_second = kHalf / dt;
            x = per_second * x;
            y = y * per_second;
            z = z * per_second;
        }
        p->velocity.x = p->velocity.x + x;
        p->velocity.y = p->velocity.y + y;
        p->velocity.z = p->velocity.z + z;
        p->place.x = p->target.x, p->place.y = p->target.y, p->place.z = p->target.z;
    }
}
void place_balls(Cloth& cloth) {
    for (ClothBall* b = cloth.balls.get(); b; b = b->next.get()) {
        Matrix m;
        bone_matrix(model_of(cloth.object.get()), b->bone.get(), &m, 0);
        const Vector* const r = m.row;
        const float x = b->local[0], y = b->local[1], z = b->local[2];
        b->center[0] = r[1].x * y + r[2].x * z + r[0].x * x + r[3].x;
        b->center[1] = r[2].y * z + r[1].y * y + r[0].y * x + r[3].y;
        b->center[2] = r[2].z * z + r[1].z * y + r[0].z * x + r[3].z;
    }
}
} // namespace

void simulate_cloth(Cloth* cloth, float seconds, uint32_t update_model, uint32_t keep_bones) {
    Pose* const poses = cloth->object->poses.get();       // of the first object, for all that follow
    ref<addr>(original::kClothInStep) = guest::to_guest(cloth);
    ref<float>(original::kClothSeconds) = seconds;
    for (; cloth; cloth = cloth->next.get(), update_model = 1) {
        SceneObject* const object = cloth->object.get();
        if (update_model) {
            update(static_cast<ModelInstance*>(object->target.get()));
            object->flags &= ~uint32_t(SceneObject::Changed);
        }
        mark_moved(object);
        if (poses) poses->changed |= 7;
        for (ClothPoint* p = cloth->points.get(); p; p = p->next.get()) p->previous.x = p->place.x, p->previous.y = p->place.y, p->previous.z = p->place.z;
        for (ClothHull* h = cloth->hulls.get(); h; h = h->next.get())
            for (ClothPlane* plane = h->planes.get(); plane; plane = plane->next.get()) place_plane(plane);
        place_balls(*cloth);
        for (ClothSpring* s = cloth->springs.get(); s; s = s->next.get()) apply_spring(s);
        fall(*cloth);
        hold(*cloth);
        settle_on_targets(*cloth);
        for (ClothBall* b = cloth->balls.get(); b; b = b->next.get()) push_out_of_ball(cloth, b);
        for (ClothPoint* p = cloth->points.get(); p; p = p->next.get())
            if (p->fixed != 1 && !p->skips_hulls) push_out_of_hulls(p);
        if (!keep_bones) finish_cloth(cloth);
    }
}

void place_plane(ClothPlane* plane) {
    if (!plane->object) plane->object = in_step().object;
    Matrix m;
    bone_matrix(model_of(plane->object.get()), plane->bone.get(), &m, 0);
    plane->point = transformed(m, plane->local_point.x, plane->local_point.y, plane->local_point.z);
    const Vector* const r = m.row;
    const float x = plane->local_normal.x, y = plane->local_normal.y, z = plane->local_normal.z;
    Vector& n = plane->normal;
    n.x = r[2].x * z + r[1].x * y + r[0].x * x;
    n.y = r[2].y * z + r[1].y * y + r[0].y * x;
    n.z = r[2].z * z + r[1].z * y + r[0].z * x;
    plane->distance = n.z * plane->point.z + n.y * plane->point.y + plane->point.x * n.x;
}
void place_cloth_plane(Cloth* cloth, ClothPlane* plane) {
    ref<addr>(original::kClothInStep) = guest::to_guest(cloth);
    place_plane(plane);
}
void push_out_of_hulls(ClothPoint* point) {
    static const float kNone = -1000.0f;
    Vector& p = point->place;
    for (const ClothHull* h = in_step().hulls.get(); h; h = h->next.get()) {
        const ClothPlane* plane = h->planes.get();
        if (!plane) continue;
        const ClothPlane* nearest = nullptr;
        float highest = kNone;
        bool outside = false;
        for (; plane && !outside; plane = plane->next.get()) {
            const float above = plane->normal.z * p.z + plane->normal.y * p.y + p.x * plane->normal.x - plane->distance;
            uint32_t i = 0;
            while (i < plane->exempt_count && plane->exempt[i].get() != point) ++i;
            if (i != plane->exempt_count) continue;
            if (above > 0.0f) outside = true;             // in front of one side: not in this hull
            else if (above > highest) highest = above, nearest = plane;
        }
        if (outside || !nearest) continue;
        const float t = 0.0f - highest;
        const float x = nearest->normal.x * t + p.x, y = nearest->normal.y * t, z = nearest->normal.z * t;
        p.x = x;
        p.y = p.y + y;
        p.z = p.z + z;
    }
}
void push_out_of_ball(Cloth* cloth, ClothBall* ball) {
    static const float kAtTheCentre = 0.0001f;
    const float radius = ball->radius, square = ball->radius * ball->radius;
    for (ClothPoint* p = cloth->points.get(); p; p = p->next.get()) {
        if (p->fixed == 1) continue;
        const float dy = p->place.y - ball->center[1], dz = p->place.z - ball->center[2], dx = p->place.x - ball->center[0];
        const float distance_square = dz * dz + dy * dy + dx * dx;
        if (!(square > distance_square) || !(distance_square > kAtTheCentre)) continue;
        const x87 distance = square_root(distance_square);
        const Vector away = unit(dx, dy, dz, distance);
        const float x = away.x * radius, y = away.y * radius, z = away.z * radius;
        p->place.x = ball->center[0] + x;
        p->place.y = ball->center[1] + y;
        p->place.z = ball->center[2] + z;
    }
}
void apply_spring(ClothSpring* s) {
    const float dt = step_seconds();
    // (dx, dy, dz): from the end `from` to the other one.
    const auto pull_end = [&](ClothPoint& from, float dx, float dy, float dz) {
        const float k = s->stiffness;
        const float fx = dx * k, fy = dy * k, fz = dz * k;
        const float against = 0.0f - s->damping, per_mass = dt / from.mass;
        Vector& v = from.velocity;
        const float x = (v.x * against + fx) * per_mass, y = (v.y * against + fy) * per_mass, z = (v.z * against + fz) * per_mass;
        v.x = v.x + x;
        v.y = v.y + y;
        v.z = v.z + z;
    };
    ClothPoint &a = *s->a, &b = *s->b;
    if (a.fixed != 1) pull_end(a, b.place.x - a.place.x, b.place.y - a.place.y, b.place.z - a.place.z);
    if (b.fixed != 1) pull_end(b, a.place.x - b.place.x, a.place.y - b.place.y, a.place.z - b.place.z);
}
void apply_offset_constraint(ClothConstraint* c) {
    const Cloth& cloth = in_step();
    const float x = c->place[0] * cloth.scale, y = c->place[1] * cloth.scale, z = c->place[2] * cloth.scale;
    Matrix m;
    bone_matrix(model_of(cloth.object.get()), c->bone.get(), &m, 0);
    const Vector* const r = m.row;
    const float ox = r[2].x * z + r[1].x * y + r[0].x * x;
    const float oy = r[2].y * z + r[1].y * y + r[0].y * x;
    const float oz = r[2].z * z + r[1].z * y + r[0].z * x;
    ClothPoint &a = *c->a, &b = *c->b;
    const float to_a_x = b.target.x - ox, to_a_y = b.target.y - oy, to_a_z = b.target.z - oz;
    const float to_b_x = a.target.x + ox, to_b_y = a.target.y + oy, to_b_z = a.target.z + oz;
    const float k = c->stiffness;
    add_pull(a, to_a_x * k, to_a_y * k, to_a_z * k, k);
    add_pull(b, k * to_b_x, to_b_y * k, to_b_z * k, k);
}

void axes_of_cloth_bone(const ClothBone* bone, Matrix* to) {
    const Vector &from = bone->from->place, &second = bone->to->place, &third = bone->side->place;
    const auto with_length_1 = [](float x, float y, float z) { return unit(x, y, z, square_root(x87(z) * z + x87(y) * y + x87(x) * x)); };
    Vector u = with_length_1(second.x - from.x, second.y - from.y, second.z - from.z);
    const Vector v = with_length_1(third.x - from.x, third.y - from.y, third.z - from.z);
    Vector n = with_length_1(u.y * v.z - v.y * u.z, v.x * u.z - v.z * u.x, v.y * u.x - v.x * u.y);
    Vector m = with_length_1(n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x);
    const uint32_t mirror = bone->kind >> 24;
    const auto negate = [](Vector& a) { a.x = 0.0f - a.x, a.y = 0.0f - a.y, a.z = 0.0f - a.z; };
    if (mirror & 1) negate(u);
    if (mirror & 2) negate(n);
    if (mirror & 4) negate(m);
    const Vector* rows[6][3] = {{&u, &m, &n}, {&u, &n, &m}, {&n, &u, &m}, {&m, &u, &n}, {&n, &m, &u}, {&m, &n, &u}};
    const uint32_t kind = (bone->kind & 0xffffff) - 1;
    if (kind >= 6) return;
    for (int i = 0; i < 3; ++i) to->row[i].x = rows[kind][i]->x, to->row[i].y = rows[kind][i]->y, to->row[i].z = rows[kind][i]->z;
}

void finish_cloth(Cloth* cloth) {
    static const float kShortest = 1e-8f;
    for (ClothBone* bone = cloth->bones.get(); bone; bone = bone->next.get()) {
        const SceneObject* const object = cloth->object.get();
        // How the parent of the bone is turned.
        Quaternion parent;
        Matrix m;
        if (!bone->has_no_parent) {
            if (const ClothBone* const sibling = bone->sibling.get()) parent = sibling->rotation;
            else parent = quaternion_of(*bone_matrix(model_of(object), bone->parent.get(), &m, 0));
        } else if (object->family && object->family->parent) {
            const ClothPoint& from = *bone->from;
            parent = quaternion_of(*bone_matrix(model_of(from.object.get()), from.bone.get(), &m, 0));
        } else {
            parent = object->turn;
        }
        // And the turn back into it.
        const float px = 0.0f - parent.x, py = 0.0f - parent.y, pz = 0.0f - parent.z;
        const float size = float(square_root(float_absolute(parent.w * parent.w + px * px + pz * pz + py * py)));
        const float inverse = 1.0f / size;
        const Quaternion back{inverse * px, inverse * py, inverse * pz, inverse * parent.w};

        if (bone->kind == 0) {
            bone_matrix(model_of(object), bone->bone.get(), &m, 0);
            bone->rotation = quaternion_of(m);
            const Vector was = bone->direction;
            const Vector &from = bone->from->place, &towards = bone->to->place;
            Vector is{towards.x - from.x, towards.y - from.y, towards.z - from.z, 0};
            rotate(&is, back, is);
            const float square = is.x * is.x + is.z * is.z + is.y * is.y;
            if (!(square > kShortest)) continue;
            const Vector u = unit(was.x, was.y, was.z, square_root(x87(was.x) * was.x + x87(was.z) * was.z + x87(was.y) * was.y));
            const Vector v = unit(is.x, is.y, is.z, square_root(square));
            Quaternion turn;
            turn_between(&turn, &u, &v);
            bone->rotation = followed_by(turn, parent);
            set_turn(bone->pose.get(), turn);
        } else if (bone->kind >= 1 && bone->kind <= 6) {  // a kind with mirrored axes is not one of these
            Matrix axes{};
            axes_of_cloth_bone(bone, &axes);
            bone->rotation = offset_turn(bone->offset, quaternion_of(axes));
            set_turn(bone->pose.get(), followed_by(bone->rotation, back));
        } else if (bone->kind == 7) {
            bone->rotation = parent;
            set_turn(bone->pose.get(), {0.0f, 0.0f, 0.0f, 1.0f});
        }
    }
}
} // namespace xmn::zge
