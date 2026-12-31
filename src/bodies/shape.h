#pragma once
// The shapes of the physics, ours. An object lies in the program's memory with the fields at the places of the original's (docs/physics.md, "Fields of
// Havok's objects"), begins with a table of functions in Havok's order, and counts its users. The constructors, the bounds, the points, the
// children and the sphere's mass compute as the original does; rays go through Jolt. The same functions read an object of the original and one that
// the game derived from it (the mirrored ones), since the fields lie at the same places.
#include "physics/physics.h"
#include <span>
#include "runtime/guest.h"
#include "zge/math.h"
#include "zge/physics_memory.h"

namespace xmn::bodies {
using guest::addr;
using zge::Matrix, zge::Quaternion, zge::Vector;

enum class Kind : uint8_t { Sphere, Box, Capsule, Cylinder, Points, Shifted, Placed, Transform, List, Mesh, Tree, Triangle, Trigger, Unknown };
constexpr uint32_t kKinds = uint32_t(Kind::Unknown);
const char* name_of(Kind);
uint32_t type_of(Kind);                                    // what slot 2 answers

struct Shape { addr table; uint16_t bytes, users; uint32_t data; };   // how every one begins; bytes 0: nobody counts the users. data: of the game
struct SphereShape : Shape { float radius; };
struct BoxShape : Shape { float radius; Vector half; };
struct CapsuleShape : Shape { float radius; Vector from, to; };       // w: the radius
struct CylinderShape : Shape { float radius, width; uint32_t unknown_14[3]; Vector from, to, side, across; }; // radius: of the edge; w of the ends: radius + width
struct PointBlock { float x[4], y[4], z[4]; };                        // four corners, the last one repeated to fill up
struct PointsShape : Shape { float radius; Vector half, centre; zge::PhysicsArray<PointBlock> blocks; uint32_t count; zge::PhysicsArray<Vector> planes; uint32_t unknown_4c; };
struct ShiftedShape : Shape { float radius; guest::Ptr<Shape> inner; uint32_t unknown_14[3]; Vector by; };
struct PlacedShape : Shape { float radius; guest::Ptr<Shape> inner; uint32_t unknown_14[3]; Matrix place; };
struct TransformShape : Shape { guest::Ptr<Shape> inner; Quaternion turn; Matrix place; };
struct ListItem { guest::Ptr<Shape> shape; uint32_t info; };
struct ListShape : Shape { uint8_t disabled, unknown_0d[3]; zge::PhysicsArray<ListItem> items; };
struct MeshPart {                                                    // hkMeshShape::Subpart
    addr points; uint32_t point_bytes, point_count;
    addr triangles;                                                  // the first of three numbers of points
    uint8_t index_kind, material_kind; uint16_t unknown_12;          // index_kind 1: numbers of 2 bytes, else 4
    uint32_t triangle_bytes, triangle_count;
    addr materials_indices; uint32_t material_index_bytes; addr materials; uint32_t material_bytes, material_count;
};
struct MeshShape : Shape { uint8_t disabled, unknown_0d[3]; Vector scale; uint32_t material_bits; zge::PhysicsArray<MeshPart> parts; float radius; uint32_t unknown_34[3]; };
struct TreeShape : Shape { guest::Ptr<Shape> inner; addr code; };     // code: hkMoppCode, which only the original reads
struct TriangleShape : Shape { float radius; Vector corners[3]; };
struct TriggerShape : Shape { guest::Ptr<Shape> inner; addr callback; };
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winvalid-offsetof"   // one base with all its fields first: both compilers lay them out as written
static_assert(sizeof(SphereShape) == 0x10 && sizeof(BoxShape) == 0x20 && sizeof(CapsuleShape) == 0x30 && sizeof(CylinderShape) == 0x60);
static_assert(sizeof(PointsShape) == 0x50 && offsetof(PointsShape, blocks) == 0x30 && offsetof(PointsShape, planes) == 0x40);
static_assert(sizeof(ShiftedShape) == 0x30 && sizeof(PlacedShape) == 0x60 && sizeof(TransformShape) == 0x60);
static_assert(sizeof(ListShape) == 0x1c && offsetof(ListShape, items) == 0x10 && sizeof(MeshPart) == 0x30 && sizeof(MeshShape) == 0x40);
static_assert(offsetof(MeshShape, parts) == 0x24 && offsetof(MeshShape, radius) == 0x30);
static_assert(sizeof(TreeShape) == 0x14 && sizeof(TriangleShape) == 0x40 && sizeof(TriggerShape) == 0x14);
#pragma GCC diagnostic pop

// ---- memory, tables and users -------------------------------------------------------------------------------------------------------------
struct Heap { addr (*take)(uint32_t bytes, uint32_t kind); void (*give)(addr, uint32_t bytes, uint32_t kind); };
void use_heap(Heap);                                       // tests; else the memory of the game's physics
addr allocate(uint32_t bytes);                             // for a shape; it remembers its size
addr table_of(Kind);                                       // of our objects, made at the first call
// Our table for a class that the game derived: its own functions stay, the original's become ours. 0: not one of the game's tables.
addr derived_table(addr game_table);
Kind kind_of(const Shape*);
bool mirrored(const Shape*);                               // of a class of the game that turns the x axis round
void add_user(Shape*);
void remove_user(Shape*);                                  // the last one ends it
void destroy(Shape*, bool release);                        // lets go of the children and the arrays; release: of its own memory too

// ---- constructors: into memory of `allocate`, one user ------------------------------------------------------------------------------------
Shape* make_sphere(addr memory, float radius);
Shape* make_box(addr memory, const Vector* half, float radius);
Shape* make_capsule(addr memory, const Vector* from, const Vector* to, float radius);
Shape* make_cylinder(addr memory, const Vector* from, const Vector* to, float width, float radius);
Shape* make_points(addr memory, addr points, int32_t count, int32_t stride, const zge::PhysicsArray<Vector>* planes, float radius);
Shape* make_shifted(addr memory, Shape* inner, const Vector* by);
Shape* make_placed(addr memory, Shape* inner, const Matrix* place);
Shape* make_transform(addr memory, Shape* inner, const Matrix* place);
Shape* make_list(addr memory, const guest::Ptr<Shape>* children, int32_t count);
Shape* make_mesh(addr memory, float radius, uint32_t material_bits);
void add_part(Shape* mesh, const MeshPart*);
Shape* make_tree(addr memory, Shape* mesh, addr code);
Shape* make_trigger(addr memory, Shape* inner, addr callback);

// ---- what is asked of a shape -------------------------------------------------------------------------------------------------------------
struct Box { Vector low, high; };
void bounds(const Shape*, const Matrix* place, float tolerance, Box* to);  // bit for bit as the original's
void points_of(const Shape*, zge::PhysicsArray<Vector>* to);       // the corners of a PointsShape, w 0
zge::PhysicsArray<Vector>* planes_of(Shape*);
// Containers (List, Mesh): keys name the children. A mesh's key is the part in the upper material_bits bits, then the triangle; degenerate ones
// are skipped, as the original does.
constexpr uint32_t kNoKey = 0xffffffff;
int32_t child_count(const Shape*);
uint32_t first_key(const Shape*);
uint32_t next_key(const Shape*, uint32_t key);
Shape* child(const Shape*, uint32_t key, void* room);      // a triangle of a mesh is made in `room` (sizeof(TriangleShape) or more)
uint32_t solid_triangles(const Shape* mesh);               // that the tree over it finds: the first so many of its part
// The solid triangles that meet the box. The original's tree names these and some a little outside of it.
void keys_in(const Shape* tree, const Box*, zge::PhysicsArray<uint32_t>* to);

// The mass of a sphere, which the game asks for, is movement::mass_of_sphere.

// ---- Jolt ---------------------------------------------------------------------------------------------------------------------------------
physics::ShapeRef counterpart(const Shape*);               // what a ray sees of it; null: nothing. Kept by address for the dear ones
void forget_counterpart(const Shape*);                     // the shape ends
struct RayHit { float fraction; Vector normal; uint32_t part; };
std::optional<RayHit> cast_ray(const Shape*, const Vector& from, const Vector& to);     // in the shape's own space
// The original's functions of the slots that its mirrored classes keep and that they and the trees' callers reach directly. Under XMN_PHYSICS=own
// ours stand there.
struct OriginalSlot { addr original; const char* name; guest::Handler run; uint8_t arguments; };
std::span<const OriginalSlot> original_slots();
float margin(const Shape*);                                // a body keeps this far from the faces that a ray sees (convex points and meshes)
} // namespace xmn::bodies
