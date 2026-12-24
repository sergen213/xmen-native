#include "harness.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <utility>

namespace xmn::gpu::test {
namespace {
struct Shared {
    std::unique_ptr<Device> device;
    std::string error;
    bool tried = false;
    std::map<std::pair<std::string, std::string>, Ref<Program>> programs;
};
Shared& shared(Api api) {
    static Shared all[2];
    Shared& s = all[api == Api::OpenGL];
    if (!s.tried) {
        s.tried = true;
        s.device = open_device(api, {.window = nullptr, .cache_dir = {}, .gpu = {}, .vsync = false, .validation = true}, s.error);
    }
    return s;
}

class CloseDevices : public ::testing::Environment {
    void TearDown() override {
        for (const Api api : {Api::Vulkan, Api::OpenGL}) {
            Shared& s = shared(api);
            if (!s.device) continue;
            const uint64_t before = validation_messages(api);
            s.programs.clear();
            s.device.reset();                     // leaks are validation messages of vkDestroyDevice
            EXPECT_EQ(validation_messages(api), before) << "objects left when the device was closed";
        }
    }
};

float half(uint16_t h) {
    const int exponent = h >> 10 & 31;
    const float mantissa = float(h & 1023);
    const float v = exponent == 0 ? std::ldexp(mantissa, -24) : exponent == 31 ? (mantissa != 0 ? NAN : INFINITY) : std::ldexp(mantissa + 1024, exponent - 25);
    return h & 0x8000 ? -v : v;
}
float small_float(uint32_t bits, int mantissa_bits) {
    const uint32_t exponent = bits >> mantissa_bits, mantissa = bits & ((1u << mantissa_bits) - 1);
    return exponent == 0 ? std::ldexp(float(mantissa), -14 - mantissa_bits) : std::ldexp(float(mantissa + (1u << mantissa_bits)), int(exponent) - 15 - mantissa_bits);
}
} // namespace

const char* const kFullScreen = R"(
layout(location = 0) out vec2 uv;
void main() {
    vec2 p = vec2((VERTEX_INDEX & 1) * 4 - 1, (VERTEX_INDEX >> 1) * 4 - 1);
    uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    gl_Position = vec4(p, 0.5, 1);
})";

bool software_only() {
    static const bool only = [] { const char* v = std::getenv("XMN_TEST_HARDWARE"); return !v || *v != '1'; }();
    return only;
}
uint64_t validation_messages(Api api) {
    if (api == Api::Vulkan) return vulkan_validation_messages ? vulkan_validation_messages() : 0;
    return opengl_validation_messages ? opengl_validation_messages() : 0;
}
std::string api_name(const ::testing::TestParamInfo<Api>& i) { return i.param == Api::Vulkan ? "Vulkan" : "OpenGL"; }

std::unique_ptr<Device> open_device(Api api, DeviceDesc d, std::string& error) {
    if (const char* only = std::getenv("XMN_TEST_API"); only && std::string_view(only) != (api == Api::Vulkan ? "vulkan" : "opengl")) {
        error = "not selected by XMN_TEST_API";
        return nullptr;
    }
    if (api == Api::Vulkan && software_only() && !std::getenv("XMN_TEST_LAVAPIPE")) {
        error = "no lavapipe driver; set LVP_ICD";
        return nullptr;
    }
    auto device = create_device(api, d, error);
    if (device && software_only() && !device->info().software) {
        error = "refusing to test on " + device->info().name + " without XMN_TEST_HARDWARE=1";
        device.reset();
    }
    return device;
}

