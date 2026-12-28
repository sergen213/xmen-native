#include "zge/picture_textures.h"
#include "core/log.h"
#include "formats/picture_file.h"
#include "port/port.h"
#include "win32/host.h"
#include "zge/device.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <vector>

namespace xmn::zge {
namespace {
constexpr uint32_t kBgr = 20, kBgra = 21, kBgrx = 22, kBgra4 = 26, kPalette = 41, kGrey = 50; // D3DFORMAT
constexpr uint32_t kManaged = 1, kTexture = 3;
enum FileType : uint32_t { Bitmap = 0, Targa = 2, Png = 3 };                                // D3DXIMAGE_FILEFORMAT
constexpr int32_t kInvalidData = int32_t(0x88760b59);                                       // D3DXERR_INVALIDDATA

struct Picture {
    uint32_t width = 0, height = 0, format = 0;
    FileType type = Png;
    bool is_grey_ramp = false;                 // a palette that is every grey in turn: D3DX keeps such a picture as grey
    std::vector<uint32_t> pixels;              // top row first, blue in the low byte
};
int32_t refuse(std::string_view why) {
    log::error(log::Cat::Resources, "picture not read: {}", why);
    return kInvalidData;
}
void take_rgba(const formats::Image& image, Picture* p) {
    p->width = image.width, p->height = image.height;
    p->pixels.resize(size_t(image.width) * image.height);
    for (size_t i = 0; i < p->pixels.size(); ++i) {
        const uint8_t* const c = &image.rgba[4 * i];
        p->pixels[i] = uint32_t(c[3]) << 24 | uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
    }
}
uint32_t half_word(std::span<const uint8_t> b, size_t at) { return b[at] | uint32_t(b[at + 1]) << 8; }
uint32_t word(std::span<const uint8_t> b, size_t at) { return half_word(b, at) | half_word(b, at + 2) << 16; }

int32_t read_png(std::span<const uint8_t> file, Picture* p) {
    if (file.size() < 33 || file[24] != 8 || file[25] != 6 || file[28]) return refuse("a PNG file that is not four channels of 8 bits without interlacing");
    const auto image = formats::read_png(file);
    if (!image) return refuse(image.error());
    take_rgba(*image, p);
    p->format = kBgra, p->type = Png;
    return 0;
}
int32_t read_bitmap(std::span<const uint8_t> file, Picture* p) {
    if (file.size() < 54 || word(file, 14) != 40 || word(file, 30) || int32_t(word(file, 22)) <= 0) return refuse("a bitmap that is compressed, stored from the top or of an unknown version");
    const uint32_t bits = half_word(file, 28);
    if (bits != 4 && bits != 8 && bits != 24) return refuse("a bitmap that does not have 4, 8 or 24 bits");
    const auto image = formats::read_bmp(file, false);
    if (!image) return refuse(image.error());
    p->width = image->width, p->height = image->height, p->type = Bitmap;
    p->pixels.resize(size_t(p->width) * p->height);
    if (bits == 24) {
        p->format = kBgr;
        for (size_t i = 0; i < p->pixels.size(); ++i) {
            const uint8_t* const c = &image->pixels[3 * i];
            p->pixels[i] = 0xff000000 | uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
        }
        return 0;
    }
    p->format = kPalette;
    std::array<uint32_t, 256> colours;
    colours.fill(0xff000000);
    std::ranges::copy(image->palette, colours.begin());
    for (size_t i = 0; i < p->pixels.size(); ++i) p->pixels[i] = colours[image->pixels[i]];
    p->is_grey_ramp = image->palette.size() == 256;
    for (uint32_t i = 0; p->is_grey_ramp && i < 256; ++i) p->is_grey_ramp = image->palette[i] == (0xff000000 | i * 0x010101);
    return 0;
}
int32_t read_targa(std::span<const uint8_t> file, Picture* p) {
    // Without a palette, plain true colour; from the bottom without alpha bits, or from the top with 8 of them.
    if (file.size() < 18 || file[1] || file[2] != 2 || !((file[16] == 24 && file[17] == 0) || (file[16] == 32 && file[17] == 0x28)))
        return refuse("neither PNG nor bitmap, and no plain TGA picture of 24 or 32 bits");
    const auto image = formats::read_targa(file);
    if (!image) return refuse(image.error());
    take_rgba(*image, p);
    p->format = file[16] == 32 ? kBgra : kBgr, p->type = Targa;
    return 0;
}
int32_t read(std::span<const uint8_t> file, Picture* p) {
    if (file.size() > 8 && !std::memcmp(file.data(), "\x89PNG\r\n\x1a\n", 8)) return read_png(file, p);
    if (file.size() > 2 && file[0] == 'B' && file[1] == 'M') return read_bitmap(file, p);
    return read_targa(file, p);
}

template <class Pixel> void fill_level(guest::addr texture, uint32_t level, uint32_t width, uint32_t height, const Pixel* from) {
    const auto rows = device::lock_level(texture, level);
    for (uint32_t y = 0; y < height; ++y, from += width) std::copy_n(from, width, guest::ptr<Pixel>(rows.first + y * rows.distance));
    device::unlock_level(texture, level);
}
// Every level down to one pixel. Each pixel of a smaller level is the mean of the four above it, channel by channel. D3DX takes two ways: with at
// least two rows and columns above it adds whole numbers; a single row or column it takes twice, and works in floating-point numbers.
template <uint32_t ChannelBits, class Pixel> void fill_all(guest::addr texture, uint32_t width, uint32_t height, std::vector<Pixel>& pixels) {
    constexpr uint32_t kMost = (1u << ChannelBits) - 1;
    const float unit = 1.0f / float(kMost);
    for (uint32_t level = 0;; ++level) {
        fill_level(texture, level, width, height, pixels.data());
        if (width == 1 && height == 1) return;
        const uint32_t before = width, right = width > 1, below = height > 1 ? before : 0;
        const bool thin = width == 1 || height == 1;
        width = std::max(width / 2, 1u), height = std::max(height / 2, 1u);
        for (uint32_t y = 0, i = 0; y < height; ++y)
            for (uint32_t x = 0; x < width; ++x, ++i) {
                const Pixel* const p = &pixels[size_t(y) * 2 * before + x * 2];
                uint32_t mean = 0;
                for (uint32_t shift = 0; shift < 8 * sizeof(Pixel); shift += ChannelBits) {
                    const auto channel = [shift](uint32_t v) { return v >> shift & kMost; };
                    const uint32_t a = channel(p[0]), b = channel(p[right]), c = channel(p[below]), d = channel(p[right + below]);
                    const float part = (((float(b) * unit + float(a) * unit) + float(c) * unit) + float(d) * unit) * 0.25f;
                    mean |= (thin ? uint32_t(double(part) * kMost + 0.5) : (a + b + c + d + 2) / 4) << shift;
                }
                pixels[i] = Pixel(mean);
            }
    }
}
// From eight bits to four. What is lost shows as a pattern of 4x4 pixels.
uint32_t coarse(uint32_t value, uint32_t x, uint32_t y) {
    static constexpr uint8_t kPattern[4][4] = {{15, 7, 13, 5}, {9, 1, 11, 3}, {12, 4, 14, 6}, {10, 2, 8, 0}};
    return (32 * value + 17 * (2 * kPattern[y % 4][x % 4] + 1)) / (32 * 17); // value / 17 + (pattern + 1/2) / 16
}
} // namespace

int32_t make_picture_texture(guest::addr on, std::span<const uint8_t> file, PictureUse use, guest::addr* texture, PictureInfo* info) {
    Picture p;
    if (const int32_t error = read(file, &p)) return error;
    if (use != PictureUse::AsStored && !(std::has_single_bit(p.width) && std::has_single_bit(p.height)))
        return refuse("its sides are not powers of two, and resampling is not supported");
    const uint32_t levels = use == PictureUse::AsStored ? 1 : uint32_t(std::bit_width(std::max(p.width, p.height)));
    uint32_t format = kBgra;
    if (use == PictureUse::Font) format = kBgra4;
    else if (use == PictureUse::Whole) format = p.is_grey_ramp ? kGrey : p.format == kBgra ? kBgra : kBgrx;
    const port::Temporary<guest::addr> room;
    if (const int32_t error = device::create_texture_on(on, p.width, p.height, levels, 0, format, kManaged, &*room)) return error;
    const guest::addr made = *room;
    if (use == PictureUse::AsStored) fill_level(made, 0, p.width, p.height, p.pixels.data());
    else if (use == PictureUse::Font) {
        std::vector<uint16_t> pixels(p.pixels.size());
        for (uint32_t y = 0, i = 0; y < p.height; ++y)
            for (uint32_t x = 0; x < p.width; ++x, ++i) {
                const uint32_t v = p.pixels[i];
                pixels[i] = uint16_t(coarse(v >> 24, x, y) << 12 | coarse(v >> 16 & 255, x, y) << 8 | coarse(v >> 8 & 255, x, y) << 4 | coarse(v & 255, x, y));
            }
        fill_all<4>(made, p.width, p.height, pixels);
    } else if (format == kGrey) {
        std::vector<uint8_t> pixels(p.pixels.begin(), p.pixels.end()); // every channel holds the grey
        fill_all<8>(made, p.width, p.height, pixels);
    } else {
        if (format == kBgrx) for (uint32_t& v : p.pixels) v &= 0xffffff; // the byte that the format does not use is 0
        fill_all<8>(made, p.width, p.height, p.pixels);
    }
    *texture = made;
    if (info) *info = {p.width, p.height, 1, 1, p.format, kTexture, p.type};
    return 0;
}
int32_t make_picture_texture_from_file(guest::addr device, const char* file, PictureUse use, guest::addr* texture, PictureInfo* info) {
    std::ifstream in(win32::host_path(file, false), std::ios::binary);
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
    if (!in) return refuse(std::format("{} cannot be read", file));
    return make_picture_texture(device, bytes, use, texture, info);
}
} // namespace xmn::zge
