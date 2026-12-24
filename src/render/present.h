#pragma once
// Puts the finished picture into the window: centred, whole pixels, black bars where the shapes differ.
#include "gpu/gpu.h"
#include "render/renderer.h"
#include <array>

namespace xmn::render {
// The largest rectangle with the picture's shape inside the window. A gap of a pixel or two that only comes from rounding is
// filled, so that a picture made for the window covers it.
PictureRect fit_picture(int window_width, int window_height, int width, int height);

// GLSL: linear light (1.0 = 80 cd/m2, BT.709 colours) as the window wants it; space: gpu::ColorSpace.
inline constexpr const char* kToWindow = R"(
vec3 to_window(vec3 light, int space) {
    if (space != 2) return light;
    vec3 y = pow(clamp(mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956) * light * 0.008, 0.0, 1.0), vec3(0.1593017578125)); // of 10000 cd/m2
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375));
}
)";

class Presenter {
public:
    using Ramp = std::array<uint16_t, 768>;        // 256 values each for red, green, blue
    void reset() { program_ = {}; table_ = {}; }   // device lost
    // Outside passes. Same size: texel for texel. Larger: bilinear. Smaller: the average of the covered texels in linear light.
    // The ramp applies to the picture, not to the bars; null: none.
    // space: what the window wants. Unless that is Srgb, the picture holds linear light (Pipeline::hdr_light) and there is no ramp.
    void draw(gpu::Device&, gpu::Texture* picture, gpu::Texture* window, const PictureRect&, const Ramp*, gpu::ColorSpace space = gpu::ColorSpace::Srgb);
private:
    gpu::Ref<gpu::Program> program_;
    gpu::Ref<gpu::Texture> table_;                 // 256 x 1, holds ramp_
    Ramp ramp_{};
};
} // namespace xmn::render
