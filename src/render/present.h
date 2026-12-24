#pragma once
// Puts the finished picture into the window: centred, whole pixels, black bars where the shapes differ.
#include "gpu/gpu.h"
#include "render/renderer.h"
#include <array>

namespace xmn::render {
// The largest rectangle with the picture's shape inside the window. A gap of a pixel or two that only comes from rounding is
// filled, so that a picture made for the window covers it.
PictureRect fit_picture(int window_width, int window_height, int width, int height);

class Presenter {
public:
    using Ramp = std::array<uint16_t, 768>;        // 256 values each for red, green, blue
    void reset() { program_ = {}; table_ = {}; }   // device lost
    // Outside passes. Same size: texel for texel. Larger: bilinear. Smaller: the average of the covered texels in linear light.
    // The ramp applies to the picture, not to the bars; null: none.
    void draw(gpu::Device&, gpu::Texture* picture, gpu::Texture* window, const PictureRect&, const Ramp*);
private:
    gpu::Ref<gpu::Program> program_;
    gpu::Ref<gpu::Texture> table_;                 // 256 x 1, holds ramp_
    Ramp ramp_{};
};
} // namespace xmn::render