Color Image::color(uint32_t x, uint32_t y) const {
    if (is_depth(format)) return {*at<float>(x, y), 0, 0, 1};
    const auto un8 = [&](int i) { return at<uint8_t>(x, y)[i] / 255.f; };
    const auto sn8 = [&](int i) { return std::max(at<int8_t>(x, y)[i] / 127.f, -1.f); };
    const auto un16 = [&](int i) { return at<uint16_t>(x, y)[i] / 65535.f; };
    const auto sn16 = [&](int i) { return std::max(at<int16_t>(x, y)[i] / 32767.f, -1.f); };
    const auto f16 = [&](int i) { return half(at<uint16_t>(x, y)[i]); };
    const auto f32 = [&](int i) { return at<float>(x, y)[i]; };
    const uint32_t u = block_bytes(format) >= 4 ? *at<uint32_t>(x, y) : 0;
    switch (format) {
    case Format::R8: return {un8(0), 0, 0, 1};
    case Format::RG8: return {un8(0), un8(1), 0, 1};
    case Format::RGBA8: return {un8(0), un8(1), un8(2), un8(3)};
    case Format::BGRA8: return {un8(2), un8(1), un8(0), un8(3)};
    case Format::RGB10A2: return {float(u & 1023) / 1023, float(u >> 10 & 1023) / 1023, float(u >> 20 & 1023) / 1023, float(u >> 30) / 3};
    case Format::R16: return {un16(0), 0, 0, 1};
    case Format::RG16: return {un16(0), un16(1), 0, 1};
    case Format::RGBA16: return {un16(0), un16(1), un16(2), un16(3)};
    case Format::RG8S: return {sn8(0), sn8(1), 0, 1};
    case Format::RGBA8S: return {sn8(0), sn8(1), sn8(2), sn8(3)};
    case Format::RG16S: return {sn16(0), sn16(1), 0, 1};
    case Format::RGBA16S: return {sn16(0), sn16(1), sn16(2), sn16(3)};
    case Format::R16F: return {f16(0), 0, 0, 1};
    case Format::RG16F: return {f16(0), f16(1), 0, 1};
    case Format::RGBA16F: return {f16(0), f16(1), f16(2), f16(3)};
    case Format::R32F: return {f32(0), 0, 0, 1};
    case Format::RG32F: return {f32(0), f32(1), 0, 1};
    case Format::RGBA32F: return {f32(0), f32(1), f32(2), f32(3)};
    case Format::R11G11B10F: return {small_float(u & 2047, 6), small_float(u >> 11 & 2047, 6), small_float(u >> 22, 5), 1};
    case Format::R32U: return {float(u), 0, 0, 1};
    case Format::RG32U: return {float(u), float(at<uint32_t>(x, y)[1]), 0, 1};
    default: ADD_FAILURE() << "no decoder for format " << int(format); return {};
    }
}

::testing::AssertionResult near(const Color& got, const Color& want, float tolerance) {
    for (int i = 0; i < 4; ++i)
        if (!(std::abs(got[i] - want[i]) <= tolerance))
            return ::testing::AssertionFailure() << "got (" << got[0] << ", " << got[1] << ", " << got[2] << ", " << got[3] << "), want (" << want[0] << ", " << want[1]
                                                 << ", " << want[2] << ", " << want[3] << ") within " << tolerance;
    return ::testing::AssertionSuccess();
}

void GpuTest::SetUp() {
    Shared& s = shared(GetParam());
    if (!s.device) {
        const char* require = std::getenv("XMN_TEST_REQUIRE");
        const std::string_view r = require ? require : "";
        if (r == "all" || r == (vulkan() ? "vulkan" : "opengl")) FAIL() << s.error;
        GTEST_SKIP() << s.error;
    }
    device_ = s.device.get();
    messages_ = validation_messages(GetParam());
    dev().begin_frame();
}
void GpuTest::TearDown() {
    if (!device_) return;
    dev().end_frame();
    dev().flush();
    EXPECT_FALSE(dev().lost());
    EXPECT_EQ(validation_messages(GetParam()), messages_) << "validation messages, see the log";
}

Ref<Texture> GpuTest::make_target(uint32_t width, uint32_t height, Format format, uint32_t samples) {
    return make_texture({.format = format, .width = width, .height = height, .samples = samples, .target = true, .name = "test target"});
}
Ref<Texture> GpuTest::make_texture(const TextureDesc& d) {
    Ref<Texture> t = dev().create_texture(d);
    EXPECT_TRUE(t) << dev().last_error();
    return t;
}
Ref<Texture> GpuTest::make_texture(uint32_t width, uint32_t height, Format format, std::span<const std::byte> data) {
    Ref<Texture> t = make_texture({.format = format, .width = width, .height = height, .name = "test texture"});
    const uint32_t columns = is_compressed(format) ? (width + 3) / 4 : width;
    if (t) dev().update_texture(t.get(), {.width = width, .height = height}, data, columns * block_bytes(format));
    return t;
}
Ref<Buffer> GpuTest::make_buffer(const BufferDesc& d, std::span<const std::byte> data) {
    Ref<Buffer> b = dev().create_buffer(d);
    EXPECT_TRUE(b) << dev().last_error();
    if (b && !data.empty()) dev().update_buffer(b.get(), 0, data);
    return b;
}
Ref<Program> GpuTest::program(std::string_view vertex, std::string_view fragment) {
    Ref<Program>& p = shared(GetParam()).programs[{std::string(vertex), std::string(fragment)}];
    if (!p) p = dev().create_program({vertex, fragment, "test"});
    EXPECT_TRUE(p) << dev().last_error();
    return p;
}
Ref<Program> GpuTest::compute(std::string_view source) {
    Ref<Program>& p = shared(GetParam()).programs[{"compute", std::string(source)}];
    if (!p) p = dev().create_compute({source, "test"});
    EXPECT_TRUE(p) << dev().last_error();
    return p;
}
Image GpuTest::read(Texture* t, uint32_t level, uint32_t layer) {
    const TextureDesc& d = t->desc();
    Image i{.bytes = {}, .width = std::max(1u, d.width >> level), .height = std::max(1u, d.height >> level), .format = d.format};
    const uint32_t depth = d.kind == TextureKind::Tex3D ? std::max(1u, d.depth >> level) : 1;
    i.bytes = dev().read_texture(t, {.level = level, .layer = layer, .width = i.width, .height = i.height, .depth = depth});
    const size_t blocks = is_compressed(d.format) ? size_t(i.width + 3) / 4 * ((i.height + 3) / 4) : size_t(i.width) * i.height;
    const size_t want = blocks * depth * (is_depth(d.format) ? 4 : block_bytes(d.format));
    EXPECT_EQ(i.bytes.size(), want);
    i.bytes.resize(std::max(want, i.bytes.size()));
    return i;
}

