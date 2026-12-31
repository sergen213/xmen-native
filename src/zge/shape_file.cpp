#include "zge/shape_file.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/rotations.h"
#include <algorithm>
#include <xmmintrin.h>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using namespace original;
namespace {
constexpr float kRadians = 0.0174532925f;
constexpr uint16_t kNoMaterial = 0xffff;
struct MaterialTable { uint32_t unknown_00[3], sizes, unknown_10; addr first; }; // sizes: 6 to 15 the bytes of one
constexpr addr kTables = 0x4a453f4, kTable = 0x4aaf4c4, kMaterialLists = 0x4aaf4c8, kGeometries = 0x4a453ec, kWantedGeometry = 0x4a453f0, kGeometry = 0x4a453f4, kMeshes = 0x4a47484;

addr material(uint16_t index) {
    const uint32_t table = ref<uint32_t>(kTable);
    if (index == kNoMaterial || !table) return 0;
    const auto& t = *ref<Ptr<MaterialTable>>(kTables + table * 4);
    return t.first + (t.sizes >> 6 & 0x3ff) * index;
}

} // namespace

// What the readers of the chunks inside of a body set fill together. Each shape chunk leaves its shape in the list; chunks that change or
// collect shapes take theirs out of it again.
struct BodyRecord {                                      // the chunk HR1D
    uint32_t bone;
    float place[3], turn[4];
    float mass, damping, spin_damping;                   // the game never uses the last one
    float friction, bounce, centre[3], inertia[3][3];    // inertia: column by column
    uint8_t motion, layer, awake;
} __attribute__((packed));
static_assert(sizeof(BodyRecord) == 0x67);
struct alignas(4) BodyRecordRoom { BodyRecord record; };
struct Reading {
    AnyPtr geometry;                                     // of the reader outside of the set
    Ptr<BodySet> set;
    Ptr<BodyRecord> record;
    Ptr<PhysicsArray<Ptr<Shape>>> shapes;
    AnyPtr tree_code;
    AnyPtr mesh;                                         // whose triangles the last mesh shape uses
    int32_t name;
    uint32_t unknown_1c;
    Matrix matrix;                                       // for the next shape that is placed; also the offset of a shifted one
};
template <uint32_t N> struct ShapeRoom {
    PhysicsArray<Ptr<Shape>> list;
    Ptr<Shape> items[N];
    void start() { list = {ptr_to(items), 0, N | list.kForeign}; }
};
struct ReadingRoom { Reading reading; ShapeRoom<40> shapes; };
namespace {

void read_inside(ChunkReader* r, void* context) {
    enter_chunk(r);
    read_chunks(r, context);
    leave_chunk(r);
}
int add_shape(Reading* c, Shape* s, addr material) {
    reinterpret_cast<ShapeUser*>(s)->data = material;
    append(*c->shapes, s);
    return 1;
}
Shape* last_shape(Reading* c) { return c->shapes->items.get()[c->shapes->count - 1].get(); }
// The new shape uses the last one and takes its place.
int replace_shape(Reading* c, Shape* old, Shape* s) {
    remove_user(old);
    reinterpret_cast<ShapeUser*>(s)->data = reinterpret_cast<ShapeUser*>(old)->data;
    --c->shapes->count;
    append(*c->shapes, s);
    return 1;
}
Vector point(const float* v) { return {v[0], v[1], v[2], 0}; }
void start(ReadingRoom& room) {
    auto* const set = static_cast<BodySet*>(operator_new(sizeof(BodySet)));
    set->bodies = {{}, 0, PhysicsArray<BodyDescription>::kForeign};
    set->joints = {{}, 0, PhysicsArray<Joint>::kForeign};
    set->name = 0;
    set->users = 1;
    room.shapes.start();
    Reading& c = room.reading;
    c.set = ptr_to(set);
    c.shapes = ptr_to(&room.shapes.list);
    c.name = -1;
    c.matrix.row[0].x = c.matrix.row[1].y = c.matrix.row[2].z = 1.0f;
}
} // namespace

