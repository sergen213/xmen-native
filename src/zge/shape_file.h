#pragma once
// The bodies of the physics as the level and model files describe them (chunks that begin with H). A set of bodies hangs on the geometry it
// belongs to; every graphic object with this geometry makes its own body from it.
#include "zge/geometry.h"
#include "zge/physics_original.h"

namespace xmn::zge {
void set_cone(void* joint, float lowest, float highest);
int start_shape_readers();                               // the readers of the chunks of bodies and shapes; always 1
struct ChunkReader;
struct BodyDescription {
    Vector place;                                        // within the object
    Quaternion turn;
    uint32_t bone;                                       // the bone it moves with
    uint32_t awake;                                      // 0: sleeps until something touches it
    uint8_t layer, unknown_29[3];                        // which others it touches
    float mass, damping, friction, bounce;               // damping: of the speed and the spin
    uint32_t motion;                                     // see Motion
    Vector centre;
    Vector inertia[3];
    Ptr<Shape> shape;
    Ptr<Shape> mirrored;                                 // for objects that stand mirrored in x; made when the first one needs it
    uint32_t unknown_88[2];

    Matrix* place_matrix(Matrix* to) const;              // without the fourth column
    int body_info(BodyInfo* to, uint32_t mirrored);      // 0 without a shape
};
static_assert(sizeof(BodyDescription) == 0x90);
struct Joint { uint32_t bone, parent_bone; AnyPtr limits; };
struct BodySet {
    uint32_t name;
    PhysicsArray<BodyDescription> bodies;
    PhysicsArray<Joint> joints;
    uint32_t users;
};
static_assert(sizeof(BodySet) == 0x20);
BodySet* bodies_of(const Detail*);                       // shared by the objects that look the same

void add_description(BodySet*, const BodyDescription*);
void add_joint(BodySet*, const Joint*);
void empty(BodySet*);                                    // and gives its memory back
RigidBody* make_rigid_body(BodyDescription*, uint32_t mirrored);
// in_tree: for a mesh with its tree, which mirrors what it hands out. A mirrored mesh asks for one of its children this way: then the new
// shape is made in the given memory and only used for a moment. Without memory only meshes, lists and trees can be made in_tree.
Shape* mirrored_in_x(Shape*, uint32_t in_tree, addr memory);
// What mirrored_in_x does for each kind of shape.
Shape* mirrored_points(Shape*, uint32_t in_tree, addr memory);
Shape* mirrored_shifted(const Shape*, uint32_t in_tree, addr memory);
Shape* mirrored_placed(const Shape*, uint32_t in_tree, addr memory);
Shape* mirrored_list(Shape*, uint32_t in_tree);
Shape* mirrored_mesh(const Shape*);                      // only within a tree: the original fails outside one
Shape* mirrored_tree(const Shape*);
Shape* mirrored_triangle(const Shape*, addr memory, uint32_t in_tree); // only within a tree, else 0
Shape* mirrored_capsule(const Shape*, uint32_t in_tree, addr memory);
Shape* mirrored_cylinder(Shape*, addr memory, uint32_t in_tree);
// ---- the classes of the mirrored shapes (mirrored_shapes.cpp). A ray and a box are mirrored on their way to the shape as it was ----
struct PhysicsRay { Vector from, to; uint32_t filter, shape_filter; uint32_t unused[2]; }; // hkShapeRayCastInput
struct PhysicsBox { Vector low, high; };
void box_of_children(const Shape*, const Matrix* place, float tolerance, PhysicsBox* to);
void box_of_mesh(Shape*, const Matrix* place, float tolerance, PhysicsBox* to);
Shape* mirrored_child_of_list(Shape*, uint32_t key, void* room);
Shape* mirrored_child_of_mesh(Shape*, uint32_t key, void* room); // a triangle with its corners mirrored, built in `room`
Shape* destroy_list_shape(Shape*, uint32_t free);
Shape* destroy_mesh_shape(Shape*, uint32_t free);
void destruct_mesh_shape(Shape*);
Shape* destroy_tree_shape(Shape*, uint32_t free);
void query_mirrored_box(Shape* tree, const PhysicsBox*, void* collector);
void cast_mirrored_tree_ray(Shape* tree, const PhysicsRay*, const void* body, void* collector);
void* cast_mirrored_triangle_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_box_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_shifted_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_placed_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_sphere_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_capsule_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_cylinder_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_points_ray(Shape*, void* hit, const PhysicsRay*, void* output);
void* cast_mirrored_nearest_tree_ray(Shape*, void* hit, const PhysicsRay*, void* output);
// Ends of classes that hold another shape or points.
void destruct_hull_shape(Shape*);
Shape* destroy_hull_shape(Shape*, uint32_t free);
Shape* destroy_shifted_shape(Shape*, uint32_t free);
Shape* destroy_placed_shape(Shape*, uint32_t free);
int32_t answer_minus_one();                              // virtual functions that many classes share
// Functions that classes without much in common share.
void ignore_two(void* self, uint32_t, uint32_t);
void ignore_four(void* self, uint32_t, uint32_t, uint32_t, uint32_t);
uint8_t answer_yes(void* self);
} // namespace xmn::zge
