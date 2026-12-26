// Shapes for objects that stand mirrored in x. The physics cannot mirror, so the game makes a second shape. Triangles stay as they are:
// classes with "Mirrored" in their names turn them round while they are asked.
#include "zge/shape_file.h"

namespace xmn::zge {
using guest::ptr;
using namespace original;
namespace {
constexpr addr kMirroredMesh = 0x800310, kMirroredList = 0x800348, kMirroredTree = 0x80037c; // virtual tables
constexpr addr kMirroredPlaced = 0x7fe664, kMirroredShifted = 0x7fe69c, kMirroredPoints = 0x7fe6d4, kMirroredBox = 0x7fe77c, kMirroredSphere = 0x7fe7b4; // for a moment
struct ShiftedShape : ShapeUser { uint32_t unknown_0c; Ptr<Shape> inner; uint32_t unknown_14[3]; Vector by; };
struct PlacedShape : ShapeUser { uint32_t unknown_0c; Ptr<Shape> inner; uint32_t unknown_14[3]; Matrix matrix; };
struct PointShape : ShapeUser { float extra; };           // of a sphere: its radius
struct BoxShape : ShapeUser { float extra; Vector half; };
struct ListItem { Ptr<Shape> shape; uint32_t unknown_04; };
struct ListShape : ShapeUser { uint32_t unknown_0c; Ptr<ListItem> items; };
struct MeshShape : ShapeUser { uint32_t unknown_0c[5]; uint32_t material_bits; AnyPtr parts; uint32_t unknown_28[2]; float extra; };
struct TreeShape : ShapeUser { Ptr<Shape> inner; AnyPtr code; };
template <class T> const T& as(const Shape* s) { return *reinterpret_cast<const T*>(s); }
Shape* like(Shape* made, const Shape* s) { reinterpret_cast<ShapeUser*>(made)->data = as<ShapeUser>(s).data; return made; }
Shape* of_class(Shape* s, addr table) { reinterpret_cast<ShapeUser*>(s)->table = table; return s; }
void mirror(PhysicsArray<Vector>& a) { for (int32_t i = 0; i < a.count; ++i) a.items.get()[i].x = a.items.get()[i].x * -1.0f; }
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
    multiply_transforms(&half, &place, &mirror);
    multiply_transforms(&place, &mirror, &half);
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
    // Three that no mission needs mirrored.
    case ShapeType::Triangle: return port::OriginalAt<Shape*(Shape*, addr, uint32_t), port::At::Eax, port::At::Ecx, port::At::Edx>{0x4b88b0}(s, memory, in_tree);
    case ShapeType::Capsule: return port::OriginalAt<Shape*(Shape*, uint32_t, addr), port::At::Eax, port::At::Esi, port::At::Eax, port::At::Edi>{0x4b8950}(s, in_tree, memory);
    case ShapeType::Cylinder: return port::OriginalAt<Shape*(Shape*, addr, uint32_t), port::At::Eax, port::At::Esi, port::At::Edi>{0x4b8a10}(s, memory, in_tree);
    }
    return nullptr;
}
} // namespace xmn::zge
