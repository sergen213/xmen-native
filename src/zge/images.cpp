#include "zge/images.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
namespace {
using guest::ref;
Pool* pool() { return guest::ptr<Pool>(ref<guest::addr>(original::kImagePool)); }
}

int start_images() {
    ref<uint32_t>(original::kImagesStarted) = 1;
    ref<uint32_t>(original::kImageChunksStarted) = 1;
    ref<guest::addr>(original::kImageFormats + 4) = original::kBmpFormat;
    ref<guest::addr>(original::kImageFormats + 12) = original::kZmpFormat;
    add_chunk_handler(chunk_id("TBMP"), original::kReadBmpChunk);
    add_chunk_handler(chunk_id("TZMP"), original::kReadZmpChunk);
    ref<uint32_t>(original::kTgaChunksStarted) = 1;
    ref<guest::addr>(original::kImageFormats + 8) = original::kTgaFormat;
    add_chunk_handler(chunk_id("TTGA"), original::kReadTgaChunk);
    ref<guest::addr>(original::kImagePool) = guest::to_guest(create_pool(sizeof(Image), 16, 0, 0, original::kReleaseImage));
    return 1;
}

int end_images() {
    if (!ref<uint32_t>(original::kImagesStarted)) return 1;
    ref<uint32_t>(original::kTgaChunksStarted) = 0;
    ref<uint32_t>(original::kImageChunksStarted) = 0;
    ref<uint32_t>(original::kImagesStarted) = 0;
    destroy(pool());
    ref<guest::addr>(original::kImagePool) = 0;
    return 1;
}

Image* create_image() {
    if (!ref<uint32_t>(original::kImagesStarted)) return nullptr;
    auto* const image = static_cast<Image*>(take(pool()));
    *image = {};
    image->flags |= Image::FromTop;
    return image;
}

void* allocate_pixels(Image* image, uint32_t bytes) {
    Heap& heap = engine_heap();
    if (!bytes) return nullptr;
    return image->flags & Image::FromTop ? heap.allocate_high(16, bytes) : heap.allocate(16, bytes);
}

int release_image_data(Image* image) {
    if (image->pixels) {
        engine_heap().release(guest::ptr(image->pixels));
        image->pixels = 0;
    }
    if (image->palette) {
        engine_heap().release(image->palette.get());
        image->palette = {};
    }
    return 1;
}

int release_image(Image* image) {
    release_image_data(image);
    give_back(pool(), image);
    return 1;
}

int read_image(Image* image, const void* file, uint32_t format) {
    // A format is a table of two functions: does the file start like one of its own, and read it.
    const auto function = [](uint32_t f, uint32_t n) { return ref<guest::addr>(ref<guest::addr>(original::kImageFormats + f * 4) + n * 4); };
    if (!format) {
        for (uint32_t f = 0; f < 5 && !format; ++f) {
            const guest::addr table = ref<guest::addr>(original::kImageFormats + f * 4);
            if (table && ref<guest::addr>(table) && port::Original<int(const void*)>::call(function(f, 0), port::Convention::Cdecl, file)) format = f;
        }
    }
    return port::Original<int(Image*, const void*, int)>::call(function(format, 1), port::Convention::Cdecl, image, file, 0);
}

