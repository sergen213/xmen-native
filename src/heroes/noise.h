#pragma once
// Curves of random numbers: several layers, each with more and smaller waves than the one before. The bolts of electricity follow them.
#include "port/port.h"

namespace xmn::heroes {
using port::Ptr;
struct NoiseLayer {
    float largest;                                 // random numbers go from -1 to 1; what is larger than this is replaced
    uint32_t knots, dimensions, size, count;       // knots: between the ends, which are 0
    Ptr<float> values;                             // 14
    void create();
    void make_room();
    void fill();
    void smooth();
    void destroy();
};
static_assert(sizeof(NoiseLayer) == 0x18);
struct Noise {
    uint32_t smooths : 1, dimensions : 3, octaves : 8, size : 20;
    uint32_t knots;
    float persistence, strength;                   // how much of a layer the next one has
    uint32_t unknown_10;
    Ptr<NoiseLayer> sum;
    Noise* create();
    void destroy();
    void set(uint32_t smooths_, uint32_t dimensions_, uint32_t octaves_, uint32_t size_, uint32_t knots_, float persistence_, float strength_);
    void add_octaves();
    float* values() const { return sum->values.get(); }
    void smooth() { sum->smooth(); }
};
static_assert(sizeof(Noise) == 0x18);
} // namespace xmn::heroes
