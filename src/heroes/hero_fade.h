#pragma once
// The hero gets nearly transparent and comes back; the picture of a place that always looks equally large; the Silver Samurai's teleport.
#include "heroes/effects.h"

namespace xmn::heroes {
struct HeroFade {                                  // particles that nothing shows any more
    uint32_t set_only_00;
    Ptr<ParticleEffect> bursts;
    HeroFade* create();
};
void make_hero_fade(), destroy_hero_fade();
void fade_hero(float to);
void update_hero_fade(float seconds);
void fade_model(uint32_t model, float opacity);   // and brighter the more transparent it is

struct ScreenPicture {
    uint32_t unknown_00, shown;
    uint32_t node;
    ScreenPicture* create(const char* name);
    void destroy();
    uint32_t hide();
    uint32_t show(const Vector* place, float distance, uint32_t opacity);
    uint32_t show_from_camera(const Vector* place, uint32_t opacity);
};

struct SamuraiTeleport {
    struct Change { float from, now, to; };
    uint32_t appears;                              // bit 0
    float seconds;
    Change height, width;                          // 08: factors
    float rise_from, rise_to;                      // 20
    Change opacity;                                // 28
    uint32_t unknown_34[3];
    Vector place;                                  // 40
    uint32_t model, node;                          // 50
};
static_assert(offsetof(SamuraiTeleport, opacity) == 0x28 && offsetof(SamuraiTeleport, place) == 0x40 && offsetof(SamuraiTeleport, model) == 0x50);
void update_samurai_teleports(float seconds), remove_samurai_teleports();
uint32_t make_locator(const char* name);
// An object that stands where another one does, or with an offset along its axes; without the other one it ends.
struct Locator {
    uint8_t unknown_00[0x28];
    uint32_t has_offset;                           // 28
    port::addr settings;                           // 2c: +c: name of the other one
    float offset[3];                               // 30: across, up, ahead
};
static_assert(sizeof(Locator) == 0x3c);
uint32_t follow_locator(Locator*, uint32_t skipped, uint32_t); // slot 8: its step
void clear_unknown_5b5a10();
} // namespace xmn::heroes
