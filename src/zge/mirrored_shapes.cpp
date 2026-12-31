// Shapes for objects that stand mirrored in x. The physics cannot mirror, so the game makes a second shape. Triangles stay as they are:
// classes with "Mirrored" in their names turn them round while they are asked.
#include "zge/shape_file.h"
#include <utility>
#include <xmmintrin.h>

namespace xmn::zge {
using namespace original;
namespace {
constexpr addr kMirroredMesh = 0x800310, kMirroredList = 0x800348, kMirroredTree = 0x80037c; // virtual tables
constexpr addr kShapeBaseTable = 0x7aeaf8, kMirroredTriangle = 0x7fe7ec, kMirroredCapsule = 0x7fe744, kMirroredCylinder = 0x7fe70c;
constexpr addr kMirroredPlaced = 0x7fe664, kMirroredShifted = 0x7fe69c, kMirroredPoints = 0x7fe6d4, kMirroredBox = 0x7fe77c, kMirroredSphere = 0x7fe7b4; // for a moment
struct ShiftedShape : ShapeUser { uint32_t unknown_0c; Ptr<Shape> inner; uint32_t unknown_14[3]; Vector by; };
struct PlacedShape : ShapeUser { uint32_t unknown_0c; Ptr<Shape> inner; uint32_t unknown_14[3]; Matrix matrix; };
struct PointShape : ShapeUser { float extra; };           // of a sphere: its radius
struct BoxShape : ShapeUser { float extra; Vector half; };
struct CapsuleShape : ShapeUser { float radius; Vector from, to; };
struct CylinderShape : ShapeUser { float extra; Vector unknown_10, from, to; };
struct HullShape : ShapeUser { float extra; uint8_t unknown_10[0x20]; PhysicsArray<std::array<uint8_t, 48>> points; uint32_t unknown_3c; PhysicsArray<Vector> planes; };
static_assert(sizeof(CapsuleShape) == 0x30 && sizeof(CylinderShape) == 0x40 && sizeof(HullShape) == 0x4c);
// An end of a capsule or cylinder on the other side. 0 - x, not -x: a zero stays positive.
void mirror_end(const Vector& end, Vector* to) {
    *to = end;
    to->x = 0.0f - end.x;
}
struct ListItem { Ptr<Shape> shape; uint32_t unknown_04; };
struct ListShape : ShapeUser { uint32_t unknown_0c; Ptr<ListItem> items; };
struct MeshShape : ShapeUser { uint32_t unknown_0c[5]; uint32_t material_bits; AnyPtr parts; uint32_t unknown_28[2]; float extra; };
struct TreeShape : ShapeUser { Ptr<Shape> inner; AnyPtr code; };
template <class T> const T& as(const Shape* s) { return *reinterpret_cast<const T*>(s); }
Shape* like(Shape* made, const Shape* s) { reinterpret_cast<ShapeUser*>(made)->data = as<ShapeUser>(s).data; return made; }
Shape* of_class(Shape* s, addr table) { reinterpret_cast<ShapeUser*>(s)->table = table; return s; }
void mirror(PhysicsArray<Vector>& a) { for (int32_t i = 0; i < a.count; ++i) a.items.get()[i].x = a.items.get()[i].x * -1.0f; }
struct TriangleShape : ShapeUser { float radius; Vector corners[3]; };
// A triangle in a place of 0x40 bytes: of the class that knows it stands mirrored, with one user.
Shape* make_triangle(const Vector (&corners)[3], float radius, void* room) {
    auto* const made = static_cast<TriangleShape*>(room);
    made->radius = radius;
    made->corners[0] = corners[0];
    made->corners[1] = corners[1];
    made->data = 0;
    made->users = 1;
    made->corners[2] = corners[2];
    made->table = kMirroredTriangle;
    return reinterpret_cast<Shape*>(made);
}
struct MeshParts { uint8_t unknown_00[0x24]; PhysicsArray<std::array<uint8_t, 48>> parts; };
struct ChildRoom { uint8_t bytes[0x200]; };              // where the library builds a child that it is asked for
enum ContainerSlot : uint32_t { FirstKey = 8, NextKey = 9, Child = 10 };
constexpr uint32_t kBoxOfShape = 3, kNoKey = 0xffffffff;
// The ray as the shape sees it that was not mirrored.
void mirror_ray(const PhysicsRay& ray, PhysicsRay* to) {
    *to = {ray.from, ray.to, ray.filter, ray.shape_filter, {}};
    to->from.x *= -1.0f;
    to->to.x *= -1.0f;
}
template <class Cast> void* cast_mirrored(const Cast& cast, Shape* s, void* hit, const PhysicsRay* ray, void* output) {
    const AlignedTemporary<PhysicsRay> mirrored;
    mirror_ray(*ray, mirrored.get());
    cast(s, hit, mirrored.get(), output);
    return hit;
}
} // namespace

Shape* mirrored_points(Shape* s, uint32_t in_tree, addr memory) {
    const port::Temporary<std::array<uint32_t, 8>> size;            // the first word: the number of points
    port::virtual_call<void>(s, 7, size->data());
    const uint32_t count = (*size)[0];
    const WorkMemory room(count * 16);
    const port::Temporary<PhysicsArray<Vector>> points;
    *points = {{room.at()}, 0, count | points->kForeign};
    points_of(s, &*points);
    const int32_t sides = planes_of(s)->count;
    const WorkMemory side_room(sides * 16);
    const port::Temporary<PhysicsArray<Vector>> planes;
    *planes = {{side_room.at()}, sides, sides | planes->kForeign};
    const Vector* const from = planes_of(s)->items.get();
    for (int32_t i = 0; i < sides; ++i) planes->items.get()[i] = from[i];
    mirror(*points);
    mirror(*planes);
    const auto make = [&](addr at) { return like(make_points(at, points->items.value, points->count, 16, &*planes, as<PointShape>(s).extra), s); };
    return in_tree ? of_class(make(memory), kMirroredPoints) : make(allocate_counted(0x50, kShapes));
}
Shape* mirrored_shifted(const Shape* s, uint32_t in_tree, addr memory) {
    const AlignedTemporary<Vector> by;
    *by = as<ShiftedShape>(s).by;
    by->x = by->x * -1.0f;
    Shape* const inner = in_tree ? as<ShiftedShape>(s).inner.get() : mirrored_in_x(as<ShiftedShape>(s).inner.get(), 0, 0);
    Shape* const made = in_tree ? of_class(make_shifted(memory, inner, &*by), kMirroredShifted) : make_shifted(allocate_counted(0x30, kShapes), inner, &*by);
    remove_user(inner);
    return like(made, inner);
}
Shape* mirrored_placed(const Shape* s, uint32_t in_tree, addr memory) {
    const AlignedTemporary<std::array<Matrix, 3>> m;
    auto& [place, mirror, half] = *m;
    place = as<PlacedShape>(s).matrix;
    mirror.row[0].x = -1.0f;
    mirror.row[1].y = mirror.row[2].z = 1.0f;
    rotations::multiply(&half, &place, &mirror);
    rotations::multiply(&place, &mirror, &half);
    Shape* const inner = in_tree ? as<PlacedShape>(s).inner.get() : mirrored_in_x(as<PlacedShape>(s).inner.get(), 0, 0);
    Shape* const made = in_tree ? of_class(make_placed(memory, inner, &place), kMirroredPlaced) : make_placed(allocate_counted(0x60, kShapes), inner, &place);
    remove_user(inner);
    return like(made, inner);
}
Shape* mirrored_list(Shape* s, uint32_t in_tree) {
    const int32_t count = child_count(s);
    const WorkMemory room(count * 4);
    auto* const shapes = room.as<Ptr<Shape>>();
    for (int32_t i = 0; i < count; ++i) {
        Shape* c = as<ListShape>(s).items.get()[i].shape.get();
        if (in_tree) add_user(c);
        else c = mirrored_in_x(c, 0, 0);
        shapes[i] = ptr_to(c);
    }
    Shape* const made = in_tree ? of_class(make_list(allocate_physics(0x1c, kShapes), shapes, count), kMirroredList) : make_list(allocate_counted(0x1c, kShapes), shapes, count);
    for (int32_t i = 0; i < count; ++i) remove_user(shapes[i].get());
    return made;
}
Shape* mirrored_mesh(const Shape* s) {
    const auto& mesh = as<MeshShape>(s);
    void* const part = mesh.parts.get();
    Shape* const made = of_class(make_mesh(allocate_physics(0x40, kShapes), mesh.extra, mesh.material_bits), kMirroredMesh);
    add_triangles(made, part);
    return like(made, s);
}
Shape* mirrored_triangle(const Shape* s, addr memory, uint32_t in_tree) {
    const auto& from = *reinterpret_cast<const TriangleShape*>(s);
    Vector corners[3] = {from.corners[0], from.corners[1], from.corners[2]};
    for (Vector& c : corners) c.x *= -1.0f;
    return in_tree && memory ? make_triangle(corners, from.radius, guest::ptr(memory)) : nullptr; // nothing outside a tree
}
Shape* mirrored_capsule(const Shape* s, uint32_t in_tree, addr memory) {
    const auto& capsule = as<CapsuleShape>(s);
    const float radius = capsule.radius;
    const AlignedTemporary<std::array<Vector, 2>> ends;
    auto& [from, to] = *ends;
    mirror_end(capsule.from, &from);
    mirror_end(capsule.to, &to);
    Shape* const made = in_tree ? of_class(make_capsule(memory, &from, &to, radius), kMirroredCapsule)
                                : make_capsule(allocate_counted(0x30, kShapes), &from, &to, radius);
    return like(made, s);
}
Shape* mirrored_cylinder(Shape* s, addr memory, uint32_t in_tree) {
    const float radius = radius_of_cylinder(s);
    const auto& cylinder = as<CylinderShape>(s);
    const AlignedTemporary<std::array<Vector, 2>> ends;
    auto& [from, to] = *ends;
    mirror_end(cylinder.from, &from);
    mirror_end(cylinder.to, &to);
    Shape* const made = in_tree ? of_class(make_cylinder(memory, &from, &to, radius, extra_radius()), kMirroredCylinder)
                                : make_cylinder(allocate_counted(0x60, kShapes), &from, &to, radius, extra_radius());
    return like(made, s);
}
Shape* mirrored_tree(const Shape* s) {
    void* const code = as<TreeShape>(s).code.get();
    Shape* const inner = mirrored_in_x(as<TreeShape>(s).inner.get(), 1, 0);
    if (!inner) return nullptr;
    Shape* const made = of_class(make_tree(allocate_counted(0x14, kShapes), inner, code), kMirroredTree);
    remove_user(inner);
    return like(made, s);
}
Shape* mirrored_in_x(Shape* s, uint32_t in_tree, addr memory) {
    switch (type_of(s)) {
    case ShapeType::Sphere:
    case ShapeType::Box:                                 // the same from both sides
        if (!in_tree) { add_user(s); return s; }
        if (!memory) return nullptr;
        if (type_of(s) == ShapeType::Sphere) return of_class(make_sphere(memory, as<PointShape>(s).extra), kMirroredSphere);
        return of_class(make_box(memory, &as<BoxShape>(s).half, as<BoxShape>(s).extra), kMirroredBox);
    case ShapeType::Points: return mirrored_points(s, in_tree, memory);
    case ShapeType::Shifted: return mirrored_shifted(s, in_tree, memory);
    case ShapeType::Placed: return mirrored_placed(s, in_tree, memory);
    case ShapeType::List: return mirrored_list(s, in_tree);
    case ShapeType::Mesh: return mirrored_mesh(s);
    case ShapeType::Tree: return mirrored_tree(s);
    case ShapeType::Triangle: return mirrored_triangle(s, memory, in_tree);
    case ShapeType::Capsule: return mirrored_capsule(s, in_tree, memory);
    case ShapeType::Cylinder: return mirrored_cylinder(s, memory, in_tree);
    }
    return nullptr;
}

// ---- the classes of the mirrored shapes -------------------------------------------------------------------------------------------------
void box_of_children(const Shape* s, const Matrix* place, float tolerance, PhysicsBox* to) {
    void* const container = const_cast<Shape*>(s);
    const AlignedTemporary<ChildRoom> room;
    const auto child = [&](uint32_t key) { return port::virtual_call<void*>(container, Child, key, room.get()); };
    uint32_t key = port::virtual_call<uint32_t>(container, FirstKey);
    port::virtual_call<void>(child(key), kBoxOfShape, place, tolerance, to);
    const AlignedTemporary<PhysicsBox> one;
    while ((key = port::virtual_call<uint32_t>(container, NextKey, key)) != kNoKey) {
        port::virtual_call<void>(child(key), kBoxOfShape, place, tolerance, one.get());
        _mm_store_ps(&to->low.x, _mm_min_ps(_mm_load_ps(&to->low.x), _mm_load_ps(&one->low.x)));
        _mm_store_ps(&to->high.x, _mm_max_ps(_mm_load_ps(&to->high.x), _mm_load_ps(&one->high.x)));
    }
}
void box_of_mesh(Shape* s, const Matrix* place, float tolerance, PhysicsBox* to) { box_of_children(s, place, tolerance, to); }
Shape* mirrored_child_of_list(Shape* s, uint32_t key, void* room) { return mirrored_in_x(child_of_list(s, key, room), 1, guest::to_guest(room)); }
Shape* mirrored_child_of_mesh(Shape* s, uint32_t key, void* room) {
    const auto& from = *reinterpret_cast<const TriangleShape*>(child_of_mesh(s, key, room));
    Vector corners[3] = {from.corners[0], from.corners[1], from.corners[2]};
    for (Vector& c : corners) c.x *= -1.0f;
    return room ? make_triangle(corners, from.radius, room) : nullptr;
}
void destruct_hull_shape(Shape* s) {
    auto& hull = *reinterpret_cast<HullShape*>(s);
    hull.planes.free();
    hull.points.free();
    hull.table = kShapeBaseTable;
}
Shape* destroy_hull_shape(Shape* s, uint32_t free) {
    destruct_hull_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), reinterpret_cast<ShapeUser*>(s)->bytes, kShapes);
    return s;
}
Shape* destroy_shifted_shape(Shape* s, uint32_t free) {
    destruct_shifted_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), reinterpret_cast<ShapeUser*>(s)->bytes, kShapes);
    return s;
}
Shape* destroy_placed_shape(Shape* s, uint32_t free) {
    destruct_placed_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), reinterpret_cast<ShapeUser*>(s)->bytes, kShapes);
    return s;
}
Shape* destroy_list_shape(Shape* s, uint32_t free) {
    destruct_list_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), 0x1c, kShapes);
    return s;
}
void destruct_mesh_shape(Shape* s) {
    reinterpret_cast<MeshParts*>(s)->parts.free();
    reinterpret_cast<ShapeUser*>(s)->table = kShapeBaseTable;
}
Shape* destroy_mesh_shape(Shape* s, uint32_t free) {
    destruct_mesh_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), 0x40, kShapes);
    return s;
}
Shape* destroy_tree_shape(Shape* s, uint32_t free) {
    destruct_tree_shape(s);
    if (free & 1) release_physics(guest::to_guest(s), reinterpret_cast<ShapeUser*>(s)->bytes, kShapes);
    return s;
}
void query_mirrored_box(Shape* tree, const PhysicsBox* box, void* collector) {
    const AlignedTemporary<PhysicsBox> mirrored;
    *mirrored = *box;
    float low = box->low.x * -1.0f, high = box->high.x * -1.0f;
    if (low > high) std::swap(low, high);                 // the corner that was the lower one is now the higher one
    mirrored->low.x = low;
    mirrored->high.x = high;
    query_tree_box(tree, &mirrored->low, collector);
}
void cast_mirrored_tree_ray(Shape* tree, const PhysicsRay* ray, const void* body, void* collector) {
    const AlignedTemporary<PhysicsRay> mirrored;
    mirror_ray(*ray, mirrored.get());
    cast_tree_ray(tree, mirrored.get(), body, collector);
}
void* cast_mirrored_triangle_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_triangle_ray, s, hit, ray, output); }
void* cast_mirrored_box_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_box_ray, s, hit, ray, output); }
void* cast_mirrored_shifted_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_shifted_ray, s, hit, ray, output); }
void* cast_mirrored_placed_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_placed_ray, s, hit, ray, output); }
void* cast_mirrored_sphere_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_sphere_ray, s, hit, ray, output); }
void* cast_mirrored_capsule_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_capsule_ray, s, hit, ray, output); }
void* cast_mirrored_cylinder_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_cylinder_ray, s, hit, ray, output); }
void* cast_mirrored_points_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_points_ray, s, hit, ray, output); }
void* cast_mirrored_nearest_tree_ray(Shape* s, void* hit, const PhysicsRay* ray, void* output) { return cast_mirrored(cast_nearest_tree_ray, s, hit, ray, output); }
int32_t answer_minus_one() { return -1; }
void ignore_two(void*, uint32_t, uint32_t) {}
void ignore_four(void*, uint32_t, uint32_t, uint32_t, uint32_t) {}
uint8_t answer_yes(void*) { return 1; }
} // namespace xmn::zge
