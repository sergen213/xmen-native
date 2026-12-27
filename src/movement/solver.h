#pragma once
// Where does a point go that wants to move and may not go through some planes? The planes can move, and rub.
#include "movement/world.h"

namespace xmn::movement {
struct Surface {                                   // a plane that stops him
    Vector plane;                                  // normal; w: distance
    Vector speed;                                  // 10
    float friction, extra_up, extra_down;          // 20: at rest; added when he would slide up or down
    float loss;                                    // 2c: 1: he only slides, 0: he keeps his whole speed
    uint32_t priority;                             // 30: the highest one is obeyed exactly
    uint8_t unknown_34[0xc];
};
static_assert(sizeof(Surface) == 0x40);
struct SurfaceTouch {
    uint8_t is_touched, unknown_01, unknown_02[2];
    float seconds, extra_distance;                 // 04
    uint32_t dropped;                              // 0c: how many planes were in the way when this one contradicted others; it is left out then
};
static_assert(sizeof(SurfaceTouch) == 0x10);
struct SolverInput {
    Vector place, speed;
    Vector most_speed;                             // 20: of each number
    Vector up;                                     // 30
    float seconds, least_seconds;                  // 40: what is shorter than the second one counts as arrived
    Ptr<Surface> surfaces;                         // 48
    int32_t count;
};
static_assert(sizeof(SolverInput) == 0x50);
struct SolverOutput {
    Vector place, speed;
    float seconds;                                 // 20: of the way until the direction changes
    Ptr<SurfaceTouch> touches;                     // one for each surface
};
void solve(const SolverInput*, SolverOutput*);

// The planes that stop him at this moment, up to four.
struct Solver {
    struct Plane { int32_t index; Ptr<const Surface> surface; Ptr<SurfaceTouch> touch; };
    Plane planes[4];
    int32_t count;                                 // 30
    float seconds;
    Ptr<const SolverInput> in;                     // 38
    Ptr<SolverOutput> out;
    void choose_speed();
private:
    void sort();                                   // by priority, then by speed
    void along_one(const Vector* wanted, const Surface&, Vector* to) const;
    void along_two(const Vector* wanted, const Surface& first, const Surface& second, Vector* to);
    void along_three(const Vector* wanted, const Surface* first, const Surface* second, const Surface* third, bool sorts, Vector* to);
    bool is_too_fast(const Vector&) const;
    SurfaceTouch& touch_of(const Surface&) const;
};
static_assert(sizeof(Solver) == 0x40);
} // namespace xmn::movement
