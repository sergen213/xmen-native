#pragma once
// The ribbon that a part of an effect draws behind it: the places where it was, newest first, resampled to even steps and drawn
// as a strip that gets narrower or wider.
#include "heroes/effect_elements.h"
#include "heroes/sprite_strip.h"

namespace xmn::heroes {
struct TrailRing {                                 // the places it was; written backwards, read forwards from the newest
    uint32_t cursor, unused_04, newest_read, newest, capacity;
    Ptr<StripPoint> places;                        // width: the way to the place before it
    StripPoint* next();                            // nullptr after the oldest
};
static_assert(sizeof(TrailRing) == 0x18);

struct TrailElement : EffectElement {
    Ptr<TrailRing> ring;                           // 14
    uint32_t capacity, count, write;               // 18
    uint8_t unknown_24[0x0c];
    float last[4];                                 // 30: the newest place
    Ptr<StripPoint> points;                        // 40: what is drawn
    uint32_t point_count;
    float min_length, max_length, min_step;        // 48
    Ptr<SpriteStrip> strip;                        // 54
    float start_width, end_width;
    SpriteSource source;                           // 60
    uint8_t color[4];                              // 74
    float shrink, length;

    TrailElement* create(const void* from);
    void update(float seconds);
    void draw();
    void end_trail();
    TrailElement* release(uint32_t how);
};
static_assert(offsetof(TrailElement, last) == 0x30 && offsetof(TrailElement, points) == 0x40 && offsetof(TrailElement, source) == 0x60 && sizeof(TrailElement) == 0x80);
} // namespace xmn::heroes
