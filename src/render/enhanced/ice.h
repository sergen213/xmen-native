#pragma once
// Ice: Iceman's slide and frozen things. The game draws them as solid, painted surfaces. Here they are drawn after the solid scene,
// with the game's vertex shader and a few lines at the end of its pixel shader: what is behind shows through, bent and tinted; the
// edge reflects more than the middle (Fresnel); lamps leave highlights. The game's own colours stay as the frost on the surface.
#include "gpu/gpu.h"
#include "render/enhanced/geometry.h"
#include <string_view>

namespace xmn::render::enhanced {
constexpr uint32_t kIceUniforms = 7, kIceScene = 21, kIceDistance = 22, kIceLights = 2; // slots the game's draws leave free
// For shader::inject_epilogue on a pixel stage that writes `oC0`.
std::string_view ice_declarations();
std::string_view ice_code();
struct alignas(16) IceBlock { float size[4], unproject[4], project[4], up[4], fog[4], fog_color[4]; uint32_t lights; float metre; };
IceBlock ice_block(const FrameBlock&);
} // namespace xmn::render::enhanced