void GpuTest::begin(Texture* color, Load load, Color clear, Texture* depth, Load depth_load, float clear_depth) {
    PassDesc p;
    p.color[0] = {.texture = color, .load = load};
    p.clear_color[0] = clear;
    p.depth = {.texture = depth, .load = depth_load};
    p.stencil_load = depth_load;
    p.clear_depth = clear_depth;
    p.name = "test";
    dev().begin_pass(p);
}
void GpuTest::rectangle(float x0, float y0, float x1, float y1, Color color, float z, PipelineDesc state) {
    const float v[6][3]{{x0, y1, z}, {x1, y1, z}, {x0, y0, z}, {x1, y1, z}, {x1, y0, z}, {x0, y0, z}}; // clockwise on the screen
    const Slice vertices = dev().upload(bytes_of(v)), colors = dev().upload(bytes_of(color));
    state.program = program(R"(
        layout(location = 0) in vec3 position;
        layout(location = 1) in vec4 color;
        layout(location = 0) out vec4 c;
        void main() { c = color; gl_Position = vec4(position, 1); })",
        "layout(location = 0) in vec4 c; layout(location = 0) out vec4 o; void main() { o = c; }").get();
    state.attributes[0] = {0, 0, VertexFormat::Float3, 0};
    state.attributes[1] = {1, 1, VertexFormat::Float4, 0};
    state.attribute_count = 2;
    state.strides = {12, 0};
    dev().set_pipeline(state);
    dev().set_vertex_buffer(0, vertices.buffer, vertices.offset);
    dev().set_vertex_buffer(1, colors.buffer, colors.offset);
    dev().draw(0, 6);
}
void GpuTest::full_screen(std::string_view fragment, PipelineDesc state) {
    state.program = program(kFullScreen, fragment).get();
    dev().set_pipeline(state);
    dev().draw(0, 3);
}
Image GpuTest::sample(Texture* t, const SamplerDesc& s, uint32_t width, uint32_t height, std::string_view expression, std::string_view type, bool srgb) {
    Ref<Texture> to = make_target(width, height, Format::RGBA32F);
    begin(to.get(), Load::Discard);
    dev().set_texture(0, t, s, srgb);
    full_screen("layout(XMN_TEX(0)) uniform " + std::string(type) + " t; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { o = vec4(" +
                std::string(expression) + "); }");
    dev().end_pass();
    return read(to.get());
}
} // namespace xmn::gpu::test

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    ::testing::InitGoogleTest(&argc, argv);
    setenv("SDL_VIDEO_DRIVER", "offscreen", 0);   // a test never opens a window on the desktop
    if (xmn::gpu::test::software_only()) {
        std::string icd = std::getenv("LVP_ICD") ? std::getenv("LVP_ICD") : "";
        std::error_code ec;
        if (icd.empty())
            for (const auto& e : fs::directory_iterator("/usr/share/vulkan/icd.d", ec))
                if (e.path().filename().string().starts_with("lvp_icd")) icd = e.path();
        if (!icd.empty() && fs::exists(icd, ec)) {
            setenv("VK_DRIVER_FILES", icd.c_str(), 1);
            setenv("VK_ICD_FILENAMES", icd.c_str(), 1);
            setenv("XMN_TEST_LAVAPIPE", "1", 1);
        }
        setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
        setenv("GALLIUM_DRIVER", "llvmpipe", 1);
        if (fs::exists("/usr/share/glvnd/egl_vendor.d/50_mesa.json", ec)) setenv("__EGL_VENDOR_LIBRARY_FILENAMES", "/usr/share/glvnd/egl_vendor.d/50_mesa.json", 1);
    }
    ::testing::AddGlobalTestEnvironment(new xmn::gpu::test::CloseDevices);
    return RUN_ALL_TESTS();
}
