#pragma once
// A font whose letters lie in one picture (the class of the Xbox samples). The page for keys keeps one, but writes with the fonts of the menus.
#include "zge/callback.h"
#include <cstddef>

namespace xmn::zge {
struct BitmapFont {
    struct Letters;                            // the data: numbers, for each letter the number of its place, and the places
    float height, above, below, line;
    float scale_x, scale_y, slant, x, y;
    uint16_t last_letter, unknown_26;
    Ptr<const uint16_t> place_of;              // by letter
    uint32_t place_count;
    Ptr<const uint8_t> places;
    uint32_t unused_34[6];                     // nothing uses them but the start and the end, which clear them
    guest::addr texture;
    uint32_t unused_50, unused_54;

    void construct();
    void clear();
    int32_t prepare(guest::addr device, const uint8_t* picture, uint32_t bytes, const Letters*); // negative: there is no texture, and nothing changes
};
int end_dormant_font();                                  // releases the font nothing makes; 0: there is none
static_assert(sizeof(BitmapFont) == 0x58 && offsetof(BitmapFont, place_of) == 0x28 && offsetof(BitmapFont, texture) == 0x4c);
} // namespace xmn::zge
