#pragma once
// Rotations and turns with a place, as the physics, the rules of movement and the ragdolls need them. The order of every sum is part of the rules: it
// decides about the last digits, and with them about the course of a mission.
#include "zge/math.h"

namespace xmn::zge::rotations {

void put(Vector* to, const Vector& v);             // three numbers
x87 dot_zyx(const Vector& a, const Vector& b);     // (z + y) + x
Vector cross(const Vector& a, const Vector& b);    // each number rounded
bool nearly(const Vector& a, const Vector& b, float most); // the first three numbers; also when one of them is none

// ---- quaternions -----------------------------------------------------------------------------------------------------------------------
void normalize(Quaternion*);
void multiply(Quaternion* to, const Quaternion* a, const Quaternion* b); // b, then a
void difference(Quaternion* to, const Quaternion* a, const Quaternion* b); // a after the opposite of b
void axis_of(const Quaternion*, Vector* to);       // unit vector, always for the shorter way
void turn_around(Quaternion* to, const Vector* axis, float angle);
void turn_between(Quaternion* to, const Quaternion* from, const Quaternion* other, float part);
void turn_of(Quaternion* to, const Matrix*);
void set_turn(Matrix* to, const Quaternion*);
bool* is_finite(const Quaternion*, bool* result);
bool* is_turn(const Quaternion*, bool* result);
struct Turned { x87 x; float y, z, w; };
Turned turned(const Quaternion&, const Vector&);
x87 quick_arc_tangent(float y, float x);

// ---- matrices: rows are the axes, row 3 the place ----------------------------------------------------------------------------------------
void rotate(Vector* to, const Matrix*, const Vector*);
void rotate_back(Vector* to, const Matrix*, const Vector*);
void place(Vector* to, const Matrix*, const Vector*);
void place_back(Vector* to, const Matrix*, const Vector*);
void multiply(Matrix* to, const Matrix* a, const Matrix* b); // b within a
void multiply_back(Matrix* to, const Matrix* a, const Matrix* b); // b as a sees it
void multiply_axes(Matrix* to, const Matrix* a, const Matrix* b); // of three rows
void invert(Matrix* to, const Matrix*);            // of a turn with a place
uint32_t invert_axes(Matrix*, float nothing);      // of any three rows; 1: they have no inverse
void transpose(Matrix*);                           // three rows
void set_transposed(Matrix* to, const Matrix*);
void set_scaled(Matrix* to, float, const Matrix*); // three rows
void add_axes(Matrix* to, const Matrix*);
bool* same_axes(const Matrix* a, bool* result, const Matrix* b, float most);
bool* same(const Matrix* a, bool* result, const Matrix* b, float most);
void copy_to(const Matrix* from, Matrix* to);      // the last column becomes 0, 0, 0, 1
void copy_from(Matrix* to, const Matrix* from);

// ---- place, turn and scale of a bone -----------------------------------------------------------------------------------------------------
struct BonePlace {
    Vector place;
    Quaternion turn;
    Vector scale;
    void multiply(const BonePlace* a, const BonePlace* b); // b within a; the scale of a does not reach the place
    void multiply_back(const BonePlace* a, const BonePlace* b);
    void invert(const BonePlace*);
    void set(const Matrix*);                       // of a turn with a place
    void get(Matrix* to) const;                    // without scale
    bool* split(bool* result, const Matrix*);      // any matrix; false: the rest is more than a scale of the three axes
    void split_any(const Matrix*);
    bool* same(bool* result, const BonePlace*, float most) const;
};
static_assert(sizeof(BonePlace) == 0x30);
void place(Vector* to, const BonePlace*, const Vector*);
struct SplitMatrix { BonePlace place; bool fits; };
void split(const Matrix*, SplitMatrix* to);

// A body on its way through one step.
struct Sweep {
    Matrix now;
    Vector centre[2];                              // 40: at the start and at the end; of the first the fourth number is the time,
    Quaternion turn[2];                            // 60    of the second how many of these steps a second has
    Vector own_centre;                             // 80: within the body
};
static_assert(sizeof(Sweep) == 0x90);
void set_time(float time, float per_second, Sweep*);
void move_centre(const Vector* own_centre, Sweep*);
} // namespace xmn::zge::rotations
namespace xmn::zge { using rotations::BonePlace; }
