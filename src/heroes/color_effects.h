#pragma once
// Scenes and missions change the colours of the whole picture ("Saturation"): for some time, or on the way from one set of colours to another.
#include "heroes/objects.h"

namespace xmn::heroes {
struct ScreenColors {
    uint32_t bytes;                                // of this structure
    uint8_t unknown_04[8];
    uint8_t color[4], from[4], to[4];              // 0c: names are a guess of the shader's
    float strength;
    uint8_t unknown_1c[0x10];
};
static_assert(sizeof(ScreenColors) == 0x2c);
struct ColorSet { uint32_t name; ScreenColors colors; };
struct ColorEffectDefinition {
    uint32_t kind, name, set, last_set;            // names
    float seconds, blend_seconds;                  // 10
    uint32_t unknown_18, next;
    uint8_t drawing_section, clears_depth;
};
struct ColorEffect {
    enum Kind : uint32_t { Once, Blends };
    uint32_t table;
    Kind kind;
    uint32_t runs : 1, clears_depth : 1, drawing_section : 30; // 08
    uint32_t name, next, usual_next;               // 0c: next: the one that follows
    Ptr<ColorSet> set, last_set;                   // 18
    float seconds, usual_seconds, time, blend_seconds, usual_blend_seconds, varies; // 20: varies: part of the colours, at random
    uint32_t effect;                               // 38
    ScreenColors first, now, last;                 // 3c
    ColorEffect* create();
    ColorEffect* release(uint8_t frees);
    void vary();
    void stop();
};
static_assert(offsetof(ColorEffect, set) == 0x18 && offsetof(ColorEffect, effect) == 0x38 && offsetof(ColorEffect, now) == 0x68 && sizeof(ColorEffect) == 0xc0);
void start_color_effect(ColorEffect*), start_color_effect_named(uint32_t name);
void change_color_effect(uint32_t name, uint32_t set, float seconds, uint32_t next); // set 0: ends it
ColorSet* find_color_set(uint32_t name);
ColorEffect* find_color_effect(uint32_t name);
void add_color_set(const ColorSet*), add_color_effect(const ColorEffectDefinition*);
void update_color_effects(float seconds), remove_color_effects();
} // namespace xmn::heroes
