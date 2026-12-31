#pragma once
// A ragdoll that is pulled into a pose: each step, every body gets the velocity and the spin that would bring it there, blended with what it
// has and limited (hkaRagdollRigidBodyController).
#include "havok/ragdoll.h"

namespace xmn::havok {
struct PullSettings {
    float hierarchy_gain;                                  // how much of the target comes from where the parent body is
    float damping, acceleration_gain, velocity_gain, position_gain, most_speed, most_spin;
    float snap_gain, snap_most_speed, snap_most_spin, snap_most_distance, snap_most_angle; // 0 gain: no snapping
};
struct PulledBefore { Vector place; Quaternion turn; Vector speed, spin; }; // of the step before: the target, and how it moved
struct PullBodies { int32_t count; addr bodies, parents; }; // parents: int16, -1: none
struct Pull {
    PullSettings settings;
    PullBodies list;                                       // +30
    Array history;                                         // +3c: PulledBefore of each
};
static_assert(sizeof(Pull) == 0x48 && offsetof(Pull, list) == 0x30 && sizeof(PulledBefore) == 0x40);
struct PoseTarget { BonePlace goal, model; };              // where the body shall go, and where the pose has its bone
struct PullStep { BonePlace root; addr pose, history; };
static_assert(offsetof(PullStep, pose) == 0x30);

Pull* start_pull(Pull*, const zge::original::RagdollBodies*); // the constructor, with the usual settings
void set_pulled_bodies(Pull*, int32_t count, addr bodies, addr parents);
void end_pull(Pull*);                                      // the destructor
void restart_pull(Pull*);                                  // what the bodies do now counts as what was asked of them before
void remember_bodies(const PullBodies*, PulledBefore* to);
// One step of `seconds`; `stress` (or null) gets how far beyond the limits of snapping each body was asked to go.
void pull_to_pose(Pull*, float seconds, const BonePlace* pose, const BonePlace* root, float* stress);
void pull_bodies(float seconds, const PullStep*, const PullBodies*, const PullSettings*, float* stress);
void pose_targets(const BonePlace* pose, int32_t count, const int16_t* parents, float blend, const addr* bodies, const BonePlace* root,
                  PoseTarget* out);
// The turn that leads from `current` to `target`, as twice the parts of a quaternion, the shorter way.
void turn_needed(const Quaternion* current, const Quaternion* target, Quaternion* out);
// Shortens `v` when it is longer than `most`: to `most` itself, or, beyond `distance`, by their squares. Returns |v|^2 / most^2.
zge::x87 limit_snap(Vector* v, float most, float distance);
} // namespace xmn::havok
