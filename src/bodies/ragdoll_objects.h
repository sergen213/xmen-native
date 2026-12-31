#pragma once
// Ragdolls of the physics, ours: the record that the game holds (hkaRagdollInstance), how it comes into a world and leaves it, the move of a body's
// frame to its joint, and the end of the skeleton of the bodies.
#include "bodies/shape.h"
#include "bodies/world.h"
#include "zge/poses.h"
#include "zge/rotations.h"

namespace xmn::bodies {
struct RagdollInstance {
    addr table;
    uint16_t bytes, users;
    Array bodies, joints;                                  // +08, +14: joint n is that of body n + 1
    addr skeleton;                                         // +20
};
static_assert(sizeof(RagdollInstance) == 0x24 && offsetof(RagdollInstance, joints) == 0x14 && offsetof(RagdollInstance, skeleton) == 0x20);

// 0x7189a0: into memory whose size is set at +4, or 0. The arrays are copied; every body and joint gets a user.
RagdollInstance* make_ragdoll(addr memory, const Array& bodies, const Array& joints, addr skeleton);
void add_user(RagdollInstance*);
void remove_user(RagdollInstance*);                        // the last one ends it
void destroy(RagdollInstance*, bool release);              // 0x718b10: lets go of the bodies and joints

// 0x718890: all bodies, then the joints. refilter: then each body of the skeleton is filtered again. 1: the first body is in a world already.
uint32_t put_ragdoll(RagdollInstance*, World&, bool refilter);
// 0x718920: the joints, then the bodies, out of the world of the first body. 1: it is in none.
uint32_t take_ragdoll(RagdollInstance*);

// What `inner`, turned and shifted by `place`, is as a shape (the game's 0x775520 and 0x775260): one shape where one kind can say both, else a
// transform shape around it; `inner` itself when the place is none. The caller holds a user of it. take: memory for a shape, its size set.
Shape* placed_shape(const Matrix& place, Shape* inner, addr (*take)(uint32_t bytes));

// The frame of a body moves to `pivot` within it (the original's 0x717b40): its shape becomes one shifted the other way, so that nothing moves in
// the world. No listener is told. False: the pivot is none, and nothing is done.
bool move_frame(Body*, const zge::rotations::BonePlace& pivot, addr (*take)(uint32_t bytes) = &allocate);

void delete_skeleton(zge::Skeleton*);                      // 0x717ac0: the skeleton made for the bodies, with its bones and their names
} // namespace xmn::bodies
