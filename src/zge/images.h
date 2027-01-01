#pragma once
// Pictures in memory ("zglImage"): the engine reads them from a file and gives them to the card as a texture. See textures.h.
#include "port/port.h"

namespace xmn::zge {
struct Image {
    enum Flag : uint32_t { NeedsMaterial = 1, Unknown2 = 2, FromTop = 4 }; // the first two go over to the texture; FromTop: the points are taken from the end of the heap
    uint32_t flags, width, height, row_bytes;
    guest::addr pixels;
    uint32_t bytes;                                     // of the points
    uint8_t bits, unknown_19;                           // of a point: 4, 8, 16, 24 or 32
    uint16_t colours;                                   // in the palette
    port::Ptr<uint32_t> palette;                        // red, green, blue, alpha
    uint32_t unknown_20;
};
static_assert(sizeof(Image) == 0x24);

int start_images();                                     // the pool and the chunks that hold pictures; 1
int end_images();                                       // 1
Image* create_image();                                  // empty; 0 before start_images()
void* allocate_pixels(Image*, uint32_t bytes);          // 0 for none
int release_image_data(Image*);                         // the points and the palette; 1
int release_image(Image*);                              // 1
// From the contents of a file. format: 1 BMP, 2 TGA, 3 ZMP, 0: whichever says that they are its own. What its reader answers.
int read_image(Image*, const void* file, uint32_t format);
// ---- its readers ----
int read_bmp(Image*, const uint8_t* file, uint32_t flags); // 4, 8 and 24 bits; flags: 1 the palette has alpha, 2 leave the palette out. 1
int read_zmp(Image*, const uint8_t* file);              // a BMP whose palette has alpha
int read_tga(Image*, const uint8_t* file);              // unpacked, without palette; 1
// ---- whether a file is one of theirs ----
int has_alpha_palette(const uint8_t* file);             // a BMP with a palette in which some fourth byte is not 0: ZMP
int is_bmp(const uint8_t* file);                        // a BMP without one
int is_tga(const uint8_t* file);                        // 16, 24 or 32 bits and sides that are powers of two
} // namespace xmn::zge
