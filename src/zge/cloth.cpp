// Making, ordering, resting and freeing cloths.
#include "zge/cloth.h"
#include "zge/animation.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/ragdoll.h"
#include "zge/scene.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr float kPinStiffness = 4.0f;                   // of a point that the description pins to its bone

// Every part of a cloth is a block of the engine's heap, filled with 0.
template <class T> T* make() {
    void* const p = engine_heap().allocate(16, sizeof(T));
    std::memset(p, 0, sizeof(T));
    return static_cast<T*>(p);
}
const ModelInstance* model_of(const SceneObject* o) { return static_cast<const ModelInstance*>(o->target.get()); }
void put(Vector& to, const float from[3]) { to.x = from[0], to.y = from[1], to.z = from[2]; }
// How far `offset` goes along each of the three axes of the matrix: the offset within the bone.
void along_axes(float (&to)[3], const Matrix& m, float dx, float dy, float dz) {
    for (int i = 0; i < 3; ++i) to[i] = m.row[i].z * dz + m.row[i].y * dy + m.row[i].x * dx;
}
BonePose* pose_of_bone(const SceneObject* o, uint32_t bone) {
    const Pose& pose = *o->poses;
    BonePose* b = pose.bones.get();
    for (uint32_t i = pose.bone_count; i; --i, ++b)
        if (b->bone == bone) return b;
    return nullptr;
}
// Points, bones, constraints and hulls as the description says. 0 if it names a point that is not there.
bool build(Cloth* cloth, const ClothDescription& d) {
    SceneObject* const object = cloth->object.get();
    const auto part = [&](uint32_t bone) { return find_part(model_of(object), bone); };
    for (const ClothPointRecord* r = d.points.get(); r; r = r->next.get()) {
        const float place[3] = {r->place[0], r->place[1], r->place[2]};
        ClothPoint* p;
        if (r->pinned) {
            p = add_point(cloth, part(r->bone), 1, place, r->mass, r->id);
            add_bone_constraint(cloth, p, part(r->bone), kPinStiffness);
        } else {
            p = add_point(cloth, part(r->bone), 0, place, r->mass, r->id);
        }
        p->radius = r->radius;
        if (r->weighed) p->force.y = p->mass * r->gravity;
        for (int i = 0; i < 3; ++i)
            if (r->flags[i]) p->file_flags[i] = 1;
    }
    for (const ClothBoneRecord* r = d.bones.get(); r; r = r->next.get()) {
        ClothPoint *const from = find_point(cloth, r->from), *const to = find_point(cloth, r->to);
        if (!from || !to) return false;
        add_cloth_bone(cloth, part(r->bone), from, to);
    }
    if (d.bones) prepare_cloth(cloth);
    for (const ClothConstraintRecord* r = d.constraints.get(); r; r = r->next.get()) {
        switch (r->kind) {
        case ClothConstraint::Distance: {
            ClothPoint *const a = find_point(cloth, r->a), *const b = find_point(cloth, r->b);
            if (!a || !b) return false;
            add_distance_constraint(cloth, a, b, r->stiffness);
            break;
        }
        case ClothConstraint::Fixed: {
            ClothPoint* const a = find_point(cloth, r->a);
            if (!a) return false;
            const float place[3] = {r->place[0], r->place[1], r->place[2]};
            add_fixed_constraint(cloth, a, place, r->stiffness);
            break;
        }
        case ClothConstraint::ToBone: {
            ClothPoint* const a = find_point(cloth, r->a);
            if (!a) return false;
            add_bone_constraint(cloth, a, part(r->bone), r->stiffness);
            break;
        }
        case ClothConstraint::Offset: {
            ClothPoint *const a = find_point(cloth, r->a), *const b = find_point(cloth, r->b);
            if (!a || !b) return false;
            add_offset_constraint(cloth, a, b, part(r->bone), r->stiffness);
            break;
        }
        default: break;
        }
    }
    for (const ClothHullRecord* r = d.hulls.get(); r; r = r->next.get()) {
        ClothHull* const hull = add_hull(cloth);
        for (uint32_t i = 0; i < r->planes; ++i) {
            const float normal[3] = {r->normal[i][0], r->normal[i][1], r->normal[i][2]};
            const float point[3] = {r->point[i][0], r->point[i][1], r->point[i][2]};
            add_plane(hull, part(r->bone), point, normal);
        }
        for (uint32_t i = 0; i < d.exempt_count; ++i) {
            const ClothExempt& e = d.exempt.get()[i];
            if (e.hull != r->id) continue;
            for (ClothPoint* p = cloth->points.get(); p; p = p->next.get()) {
                if (p->id != e.point) continue;
                for (ClothPlane* plane = hull->planes.get(); plane; plane = plane->next.get()) plane->exempt[plane->exempt_count++] = ptr_to(p);
            }
        }
    }
    return true;
}
// Of one description, for an object. The model is brought up to date first.
Cloth* start_cloth(SceneObject* object, const ClothDescription& d, Cloth* next) {
    update(static_cast<ModelInstance*>(object->target.get()));
    object->flags &= ~uint32_t(SceneObject::Changed);
    Cloth* const cloth = make_empty_cloth(object);
    cloth->file_block = d.file_block;
    cloth->next = ptr_to(next);
    return cloth;
}
} // namespace

