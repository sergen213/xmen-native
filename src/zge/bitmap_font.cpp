#include "zge/bitmap_font.h"
#include "zge/device.h"
#include "zge/memory.h"
#include "zge/picture_textures.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
struct BitmapFont::Letters {
    static constexpr uint32_t kVersion = 5;    // the original reads version 4 as well; the program contains none
    uint32_t version;
    float height, above, below, line;
    uint16_t last;
    uint16_t place_of[1];                      // last + 1, then the number of places and the places
};

void BitmapFont::construct() {
    scale_x = scale_y = 1;
    slant = x = y = 0;
    texture = 0;
    clear();
}
void BitmapFont::clear() {
    if (texture) device::release(texture);
    texture = 0;
    height = line = 36;
    above = below = 0;
    last_letter = 0;
    place_of = {}, place_count = 0, places = {};
    std::ranges::fill(unused_34, 0);
    unused_50 = unused_54 = 0;
}
int32_t BitmapFont::prepare(guest::addr on, const uint8_t* picture, uint32_t bytes, const Letters* l) {
    constexpr int32_t kFailed = int32_t(0x80004005);
    if (make_picture_texture(on, {picture, bytes}, PictureUse::Font, &texture) < 0) return kFailed;
    if (l->version != Letters::kVersion) return kFailed;
    height = l->height, above = l->above, below = l->below, line = l->line;
    last_letter = l->last;
    place_of = ptr_to(l->place_of);
    const uint16_t* const count = l->place_of + l->last + 1; // two words
    std::memcpy(&place_count, count, sizeof place_count);
    places = ptr_to(reinterpret_cast<const uint8_t*>(count + 2));
    return 0;
}
int end_dormant_font() {
    uint32_t& made = guest::ref<uint32_t>(0x4ab07c4);
    if (!made) return 0;
    BitmapFont* const font = guest::ref<Ptr<BitmapFont>>(0x4ab07c8).get();
    font->clear();
    if (font) {
        font->clear();                                   // its destructor
        operator_delete(font);
    }
    made = 0;
    return 1;
}
} // namespace xmn::zge
