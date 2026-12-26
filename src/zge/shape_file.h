#pragma once
// The bodies of the physics as the level and model files describe them (chunks that begin with H). A set of bodies hangs on the geometry it
// belongs to; every graphic object with this geometry makes its own body from it.
#include "zge/physics_original.h"

namespace xmn::zge {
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
struct Geometry { uint32_t unknown_00, has_mesh; AnyPtr mesh; Ptr<BodySet> bodies; }; // shared by the objects that look the same

void add_description(BodySet*, const BodyDescription*);
void add_joint(BodySet*, const Joint*);
void empty(BodySet*);                                    // and gives its memory back
RigidBody* make_rigid_body(BodyDescription*, uint32_t mirrored);
// in_tree: for a mesh with its tree, which mirrors what it hands out. A mirrored mesh asks for one of its children this way: then the new
// shape is made in the given memory and only used for a moment. Without memory only meshes, lists and trees can be made in_tree.
Shape* mirrored_in_x(Shape*, uint32_t in_tree, addr memory);
} // namespace xmn::zge
