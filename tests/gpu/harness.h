#pragma once
// Runs one test body against the Vulkan and the OpenGL implementation of gpu::Device.
//
// Without XMN_TEST_HARDWARE=1 only software drivers are used: lavapipe ($LVP_ICD or /usr/share/vulkan/icd.d/lvp_icd*.json) and
// llvmpipe. A missing driver skips the test, unless XMN_TEST_REQUIRE names the interface ("vulkan", "opengl", "all").
// Hardware runs go through scripts/gpu.sh.
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "gpu/gpu.h"

namespace xmn::gpu {
// Messages of the validation layer or of GL_KHR_debug since the start (errors and warnings). A backend that has none may leave its
// function out; put it into the same source file as create_*_device.
[[gnu::weak]] uint64_t vulkan_validation_messages();
[[gnu::weak]] uint64_t opengl_validation_messages();

namespace test {
using Color = std::array<float, 4>;

struct Image {                                    // tightly packed result of read_texture
    std::vector<std::byte> bytes;
    uint32_t width = 0, height = 0;
    Format format = Format::None;
    template <class T> const T* at(uint32_t x, uint32_t y) const {
        return reinterpret_cast<const T*>(bytes.data() + (size_t(y) * width + x) * (is_depth(format) ? 4 : block_bytes(format)));
    }
    Color color(uint32_t x, uint32_t y) const;    // any uncompressed colour format to floats; depth in the first component
};

// Compares with a tolerance; prints both values.
::testing::AssertionResult near(const Color& got, const Color& want, float tolerance = 1.01f / 255);
#define EXPECT_COLOR(got, ...) EXPECT_TRUE(::xmn::gpu::test::near((got), __VA_ARGS__))
#define ASSERT_COLOR(got, ...) ASSERT_TRUE(::xmn::gpu::test::near((got), __VA_ARGS__))

template <class T> std::span<const std::byte> bytes_of(const T& v) { return std::as_bytes(std::span<const T, 1>(&v, 1)); } // plain values and arrays

class GpuTest : public ::testing::TestWithParam<Api> {
protected:
    void SetUp() override;                        // begin_frame
    void TearDown() override;                     // end_frame, then no validation message may have appeared
    Device& dev() { return *device_; }
    bool vulkan() const { return GetParam() == Api::Vulkan; }

    Ref<Texture> make_target(uint32_t width, uint32_t height, Format = Format::RGBA8, uint32_t samples = 1);
    Ref<Texture> make_texture(uint32_t width, uint32_t height, Format, std::span<const std::byte>); // one level
    Ref<Texture> make_texture(const TextureDesc&);
    Ref<Buffer> make_buffer(const BufferDesc&, std::span<const std::byte> = {});
    // Compiled once per process and interface.
    Ref<Program> program(std::string_view vertex, std::string_view fragment);
    Ref<Program> compute(std::string_view source);
    Image read(Texture*, uint32_t level = 0, uint32_t layer = 0);
    Color pixel(Texture* t, uint32_t x, uint32_t y) { return read(t).color(x, y); }

    // Pass with one colour target and optionally a depth target.
    void begin(Texture* color, Load = Load::Clear, Color clear = {0, 0, 0, 0}, Texture* depth = nullptr, Load depth_load = Load::Clear, float clear_depth = 1);
    // Rectangle in clip space at depth z with one colour; `state` gives everything but the program and the attributes.
    void rectangle(float x0, float y0, float x1, float y1, Color color, float z = 0.5f, PipelineDesc state = {});
    // The whole target through a fragment shader that sees `in vec2 uv` (0,0 at the top left).
    void full_screen(std::string_view fragment, PipelineDesc state = {});
    // Draws `t` over a new RGBA32F target of the given size and returns it.
    Image sample(Texture* t, const SamplerDesc&, uint32_t width, uint32_t height, std::string_view expression = "texture(t, uv)",
                 std::string_view type = "sampler2D", bool srgb = false);
    uint64_t messages_ = 0;                       // that are allowed; TearDown compares
private:
    Device* device_ = nullptr;
};

// Vertex shader of full_screen(): writes uv.
extern const char* const kFullScreen;

// Creates a device of its own with the settings of the harness; null and a reason when the driver is not there.
std::unique_ptr<Device> open_device(Api, DeviceDesc, std::string& error);
bool software_only();                             // XMN_TEST_HARDWARE is not set
uint64_t validation_messages(Api);
std::string api_name(const ::testing::TestParamInfo<Api>&);

#define XMN_GPU_TESTS(suite) \
    INSTANTIATE_TEST_SUITE_P(Both, suite, ::testing::Values(::xmn::gpu::Api::Vulkan, ::xmn::gpu::Api::OpenGL), ::xmn::gpu::test::api_name)
} // namespace test
} // namespace xmn::gpu