Cloth* create_cloth(SceneObject* object, uint32_t asset) {
    const ClothDescription* d = descriptions_of_asset(asset);
    if (!ref<addr>(original::kClothPool)) return nullptr;
    Cloth* cloth = nullptr;
    for (; d; d = d->next_of_asset.get()) {
        cloth = start_cloth(object, *d, cloth);
        if (!build(cloth, *d)) return nullptr;            // what has been made stays allocated
    }
    return cloth;
}
Cloth* make_cloth(SceneObject* object, uint32_t asset, uint32_t name) {
    const Pool* const pool = ptr<Pool>(ref<addr>(original::kClothPool));
    if (!pool) return nullptr;
    for (Link* l = pool->used.first.get(); l; l = l->next.get()) {
        const ClothDescription& d = *reinterpret_cast<ClothDescription*>(static_cast<PoolLink*>(l) + 1);
        if (!d.header || d.header->asset != asset || d.header->name != name) continue;
        Cloth* const cloth = start_cloth(object, d, nullptr);
        return build(cloth, d) ? cloth : nullptr;
    }
    return nullptr;
}
Cloth* make_empty_cloth(SceneObject* object) {
    Cloth* const cloth = make<Cloth>();
    cloth->object = ptr_to(object);
    cloth->iterations = 1.0f;
    cloth->scale = 1.0f;
    return cloth;
}

ClothPoint* add_point(Cloth* cloth, ModelPart* part, uint32_t fixed, const float place[3], float mass, uint32_t id) {
    ClothPoint* const p = make<ClothPoint>();
    Matrix m;
    bone_matrix(model_of(cloth->object.get()), part, &m, 1);
    const Vector* const r = m.row;
    const float x = place[0], y = place[1], z = place[2];
    p->place.x = r[0].x * x + r[2].x * z + r[1].x * y + r[3].x;
    p->fixed = fixed;
    p->mass = mass;
    p->place.y = r[2].y * z + r[1].y * y + r[0].y * x + r[3].y;
    p->place.z = r[2].z * z + r[1].z * y + r[0].z * x + r[3].z;
    float inverse = 0.0f;
    if (mass > 0.0f) inverse = 1.0f / mass;
    p->bone = ptr_to(part);
    p->inverse_mass = inverse;
    p->next = cloth->points;
    p->object = cloth->object;
    cloth->points = ptr_to(p);
    p->id = id;
    p->on_bone.x = x, p->on_bone.y = y, p->on_bone.z = z;
    ++cloth->point_count;
    return p;
}
ClothPoint* find_point(const Cloth* cloth, uint32_t id) {
    ClothPoint* p = cloth->points.get();
    while (p && p->id != id) p = p->next.get();
    return p;
}

