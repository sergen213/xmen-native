#include "zge/images.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"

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
} // namespace xmn::zge
