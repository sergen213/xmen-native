#pragma once
// Soft particles: smoke and fire that fade out where they touch something, instead of ending in a hard line. The game's own pixel
// shader is kept; a few lines at its end compare the depth of the pixel with that of the scene behind it.
#include "gpu/gpu.h"
#include "render/enhanced/geometry.h"
#include <optional>
#include <string>
#include <string_view>

namespace xmn::render::enhanced {
enum class SoftBlend : uint8_t {
    Alpha,                                         // colour is multiplied by alpha when blended: fade alpha
    Add,                                           // colour is added as it is: fade colour and alpha
    Multiply,                                      // colour darkens what is behind it: fade towards white
};
// How a draw with this blending has to fade; nothing when it cannot (opaque, or an unusual equation).
std::optional<SoftBlend> soft_blend(const gpu::BlendTarget&);

constexpr uint32_t kSoftTexture = 20, kSoftUniforms = 6; // slots the game's draws leave free
// For shader::inject_epilogue on a pixel stage that writes `oC0`.
std::string_view soft_declarations();
std::string soft_code(SoftBlend);

struct alignas(16) SoftBlock { float depth[4]; };  // as FrameBlock::depth; z: 1 / length of the fade
SoftBlock soft_block(const FrameBlock&, float metres = 0.5f);
} // namespace xmn::render::enhanced
