#pragma once
// Read-back texture data as pictures.
#include "gpu/gpu.h"
#include <filesystem>
#include <vector>

namespace xmn::render {
struct Picture {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;                     // empty: the format has no sensible picture
};
// `bytes` as Device::read_texture returns them. Values are clamped to 0..1; depth is stretched to its own range.
Picture to_picture(std::span<const std::byte> bytes, uint32_t width, uint32_t height, gpu::Format, bool keep_alpha);
bool save_png(const Picture&, const std::filesystem::path&);
} // namespace xmn::render
