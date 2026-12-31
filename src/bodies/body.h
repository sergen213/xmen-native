#pragma once
// Bodies of the physics, ours: the object that the game holds, with its fields at the places of the original's (docs/physics.md, "Fields of
// Havok's objects"), its motion, its properties and its listeners. What a body does in a world is in world.h.
#include "bodies/listeners.h"
#include "bodies/motion.h"

namespace xmn::bodies {
struct Shape;                                              // shape.h

struct BodyInfo {                                          // what a body is made from (hkRigidBodyCinfo)
    uint32_t filter;
    addr shape;
    uint8_t material, unused_09;
    uint16_t unknown_0a;
    uint32_t unknown_0c;
    Vector place;
    Quaternion turn;
    Vector speed, spin;
    Vector inertia[3];
    Vector centre;                                         // of mass
    float mass, damping, spin_damping, friction, bounce, most_speed, most_spin;
    float penetration;                                     // how deep other things may be; 0 or less: from the size of the shape
    uint8_t motion, deactivator, quality, quality_type, unknown_b4, unused_b5[11];
};
static_assert(sizeof(BodyInfo) == 0xc0 && offsetof(BodyInfo, mass) == 0x90 && offsetof(BodyInfo, motion) == 0xb0);
void start_body_info(BodyInfo*);                           // the defaults (0x6fbc30); what it leaves out stays

struct Property { uint32_t key, unused, value[2]; };       // unused: never set by the original

struct Body {                                              // hkRigidBody
    addr table;
    uint16_t bytes, users;                                 // bytes 0: nobody counts the users
    addr world;                                            // 0: not in one
    uint32_t unknown_0c;                                   // set once by the game
    addr name;                                             // +10, set by the game
    // +14, the part that the broad phase and shapes work with:
    addr shape;
    uint32_t key;
    addr transform;                                        // of the motion
    addr parent;
    int32_t to_owner;
    uint32_t handle_place;                                 // in the broad phase
    uint8_t handle_kind;
    int8_t to_collidable;
    uint16_t quality;
    uint32_t filter;                                       // +30
    float penetration;
    Array agents;                                          // +38, the step's
    Array properties;                                      // +44
    addr motion;                                           // +50
    addr island;                                           // +54, the step's
    uint8_t material, unused_59[3];
    float friction, bounce;                                // +5c
    addr deactivator;                                      // +64, the step's
    Array constraints, constraints_of_others, unknown_80;  // +68, +74, +80
    uint16_t storage, unknown_8e;                          // +8c
    uint8_t unknown_90, fixed, moved, unused_93;           // +92: fixed or led
    Array collision_listeners, activation_listeners, entity_listeners, unknown_b8; // +94, +a0, +ac, +b8
};
static_assert(sizeof(Body) == 0xc4 && offsetof(Body, shape) == 0x14 && offsetof(Body, filter) == 0x30 && offsetof(Body, properties) == 0x44 &&
              offsetof(Body, motion) == 0x50 && offsetof(Body, storage) == 0x8c && offsetof(Body, entity_listeners) == 0xac);

// The virtual functions of the listeners that are told here: of bodies (entity listeners).
constexpr uint32_t kAdded = 1, kRemoved = 2, kShapeSet = 3, kDeleted = 4;

void use_tell(Tell);                                       // else the listener's virtual function is called
Tell teller();
// Shapes and phantoms of the original beside ours: their users are not counted, and nothing of them is written.
void use_foreign_objects(bool);
bool foreign_objects();

// ---- motions ------------------------------------------------------------------------------------------------------------------------------
addr motion_table(MotionKind);                             // ours, made at the first call
MotionKind kind_of_motion(addr table);                     // of one of our tables
inline Motion& motion_of(const Body& b) { return *guest::ptr<Motion>(b.motion); }
inline MotionKind motion_kind(const Body& b) { return kind_of_motion(motion_of(b).table); }
using MotionChanged = void (*)(addr motion);               // the game changed the speeds through a virtual function
void on_motion_changed(MotionChanged);

// ---- making, users ------------------------------------------------------------------------------------------------------------------------
Body* make_body(addr memory, const BodyInfo*);             // memory with `bytes` set, else 0
void destroy(Body*, bool release);                         // virtual 0: tells that it goes, lets go of motion and shape
void add_user(Body*);
void remove_user(Body*);                                   // the last one ends it
addr body_table();

// The body gets another shape (0x6faae0): its users, its radius and, when it had one before, its penetration follow. The world is told by World.
void set_shape(Body*, addr shape);
void set_centre(Body*, const Vector* own);                // the centre of mass, and the radius around it (0x6fac20)

// ---- properties and listeners -------------------------------------------------------------------------------------------------------------
void set_property(Body*, uint32_t key, uint32_t low, uint32_t high); // a key that is there keeps its value
void take_property(Body*, uint32_t (&value)[2], uint32_t key);       // 0 and 0 when it is not there
const Property* property_of(const Body*, uint32_t key);

// ---- place and motion ---------------------------------------------------------------------------------------------------------------------
// The motion changes at once; the world is told by World::moved.
inline void set_transform_of(Body* b, const Matrix* to) { set_transform(motion_of(*b), to); }
inline void set_place_of(Body* b, const Vector* to) { set_position(motion_of(*b), to); }
// The motion of a body becomes of this type (0x6ff050). falls, fell: whether the new and the old type fall. time: of the world, when it is in one.
void change_motion(Body*, uint32_t type, bool falls, bool fell, const float* time);
} // namespace xmn::bodies
