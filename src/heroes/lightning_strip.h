#pragma once
// A bolt of lightning between two places: a strip of pictures along a line of random steps.
#include "heroes/objects.h"
#include "heroes/sprite_strip.h"
#include "zge/memory.h"

namespace xmn::heroes {
struct EffectPart;
struct LightningStrip {
    struct Step { float x, y, along, unknown_0c[5]; };   // along: 0 to 1
    enum Flags : uint8_t { Unfolds = 1, OnlyAbove = 2, OnlyBelow = 4 };
    Ptr<LightningStrip> next, previous;            // in a ring of its element
    Ptr<EffectPart> target;
    uint32_t index;                                // 0c: of the target
    Vector up;                                     // 10
    Vector target_offset, own_offset;              // 20: of the ends
    float time, lasts;                             // 40
    Ptr<zge::ClassPool> pool;                      // 48: of the steps
    Ptr<SpriteStrip> strip;
    uint8_t flags, unknown_51;
    uint16_t count;
    Ptr<Step> steps;                               // 54
    Ptr<StripPoint> points;                            // behind the steps
    uint32_t unknown_5c;
    Vector from, to;                               // 60
    uint32_t unknown_80, unknown_84;
    float wide, high;                              // 88: of the whole bolt
    float width, spread;                           // 90: of the strip; how far a step may lead aside
    float alpha;                                   // 98: 0 to 255
    uint8_t faded_ends, unknown_9d[3];             // points at either end
    float wide_now, high_now, length, unknown_ac;  // a0
    LightningStrip* create(uint16_t count_, uint32_t unknown_2, uint32_t unknown_3, uint32_t unknown_4, uint32_t repeats, uint32_t unknown_6, uint32_t unknown_7, float spread_, uint32_t unknown_9);
    void destroy();
    void choose_steps();
    uint32_t place_points(float seconds, float at, uint32_t grows);
    void draw(uint32_t a, uint32_t b, uint32_t c);
    void set_unknown_80(uint32_t a, uint32_t b) { unknown_80 = a, unknown_84 = b; }
    void get_unknown_80(uint32_t* a, uint32_t* b) const { *a = unknown_80, *b = unknown_84; }
    void set_size(float wide_, float high_) { wide = wide_, high = high_; }
    void set_width(float);
    void set_color(const uint32_t*);
    void set_ends(const Vector* from_, const Vector* to_);
    void set_faded_ends(uint32_t);
};
static_assert(offsetof(LightningStrip, steps) == 0x54 && offsetof(LightningStrip, from) == 0x60 && offsetof(LightningStrip, faded_ends) == 0x9c && offsetof(LightningStrip, length) == 0xa8);
LightningStrip* new_lightning_strip();
void free_lightning_strip(LightningStrip*);
} // namespace xmn::heroes