// ---- sets of bodies ----------------------------------------------------------------------------------------------------------------------
void copy_description(BodyDescription* to, const BodyDescription* from) {
    to->place.x = from->place.x; to->place.y = from->place.y; to->place.z = from->place.z;
    to->turn = from->turn;
    to->bone = from->bone;
    to->awake = from->awake;
    to->layer = from->layer;
    to->mass = from->mass; to->damping = from->damping; to->friction = from->friction; to->bounce = from->bounce;
    to->motion = from->motion;
    to->centre = from->centre;
    for (int i = 0; i < 3; ++i) to->inertia[i] = from->inertia[i];
    for (auto shape : {&BodyDescription::shape, &BodyDescription::mirrored}) {
        if (to->*shape) remove_user((to->*shape).get());
        to->*shape = from->*shape;
        if (to->*shape) add_user((to->*shape).get());
    }
}
void drop_shapes(BodyDescription* d) {
    for (auto shape : {&BodyDescription::shape, &BodyDescription::mirrored}) if (d->*shape) {
        remove_user((d->*shape).get());
        d->*shape = {};
    }
}
void copy_joint(Joint* to, const Joint* from) {
    to->bone = from->bone;
    to->parent_bone = from->parent_bone;
    if (to->limits) remove_user(to->limits.get());
    to->limits = from->limits;
    if (to->limits) add_user(to->limits.get());
}
void drop_joint(Joint* j) {
    j->bone = j->parent_bone = ~0u;
    if (j->limits) { remove_user(j->limits.get()); j->limits = {}; }
}
namespace {
void start(BodyDescription* d) { d->shape = d->mirrored = {}; }
void start(Joint* j) { j->limits = {}; }
template <class T, void (*Copy)(T*, const T*), void (*Drop)(T*)> void add(PhysicsArray<T>& a, const T* v) {
    if (a.count == int32_t(a.size())) {
        const PhysicsArray<T> old = a;
        a = {{}, 0, a.kForeign};
        reserve_array(&a, std::max(old.count ? old.count * 2 : 1, int32_t(old.size()) * 2), sizeof(T));
        for (int32_t i = 0; i < old.count; ++i) { start(&a.items.get()[i]); Copy(&a.items.get()[i], &old.items.get()[i]); }
        a.count = old.count;
        for (int32_t i = 0; i < old.count; ++i) Drop(&old.items.get()[i]);
        PhysicsArray<T> gone = old;
        gone.free();
    }
    T* const to = &a.items.get()[a.count++];
    start(to);
    Copy(to, v);
}
} // namespace
void add_description(BodySet* s, const BodyDescription* d) { add<BodyDescription, copy_description, drop_shapes>(s->bodies, d); }
void add_joint(BodySet* s, const Joint* j) { add<Joint, copy_joint, drop_joint>(s->joints, j); }
void empty(BodySet* s) {
    for (int32_t i = 0; i < s->bodies.count; ++i) drop_shapes(&s->bodies.items.get()[i]);
    s->bodies.count = 0;
    for (int32_t i = 0; i < s->joints.count; ++i) drop_joint(&s->joints.items.get()[i]);
    s->joints.count = 0;
    s->joints.free();
    s->bodies.free();
}
BodyDescription* description_at(const BodySet* s, uint32_t index) { return &s->bodies.items.get()[index]; }
uint32_t description_count(const BodySet* s) { return s->bodies.count; }

