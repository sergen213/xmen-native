#include "editor/picture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <zlib.h>

namespace xmn::editor {
using namespace formats;
namespace {
constexpr std::uint32_t max_side = 16384;

std::uint32_t big_endian(Bytes b) { return std::uint32_t{b[0]} << 24 | std::uint32_t{b[1]} << 16 | std::uint32_t{b[2]} << 8 | b[3]; }
} // namespace

// ---- reading ---------------------------------------------------------------------------------------------------------
Result<Image> read_png(Bytes file) {
    static constexpr std::array<std::uint8_t, 8> magic{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (file.size() < 33 || !std::equal(magic.begin(), magic.end(), file.begin())) return fail("not a PNG file");
    Reader in(file, 8);
    std::uint32_t width = 0, height = 0, bits = 0, kind = 0;
    std::vector<std::uint8_t> packed;
    std::array<std::array<std::uint8_t, 4>, 256> palette{};
    for (auto& c : palette) c[3] = 255;
    std::array<int, 3> key{-1, -1, -1};
    while (in.remaining() >= 12) {
        const std::uint32_t size = big_endian(in.take(4)), name = big_endian(in.take(4));
        const Bytes data = in.take(size);
        in.skip(4);
        if (!in.ok()) return fail("the PNG file ends early");
        if (name == 0x49484452) { // IHDR
            if (size != 13) return fail("damaged PNG header");
            width = big_endian(data), height = big_endian(data.subspan(4));
            bits = data[8], kind = data[9];
            if (!width || !height || width > max_side || height > max_side) return fail("PNG picture of {}x{}", width, height);
            if (data[12]) return fail("interlaced PNG pictures are not supported; save it without interlacing");
        } else if (name == 0x504c5445) { // PLTE
            for (std::size_t i = 0; i < std::min<std::size_t>(256, size / 3); ++i) std::copy_n(&data[3 * i], 3, palette[i].begin());
        } else if (name == 0x74524e53) { // tRNS
            if (kind == 3)
                for (std::size_t i = 0; i < std::min<std::size_t>(256, size); ++i) palette[i][3] = data[i];
            else
                for (std::size_t i = 0; i < std::min<std::size_t>(3, size / 2); ++i) key[i] = data[2 * i] << 8 | data[2 * i + 1];
        } else if (name == 0x49444154) { // IDAT
            packed.insert(packed.end(), data.begin(), data.end());
        } else if (name == 0x49454e44) {
            break;
        }
    }
    static constexpr std::uint32_t channels_of[] = {1, 0, 3, 1, 2, 0, 4};
    const std::uint32_t channels = kind < 7 ? channels_of[kind] : 0;
    if (!width || !channels || !std::has_single_bit(bits) || bits > 16 || (bits < 8 && kind != 0 && kind != 3) || (kind == 3 && bits > 8))
        return fail("PNG picture with {} bits of kind {}", bits, kind);
    const std::size_t row = (std::size_t{width} * channels * bits + 7) / 8, step = std::max(1u, channels * bits / 8);
    std::vector<std::uint8_t> raw((row + 1) * height);
    uLongf size = raw.size();
    if (uncompress(raw.data(), &size, packed.data(), packed.size()) != Z_OK || size != raw.size()) return fail("the pixels of the PNG file are damaged");
    Image image{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    const std::uint8_t* before = nullptr;
    for (std::uint32_t y = 0; y < height; ++y) {
        std::uint8_t* line = &raw[(row + 1) * y];
        const int filter = *line++;
        if (filter > 4) return fail("the pixels of the PNG file are damaged");
        for (std::size_t x = 0; filter && x < row; ++x) {
            const int left = x >= step ? line[x - step] : 0, up = before ? before[x] : 0, corner = before && x >= step ? before[x - step] : 0;
            int add = 0;
            if (filter == 1) add = left;
            else if (filter == 2) add = up;
            else if (filter == 3) add = (left + up) / 2;
            else {
                const int p = left + up - corner, a = std::abs(p - left), b = std::abs(p - up), c = std::abs(p - corner);
                add = a <= b && a <= c ? left : b <= c ? up : corner;
            }
            line[x] = static_cast<std::uint8_t>(line[x] + add);
        }
        before = line;
        std::uint8_t* out = &image.rgba[std::size_t{y} * width * 4];
        const auto sample = [&](std::uint32_t x, std::uint32_t c) -> int { // as stored
            const std::size_t i = std::size_t{x} * channels + c;
            if (bits == 16) return line[2 * i] << 8 | line[2 * i + 1];
            if (bits == 8) return line[i];
            return line[i * bits / 8] >> (8 - bits - i * bits % 8) & ((1 << bits) - 1);
        };
        const int full = (1 << bits) - 1;
        const auto byte = [&](int v) { return static_cast<std::uint8_t>((v * 255 + full / 2) / full); };
        for (std::uint32_t x = 0; x < width; ++x, out += 4) {
            if (kind == 3) {
                std::ranges::copy(palette[static_cast<std::size_t>(sample(x, 0))], out);
                continue;
            }
            const bool grey = channels < 3;
            const std::array<int, 3> c{sample(x, 0), sample(x, grey ? 0 : 1), sample(x, grey ? 0 : 2)};
            for (std::size_t i = 0; i < 3; ++i) out[i] = byte(c[i]);
            const bool keyed = key[0] >= 0 && c[0] == key[0] && (grey || (c[1] == key[1] && c[2] == key[2]));
            out[3] = channels == 2 || channels == 4 ? byte(sample(x, channels - 1)) : keyed ? 0 : 255;
        }
    }
    return image;
}

Result<Image> read_targa(Bytes file) {
    Reader in(file);
    const auto comment = in.u8(), map = in.u8(), kind = in.u8();
    in.skip(9);
    const std::uint32_t width = in.u16(), height = in.u16();
    const auto bits = in.u8(), flags = in.u8();
    in.skip(comment);
    const bool grey = kind == 3 || kind == 11, runs = kind == 10 || kind == 11;
    if (!in.ok() || map || !(kind == 2 || grey || runs) || !width || !height || width > max_side || height > max_side || (grey ? bits != 8 : bits != 24 && bits != 32))
        return fail("only true-colour and grey TGA pictures of 8, 24 or 32 bits are supported");
    Image image{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    const std::size_t step = bits / 8, count = std::size_t{width} * height;
    const auto store = [&](std::size_t i, Bytes p) {
        const std::size_t x = flags & 0x10 ? width - 1 - i % width : i % width, y = flags & 0x20 ? i / width : height - 1 - i / width;
        std::uint8_t* out = &image.rgba[(y * width + x) * 4];
        out[0] = p[grey ? 0 : 2], out[1] = p[grey ? 0 : 1], out[2] = p[0], out[3] = step == 4 ? p[3] : 255;
    };
    for (std::size_t i = 0; i < count;) {
        const std::uint8_t head = runs ? in.u8() : 0;
        const std::size_t length = runs ? (head & 127) + std::size_t{1} : count;
        const bool same = head & 128;
        const Bytes pixels = in.take(same ? step : length * step);
        if (!in.ok() || length > count - i) return fail("the TGA file ends early");
        for (std::size_t k = 0; k < length; ++k) store(i++, pixels.subspan(same ? 0 : k * step, step));
    }
    return image;
}

Result<Image> read_picture(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail("{} cannot be read", path.string());
    const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in), {}};
    auto image = data.size() > 4 && data[0] == 0x89 ? read_png(data) : read_targa(data);
    if (!image) return fail("{}: {}", path.filename().string(), image.error());
    return image;
}

// ---- writing ---------------------------------------------------------------------------------------------------------
std::string save_png(const Image& image, const std::filesystem::path& path) {
    std::vector<std::uint8_t> raw;
    raw.reserve((std::size_t{image.width} * 4 + 1) * image.height);
    for (std::uint32_t y = 0; y < image.height; ++y) {
        raw.push_back(0);
        const auto* row = &image.rgba[std::size_t{y} * image.width * 4];
        raw.insert(raw.end(), row, row + std::size_t{image.width} * 4);
    }
    uLongf size = compressBound(raw.size());
    std::vector<std::uint8_t> packed(size);
    if (compress2(packed.data(), &size, raw.data(), raw.size(), 6) != Z_OK) return "the picture could not be compressed";
    packed.resize(size);
    std::ofstream out(path, std::ios::binary);
    const auto word = [](std::uint32_t v) { return std::array<char, 4>{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    const auto chunk = [&](std::string_view name, Bytes data) {
        uLong sum = crc32(0, reinterpret_cast<const Bytef*>(name.data()), 4);
        if (!data.empty()) sum = crc32(sum, data.data(), static_cast<uInt>(data.size()));
        out.write(word(static_cast<std::uint32_t>(data.size())).data(), 4);
        out << name;
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.write(word(static_cast<std::uint32_t>(sum)).data(), 4);
    };
    out << "\x89PNG\r\n\x1a\n";
    std::array<std::uint8_t, 13> header{};
    for (std::size_t i = 0; i < 4; ++i) {
        header[i] = static_cast<std::uint8_t>(word(image.width)[i]);
        header[4 + i] = static_cast<std::uint8_t>(word(image.height)[i]);
    }
    header[8] = 8, header[9] = 6;
    chunk("IHDR", header);
    chunk("IDAT", packed);
    chunk("IEND", {});
    out.flush();
    return out ? "" : std::format("{} cannot be written", path.string());
}

// ---- size ------------------------------------------------------------------------------------------------------------
Image half_size(const Image& in) {
    Image out{std::max(1u, in.width / 2), std::max(1u, in.height / 2), {}};
    out.rgba.resize(std::size_t{out.width} * out.height * 4);
    for (std::uint32_t y = 0; y < out.height; ++y)
        for (std::uint32_t x = 0; x < out.width; ++x) {
            std::array<std::uint32_t, 4> sum{};
            std::array<std::uint32_t, 3> plain{};
            for (std::uint32_t k = 0; k < 4; ++k) {
                const std::uint32_t sx = std::min(in.width - 1, 2 * x + (k & 1)), sy = std::min(in.height - 1, 2 * y + (k >> 1));
                const std::uint8_t* p = &in.rgba[(std::size_t{sy} * in.width + sx) * 4];
                for (std::size_t c = 0; c < 3; ++c) sum[c] += p[c] * p[3], plain[c] += p[c];
                sum[3] += p[3];
            }
            std::uint8_t* p = &out.rgba[(std::size_t{y} * out.width + x) * 4];
            for (std::size_t c = 0; c < 3; ++c) p[c] = static_cast<std::uint8_t>(sum[3] ? (sum[c] + sum[3] / 2) / sum[3] : plain[c] / 4);
            p[3] = static_cast<std::uint8_t>((sum[3] + 2) / 4);
        }
    return out;
}

Image resized(const Image& in, std::uint32_t width, std::uint32_t height) {
    if (in.width == width && in.height == height) return in;
    // Halve while the step is large, then blend neighbours.
    Image source = in;
    while (source.width >= 2 * width && source.height >= 2 * height) source = half_size(source);
    Image out{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            const float fx = std::clamp((float(x) + 0.5f) * float(source.width) / float(width) - 0.5f, 0.f, float(source.width - 1));
            const float fy = std::clamp((float(y) + 0.5f) * float(source.height) / float(height) - 0.5f, 0.f, float(source.height - 1));
            const auto x0 = std::uint32_t(fx), y0 = std::uint32_t(fy), x1 = std::min(x0 + 1, source.width - 1), y1 = std::min(y0 + 1, source.height - 1);
            const float ax = fx - float(x0), ay = fy - float(y0);
            const auto at = [&](std::uint32_t px, std::uint32_t py, std::size_t c) { return float(source.rgba[(std::size_t{py} * source.width + px) * 4 + c]); };
            for (std::size_t c = 0; c < 4; ++c)
                out.rgba[(std::size_t{y} * width + x) * 4 + c] = static_cast<std::uint8_t>(
                    (at(x0, y0, c) * (1 - ax) + at(x1, y0, c) * ax) * (1 - ay) + (at(x0, y1, c) * (1 - ax) + at(x1, y1, c) * ax) * ay + 0.5f);
        }
    return out;
}

Image power_of_two(const Image& in, std::uint32_t limit) {
    const auto nearest = [&](std::uint32_t v) {
        const std::uint32_t low = std::bit_floor(v), high = low * 2;
        return std::min(limit, std::uint64_t{v} * v > std::uint64_t{low} * high ? high : low);
    };
    return resized(in, nearest(in.width), nearest(in.height));
}

// ---- block compression -----------------------------------------------------------------------------------------------
namespace {
using Color = std::array<float, 3>;
std::uint16_t to_565(const Color& c) {
    const auto part = [](float v, int full) { return std::uint16_t(std::clamp(int(v * float(full) / 255 + 0.5f), 0, full)); };
    return static_cast<std::uint16_t>(part(c[0], 31) << 11 | part(c[1], 63) << 5 | part(c[2], 31));
}
Color from_565(std::uint16_t v) {
    const int r = v >> 11, g = v >> 5 & 63, b = v & 31;
    return {float(r << 3 | r >> 2), float(g << 2 | g >> 4), float(b << 3 | b >> 2)};
}

struct ColorBlock {
    std::uint16_t a = 0, b = 0;
    std::uint32_t indices = 0;
    float error = 0;
};
// The best index for each pixel. With `holes` the block has three colours and transparent pixels.
ColorBlock choose(std::uint16_t a, std::uint16_t b, const std::array<Color, 16>& pixels, std::uint32_t hidden, bool holes) {
    ColorBlock block{a, b, 0, 0};
    const bool four = !holes;
    if (four ? a < b : a > b) std::swap(block.a, block.b);
    if (four && a == b) { // would mean three colours in DXT1; index 0 is right in both
        for (std::size_t i = 0; i < 16; ++i)
            for (std::size_t c = 0; c < 3; ++c) block.error += (pixels[i][c] - from_565(a)[c]) * (pixels[i][c] - from_565(a)[c]);
        return block;
    }
    std::array<Color, 4> ramp{from_565(block.a), from_565(block.b), {}, {}};
    for (std::size_t c = 0; c < 3; ++c) {
        ramp[2][c] = four ? (2 * ramp[0][c] + ramp[1][c]) / 3 : (ramp[0][c] + ramp[1][c]) / 2;
        ramp[3][c] = (ramp[0][c] + 2 * ramp[1][c]) / 3;
    }
    for (std::size_t i = 0; i < 16; ++i) {
        if (hidden >> i & 1) {
            block.indices |= 3u << 2 * i;
            continue;
        }
        float best = 1e30f;
        std::uint32_t index = 0;
        for (std::uint32_t k = 0; k < (four ? 4u : 3u); ++k) {
            float d = 0;
            for (std::size_t c = 0; c < 3; ++c) d += (pixels[i][c] - ramp[k][c]) * (pixels[i][c] - ramp[k][c]);
            if (d < best) best = d, index = k;
        }
        block.error += best;
        block.indices |= index << 2 * i;
    }
    return block;
}

ColorBlock color_block(const std::array<std::uint8_t, 64>& rgba, bool holes) {
    std::array<Color, 16> pixels{};
    std::uint32_t hidden = 0;
    Color mean{}, low{255, 255, 255}, high{};
    float count = 0;
    for (std::size_t i = 0; i < 16; ++i) {
        for (std::size_t c = 0; c < 3; ++c) pixels[i][c] = rgba[4 * i + c];
        if (holes && rgba[4 * i + 3] < 128) {
            hidden |= 1u << i;
            continue;
        }
        count += 1;
        for (std::size_t c = 0; c < 3; ++c) mean[c] += pixels[i][c], low[c] = std::min(low[c], pixels[i][c]), high[c] = std::max(high[c], pixels[i][c]);
    }
    if (count == 0) return {0, 0, 0xffffffff, 0};
    for (float& m : mean) m /= count;
    if (low == high) return choose(to_565(low), to_565(low), pixels, hidden, hidden != 0);
    // The main axis of the colours by repeated multiplication with their covariance.
    std::array<Color, 3> covariance{};
    for (std::size_t i = 0; i < 16; ++i) {
        if (hidden >> i & 1) continue;
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c) covariance[r][c] += (pixels[i][r] - mean[r]) * (pixels[i][c] - mean[c]);
    }
    Color axis{high[0] - low[0], high[1] - low[1], high[2] - low[2]};
    for (int round = 0; round < 6; ++round) {
        Color next{};
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c) next[r] += covariance[r][c] * axis[c];
        const float length = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
        if (length < 1e-6f) break;
        for (std::size_t c = 0; c < 3; ++c) axis[c] = next[c] / length;
    }
    const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    for (float& a : axis) a /= length;
    float first = 1e30f, last = -1e30f;
    for (std::size_t i = 0; i < 16; ++i) {
        if (hidden >> i & 1) continue;
        float t = 0;
        for (std::size_t c = 0; c < 3; ++c) t += (pixels[i][c] - mean[c]) * axis[c];
        first = std::min(first, t), last = std::max(last, t);
    }
    const auto on_axis = [&](float t) { return Color{mean[0] + axis[0] * t, mean[1] + axis[1] * t, mean[2] + axis[2] * t}; };
    ColorBlock best = choose(to_565(on_axis(last)), to_565(on_axis(first)), pixels, hidden, hidden != 0);
    // Then the ends that fit the chosen indices best, by least squares.
    for (int round = 0; round < 3; ++round) {
        static constexpr float four[] = {1, 0, 2 / 3.f, 1 / 3.f}, three[] = {1, 0, 0.5f, 0};
        float aa = 0, ab = 0, bb = 0;
        Color ax{}, bx{};
        for (std::size_t i = 0; i < 16; ++i) {
            if (hidden >> i & 1) continue;
            const float w = (hidden ? three : four)[best.indices >> 2 * i & 3];
            aa += w * w, ab += w * (1 - w), bb += (1 - w) * (1 - w);
            for (std::size_t c = 0; c < 3; ++c) ax[c] += w * pixels[i][c], bx[c] += (1 - w) * pixels[i][c];
        }
        const float det = aa * bb - ab * ab;
        if (std::abs(det) < 1e-4f) break;
        Color a{}, b{};
        for (std::size_t c = 0; c < 3; ++c) a[c] = (ax[c] * bb - bx[c] * ab) / det, b[c] = (bx[c] * aa - ax[c] * ab) / det;
        const ColorBlock next = choose(to_565(a), to_565(b), pixels, hidden, hidden != 0);
        if (next.error >= best.error) break;
        best = next;
    }
    return best;
}

std::uint64_t alpha_block(const std::array<std::uint8_t, 64>& rgba) { // DXT5 with eight steps
    int low = 255, high = 0;
    for (std::size_t i = 0; i < 16; ++i) low = std::min<int>(low, rgba[4 * i + 3]), high = std::max<int>(high, rgba[4 * i + 3]);
    std::uint64_t block = std::uint64_t(high) | std::uint64_t(low) << 8;
    if (low == high) return block;
    std::array<int, 8> ramp{high, low};
    for (int k = 1; k < 7; ++k) ramp[std::size_t(k + 1)] = ((7 - k) * high + k * low) / 7;
    for (std::size_t i = 0; i < 16; ++i) {
        std::uint64_t index = 0;
        int best = 256;
        for (std::size_t k = 0; k < 8; ++k)
            if (const int d = std::abs(rgba[4 * i + 3] - ramp[k]); d < best) best = d, index = k;
        block |= index << (16 + 3 * i);
    }
    return block;
}
} // namespace

Picture compress(const Image& image, PixelFormat format) {
    Picture out{format, image.width, image.height, {}, {}};
    out.pixels.reserve(picture_size(format, image.width, image.height));
    const auto put = [&](auto value) {
        const auto raw = std::bit_cast<std::array<std::uint8_t, sizeof(value)>>(value);
        out.pixels.insert(out.pixels.end(), raw.begin(), raw.end());
    };
    std::array<std::uint8_t, 64> block{};
    for (std::uint32_t y = 0; y < image.height; y += 4)
        for (std::uint32_t x = 0; x < image.width; x += 4) {
            for (std::uint32_t i = 0; i < 16; ++i)
                std::copy_n(&image.rgba[(std::size_t{std::min(y + i / 4, image.height - 1)} * image.width + std::min(x + i % 4, image.width - 1)) * 4], 4, &block[4 * i]);
            if (format == PixelFormat::Dxt5) put(alpha_block(block));
            if (format == PixelFormat::Dxt3) {
                std::uint64_t alpha = 0;
                for (std::size_t i = 0; i < 16; ++i) alpha |= std::uint64_t((block[4 * i + 3] * 15 + 127) / 255) << 4 * i;
                put(alpha);
            }
            const ColorBlock c = color_block(block, format == PixelFormat::Dxt1);
            put(c.a), put(c.b), put(c.indices);
        }
    return out;
}
} // namespace xmn::editor
