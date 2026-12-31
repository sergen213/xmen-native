#pragma once
// Ragdolls as far as they are arithmetic: the frames of their joints, the order and the skeleton of their bodies, and their pose taken from the
// bodies and given to them. How two skeletons are connected and poses mapped is zge (zge/poses.h).
#include "havok/objects.h"
#include "zge/physics_original.h"
#include "zge/poses.h"

namespace xmn::havok {
using zge::Vector, zge::Quaternion, zge::Matrix, zge::rotations::BonePlace;

struct MotionState {                                       // hkMotion, the fields that ragdolls read
    addr table;
    uint8_t unknown_04[0xc];
    Matrix transform;                                      // +10: three axes, then the place
    uint32_t unknown_50[4];
    Vector centre;                                         // +60: of mass, in the world
    uint32_t unknown_70[4];
    Quaternion turn;                                       // +80
    Vector centre_in_body;                                 // +90
    uint32_t unknown_a0[12];
    Vector velocity, spin;                                 // +d0, +e0
};
static_assert(offsetof(MotionState, centre) == 0x60 && offsetof(MotionState, turn) == 0x80 && offsetof(MotionState, velocity) == 0xd0);
struct BodyFields {                                        // hkRigidBody, the same
    uint8_t unknown_00[0x10];
    addr name, shape;                                      // +10, +14
    uint8_t unknown_18[0x38];
    addr motion;                                           // +50
};
static_assert(offsetof(BodyFields, motion) == 0x50);
struct JointFields { uint8_t unknown_00[0xc]; addr data, child, parent; }; // hkConstraintInstance

// A comparison (src/bodies/ragdoll_compare.cpp) is told around each move of a body's frame; done: after it.
// Who moves a body's frame instead: our physics, whose shapes and bodies are its own (bodies/own.cpp).
void use_frame_mover(void (*move)(addr body, const BonePlace& pivot));
void watch_frames(void (*watch)(addr body, const BonePlace& pivot, bool done));

// The data of a joint. Places and axes are four floats; axes are made unit vectors by the length of their first three.
void set_joint_friction(addr data, uint32_t torque);
void place_ragdoll_joint(addr data, const Vector* at, const Vector* parent_at, const Vector* plane, const Vector* parent_plane, const Vector* twist,
                         const Vector* parent_twist);
void place_hinge(addr data, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis, const Vector* side,
                 const Vector* parent_side);
addr finish_ragdoll_joint_data(addr data, uint32_t convert); // the loader's constructor; convert: old files have angles for their sines
float sine_limit(float sine);                              // the angle of a sine; beyond 1 a right angle of its sign

// The bodies of a ragdoll, so that a parent comes before its children and joint n is that of body n + 1. 1: they are not one tree.
int sort_tree(Array* bodies, Array* joints);
int centre_joints_on_pivots(Array* joints);                // each child body's frame moves so that its joint is at its origin
int set_joint_places(Array* joints);                       // the joints' own places, from where the bodies are
int sort_ragdoll(Array* bodies, Array* joints);            // the three in turn; 1: failed
addr copy_text(const char* text);                          // in Havok's memory
zge::Skeleton* skeleton_of_bodies(Array* bodies, Array* joints);

// hkaRagdollInstance
void get_pose(const zge::original::RagdollBodies*, BonePlace* pose, const BonePlace* root); // of each body within `root`
void set_pose(const zge::original::RagdollBodies*, const BonePlace* pose, const BonePlace* root); // the bodies stand there, at rest
} // namespace xmn::havok
