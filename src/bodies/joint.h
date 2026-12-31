#pragma once
// Joints of the physics, ours: what holds two bodies at one point. The record that the game holds (hkConstraintInstance) and its data, by kind: the
// joint of a ragdoll, a hinge with limits and one without (docs/physics.md, "Joints"). What a joint does in a world is in world.h.
#include "bodies/body.h"
#include "physics/physics.h"

namespace xmn::bodies {
// What slot 3 of a data's table answers.
enum class JointKind : uint32_t { Hinge = 1, LimitedHinge = 2, Ragdoll = 7 };

struct JointData {
    addr table;
    uint16_t bytes, users;                                 // bytes 0: nobody counts the users
    uint32_t unused_08;
};
// Places are seen from the body of their end, axes are unit vectors. a: the child's end, b: the parent's.
struct RagdollEnd { Vector at, side, axis; };              // side: what the original calls the plane axis; axis: the twist axis
struct RagdollJointData : JointData {
    uint8_t angles, unused_0d[3];                          // 1: the limits are angles, else their sines and cosines (old files)
    RagdollEnd a, b;                                       // +10, +40
    float cone;                                            // +70: most angle between the two axes
    float tilt_from, tilt_to;                              // of the axis of a towards the side of b
    float turn_from, turn_to;                              // round the axis
    float friction;                                        // torque
    uint32_t unused_88[2];
};
static_assert(sizeof(RagdollJointData) == 0x90);
struct LimitedHingeData : JointData {
    float lowest, highest, friction;                       // +0c: the angle of a against b
    uint32_t unused_18[2];
    Vector at_a, axis_a, third_a, side_a;                  // +20; third: axis x side
    Vector at_b, axis_b, side_b;                           // +60
};
static_assert(sizeof(LimitedHingeData) == 0x90);
struct HingeData : JointData {
    uint32_t unused_0c;
    Vector at_a, side_a, third_a;                          // +10; side and third are at right angles to the axis of a, which is side x third
    Vector at_b, axis_b;                                   // +40
};
static_assert(sizeof(HingeData) == 0x60);

struct Joint {                                             // hkConstraintInstance
    addr table;
    uint16_t bytes, users;
    addr owner;                                            // +08: not 0 while in a world (the original: its island; ours: the world)
    addr data, body_a, body_b;                             // +0c; a: the child in a ragdoll
    uint8_t priority, unknown_19, unused_1a[2];
    uint32_t unknown_1c[3];                                // the step's
};
static_assert(sizeof(Joint) == 0x28 && offsetof(Joint, data) == 0x0c && offsetof(Joint, priority) == 0x18);

// The constructors write into memory whose size is set at +4, or 0; words that the original leaves alone stay.
RagdollJointData* start_ragdoll_data(addr memory);         // 0x6cde30
LimitedHingeData* start_limited_hinge(addr memory);        // 0x6fc990
HingeData* start_hinge(addr memory);                       // 0x6fe270
void place_hinge(HingeData*, const Vector* at_a, const Vector* at_b, const Vector* axis_a, const Vector* axis_b); // 0x6fe2c0
Joint* make_joint(addr memory, Body* a, Body* b, JointData*, uint8_t priority); // 0x6fd370
JointKind kind_of_data(const JointData&);                  // of one of our tables

void add_user(JointData*);
void remove_user(JointData*);                              // the last one ends it
void destroy(JointData*, bool release);                    // 0x6fce60; release: of its memory too
void add_user(Joint*);
void remove_user(Joint*);
void destroy(Joint*, bool release);                        // 0x6fd2d0: lets go of the bodies and the data

// The joint as physics::World::join takes it, the bodies left open: first is the end of b, second that of a. No answer: data of no kind of ours.
std::optional<physics::Joint> jolt_joint(const JointData&);
} // namespace xmn::bodies