Matrix* BodyDescription::place_matrix(Matrix* to) const {
    set_axes(to, turn);
    to->row[3].x = place.x; to->row[3].y = place.y; to->row[3].z = place.z;
    return to;
}
int BodyDescription::body_info(BodyInfo* to, uint32_t in_mirror) {
    to->layer = layer;
    for (int i = 0; i < 3; ++i) to->inertia[i] = inertia[i];
    to->centre = centre;
    to->mass = mass;
    to->damping = to->spin_damping = damping;
    to->friction = friction;
    to->bounce = bounce;
    to->motion = uint8_t(motion);
    if (in_mirror) {
        if (!mirrored) mirrored = ptr_to(mirrored_in_x(shape.get(), 0, 0));
        to->shape = mirrored;
        for (float* v : {&to->centre.x, &to->inertia[1].x, &to->inertia[2].x, &to->inertia[0].y, &to->inertia[0].z}) *v = *v * -1.0f;
    } else to->shape = shape;
    to->place = {};
    to->turn = {0, 0, 0, 1.0f};
    to->speed = to->spin = {};
    return bool(to->shape);
}
// A body that the game moves, or that never moves, is made as one that falls, when it has a mass: this way it still knows it if it is let loose.
RigidBody* make_rigid_body(BodyDescription* d, uint32_t mirrored) {
    const AlignedTemporary<BodyInfo> info;
    start_body_info(&*info);
    if (!d->body_info(&*info, mirrored)) return nullptr;
    const uint32_t motion = info->motion;
    const bool later = (motion == uint32_t(Motion::Keyframed) || motion == uint32_t(Motion::Fixed)) && info->mass > 0;
    if (later) info->motion = uint8_t(Motion::Dynamic);
    RigidBody* const b = make_body(allocate_counted(0xc4, kBodies), &*info);
    if (later) set_motion(b, motion, 1, 0);
    ref<uint32_t>(guest::to_guest(b) + 0xc) = 0;
    return b;
}

// ---- chunks of a set ---------------------------------------------------------------------------------------------------------------------
int read_body_record(ChunkReader* r, Reading* c) { r->read_all(c->record.get()); return 1; }
int read_body(ChunkReader* r, Reading* c) {
    const port::Temporary<BodyRecordRoom> room;
    c->record = ptr_to(&room->record);
    read_inside(r, c);
    const BodyRecord& f = room->record;
    const AlignedTemporary<BodyDescription> d;
    for (int i = 0; i < 3; ++i) (&d->place.x)[i] = f.place[i];
    for (int i = 0; i < 4; ++i) (&d->turn.x)[i] = f.turn[i];
    for (int column = 0; column < 3; ++column) for (int row = 0; row < 3; ++row) (&d->inertia[row].x)[column] = f.inertia[column][row];
    d->bone = f.bone;
    d->mass = f.mass; d->damping = f.damping; d->friction = f.friction; d->bounce = f.bounce;
    d->centre = {f.centre[0], f.centre[1], f.centre[2], 0};
    d->motion = f.motion;
    d->layer = f.layer;
    d->awake = f.awake;
    d->shape = ptr_to(last_shape(c));                    // its user is now the description
    add_description(c->set.get(), &*d);
    const BodySet& set = *c->set;
    for (const Vector& v : set.bodies.items.get()[set.bodies.count - 1].inertia) port::garbage(&v.w, 4);
    drop_shapes(&*d);
    return 1;
}
int read_body_chunk(ChunkReader* r, Reading* c) { return read_body(r, c); }
BodySet* bodies_of(const Detail* d) { return ptr<BodySet>(d->collision); }
struct OuterReading { uint32_t unknown_00[4]; Ptr<Detail> detail; };
int read_body_set(ChunkReader* r, OuterReading* outer) {  // for the geometry that is being read
    const AlignedTemporary<ReadingRoom> room;
    start(*room);
    Reading& c = room->reading;
    c.geometry.value = guest::to_guest(outer);
    read_inside(r, &c);
    Detail* const d = outer->detail.get();
    d->collision = c.set.value;
    if (c.mesh) { d->has_shadow = 1; d->shadow.value = c.mesh.value; }
    room->shapes.list.free();
    return 1;
}
struct GeometryNode { Ptr<GeometryNode> next; uint32_t unknown_04[3]; uint16_t users; uint8_t unknown_12[0x52]; uint32_t name; };
void* select_geometry(uint32_t name) {
    ref<uint32_t>(kWantedGeometry) = name;
    addr& found = ref<addr>(kGeometry);
    found = 0;
    const auto list = ref<Ptr<Ptr<GeometryNode>>>(kGeometries);
    if (list) for (GeometryNode* n = list->get(); n; n = n->next.get()) if (n->users && n->name == name) {
        found = guest::to_guest(&n->users);
        break;
    }
    return ptr(found);
}
int read_named_body_set(ChunkReader* r, void*) {          // for one that is there already
    const AlignedTemporary<ReadingRoom> room;
    start(*room);
    Reading& c = room->reading;
    read_inside(r, &c);
    void* const found = select_geometry(uint32_t(c.name));
    c.set->name = uint32_t(c.name);
    struct NamedGeometry { uint8_t unknown_00[3]; addr parts; } __attribute__((packed));
    const auto& parts = ref<PointerArray>(static_cast<NamedGeometry*>(found)->parts);
    static_cast<Detail*>(parts.items.get()[0].get())->collision = c.set.value;
    room->shapes.list.free();
    return 1;
}
int read_set_name(ChunkReader* r, Reading* c) {
    const port::Temporary<int32_t> name;
    r->read(&*name);
    c->name = *name;
    return 1;
}

