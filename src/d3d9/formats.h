#pragma once
#include "d3d9/frame.h"
#include "d3d9/types.h"
#include "gpu/gpu.h"
#include <cstddef>

namespace xmn::d3d9 {
enum class Convert : uint8_t { None, X8R8G8B8, R8G8B8, R5G6B5, X1R5G5B5, A1R5G5B5, X4R4G4B4, A4R4G4B4, R3G3B2, A4L4, L6V5U5, X8L8V8U8 };
struct FormatInfo {
    uint32_t d3d = 0;
    gpu::Format gpu = gpu::Format::None;
    uint8_t bytes = 0;                       // of the guest's data: per texel, or per 4x4 block
    bool compressed = false;
    Convert convert = Convert::None;
    std::array<gpu::Swizzle, 4> swizzle{gpu::Swizzle::R, gpu::Swizzle::G, gpu::Swizzle::B, gpu::Swizzle::A};
    bool renderable = false, depth = false, stencil = false;
};
const FormatInfo* format_info(uint32_t d3d_format);     // null: unknown

// Render targets without alpha read as opaque, whatever the gpu format has there.
inline bool has_alpha(const FormatInfo& f) { return f.swizzle[3] != gpu::Swizzle::One; }

struct Layout { uint32_t pitch = 0, rows = 0, slice = 0; };   // of guest memory for one level
Layout level_layout(const FormatInfo&, uint32_t width, uint32_t height);

// Converts a block of guest texels (rows of `pitch` bytes) to the gpu format; returns the row pitch of the result.
uint32_t convert_rows(const FormatInfo&, const std::byte* from, uint32_t pitch, uint32_t width, uint32_t height, uint32_t depth, uint32_t slice, Bytes& out);
} // namespace xmn::d3d9
