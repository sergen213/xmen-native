#pragma once
// Everything that the rules of movement ask of the physics. Today the original answers; this is the place where another engine is connected.
//
// Two orders are part of the answers. Contacts of one cast come sorted by their distance, and those at the same distance in the order in
// which the bodies appeared in the world. And triggers hear of a character only through the casts of its phantom.
#include "port/port.h"
#include "zge/math.h"

namespace xmn::movement {
using guest::Ptr;
using port::addr;
using zge::Matrix, zge::Quaternion, zge::Vector, zge::x87;

// A local number that functions of the game get to see: on their stack, at a place that they can load at once.
template <class T> class Shared {
    struct Room { uint8_t bytes[sizeof(T) + 16]; };
    port::Temporary<Room> room_;
    T* at_ = guest::ptr<T>((guest::to_guest(&*room_) + 15) & ~15u);
public:
    T* operator->() const { return at_; }
    T& operator*() const { return *at_; }
    T* get() const { return at_; }
};

// ---- layouts -----------------------------------------------------------------------------------------------------------------------------
template <class T> struct Array {                  // memory of the physics; or lent, then the highest bit of the room is set
    static constexpr uint32_t kBorrowed = 0x80000000;
    Ptr<T> data;
    int32_t count;
    uint32_t room;
    int32_t most() const { return int32_t(room & 0x3fffffff); }
    T* begin() const { return data.get(); }
    T* end() const { return data.get() + count; }
    T& operator[](int32_t i) const { return data.get()[i]; }
    void add(const T&);
    void reserve(int32_t);                         // for so many in all
    void remove(int32_t i) { data.get()[i] = data.get()[--count]; } // the last one takes the place
    void free();
};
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
const Vector &centre(const Body*), &centre_before(const Body*), &own_centre(const Body*);
const Quaternion& turn(const Body*);
x87 steps_per_second(const Body*);
const Vector& turned_in_step(const Body*);         // axis * angle
void speed_at(const Body*, const Vector* place, Vector* to);
float inverse_mass(const Body*);
void read_inverse_inertia(const Body*, Matrix* to);
void wake(Body*);
void set_linear_speed(Body*, const Vector*), set_angular_speed(Body*, const Vector*);
void push(Body*, const Vector* impulse, const Vector* place);

// Who hears when a body or a phantom is taken away. The listener is a place with a table of functions.
void listen(Body*, void* listener), ignore(Body*, void* listener);
void listen(Phantom*, void* listener), ignore(Phantom*, void* listener);
// The capsule that a phantom belongs to.
void* walker_of(const Collidable*);                // nullptr: none. Looks also at bodies
void set_walker(Phantom*, void*), forget_walker(Phantom*);
Counted* counted(Phantom*);
}

// ---- memory: containers.cpp --------------------------------------------------------------------------------------------------------------------------------
void* take_block(uint32_t bytes, uint32_t kind);
void free_block(void*, uint32_t bytes, uint32_t kind);
// Room for one function call, from a pile: give back in the opposite order.
void* take_scratch(uint32_t bytes);
void return_scratch(void*);
void grow_array(void* array, uint32_t bytes), reserve_array(void* array, int32_t most, uint32_t bytes);
template <class T> void Array<T>::add(const T& v) {
    if (count == most()) grow_array(this, sizeof(T));
    data.get()[count++] = v;
}
template <class T> void Array<T>::reserve(int32_t n) {
    if (most() < n) reserve_array(this, n < 2 * most() ? 2 * most() : n, sizeof(T));
}
template <class T> void Array<T>::free() {
    constexpr uint32_t kArrays = 0x14;
    if (int32_t(room) >= 0) free_block(data.get(), uint32_t(most()) * sizeof(T), kArrays);
}
// An array for one function call. It may grow, then it moves into other memory.
template <class T> class Scratch {
    Shared<Array<T>> all_;
    void* start_;
public:
    Scratch(int32_t count, int32_t most) : start_(take_scratch((uint32_t(most) * sizeof(T) + 16) & ~15u)) { *all_ = {{guest::to_guest(start_)}, count, uint32_t(most) | Array<T>::kBorrowed}; }
    ~Scratch() {
        return_scratch(start_);
        all_->free();
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    Array<T>* operator->() const { return all_.get(); }
    Array<T>* get() const { return all_.get(); }
    T& operator[](int32_t i) const { return (*all_)[i]; }
};
} // namespace xmn::movement