// ---- chunks of shapes --------------------------------------------------------------------------------------------------------------------
struct BoxRecord { float half[3]; uint16_t material, unknown; };
struct SphereRecord { float radius; uint16_t material, unknown; };
struct ConvexRecord { uint16_t points, planes, material, unknown; };
int read_box(ChunkReader* r, Reading* c) {
    const port::Temporary<BoxRecord> f;
    r->read(&*f);
    const AlignedTemporary<Vector> half;
    *half = point(f->half);
    return add_shape(c, make_box(allocate_counted(0x20, kShapes), &*half, extra_radius()), material(f->material));
}
int read_sphere(ChunkReader* r, Reading* c) {
    const port::Temporary<SphereRecord> f;
    r->read(&*f);
    return add_shape(c, make_sphere(allocate_counted(0x10, kShapes), f->radius), material(f->material));
}
struct TubeRecord { float from[3], to[3], radius; uint16_t material, unknown; };
int read_capsule(ChunkReader* r, Reading* c) {
    const port::Temporary<TubeRecord> f;
    r->read(&*f);
    const AlignedTemporary<std::array<Vector, 2>> ends;
    (*ends)[0] = point(f->from);
    (*ends)[1] = point(f->to);
    return add_shape(c, make_capsule(allocate_counted(0x30, kShapes), &(*ends)[0], &(*ends)[1], f->radius), material(f->material));
}
int read_cylinder(ChunkReader* r, Reading* c) {
    const port::Temporary<TubeRecord> f;
    r->read(&*f);
    const AlignedTemporary<std::array<Vector, 2>> ends;
    (*ends)[0] = point(f->from);
    (*ends)[1] = point(f->to);
    return add_shape(c, make_cylinder(allocate_counted(0x60, kShapes), &(*ends)[0], &(*ends)[1], f->radius, extra_radius()), material(f->material));
}
int read_convex(ChunkReader* r, Reading* c) {             // corners and the planes of the sides
    const port::Temporary<ConvexRecord> f;
    r->read(&*f);
    const WorkMemory points(f->points * 12);
    r->read(points.as<void>(), f->points * 12);
    const WorkMemory room(f->planes * 16);
    r->read(room.as<void>(), f->planes * 16);
    const port::Temporary<PhysicsArray<Vector>> planes;
    *planes = {{room.at()}, f->planes, f->planes | planes->kForeign};
    return add_shape(c, make_points(allocate_counted(0x50, kShapes), points.at(), f->points, 12, &*planes, extra_radius()), material(f->material));
}
int read_shifted(ChunkReader* r, Reading* c) {
    read_inside(r, c);
    Shape* const inner = last_shape(c);
    return replace_shape(c, inner, make_shifted(allocate_counted(0x30, kShapes), inner, &c->matrix.row[3]));
}
int read_shift(ChunkReader* r, Reading* c) {
    const port::Temporary<std::array<float, 3>> by;
    r->read(&*by);
    c->matrix = {};
    c->matrix.row[0].x = c->matrix.row[1].y = c->matrix.row[2].z = 1.0f;
    c->matrix.row[3] = point(by->data());
    return 1;
}
int read_placed(ChunkReader* r, Reading* c) {
    read_inside(r, c);
    Shape* const inner = last_shape(c);
    return replace_shape(c, inner, make_placed(allocate_counted(0x60, kShapes), inner, &c->matrix));
}
int read_place(ChunkReader* r, Reading* c) {
    const port::Temporary<std::array<float, 12>> rows;
    r->read(&*rows);
    for (int i = 0; i < 4; ++i) c->matrix.row[i] = point(&(*rows)[i * 3]);
    return 1;
}
int read_shape_list(ChunkReader* r, Reading* c) {
    const auto outside = c->shapes;
    const port::Temporary<ShapeRoom<40>> room;
    room->start();
    PhysicsArray<Ptr<Shape>>& inside = room->list;
    c->shapes = ptr_to(&inside);
    read_inside(r, c);
    Shape* const list = make_list(allocate_counted(0x1c, kShapes), inside.items.get(), inside.count);
    for (int32_t i = 0; i < inside.count; ++i) remove_user(inside.items.get()[i].get());
    c->shapes = outside;
    append(*outside, list);
    inside.free();
    return 1;
}
int read_mesh_geometry(ChunkReader* r, Reading* c) { read_inside(r, c->geometry.get()); return 1; } // the mesh itself, as for the renderer

