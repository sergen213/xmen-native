#pragma once
// Numbers, vectors and small helpers of the game code. What belongs to the engine moves to src/zge once it has it.
#include "port/port.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/random.h"
#include <bit>

namespace xmn::world {
using guest::addr;
using port::Ptr;

using zge::absolute, zge::x87;

template <class T> Ptr<T> to_ptr(T* p) { return {guest::to_guest(p)}; }

struct Vec {
    float x = 0, y = 0, z = 0, w = 0;                      // w is mostly unused; see copy_place
    float& operator[](uint32_t i) { return (&x)[i]; }
};
static_assert(sizeof(Vec) == 16);
struct Matrix { Vec right, up, forward, position; };
static_assert(sizeof(Matrix) == 64);

inline x87 root(x87 v) { return zge::square_root(v); }
inline bool near_zero(x87 v) { return absolute(v) < 1e-5f; }

// Close to the length of a vector with these two parts.
inline x87 about_length(float a, float b) {
    const x87 x = absolute(a), y = absolute(b);
    constexpr float kMore = 0.94805944f, kLess = 0.392699093f;
    return x > y ? x * kMore + y * kLess : x * kLess + y * kMore;
}

// The order of the two additions decides about the last bit.
inline x87 squared_xyz(x87 x, x87 y, x87 z) { return x * x + y * y + z * z; }
inline x87 squared_zyx(x87 x, x87 y, x87 z) { return z * z + y * y + x * x; }

// Angles as the game stores them: a full turn has 65536 steps.
constexpr float kStepsPerRadian = 10430.3779f, kRadiansPerStep = 9.58738019e-05f, kStepsPerDegree = 182.044449f, kDegreesPerStep = 0.00549316406f;
inline int16_t angle_steps(x87 steps) { return int16_t(int32_t(float(steps))); }

// Copies x, y and z of a place that a function kept in a local variable: the original copies whatever stands behind it as well.
inline void copy_place(Vec& to, const Vec& from) {
    to = {from.x, from.y, from.z, 0};
    port::garbage(&to.w, 4);
}

// A variable on the guest's stack, for original functions that take its address. At a multiple of 16, as vector instructions want it.
template <class T> class Local {
    struct Room { uint32_t words[(sizeof(T) + 12) / 4]; };
    port::Temporary<Room> room_;
    T* at_ = ::new (guest::ptr((guest::to_guest(&*room_) + 15) & ~15u)) T{};
public:
    T& operator*() const { return *at_; }
    T* operator->() const { return at_; }
};

// Objects of one class come from its pool; free ones are linked through their first word.
using Pool = zge::ClassPool;
inline void* take(Pool& pool) { return pool.take(); }
inline void give(Pool& pool, void* object) {
    static_cast<zge::AnyPtr*>(object)->value = pool.unused.value;
    pool.unused = {guest::to_guest(object)};
}

// The game's random numbers: particles, artificial intelligence and presentation share them, so their order is behaviour.
using zge::next_random;
inline x87 random_part() { return x87(int32_t(next_random() & 0x7fffffff)) * 0x1p-31f; } // [0, 1)
inline x87 random_between(float least, float most) {
    const x87 low = least, high = most, part = random_part();
    return part * (high - low) + low;
}

// List of the engine that remembers where a walk over it is.
template <class T> struct List {
    Ptr<Ptr<T>> items;
    int32_t current;                                       // -1: none
    uint16_t count, room;
    uint32_t unknown_0c;

    zge::PointerArray* array() { return reinterpret_cast<zge::PointerArray*>(this); }
    void append(T* item) { zge::append(array(), item); }
    void remove(T* item) { zge::remove(array(), item); }
    T* first() {
        if (!count) { current = -1; return nullptr; }
        current = 0;
        return items.get()[0].get();
    }
    T* next() {
        if (current >= 0 && ++current < count) return items.get()[current].get();
        current = -1;
        return nullptr;
    }
    T* last() {
        current = int32_t(count) - 1;
        return current < 0 ? nullptr : items.get()[current].get();
    }
    T* at(int32_t i) const { return i < count ? items.get()[i].get() : nullptr; }
};
} // namespace xmn::world
