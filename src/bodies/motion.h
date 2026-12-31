#pragma once
// How a body moves, ours: the object that lies at the body's +50 (docs/physics.md, "Fields of Havok's objects"). Six kinds, each with a table of
// functions in Havok's order. All arithmetic is the original's, on the x87 unit where the original computes there.
#include "runtime/guest.h"
#include "zge/math.h"

namespace xmn::bodies {
using guest::addr;
using zge::Matrix, zge::Quaternion, zge::Vector;

// What virtual 2 answers. The game asks for it (0x46...: fixed = 7, led = 6).
enum class MotionKind : uint8_t { Sphere = 2, StableSphere = 3, Box = 4, StableBox = 5, Keyframed = 6, Fixed = 7 };
// What the game asks a body to be (0x6faa70). Dynamic: a falling body whose inertia decides between sphere and box.
constexpr uint32_t kDynamic = 1, kSphereInertia = 2, kStableSphereInertia = 3, kBoxInertia = 4, kStableBoxInertia = 5, kLed = 6, kUnmoving = 7;

struct MotionSweep {                                       // where a motion is, +10 to +bf of it
    Matrix now;                                            // three columns and the place
    Vector centre[2];                                      // of mass, at the start and the end of the step; w: the time, and steps per second
    Quaternion turn[2];
    Vector own_centre;                                     // the centre of mass within the body
    Vector delta_turn;                                     // turned in the last step
    float radius;                                          // of the body around its centre of mass
    float most_speed, most_spin;
    uint16_t quality, calm_counter;
};
static_assert(sizeof(MotionSweep) == 0xb0);

struct Motion {
    addr table;
    uint16_t bytes, users;
    uint32_t unknown_08, unknown_0c;                       // +0c is never written
    MotionSweep sweep;                                     // +10
    float mass_inverse, inertia_inverse;                   // +c0, +c4 (spheres: of every axis; boxes: -1)
    float damping, spin_damping;                           // +c8
    Vector speed, spin;                                    // +d0, +e0
    // +f0 and on: a box keeps the inverse inertia of its axes (w: the inverse mass), a fixed or led motion what it was when it fell.
    union {
        Vector box_inverse;
        struct { addr saved; uint32_t saved_quality, unused[2]; } held;
    };
};
static_assert(offsetof(Motion, sweep) == 0x10 && offsetof(Motion, mass_inverse) == 0xc0 && offsetof(Motion, speed) == 0xd0 && sizeof(Motion) == 0x100);

// Bytes of an object of this kind: spheres end before +f0.
constexpr uint32_t bytes_of(MotionKind k) { return k <= MotionKind::StableSphere ? 0xf0u : 0x100u; }
constexpr bool falls(MotionKind k) { return k <= MotionKind::StableBox; }
constexpr bool has_box_inertia(MotionKind k) { return k == MotionKind::Box || k == MotionKind::StableBox; }

struct MotionInfo {                                        // what a motion is made from (0x6fa630)
    const Vector* place;
    const Quaternion* turn;
    float mass;
    const Vector* inertia;                                 // three columns
    const Vector* centre;
    float most_speed, most_spin;
};
// The kind that a body of this motion type gets: Dynamic is a sphere when the diagonal of the inertia is nearly equal.
MotionKind kind_for(uint32_t type, const Vector* inertia);
// Into memory of `bytes_of(kind)`; table: that of the kind. make_motion sets everything that 0x6fa630 sets; a fixed one made by it gets no inertia.
void start_motion(Motion&, MotionKind, addr table, const Vector* place, const Quaternion* turn); // the constructors: place, turn, no speed
void set_up_motion(Motion&, MotionKind, const MotionInfo&);                                       // what follows them in 0x6fa630

// ---- virtual functions ----
void set_mass(Motion&, MotionKind, float mass);                     // 8
void set_mass_inverse(Motion&, MotionKind, float inverse);          // 9
void get_inertia_local(const Motion&, MotionKind, Matrix* to);      // 10, 11 for spheres
void set_inertia_local(Motion&, MotionKind, const Vector* columns); // 12
void set_inertia_inverse(Motion&, MotionKind, const Vector* columns); // 13
void get_inertia_inverse_world(const Motion&, MotionKind, Matrix* to); // 15: three columns
void set_centre_of_mass(Motion&, const Vector* own);                // 16
void set_position(Motion&, const Vector* place);                    // 17
void set_turn(Motion&, const Quaternion* turn);                     // 18
void set_position_and_turn(Motion&, const Vector* place, const Quaternion* turn); // 19
void set_transform(Motion&, const Matrix* transform);               // 20
void set_speed(Motion&, const Vector* speed);                       // 21
void set_spin(Motion&, const Vector* spin);                         // 22
void push(Motion&, MotionKind, const Vector* impulse);              // 23: nothing for fixed and led ones
void push_at(Motion&, MotionKind, const Vector* impulse, const Vector* where); // 24
void push_around(Motion&, MotionKind, const Vector* angular);       // 25
float mass_of(const Motion&);                                       // 0x6fbd70, not virtual: 0 for no inverse

void copy_sweep(Motion& to, const Motion& from);                    // 0x6fc350
void copy_state(Motion& from, Motion& to);                          // 29 (0x6fc3f0): sweep and speeds of `from` into `to`
void step_to(Motion&, float time);                                  // 0x70e210: the sweep ends here at this time
} // namespace xmn::bodies