// ---- triangles ---------------------------------------------------------------------------------------------------------------------------
struct IndexList { Ptr<uint16_t> items; uint32_t count; };
// Pointers to the materials with these numbers. They stay until the level goes.
void* material_pointers(const IndexList* l) {
    if (!l->count) return nullptr;
    const uint32_t bytes = l->count * 4 + 4;
    auto* const list = static_cast<uint32_t*>(engine_heap().allocate(16, bytes));
    list[0] = bytes;
    append(ref<Ptr<PointerArray>>(kMaterialLists).get(), list);
    for (uint32_t i = 0; i < l->count; ++i) list[i + 1] = material(l->items.get()[i]);
    return list + 1;
}
struct MeshNode {                                        // of the list of all meshes; the mesh begins at +10
    addr next;
    uint8_t unknown_04[16];
    uint16_t users;
    uint8_t unknown_16[8];
    addr faces;                                          // 0x20 bytes, then for each face its material slot, flags and three numbers of points
    uint8_t unknown_22[0x30];
    uint16_t points, triangles;
    uint8_t unknown_56[8];
    uint8_t flags;                                       // 1: the physics uses it
    uint32_t name;
    uint8_t unknown_63[8];
    addr vertices;
} __attribute__((packed));
struct MeshPart {                                        // hkMeshShape::Part
    addr points;
    uint32_t point_bytes, point_count;
    addr triangles;                                      // the first of three numbers of points
    uint8_t index_kind, material_kind, unknown_12[2];
    uint32_t triangle_bytes, triangle_count, unknown_1c[4], unknown_2c;
};
MeshPart* last_part(Shape* mesh) {                       // the shape keeps a copy
    struct MeshShape { uint32_t unknown_00[9]; Ptr<MeshPart> parts; int32_t count; };
    const auto& m = *reinterpret_cast<MeshShape*>(mesh);
    return &m.parts.get()[m.count - 1];
}
// Of a word of the part 0x4bfb16 and 0x4bfb3f set only the first two bytes, and the shape copies the whole word.
void mark_unset_bytes(Shape* mesh) { port::garbage(last_part(mesh)->unknown_12, 2); }
int read_mesh_shape(ChunkReader* r, Reading* c) {
    const int32_t before = c->shapes->count;
    read_inside(r, c);
    if (c->shapes->count > before) mark_unset_bytes(last_shape(c));
    return 1;
}
struct TrianglesRecord { uint32_t mesh, materials; };
int read_triangles(ChunkReader* r, Reading* c) {
    const port::Temporary<TrianglesRecord> f;
    r->read(&*f);
    void* materials = nullptr;
    if (f->materials) {
        const WorkMemory numbers(f->materials * 2);
        r->read(numbers.as<void>(), f->materials * 2);
        const port::Temporary<IndexList> list;
        *list = {{numbers.at()}, f->materials};
        materials = material_pointers(&*list);
    }
    auto* mesh = ptr<MeshNode>(ref<addr>(ref<addr>(kMeshes)));
    while (mesh->name != f->mesh) mesh = ptr<MeshNode>(mesh->next);
    mesh->flags |= 1;
    ++mesh->users;
    const port::Temporary<MeshPart> part;
    *part = {mesh->vertices, 16, mesh->points, mesh->faces + 0x22, 1, 1, {}, 8, mesh->triangles, {}, 1};
    Shape* const s = make_mesh(allocate_counted(0x40, kShapes), extra_radius(), 12);
    add_triangles(s, &*part);
    mark_unset_bytes(s);
    add_shape(c, s, guest::to_guest(materials));
    c->mesh.value = guest::to_guest(mesh) + 0x10;
    return 1;
}
int read_tree(ChunkReader* r, Reading* c) {               // a mesh with the tree that finds its triangles
    read_inside(r, c);
    Shape* const mesh = last_shape(c);
    Shape* const tree = make_tree(allocate_counted(0x14, kShapes), mesh, c->tree_code.get());
    remove_user(mesh);
    remove_user(c->tree_code.get());
    reinterpret_cast<ShapeUser*>(tree)->data = reinterpret_cast<ShapeUser*>(mesh)->data;
    --c->shapes->count;
    append(*c->shapes, tree);
    c->tree_code = {};
    return 1;
}
int read_tree_code(ChunkReader* r, Reading* c) {
    const port::Temporary<uint32_t> bytes;
    r->read(&*bytes);
    const WorkMemory code(*bytes);
    r->read(code.as<void>(), *bytes);
    const port::Temporary<std::array<uint32_t, 8>> stream;
    const port::Temporary<std::array<uint32_t, 4>> archive;
    original::open_memory(&*stream, code.as<void>(), *bytes, 2);
    open_archive(&*archive, &*stream, 0);
    c->tree_code.value = guest::to_guest(original::read_tree_code(&*archive));
    close_archive(&*archive);
    close_memory(&*stream);
    return 1;
}

