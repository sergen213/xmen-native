#include "render/picture.h"
#include "core/log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::render {
namespace {
float half(uint16_t h) {
    const uint32_t sign = h >> 15, exponent = h >> 10 & 31, fraction = h & 1023;
    const float v = exponent == 0 ? std::ldexp(float(fraction), -24) : exponent == 31 ? 65504.f : std::ldexp(float(fraction | 1024), int(exponent) - 25);
    return sign ? -v : v;
}
uint8_t unorm(float v) { return uint8_t(std::lround(std::clamp(std::isnan(v) ? 0.f : v, 0.f, 1.f) * 255)); }
template <class T> T load(const std::byte* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
} // namespace

Picture to_picture(std::span<const std::byte> bytes, uint32_t width, uint32_t height, gpu::Format format, bool keep_alpha) {
    using gpu::Format;
    Picture out{width, height, {}};
    const bool depth = gpu::is_depth(format);
    const size_t count = size_t(width) * height, texel = depth ? 4 : gpu::block_bytes(format);
    if (gpu::is_compressed(format) || texel == 0 || bytes.size() < count * texel) return out;
    out.rgba.resize(count * 4, 255);
    float low = 1, high = 0;
    if (depth)
        for (size_t n = 0; n < count; ++n) {
            const float z = load<float>(bytes.data() + n * 4);
            if (z < 1) { low = std::min(low, z); high = std::max(high, z); }
        }
    for (size_t n = 0; n < count; ++n) {
        const std::byte* p = bytes.data() + n * texel;
        uint8_t* o = out.rgba.data() + n * 4;
        const auto grey = [&](float v) { o[0] = o[1] = o[2] = unorm(v); };
        const auto floats = [&](int channels, auto get) { for (int c = 0; c < channels; ++c) o[c] = unorm(get(c)); for (int c = channels; c < 3; ++c) o[c] = 0; };
        if (depth) {
            const float z = load<float>(p);
            grey(z >= 1 || high <= low ? 1 : 0.9f * (z - low) / (high - low));
            continue;
        }
        switch (format) {
        case Format::BGRA8: o[0] = uint8_t(p[2]); o[1] = uint8_t(p[1]); o[2] = uint8_t(p[0]); o[3] = uint8_t(p[3]); break;
        case Format::RGBA8: std::memcpy(o, p, 4); break;
        case Format::R8: o[0] = o[1] = o[2] = uint8_t(p[0]); break;
        case Format::RG8: o[0] = uint8_t(p[0]); o[1] = uint8_t(p[1]); o[2] = 0; break;
        case Format::RGB10A2: { const uint32_t v = load<uint32_t>(p); for (int c = 0; c < 3; ++c) o[c] = uint8_t((v >> (10 * c) & 1023) >> 2); o[3] = uint8_t((v >> 30) * 85); break; }
        case Format::RG8S: case Format::RGBA8S: floats(format == Format::RG8S ? 2 : 4, [&](int c) { return float(int8_t(p[c])) / 254 + 0.5f; }); break;
        case Format::R16: grey(float(load<uint16_t>(p)) / 65535); break;
        case Format::RG16: case Format::RGBA16: floats(format == Format::RG16 ? 2 : 4, [&](int c) { return float(load<uint16_t>(p + 2 * c)) / 65535; }); break;
        case Format::RG16S: case Format::RGBA16S: floats(format == Format::RG16S ? 2 : 4, [&](int c) { return float(load<int16_t>(p + 2 * c)) / 65534 + 0.5f; }); break;
        case Format::R16F: grey(half(load<uint16_t>(p))); break;
        case Format::RG16F: case Format::RGBA16F: floats(format == Format::RG16F ? 2 : 4, [&](int c) { return half(load<uint16_t>(p + 2 * c)); }); break;
        case Format::R32F: grey(load<float>(p)); break;
        case Format::RG32F: case Format::RGBA32F: floats(format == Format::RG32F ? 2 : 4, [&](int c) { return load<float>(p + 4 * c); }); break;
        default: out.rgba.clear(); return out;
        }
        if (!keep_alpha) o[3] = 255;
    }
    return out;
}

bool save_png(const Picture& picture, const std::filesystem::path& path) {
    if (picture.rgba.empty()) return false;
    std::error_code ignored;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ignored);
    SDL_Surface* s = SDL_CreateSurfaceFrom(int(picture.width), int(picture.height), SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(picture.rgba.data()), int(picture.width * 4));
    const bool ok = s && SDL_SavePNG(s, path.c_str());
    if (!ok) log::warn(log::Cat::Renderer, "cannot write {}: {}", path.string(), SDL_GetError());
    SDL_DestroySurface(s);
    return ok;
}
} // namespace xmn::render
