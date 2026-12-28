#include "editor/picture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace xmn::editor {
using namespace formats;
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
