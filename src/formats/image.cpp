#include "formats/image.h"

#include "formats/chunk.h"

#include <algorithm>
#include <array>
#include <bit>

namespace xmn::formats {
namespace {
constexpr std::uint32_t max_side = 8192;

bool is_block_format(PixelFormat f) { return f == PixelFormat::Dxt1 || f == PixelFormat::Dxt3 || f == PixelFormat::Dxt5; }

std::size_t pixel_size(PixelFormat f) {
    switch (f) {
    case PixelFormat::Palette8: return 1;
    case PixelFormat::Bump8: return 2;
    case PixelFormat::Bgr8: return 3;
    default: return 4;
    }
}

void expand_565(std::uint16_t c, std::uint8_t* out) {
    const int r = c >> 11, g = c >> 5 & 63, b = c & 31;
    out[0] = static_cast<std::uint8_t>(r << 3 | r >> 2);
    out[1] = static_cast<std::uint8_t>(g << 2 | g >> 4);
    out[2] = static_cast<std::uint8_t>(b << 3 | b >> 2);
    out[3] = 255;
}

void decode_block(PixelFormat format, Reader& in, std::array<std::uint8_t, 64>& out) {
    const auto alpha = format == PixelFormat::Dxt1 ? 0 : in.get<std::uint64_t>();
    const auto c0 = in.u16(), c1 = in.u16();
    const auto indices = in.u32();
    std::array<std::uint8_t, 16> colors{};
    expand_565(c0, &colors[0]);
    expand_565(c1, &colors[4]);
    const bool four = format != PixelFormat::Dxt1 || c0 > c1;
    for (int i = 0; i < 3; ++i) {
        const int a = colors[i], b = colors[4 + i];
        colors[8 + i] = static_cast<std::uint8_t>(four ? (2 * a + b) / 3 : (a + b) / 2);
        colors[12 + i] = static_cast<std::uint8_t>(four ? (a + 2 * b) / 3 : 0);
    }
    colors[11] = 255;
    colors[15] = four ? 255 : 0;
    std::array<int, 8> ramp{};
    if (format == PixelFormat::Dxt5) {
        ramp[0] = alpha & 255;
        ramp[1] = alpha >> 8 & 255;
        const int steps = ramp[0] > ramp[1] ? 7 : 5;
        for (int i = 1; i < steps; ++i) ramp[i + 1] = ((steps - i) * ramp[0] + i * ramp[1]) / steps;
        if (steps == 5) ramp[7] = 255;
    }
    for (int i = 0; i < 16; ++i) {
        std::copy_n(&colors[4 * (indices >> 2 * i & 3)], 4, &out[4 * i]);
        if (format == PixelFormat::Dxt3) out[4 * i + 3] = static_cast<std::uint8_t>((alpha >> 4 * i & 15) * 17);
        if (format == PixelFormat::Dxt5) out[4 * i + 3] = static_cast<std::uint8_t>(ramp[alpha >> (16 + 3 * i) & 7]);
    }
}

// Xbox textures that are not block compressed are stored in Morton order: the bits of x and y alternate, x first, and the longer
// side keeps its remaining bits on top.
std::vector<std::uint8_t> unswizzle(Bytes in, std::uint32_t width, std::uint32_t height, std::size_t size) {
    std::vector<std::uint8_t> out(in.size());
    std::uint32_t x_mask = 0, y_mask = 0;
    for (std::uint32_t bit = 1, side = 1; side < width || side < height; side <<= 1) {
        if (side < width) x_mask |= bit, bit <<= 1;
        if (side < height) y_mask |= bit, bit <<= 1;
    }
    for (std::uint32_t y = 0, yy = 0; y < height; ++y, yy = (yy - y_mask) & y_mask)
        for (std::uint32_t x = 0, xx = 0; x < width; ++x, xx = (xx - x_mask) & x_mask)
            std::copy_n(&in[(xx | yy) * size], size, &out[(std::size_t{y} * width + x) * size]);
    return out;
}
} // namespace

std::string_view format_name(PixelFormat f) {
    switch (f) {
    case PixelFormat::Dxt1: return "DXT1";
    case PixelFormat::Dxt3: return "DXT3";
    case PixelFormat::Dxt5: return "DXT5";
    case PixelFormat::Rgba8: return "RGBA8";
    case PixelFormat::Bgra8: return "BGRA8";
    case PixelFormat::Bgr8: return "BGR8";
    case PixelFormat::Palette8: return "P8";
    case PixelFormat::Bump8: return "V8U8";
    case PixelFormat::Bump8888: return "Q8W8V8U8";
    }
    return "?";
}

std::size_t picture_size(PixelFormat f, std::uint32_t width, std::uint32_t height) {
    if (is_block_format(f)) return std::size_t{(width + 3) / 4} * ((height + 3) / 4) * (f == PixelFormat::Dxt1 ? 8 : 16);
    return std::size_t{width} * height * pixel_size(f);
}

Result<Image> decode(const Picture& p) {
    if (!p.width || !p.height || p.width > max_side || p.height > max_side) return fail("picture of {}x{}", p.width, p.height);
    if (p.pixels.size() < picture_size(p.format, p.width, p.height)) return fail("picture has only {} bytes", p.pixels.size());
    Image image{p.width, p.height, std::vector<std::uint8_t>(std::size_t{p.width} * p.height * 4)};
    if (is_block_format(p.format)) {
        Reader in(p.pixels);
        std::array<std::uint8_t, 64> block{};
        for (std::uint32_t y = 0; y < p.height; y += 4)
            for (std::uint32_t x = 0; x < p.width; x += 4) {
                decode_block(p.format, in, block);
                const auto columns = std::min(4u, p.width - x);
                for (std::uint32_t row = 0; row < std::min(4u, p.height - y); ++row)
                    std::copy_n(&block[16 * row], 4 * columns, &image.rgba[(std::size_t{y + row} * p.width + x) * 4]);
            }
        return image;
    }
    const std::uint8_t* in = p.pixels.data();
    const std::size_t step = pixel_size(p.format);
    for (std::size_t i = 0; i < std::size_t{p.width} * p.height; ++i, in += step) {
        std::uint8_t* out = &image.rgba[4 * i];
        switch (p.format) {
        case PixelFormat::Palette8: {
            const std::uint32_t c = *in < p.palette.size() ? p.palette[*in] : 0;
            out[0] = static_cast<std::uint8_t>(c >> 16);
            out[1] = static_cast<std::uint8_t>(c >> 8);
            out[2] = static_cast<std::uint8_t>(c);
            out[3] = static_cast<std::uint8_t>(c >> 24);
            break;
        }
        // Signed directions, shifted for viewing.
        case PixelFormat::Bump8: out[0] = in[0] ^ 128, out[1] = in[1] ^ 128, out[2] = out[3] = 255; break;
        case PixelFormat::Bump8888: out[0] = in[0] ^ 128, out[1] = in[1] ^ 128, out[2] = in[2] ^ 128, out[3] = 255; break;
        case PixelFormat::Rgba8: std::copy_n(in, 4, out); break;
        default: out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = step == 4 ? in[3] : 255; break;
        }
    }
    return image;
}

Result<Picture> read_bmp(Bytes file, bool keep_alpha) {
    Reader in(file);
    const auto magic = in.u16();
    in.skip(8);
    const auto pixel_offset = in.u32();
    const auto header_size = in.u32();
    const auto width = in.get<std::int32_t>();
    const auto height = in.get<std::int32_t>();
    in.skip(2);
    const auto bits = in.u16();
    const auto compression = in.u32();
    in.skip(12);
    auto colors = in.u32();
    if (!in.ok() || magic != 0x4d42 || header_size < 40) return fail("not a Windows bitmap");
    if (width <= 0 || width > std::int32_t{max_side} || height == 0 || height < -std::int32_t{max_side} || height > std::int32_t{max_side})
        return fail("bitmap of {}x{}", width, height);
    if (compression != 0 || (bits != 4 && bits != 8 && bits != 24 && bits != 32))
        return fail("bitmap with {} bits and compression {}", bits, compression);

    Picture picture;
    picture.width = static_cast<std::uint32_t>(width);
    picture.height = static_cast<std::uint32_t>(height < 0 ? -height : height);
    if (bits <= 8) {
        if (colors == 0) colors = 1u << bits;
        if (colors > 256) return fail("bitmap with {} colours", colors);
        in.seek(std::size_t{14} + header_size);
        picture.palette = in.array<std::uint32_t>(colors);
        if (!keep_alpha)
            for (auto& c : picture.palette) c |= 0xff000000;
    }
    picture.format = bits <= 8 ? PixelFormat::Palette8 : bits == 24 ? PixelFormat::Bgr8 : PixelFormat::Bgra8;
    in.seek(pixel_offset);
    const std::size_t row_size = std::size_t{picture.width} * (bits == 4 ? 8 : bits) / 8;
    const std::size_t stored_row = (std::size_t{picture.width} * bits + 31) / 32 * 4;
    const Bytes rows = in.take(stored_row * picture.height);
    if (!in.ok()) return fail("bitmap of {}x{} ends early", picture.width, picture.height);
    picture.pixels.resize(row_size * picture.height);
    for (std::uint32_t y = 0; y < picture.height; ++y) {
        const std::uint8_t* row = &rows[stored_row * (height < 0 ? y : picture.height - 1 - y)];
        std::uint8_t* out = &picture.pixels[row_size * y];
        if (bits == 4)
            for (std::uint32_t x = 0; x < picture.width; ++x) out[x] = x & 1 ? row[x / 2] & 15 : row[x / 2] >> 4;
        else
            std::copy_n(row, row_size, out);
    }
    return picture;
}

Result<Picture> read_tga(Bytes file) {
    Reader in(file);
    const auto comment = in.u8();
    const auto color_map = in.u8();
    const auto kind = in.u8();
    in.skip(9);
    const std::uint32_t width = in.u16(), height = in.u16();
    const auto bits = in.u8();
    const auto flags = in.u8();
    in.skip(comment);
    if (!in.ok() || color_map != 0 || kind != 2 || !width || !height || width > max_side || height > max_side)
        return fail("not a true-colour TGA picture");
    if (bits != 24 && bits != 32) return fail("TGA with {} bits", bits);
    const std::size_t row_size = std::size_t{width} * bits / 8;
    const Bytes rows = in.take(row_size * height);
    if (!in.ok()) return fail("TGA of {}x{} ends early", width, height);
    Picture picture{bits == 24 ? PixelFormat::Bgr8 : PixelFormat::Bgra8, width, height, {rows.begin(), rows.end()}, {}};
    if (!(flags & 0x20)) // bottom row first
        for (std::uint32_t y = 0; y < height; ++y)
            std::ranges::copy(rows.subspan(row_size * (height - 1 - y), row_size), &picture.pixels[row_size * y]);
    return picture;
}

Result<Picture> read_raw_screen(Bytes file) {
    constexpr std::uint32_t width = 512;
    const std::size_t height = file.size() / (width * 3);
    if (!height || height > 1024 || file.size() % (width * 3)) return fail("{} bytes are no picture of 512 pixels width", file.size());
    return Picture{PixelFormat::Rgba8, width, static_cast<std::uint32_t>(height),
                   [&] {
                       std::vector<std::uint8_t> pixels(width * height * 4, 255);
                       for (std::size_t i = 0; i < width * height; ++i) std::copy_n(&file[3 * i], 3, &pixels[4 * i]);
                       return pixels;
                   }(),
                   {}};
}

Result<std::vector<XprTexture>> read_xpr(Bytes file) {
    Reader in(file);
    const auto magic = in.u32();
    const auto total = in.u32();
    const auto header = in.u32();
    if (!in.ok() || magic != tag("XPR0")) return fail("not an XPR0 file");
    if (total > file.size() || header > total) return fail("XPR0 says {} bytes, the file has {}", total, file.size());
    const Bytes pixels = file.subspan(header, total - header);
    std::vector<XprTexture> textures;
    std::size_t used = 0;
    // Direct3D 8 texture objects follow until 0xffffffff.
    for (;;) {
        if (in.position() + 4 > header) return fail("XPR0: the resource list has no end");
        const auto common = in.u32();
        if (common == 0xffffffff) break;
        const auto offset = in.u32();
        in.skip(4);
        const auto format = in.u32();
        const auto size = in.u32();
        if (!in.ok() || (common >> 16 & 7) != 4) return fail("XPR0: resource 0x{:08x} is not a texture", common);
        if ((format >> 4 & 15) == 3) return fail("XPR0: volume texture");
        if (size != 0 || (format >> 4 & 15) != 2 || (format & 4)) return fail("XPR0: texture layout 0x{:08x}/0x{:08x}", format, size);
        PixelFormat pixel_format;
        switch (format >> 8 & 0xff) {
        case 0x06: pixel_format = PixelFormat::Bgra8; break;
        case 0x0c: pixel_format = PixelFormat::Dxt1; break;
        case 0x0e: pixel_format = PixelFormat::Dxt3; break;
        case 0x0f: pixel_format = PixelFormat::Dxt5; break;
        case 0x28: pixel_format = PixelFormat::Bump8; break;
        case 0x3a: pixel_format = PixelFormat::Bump8888; break;
        default: return fail("XPR0: pixel format 0x{:02x}", format >> 8 & 0xff);
        }
        const auto level_count = format >> 16 & 15;
        std::uint32_t width = 1u << (format >> 20 & 15), height = 1u << (format >> 24 & 15);
        if (!level_count || level_count > 13 || width > max_side || height > max_side) return fail("XPR0: texture of {}x{}", width, height);
        Reader data(pixels, offset);
        XprTexture texture;
        for (std::uint32_t level = 0; level < level_count; ++level) {
            const Bytes raw = data.take(picture_size(pixel_format, width, height));
            used += raw.size();
            if (!data.ok() || used > pixels.size()) return fail("XPR0: level {} of {}x{} leaves the file", level, width, height);
            texture.levels.push_back({pixel_format, width, height,
                                      is_block_format(pixel_format) ? std::vector(raw.begin(), raw.end())
                                                                    : unswizzle(raw, width, height, pixel_size(pixel_format)),
                                      {}});
            width = std::max(1u, width / 2);
            height = std::max(1u, height / 2);
        }
        textures.push_back(std::move(texture));
    }
    return textures;
}
} // namespace xmn::formats
