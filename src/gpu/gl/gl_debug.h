#pragma once
// What tests and benchmarks may see of the OpenGL device. `device` must come from create_opengl_device.
#include "gpu/gpu.h"

namespace xmn::gpu::gl {
struct Internals {
    uint32_t programs_from_disk = 0;
    uint32_t vertex_arrays = 0, samplers = 0, framebuffers = 0;
    std::array<float, 3> depth_units{}; // measured size of one polygon offset unit: 16 bit, 24 bit, float
};
Internals internals(const Device& device);
} // namespace xmn::gpu::gl

namespace xmn::gpu {
uint64_t opengl_validation_messages(); // KHR_debug errors since the program started; needs DeviceDesc::validation
}