namespace {
ClothConstraint* keep(Cloth* cloth, ClothConstraint* c) {
    c->next = cloth->constraints;
    cloth->constraints = ptr_to(c);
    ++cloth->constraint_count;
    return c;
}
} // namespace
ClothConstraint* add_distance_constraint(Cloth* cloth, ClothPoint* a, ClothPoint* b, float stiffness) {
    ClothConstraint* const c = make<ClothConstraint>();
    const x87 dx = x87(a->place.x) - b->place.x, dy = x87(a->place.y) - b->place.y, dz = x87(a->place.z) - b->place.z;
    c->kind = ClothConstraint::Distance;
    c->a = ptr_to(a);
    c->b = ptr_to(b);
    c->stiffness = stiffness;
    c->rest = float(square_root(dy * dy + dz * dz + dx * dx));
    return keep(cloth, c);
}
ClothConstraint* add_fixed_constraint(Cloth* cloth, ClothPoint* point, const float place[3], float stiffness) {
    ClothConstraint* const c = make<ClothConstraint>();
    c->place[0] = place[0], c->place[1] = place[1], c->place[2] = place[2];
    c->kind = ClothConstraint::Fixed;
    c->a = ptr_to(point);
    c->stiffness = stiffness;
    return keep(cloth, c);
}
ClothConstraint* add_bone_constraint(Cloth* cloth, ClothPoint* point, ModelPart* part, float stiffness) {
    ClothConstraint* const c = make<ClothConstraint>();
    if (!part) return nullptr;                            // the block stays allocated
    Matrix m;
    bone_matrix(model_of(point->object.get()), part, &m, 1);
    // the place of the bone itself
    static const float kNothing = 0.0f;
    const Vector* const r = m.row;
    const float x = r[0].x * kNothing + r[1].x * kNothing + (r[2].x * kNothing + r[3].x);
    const float y = r[0].y * kNothing + r[1].y * kNothing + (r[2].y * kNothing + r[3].y);
    const float z = r[0].z * kNothing + r[1].z * kNothing + (r[2].z * kNothing + r[3].z);
    along_axes(c->place, m, point->place.x - x, point->place.y - y, point->place.z - z);
    c->a = ptr_to(point);
    c->kind = ClothConstraint::ToBone;
    c->bone = ptr_to(part);
    c->object = point->object;
    c->stiffness = stiffness;
    return keep(cloth, c);
}
ClothConstraint* add_offset_constraint(Cloth* cloth, ClothPoint* a, ClothPoint* b, ModelPart* part, float stiffness) {
    ClothConstraint* const c = make<ClothConstraint>();
    if (!part) return nullptr;                            // the block stays allocated
    const float dx = b->place.x - a->place.x, dy = b->place.y - a->place.y, dz = b->place.z - a->place.z;
    Matrix m;
    bone_matrix(model_of(cloth->object.get()), part, &m, 1);
    along_axes(c->place, m, dx, dy, dz);
    c->b = ptr_to(b);
    c->a = ptr_to(a);
    c->kind = ClothConstraint::Offset;
    c->stiffness = stiffness;
    c->bone = ptr_to(part);
    c->object = a->object;
    return keep(cloth, c);
}

ClothBone* add_cloth_bone(Cloth* cloth, ModelPart* part, ClothPoint* from, ClothPoint* to) {
    ClothBone* const b = make<ClothBone>();
    b->from = ptr_to(from);
    b->to = ptr_to(to);
    ModelPart* const parent = part->parent.get();
    const float dx = to->place.x - from->place.x, dy = to->place.y - from->place.y, dz = to->place.z - from->place.z;
    // The turn that takes a direction of the world into the parent.
    Quaternion back;
    Matrix m;
    const SceneObject* const object = cloth->object.get();
    if (!parent) {
        b->has_no_parent = 1;
        if (object->family && object->family->parent) {
            bone_matrix(model_of(from->object.get()), from->bone.get(), &m, 1);
            const Quaternion q = quaternion_of(m);
            invert(&back, &q);
        } else {
            invert(&back, &object->turn);
        }
    } else {
        bone_matrix(model_of(object), parent, &m, 1);
        const Quaternion q = quaternion_of(m);
        const float x = 0.0f - q.x, y = 0.0f - q.y, z = 0.0f - q.z;
        const float square = z * z + y * y + x * x + q.w * q.w;
        const float length = float(square_root(float_absolute(square)));
        const float inverse = 1.0f / length;
        back = {inverse * x, inverse * y, inverse * z, inverse * q.w};
    }
    Matrix axes;
    set_axes(&axes, back);
    const Vector* const r = axes.row;
    b->direction.x = r[2].x * dz + r[1].x * dy + r[0].x * dx;
    b->direction.y = r[2].y * dz + r[1].y * dy + r[0].y * dx;
    b->direction.z = r[2].z * dz + r[1].z * dy + r[0].z * dx;
    b->kind = 0;
    b->bone = ptr_to(part);
    b->parent = ptr_to(parent);
    b->next = cloth->bones;
    b->pose = ptr_to(pose_of_bone(object, part->bone));
    ++cloth->bone_count;
    cloth->bones = ptr_to(b);
    return b;
}
ClothHull* add_hull(Cloth* cloth) {
    ClothHull* const h = make<ClothHull>();
    h->next = cloth->hulls;
    cloth->hulls = ptr_to(h);
    return h;
}
ClothPlane* add_plane(ClothHull* hull, ModelPart* part, const float point[3], const float normal[3]) {
    ClothPlane* const p = make<ClothPlane>();
    put(p->local_point, point);
    put(p->local_normal, normal);
    p->bone = ptr_to(part);
    p->next = hull->planes;
    hull->planes = ptr_to(p);
    return p;
}
ClothBall* add_ball(Cloth* cloth, ModelPart* part, const Vector* local, float radius) {
    ClothBall* const b = make<ClothBall>();
    b->next = cloth->balls;
    cloth->balls = ptr_to(b);
    b->local[0] = local->x, b->local[1] = local->y, b->local[2] = local->z;
    b->bone = ptr_to(part);
    b->radius = radius;
    return b;
}