namespace {
uint16_t half_word(const uint8_t* at) { uint16_t v; std::memcpy(&v, at, sizeof v); return v; }
constexpr uint16_t kBmpSignature = 0x4d42;               // "BM"
}
int has_alpha_palette(const uint8_t* file) {
    if (half_word(file) != kBmpSignature) return 0;
    uint32_t header[10];                                 // BITMAPINFOHEADER
    std::memcpy(header, file + 14, sizeof header);
    uint32_t colours = header[8];
    if (!colours) {
        const auto bits = int16_t(header[3] >> 16);
        colours = bits == 4 ? 16 : bits == 8 ? 256 : 0;
    }
    const uint8_t* const palette = file + 14 + header[0];
    for (uint32_t i = 0; i < colours; ++i)
        if (palette[i * 4 + 3]) return 1;
    return 0;
}
int is_bmp(const uint8_t* file) { return half_word(file) == kBmpSignature && !has_alpha_palette(file); }
int is_tga(const uint8_t* file) {
    if (half_word(file) == kBmpSignature) return 0;
    const uint32_t width = half_word(file + 12), height = half_word(file + 14);
    const uint8_t bits = file[16];
    return (bits == 16 || bits == 24 || bits == 32) && !(width & (width - 1)) && !(height & (height - 1));
}
int read_tga(Image* image, const uint8_t* file) {
    const uint8_t* const points = file + 18 + file[0];   // behind the text; a palette is not looked for
    const uint8_t bits = file[16], origin = file[17] & 0x30;
    const uint32_t width = half_word(file + 12), height = half_word(file + 14);
    image->bits = bits;
    image->flags = (image->flags & ~uint32_t(Image::Unknown2)) | (bits == 32 ? uint32_t(Image::Unknown2) : 0u);
    image->width = width;
    image->height = height;
    image->row_bytes = uint32_t(bits >> 3) * width;
    image->bytes = uint32_t(bits >> 3) * height * width;
    image->pixels = guest::to_guest(allocate_pixels(image, image->bytes));
    auto* const to = guest::ptr<uint8_t>(image->pixels);
    if (origin == 0x20) std::memcpy(to, points, image->bytes); // rows from the top
    else if (!origin) {                                  // from the bottom: turned over, and blue and red change places, three bytes a point whatever `bits` is
        const uint32_t row = uint32_t(image->bits >> 3) * image->width;
        for (uint32_t y = 0; y < height; ++y) {
            const uint8_t* from = points + (height - 1 - y) * row;
            uint8_t* at = to + y * row;
            for (uint32_t x = 0; x < image->width; ++x, at += 3, from += 3) {
                at[0] = from[2];
                at[1] = from[1];
                at[2] = from[0];
            }
        }
    }
    return 1;
}

int read_bmp(Image* image, const uint8_t* file, uint32_t flags) {
    enum : uint32_t { HasAlpha = 1, WithoutPalette = 2 };
    struct Header { uint32_t size; int32_t width, height; uint16_t planes, bits; uint32_t compression, image_bytes; int32_t x_density, y_density; uint32_t colours, important; };
    static_assert(sizeof(Header) == 40);
    Header header;
    std::memcpy(&header, file + 14, sizeof header);
    const uint8_t* from = file + 14 + header.size;      // the palette, or the points if there is none
    image->bits = uint8_t(header.bits);
    image->width = uint32_t(header.width);
    image->height = uint32_t(header.height);
    bool only_full = true;                              // alpha is 0 or 255 everywhere
    int32_t colours = int32_t(header.colours);
    if (!colours) colours = header.bits == 4 ? 16 : header.bits == 8 ? 256 : 0;
    if (colours && (flags & WithoutPalette)) from += colours * 4;
    else if (colours) {
        image->unknown_20 = uint32_t(colours) * 4;
        auto* to = static_cast<uint8_t*>(allocate_pixels(image, uint32_t(colours) * 4));
        image->palette = {guest::to_guest(to)};
        image->colours = uint16_t(colours);
        for (int32_t i = 0; i < colours; ++i, to += 4, from += 4) {
            to[2] = from[0];
            to[1] = from[1];
            to[0] = from[2];
            if (to[0] == 0xff && to[1] == 0 && to[2] == 0xff) { // magenta: nothing to see
                to[0] = to[1] = to[2] = to[3] = 0;
                image->flags |= Image::NeedsMaterial;
            } else if (flags & HasAlpha) {
                to[3] = from[3];
                if (from[3] != 0 && from[3] != 0xff) only_full = false;
            } else to[3] = 0xff;
        }
    }
    if (flags & HasAlpha) image->flags |= only_full ? Image::NeedsMaterial : Image::Unknown2;

    const int32_t bits = int16_t(header.bits), height = header.height;
    const int32_t row = int32_t(uint32_t(bits) * uint32_t(header.width)) / 8, padded = (row + 3) / 4 * 4;
    image->bytes = uint32_t(row) * uint32_t(height);
    image->pixels = guest::to_guest(allocate_pixels(image, image->bytes));
    image->row_bytes = uint32_t(row);
    for (int32_t y = height - 1; y >= 0; --y, from += padded) { // the file has the bottom row first
        auto* const to = guest::ptr<uint8_t>(image->pixels + uint32_t(y) * uint32_t(row));
        if (bits == 4) for (int32_t i = 0; i < row; ++i) to[i] = uint8_t(from[i] >> 4 | from[i] << 4);
        else if (bits == 8) copy_bytes(to, from, uint32_t(row));
        else if (bits == 24) for (int32_t i = 0; i < row; i += 3) to[i] = from[i + 2], to[i + 1] = from[i + 1], to[i + 2] = from[i];
        else break;
    }
    return 1;
}

int read_zmp(Image* image, const uint8_t* file) { return read_bmp(image, file, 1); }
} // namespace xmn::zge