// ---- chunks of joints --------------------------------------------------------------------------------------------------------------------
namespace {
// Both kinds of joints have two directions, seen from the one body and from the other. Of a hinge: its axis, and a side across it. Of a
// ragdoll joint: the plane axis and the twist axis.
struct JointRecord {
    uint32_t parent_bone, bone;
    float parent_at[3], at[3], parent_first[3], first[3], parent_second[3], second[3];
};
struct HingeRecord { JointRecord joint; float lowest, highest, friction; uint8_t limited, unknown[3]; };
struct RagdollJointRecord { JointRecord joint; float twist[2], plane[2], cone[2], friction; }; // from, to in degrees
struct JointPlaces { Vector at, parent_at, first, parent_first, second, parent_second; };
void set_places(JointPlaces& to, const JointRecord& f) {
    to = {point(f.at), point(f.parent_at), point(f.first), point(f.parent_first), point(f.second), point(f.parent_second)};
}
int finish_joint(Reading* c, const JointRecord& f, void* limits) {
    const port::Temporary<Joint> j;
    *j = {f.bone, f.parent_bone, {guest::to_guest(limits)}};
    add_joint(c->set.get(), &*j);
    remove_user(limits);
    return 1;
}
} // namespace
int read_hinge(ChunkReader* r, Reading* c) {
    const port::Temporary<HingeRecord> f;
    r->read(&*f);
    const AlignedTemporary<JointPlaces> p;
    set_places(*p, f->joint);
    void* limits;
    if (f->limited) {
        limits = start_limited_hinge(allocate_counted(0x90, kJoints));
        place_limited_hinge(limits, &p->at, &p->parent_at, &p->first, &p->parent_first, &p->second, &p->parent_second);
        float* const to = static_cast<float*>(limits);
        to[3] = f->lowest * kRadians;
        to[4] = f->highest * kRadians;
        to[5] = f->friction;
    } else {
        limits = start_hinge(allocate_counted(0x60, kJoints));
        place_hinge(limits, &p->at, &p->parent_at, &p->first, &p->parent_first);
    }
    return finish_joint(c, f->joint, limits);
}
int read_ragdoll_joint(ChunkReader* r, Reading* c) {
    const port::Temporary<RagdollJointRecord> f;
    r->read(&*f);
    const AlignedTemporary<JointPlaces> p;
    set_places(*p, f->joint);
    void* const limits = start_ragdoll_joint(allocate_counted(0x90, kJoints));
    place_ragdoll_joint(limits, &p->at, &p->parent_at, &p->first, &p->parent_first, &p->second, &p->parent_second);
    float* const to = static_cast<float*>(limits);
    to[31] = f->twist[0] * kRadians;
    to[32] = f->twist[1] * kRadians;
    to[29] = f->plane[0] * kRadians;
    to[30] = f->plane[1] * kRadians;
    set_cone(limits, f->cone[0] * kRadians, f->cone[1] * kRadians);
    set_joint_friction(limits, f->friction);
    return finish_joint(c, f->joint, limits);
}
// A ragdoll's joint swings within a cone. The frame it is measured from is turned so that the cone lies in its middle.
void set_cone(void* joint, float lowest, float highest) {
    auto* const bytes = static_cast<uint8_t*>(joint);
    const AlignedTemporary<Quaternion> turn;
    rotations::turn_around(turn.get(), reinterpret_cast<const Vector*>(bytes + 0x50), 0.0f - (lowest + highest) * 0.5f);
    const __m128 old = _mm_load_ps(reinterpret_cast<const float*>(bytes + 0x60));
    const float w = turn->w;
    const __m128 q = _mm_setr_ps(turn->x, turn->y, turn->z, 0);
    const __m128 along = _mm_mul_ps(q, old);
    const float dot = _mm_cvtss_f32(_mm_shuffle_ps(along, along, 0xaa)) + (_mm_cvtss_f32(_mm_shuffle_ps(along, along, 0x55)) + _mm_cvtss_f32(along));
    const __m128 cross = _mm_sub_ps(_mm_mul_ps(_mm_shuffle_ps(q, q, 0xc9), _mm_shuffle_ps(old, old, 0xd2)),
                                    _mm_mul_ps(_mm_shuffle_ps(q, q, 0xd2), _mm_shuffle_ps(old, old, 0xc9)));
    __m128 turned = _mm_mul_ps(_mm_set1_ps(w * w * 2.0f - 1.0f), old);
    turned = _mm_add_ps(turned, _mm_mul_ps(_mm_set1_ps(dot * 2.0f), q));
    turned = _mm_add_ps(turned, _mm_mul_ps(_mm_set1_ps(w * 2.0f), cross));
    _mm_store_ps(reinterpret_cast<float*>(bytes + 0x60), turned);
    *reinterpret_cast<float*>(bytes + 0x70) = (highest - lowest) * 0.5f;
}
int start_shape_readers() {
    struct Reader { char tag[5]; addr read; };
    constexpr Reader kReaders[] = {{"HRBM", 0x4be990}, {"HRBD", 0x4607c0}, {"HR1D", 0x4607d0}, {"HBOS", 0x4bed00}, {"HSPS", 0x4bee10}, {"HCAS", 0x4beef0}, {"HCYS", 0x4bf030}, {"HCOS", 0x4bf170}, {"HCLS", 0x4bf460}, {"HC1S", 0x4bf560}, {"HCFS", 0x4bf620}, {"HC2S", 0x4bf720}, {"HLIS", 0x4bf820}, {"HTMS", 0x4bf970}, {"HT1S", 0x4bf9a0}, {"HT2S", 0x4bf9d0}, {"HMOS", 0x4bfbd0}, {"HMCS", 0x4bfcd0}, {"HRDM", 0x4beb10}, {"HR1M", 0x4beca0}, {"HHNC", 0x4bff50}, {"HRAC", 0x4c01f0}, {"HMTD", 0x450420}};
    for (const Reader& r : kReaders) add_chunk_handler(uint32_t(r.tag[0]) | uint32_t(r.tag[1]) << 8 | uint32_t(r.tag[2]) << 16 | uint32_t(r.tag[3]) << 24, r.read);
    return 1;
}
} // namespace xmn::zge
