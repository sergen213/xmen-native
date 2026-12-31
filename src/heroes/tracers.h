#pragma once
// Trails that weapons and claws leave in the air: a band between two nodes of a model, which gets older and changes its colour.
#include "heroes/objects.h"
#include "heroes/physics_original.h"

namespace xmn::heroes {
struct TracerRequest {
    uint32_t model;
    uint32_t name;                                 // under which it can be ended
    uint32_t object;                               // definition; changed to the next one of a chain
};
struct TracerPoint {
    Vector place;
    float seconds;                                 // 10: left
    uint8_t color[4];
    uint32_t unknown_18[2];
};
static_assert(sizeof(TracerPoint) == 0x20);
struct TracerEdge {
    uint32_t oldest, next;                         // in the ring of points
    uint16_t known;                                // 0 nothing, 1 a place, 2 a direction, too
    uint16_t steps;                                // of the last move
    float time, seconds;                           // 0c: since the start; what the newest point has left
    Ptr<TracerPoint> points;
    uint32_t unknown_18[2];
    Vector now;                                    // 20: of the node
    Vector from, to, leaves, arrives;              // 30: the last piece of the curve and its directions
};
static_assert(sizeof(TracerEdge) == 0x70);
struct Tracer {
    uint32_t runs, ends, faded;
    uint32_t steps_per_distance;                   // 0c
    uint32_t points;                               // 10: of each edge
    float seconds;                                 // a point lasts
    uint32_t name, model, material;                // 18
    uint8_t color[3][4];                           // 24
    float first_seconds, second_seconds, longer;   // 30: from the first colour to the second, on to the third; longer: each step more than the last
    float width[3];                                // 3c: factors at the times of the colours
    float half_width, unknown_4c;                  // 48
    TracerEdge edges[2];                           // 50
    float picture_length;                          // 130
    uint32_t unknown_134[3];
    void create();
    void destroy();
    bool set_up(const TracerRequest*, float distance);
    void restart();
    void age(float seconds_);
    void move(float seconds_);
    void draw();
    void add_curve(TracerEdge*, uint32_t index, float length, const Vector* first, const Vector* second, float seconds_);
    void curve_point(TracerPoint*, const Vector* from, const Vector* to, const Vector* first, const Vector* second, float part);
private:
    void add_time(TracerEdge*, TracerPoint*, float seconds_);
};
static_assert(offsetof(Tracer, edges) == 0x50 && offsetof(Tracer, picture_length) == 0x130 && sizeof(Tracer) == 0x140);
struct TracerPlace {                               // between which nodes a tracer hangs
    uint32_t nodes[2];
    Ptr<Tracer> tracer;
    uint32_t model, run;
    TracerPlace* create();
    bool find_nodes(const TracerRequest*);
    void follow(float seconds);
};
static_assert(sizeof(TracerPlace) == 0x14);
struct Tracers {
    uint32_t listener;
    PhysicsArray<Ptr<Tracer>> all;
    PhysicsArray<Ptr<TracerPlace>> places;         // 10
    TracerPlace* find(uint32_t name, uint32_t object);
};
static_assert(sizeof(Tracers) == 0x1c);
Tracer* add_tracer(const TracerRequest*, float distance);
TracerPlace* add_tracer_place(const TracerRequest*);
void start_tracer(TracerRequest*), end_tracer(const TracerRequest*), stop_tracers_of(uint32_t model);
uint32_t draw_tracers(Tracers*);
void set_tracer_ends(Tracer*, const Vector* first, const Vector* second); // of its two edges, for the next step
void forget_tracer(Ptr<Tracer>*);                                         // destroys it, if it is one of those that run
bool start_tracers(), end_tracers();
void clear_tracers(), update_tracers(float seconds);
Entity* make_tracer_object(uint32_t name, const void* source);
uint32_t tracer_object_type();
} // namespace xmn::heroes
