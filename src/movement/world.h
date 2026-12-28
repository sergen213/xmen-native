#pragma once
// Everything that the rules of movement ask of the physics. Today the original answers; this is the place where another engine is connected.
//
// Two orders are part of the answers. Contacts of one cast come sorted by their distance, and those at the same distance in the order in
// which the bodies appeared in the world. And triggers hear of a character only through the casts of its phantom.
#include "zge/physics_memory.h"
#include "zge/rotations.h"

namespace xmn::movement {
using guest::Ptr;
using port::addr;
using zge::Matrix, zge::Quaternion, zge::Vector, zge::x87;
using namespace zge::rotations;
using zge::free_block, zge::take_block;

template <class T> using Shared = zge::AlignedTemporary<T>;    // a local number that functions of the game get to see
template <class T> using Array = zge::PhysicsArray<T>;
template <class T> using Scratch = zge::WorkArray<T>;

// ---- layouts -----------------------------------------------------------------------------------------------------------------------------
struct Counted {                                   // an object that counts its users; without a size it is not counted
    uint32_t table;
    uint16_t bytes, users;
    void add_user() { if (bytes) ++users; }
    void remove_user() { if (bytes && --users == 0) port::virtual_call<void>(this, 0, 1u); }
};
struct Body;
struct Phantom;
struct Collidable {                                // what a contact names: a body or a phantom with its shape
    enum Kind : uint8_t { OfBody = 1, OfPhantom = 2 };
    uint8_t unknown_00[0x10];
    int32_t owner_offset;                          // from here
    uint8_t unknown_14[4];
    Kind kind;
    void* owner() const { return owner_offset ? guest::ptr(guest::to_guest(this) + owner_offset) : nullptr; }
    Body* body() const { return kind == OfBody ? static_cast<Body*>(owner()) : nullptr; }
    Phantom* phantom() const { return kind == OfPhantom ? static_cast<Phantom*>(owner()) : nullptr; }
};
static_assert(offsetof(Collidable, kind) == 0x18);
struct Contact {
    Vector place, normal;                          // normal.w: distance; of a cast: which part of the way
    Ptr<Collidable> own;
    uint32_t own_part;
    Ptr<Collidable> touched;                       // 28
    uint32_t part;
};
static_assert(sizeof(Contact) == 0x30);
struct Contacts {                                  // collects them; the table decides what it takes
    static constexpr uint32_t kOwnRoom = 8;
    uint32_t table;
    float farthest;                                // what is farther away is not reported any more
    uint8_t unknown_08[8];
    Array<Contact> found;                          // 10
    uint32_t unknown_1c;
    Contact own[kOwnRoom];
    void begin();                                  // takes everything
    void clear();
    void sort();                                   // the nearest first
};
static_assert(offsetof(Contacts, own) == 0x20);

// ---- questions and orders ------------------------------------------------------------------------------------------------------------------
namespace world {
struct Way { Vector to; float most_overlap, start_distance; }; // surfaces nearer than that are touched at the start
// A capsule on its way. Both lists are optional.
void cast(Phantom*, const Vector* from, const Way*, Contacts* on_way, Contacts* at_start);
void touch(Phantom*, float near, float keep, Contacts*); // what it touches where it stands: surfaces nearer than both distances together
const Vector& place(const Phantom*);
void set_place(Phantom*, const Vector*, float distance);
bool is_in_world(const Phantom*);

bool is_unmovable(const Body*);                    // it belongs to the level
bool is_fixed(const Body*), is_keyframed(const Body*); // kinds of its motion
const Vector &centre(const Body*), &centre_before(const Body*);
x87 steps_per_second(const Body*);
const Vector& turned_in_step(const Body*);         // axis * angle
void speed_at(const Body*, const Vector* place, Vector* to);
float inverse_mass(const Body*);
void read_inverse_inertia(const Body*, Matrix* to);
void wake(Body*);
void push(Body*, const Vector* impulse, const Vector* place);

// Who hears when a body or a phantom is taken away. The listener is a place with a table of functions.
void listen(Body*, void* listener), ignore(Body*, void* listener);
void listen(Phantom*, void* listener), ignore(Phantom*, void* listener);
// The capsule that a phantom belongs to.
void* walker_of(const Collidable*);                // nullptr: none. Looks also at bodies
void set_walker(Phantom*, void*), forget_walker(Phantom*);
Counted* counted(Phantom*);
}
} // namespace xmn::movement