void remove_point(Cloth* cloth, ClothPoint* point) {
    for (ClothPoint* p = cloth->points.get(); p; p = p->next.get()) {
        if (p == point) {
            cloth->points = p->next;
            return;
        }
        if (p->next && p->next.get() == point) {
            p->next = point->next;
            engine_heap().release(point);
            return;
        }
    }
}
void remove_constraint(Cloth* cloth, ClothConstraint* constraint) {
    ClothConstraint* const head = cloth->constraints.get();
    for (ClothConstraint* c = head; c; c = c->next.get()) {
        if (head == constraint) cloth->constraints = c->next;
        else if (c->next && c->next.get() == constraint) c->next = constraint->next;
        else continue;
        engine_heap().release(constraint);
        return;
    }
}

namespace {
template <class T> void release_list(T* p) {
    while (p) {
        T* const next = p->next.get();
        engine_heap().release(p);
        p = next;
    }
}
} // namespace
void release_cloth_points(ClothPoint* p) { release_list(p); }
void release_cloth_bones(ClothBone* b) { release_list(b); }
void release_cloth_constraints(ClothConstraint* c) { release_list(c); }
void release_cloth_planes(ClothPlane* p) { release_list(p); }
void release_cloth_hulls(ClothHull* h) {
    while (h) {
        ClothHull* const next = h->next.get();
        release_cloth_planes(h->planes.get());
        engine_heap().release(h);
        h = next;
    }
}
void release_cloth_balls(ClothBall* b) { release_list(b); }
void release_cloth_springs(ClothSpring* s) { release_list(s); }
void destroy_cloth(Cloth* cloth) {
    while (cloth) {
        Cloth* const next = cloth->next.get();
        release_cloth_points(cloth->points.get());
        release_cloth_bones(cloth->bones.get());
        release_cloth_constraints(cloth->constraints.get());
        release_cloth_hulls(cloth->hulls.get());
        release_cloth_balls(cloth->balls.get());
        release_cloth_springs(cloth->springs.get());
        engine_heap().release(cloth);
        cloth = next;
    }
}

void prepare_cloth(Cloth* cloth) {
    // A bone must come after its parent: the two change places until none is out of order.
    for (bool moved = true; moved;) {
        moved = false;
        for (ClothBone* b = cloth->bones.get(); b; b = b->next.get()) {
            ClothBone* parent = b;
            while (parent && parent->bone.get() != b->parent.get()) parent = parent->next.get();
            if (!parent) continue;
            ClothBone kept = *b;
            const Ptr<ClothBone> next = b->next;
            std::memcpy(static_cast<void*>(b), parent, sizeof *b);
            b->next = next;
            const Ptr<ClothBone> parent_next = parent->next;
            std::memcpy(static_cast<void*>(parent), &kept, sizeof *parent);
            parent->next = parent_next;
            moved = true;
        }
    }
    for (ClothBone* b = cloth->bones.get(); b; b = b->next.get()) {
        b->sibling = {};
        for (ClothBone* o = cloth->bones.get(); o != b; o = o->next.get())
            if (o->bone.get() == b->parent.get()) {
                b->sibling = ptr_to(o);
                break;
            }
    }
}
void settle_cloth(Cloth* cloth) {
    for (; cloth; cloth = cloth->next.get())
        for (ClothPoint* p = cloth->points.get(); p; p = p->next.get()) {
            p->velocity.z = 0;
            p->velocity.y = 0;
            p->velocity.x = 0;
            p->velocity.w = 0;
            Matrix m;
            bone_matrix(model_of(p->object.get()), p->bone.get(), &m, 0);
            const Vector* const r = m.row;
            const float x = p->on_bone.x, y = p->on_bone.y, z = p->on_bone.z;
            p->place.x = r[0].x * x + r[1].x * y + r[2].x * z + r[3].x;
            p->place.y = r[2].y * z + r[1].y * y + r[0].y * x + r[3].y;
            p->place.z = r[2].z * z + r[1].z * y + r[0].z * x + r[3].z;
        }
}
void set_cloth_iterations(Cloth* cloth, float iterations) { cloth->iterations = iterations; }
} // namespace xmn::zge
