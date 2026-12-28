#include "zge/picture_textures.h"
#include "formats/picture_file.h"
#include "win32/host.h"
#include "zge/device.h"
#include <algorithm>
#include <bit>
#include <vector>

namespace xmn::zge {
namespace {
constexpr uint32_t kColours8 = 21, kColours4 = 26;        // D3DFMT_A8R8G8B8, D3DFMT_A4R4G4B4
constexpr uint32_t kManaged = 1;
template <class Pixel> void fill_level(guest::addr texture, uint32_t level, uint32_t width, uint32_t height, const Pixel* from) {
    const auto rows = device::lock_level(texture, level);
    for (uint32_t y = 0; y < height; ++y, from += width) std::copy_n(from, width, guest::ptr<Pixel>(rows.first + y * rows.distance));
    device::unlock_level(texture, level);
}
// From eight bits to four. What is lost shows as a pattern of 4x4 pixels.
uint32_t coarse(uint32_t value, uint32_t x, uint32_t y) {
    static constexpr uint8_t kPattern[4][4] = {{15, 7, 13, 5}, {9, 1, 11, 3}, {12, 4, 14, 6}, {10, 2, 8, 0}};
    return (32 * value + 17 * (2 * kPattern[y % 4][x % 4] + 1)) / (32 * 17); // value / 17 + (pattern + 1/2) / 16
}
} // namespace

bool load_picture(const char* file, guest::addr* texture, PictureSize* size) {
    const auto image = formats::read_picture(win32::host_path(file, false));
    if (!image || device::create_texture(image->width, image->height, 1, 0, kColours8, kManaged, texture) < 0) return false;
    std::vector<uint32_t> pixels(size_t(image->width) * image->height);
    for (size_t i = 0; i < pixels.size(); ++i) {
        const uint8_t* const p = &image->rgba[4 * i];
        pixels[i] = uint32_t(p[3]) << 24 | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
    }
    fill_level(*texture, 0, image->width, image->height, pixels.data());
    if (size) *size = {image->width, image->height};
    return true;
}
bool make_font_texture(std::span<const uint8_t> tga, guest::addr* texture) {
    const auto image = formats::read_targa(tga);
    if (!image) return false;
    uint32_t width = image->width, height = image->height;
    if (device::create_texture(width, height, uint32_t(std::bit_width(std::max(width, height))), 0, kColours4, kManaged, texture) < 0) return false;
    std::vector<uint16_t> pixels(size_t(width) * height);
    for (uint32_t y = 0, i = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x, ++i) {
            const uint8_t* const p = &image->rgba[size_t(4) * i];
            pixels[i] = uint16_t(coarse(p[3], x, y) << 12 | coarse(p[0], x, y) << 8 | coarse(p[1], x, y) << 4 | coarse(p[2], x, y));
        }
    for (uint32_t level = 0;; ++level) {
        fill_level(*texture, level, width, height, pixels.data());
        if (width == 1 && height == 1) return true;
        const uint32_t before = width, right = width > 1, below = height > 1 ? before : 0;
        width = std::max(width / 2, 1u), height = std::max(height / 2, 1u);
        for (uint32_t y = 0, i = 0; y < height; ++y)      // each pixel is the mean of four
            for (uint32_t x = 0; x < width; ++x, ++i) {
                const uint16_t* const p = &pixels[size_t(y) * 2 * before + x * 2];
                uint32_t mean = 0;
                for (uint32_t shift = 0; shift < 16; shift += 4) {
                    const auto colour = [shift](uint32_t v) { return v >> shift & 15; };
                    mean |= (colour(p[0]) + colour(p[right]) + colour(p[below]) + colour(p[right + below]) + 2) / 4 << shift;
                }
                pixels[i] = uint16_t(mean);
            }
    }
}
} // namespace xmn::zge
