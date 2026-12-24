#include "d3d9/formats.h"
#include <cstring>

namespace xmn::d3d9 {
namespace {
using G = gpu::Format;
using S = gpu::Swizzle;
constexpr std::array<S, 4> kRgb1{S::R, S::G, S::B, S::One}, kLum{S::R, S::R, S::R, S::One}, kLumAlpha{S::R, S::R, S::R, S::G}, kAlpha{S::Zero, S::Zero, S::Zero, S::R},
    kRed{S::R, S::One, S::One, S::One}, kRg{S::R, S::G, S::One, S::One}, kRgba{S::R, S::G, S::B, S::A};
constexpr FormatInfo kFormats[] = {
    {F_A8R8G8B8, G::BGRA8, 4, false, Convert::None, kRgba, true},
    {F_X8R8G8B8, G::BGRA8, 4, false, Convert::X8R8G8B8, kRgb1, true},
    {F_A8B8G8R8, G::RGBA8, 4, false, Convert::None, kRgba, true},
    {F_X8B8G8R8, G::RGBA8, 4, false, Convert::X8R8G8B8, kRgb1, true},
    {F_R8G8B8, G::BGRA8, 3, false, Convert::R8G8B8, kRgb1},
    {F_R5G6B5, G::BGRA8, 2, false, Convert::R5G6B5, kRgb1, true},
    {F_X1R5G5B5, G::BGRA8, 2, false, Convert::X1R5G5B5, kRgb1, true},
    {F_A1R5G5B5, G::BGRA8, 2, false, Convert::A1R5G5B5, kRgba, true},
    {F_X4R4G4B4, G::BGRA8, 2, false, Convert::X4R4G4B4, kRgb1},
    {F_A4R4G4B4, G::BGRA8, 2, false, Convert::A4R4G4B4, kRgba},
    {F_R3G3B2, G::BGRA8, 1, false, Convert::R3G3B2, kRgb1},
    {F_A2B10G10R10, G::RGB10A2, 4, false, Convert::None, kRgba, true},
    {F_A8, G::R8, 1, false, Convert::None, kAlpha},
    {F_L8, G::R8, 1, false, Convert::None, kLum},
    {F_A8L8, G::RG8, 2, false, Convert::None, kLumAlpha},
    {F_A4L4, G::RG8, 1, false, Convert::A4L4, kLumAlpha},
    {F_L16, G::R16, 2, false, Convert::None, kLum},
    {F_G16R16, G::RG16, 4, false, Convert::None, kRg, true},
    {F_A16B16G16R16, G::RGBA16, 8, false, Convert::None, kRgba, true},
    {F_V8U8, G::RG8S, 2, false, Convert::None, kRg},
    {F_L6V5U5, G::RGBA8S, 2, false, Convert::L6V5U5, kRgb1},
    {F_X8L8V8U8, G::RGBA8S, 4, false, Convert::X8L8V8U8, kRgb1},
    {F_Q8W8V8U8, G::RGBA8S, 4, false, Convert::None, kRgba},
    {F_V16U16, G::RG16S, 4, false, Convert::None, kRg},
    {F_Q16W16V16U16, G::RGBA16S, 8, false, Convert::None, kRgba},
    {F_R16F, G::R16F, 2, false, Convert::None, kRed, true},
    {F_G16R16F, G::RG16F, 4, false, Convert::None, kRg, true},
    {F_A16B16G16R16F, G::RGBA16F, 8, false, Convert::None, kRgba, true},
    {F_R32F, G::R32F, 4, false, Convert::None, kRed, true},
    {F_G32R32F, G::RG32F, 8, false, Convert::None, kRg, true},
    {F_A32B32G32R32F, G::RGBA32F, 16, false, Convert::None, kRgba, true},
    {F_DXT1, G::BC1, 8, true}, {F_DXT2, G::BC2, 16, true}, {F_DXT3, G::BC2, 16, true}, {F_DXT4, G::BC3, 16, true}, {F_DXT5, G::BC3, 16, true},
    {F_D16, G::D16, 2, false, Convert::None, kLum, false, true}, {F_D16_LOCKABLE, G::D16, 2, false, Convert::None, kLum, false, true},
    {F_D24S8, G::D24S8, 4, false, Convert::None, kLum, false, true, true}, {F_D24X8, G::D24S8, 4, false, Convert::None, kLum, false, true},
    {F_D32, G::D32F, 4, false, Convert::None, kLum, false, true}, {F_D32F_LOCKABLE, G::D32F, 4, false, Convert::None, kLum, false, true},
};
constexpr uint32_t up5(uint32_t v) { return v << 3 | v >> 2; }
constexpr uint32_t up6(uint32_t v) { return v << 2 | v >> 4; }
constexpr uint32_t bgra(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return b | g << 8 | r << 16 | a << 24; }
uint32_t texel(Convert c, const uint8_t* p) {
    const uint32_t v = p[0] | uint32_t(p[1]) << 8;
    switch (c) {
    case Convert::R5G6B5: return bgra(up5(v >> 11), up6(v >> 5 & 63), up5(v & 31), 255);
    case Convert::X1R5G5B5: return bgra(up5(v >> 10 & 31), up5(v >> 5 & 31), up5(v & 31), 255);
    case Convert::A1R5G5B5: return bgra(up5(v >> 10 & 31), up5(v >> 5 & 31), up5(v & 31), v >> 15 ? 255 : 0);
    case Convert::X4R4G4B4: return bgra((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, 255);
    case Convert::A4R4G4B4: return bgra((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, (v >> 12) * 17);
    case Convert::L6V5U5: { // signed u, v and unsigned l, as signed bytes
        const auto s5 = [](uint32_t x) { const int i = int(x << 27) >> 27; return uint32_t(uint8_t(int8_t(i < -15 ? -127 : i * 127 / 15))); };
        return s5(v & 31) | s5(v >> 5 & 31) << 8 | ((v >> 10) * 127 / 63) << 16 | 127u << 24;
    }
    default: return 0;
    }
}
} // namespace

const FormatInfo* format_info(uint32_t f) {
    for (const auto& i : kFormats) if (i.d3d == f) return &i;
    return nullptr;
}
Layout level_layout(const FormatInfo& f, uint32_t w, uint32_t h) {
    Layout l;
    if (f.compressed) { l.pitch = (w + 3) / 4 * f.bytes; l.rows = (h + 3) / 4; }
    else { l.pitch = (w * f.bytes + 3) & ~3u; l.rows = h; }
    l.slice = l.pitch * l.rows;
    return l;
}
uint32_t convert_rows(const FormatInfo& f, const std::byte* from, uint32_t pitch, uint32_t width, uint32_t height, uint32_t depth, uint32_t slice, std::vector<std::byte>& out) {
    const uint32_t rows = f.compressed ? (height + 3) / 4 : height;
    const uint32_t row_bytes = f.compressed ? (width + 3) / 4 * f.bytes : width * gpu::block_bytes(f.gpu);
    const size_t base = out.size();
    out.resize(base + size_t(row_bytes) * rows * depth);
    std::byte* to = out.data() + base;
    for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < rows; ++y, to += row_bytes) {
        const auto* p = reinterpret_cast<const uint8_t*>(from + size_t(z) * slice + size_t(y) * pitch);
        auto* d32 = reinterpret_cast<uint32_t*>(to);
        auto* d8 = reinterpret_cast<uint8_t*>(to);
        switch (f.convert) {
        case Convert::None: std::memcpy(to, p, row_bytes); break;
        case Convert::X8R8G8B8: for (uint32_t x = 0; x < width; ++x) { uint32_t v; std::memcpy(&v, p + x * 4, 4); d32[x] = v | 0xff000000; } break;
        case Convert::R8G8B8: for (uint32_t x = 0; x < width; ++x, p += 3) d32[x] = p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | 0xff000000; break;
        case Convert::R3G3B2: for (uint32_t x = 0; x < width; ++x) d32[x] = bgra((p[x] >> 5) * 255u / 7, (p[x] >> 2 & 7) * 255u / 7, (p[x] & 3) * 85u, 255); break;
        case Convert::A4L4: for (uint32_t x = 0; x < width; ++x) { d8[x * 2] = uint8_t((p[x] & 15) * 17); d8[x * 2 + 1] = uint8_t((p[x] >> 4) * 17); } break;
        case Convert::X8L8V8U8: for (uint32_t x = 0; x < width; ++x, p += 4) d32[x] = p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2] >> 1) << 16 | 127u << 24; break;
        default: for (uint32_t x = 0; x < width; ++x) d32[x] = texel(f.convert, p + x * 2);
        }
    }
    return row_bytes;
}
} // namespace xmn::d3d9
