// What only the Vulkan backend has: caches, loss of the device, window without a display, ray queries, substitutes for missing
// extensions, overlapping queries.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "harness.h"

namespace xmn::gpu::test {
namespace {
constexpr Color kRed{1, 0, 0, 1}, kGreen{0, 1, 0, 1};
const char* const kColor = "layout(XMN_UBO(0), std140) uniform Block { vec4 color; }; layout(location = 0) out vec4 o; void main() { o = color; }";

class Vk : public GpuTest {
protected:
    // Draws one colour and reads it back.
    static Color draw(Device& d) {
        Ref<Texture> t = d.create_texture({.width = 4, .height = 4, .target = true});
        Ref<Program> p = d.create_program({kFullScreen, kColor, "test"});
        if (!t || !p) return {};
        d.begin_frame();
        PassDesc pass;
        pass.color[0] = {.texture = t.get(), .load = Load::Clear};
        d.begin_pass(pass);
        d.set_uniforms(0, d.upload(bytes_of(kGreen)));
        d.set_pipeline({.program = p.get()});
        d.draw(0, 3);
        d.end_pass();
        const std::vector<std::byte> b = d.read_texture(t.get(), {.x = 1, .y = 1, .width = 1, .height = 1});
        d.end_frame();
        return {float(b[0]) / 255, float(b[1]) / 255, float(b[2]) / 255, float(b[3]) / 255};
    }
};
INSTANTIATE_TEST_SUITE_P(Only, Vk, ::testing::Values(Api::Vulkan), api_name);

struct Environment {                              // for the life of the object
    Environment(const char* name, const char* value) : name_(name) { if (const char* v = std::getenv(name)) before_ = v; setenv(name, value, 1); }
    ~Environment() { before_.empty() ? unsetenv(name_) : setenv(name_, before_.c_str(), 1); }
    const char* name_;
    std::string before_;
};
struct Folder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("xmn-gpu-test-" + std::to_string(getpid()));
    Folder() { std::filesystem::remove_all(path); }
    ~Folder() { std::filesystem::remove_all(path); }
};

TEST_P(Vk, ValidationIsReallyWatching) {
    std::string error;
    auto d = open_device(Api::Vulkan, {.validation = true}, error);
    ASSERT_TRUE(d) << error;
    const uint64_t before = validation_messages(Api::Vulkan);
    d->begin_frame();
    Ref<Buffer> b = d->create_buffer({.size = 64, .index = true});
    Ref<Texture> t = d->create_texture({.width = 4, .height = 4, .target = true});
    Ref<Program> p = d->create_program({kFullScreen, "layout(location = 0) out vec4 o; void main() { o = vec4(1); }"});
    PassDesc pass;
    pass.color[0] = {.texture = t.get(), .load = Load::Clear};
    d->begin_pass(pass);
    d->set_pipeline({.program = p.get()});
    d->set_index_buffer(b.get(), 1, true);        // indices must be aligned
    d->draw_indexed(0, 3, 0);
    d->end_pass();
    d->end_frame();
    d->flush();
    EXPECT_GT(validation_messages(Api::Vulkan), before) << "the validation layer is missing or not connected";
    messages_ = validation_messages(Api::Vulkan);
}

TEST_P(Vk, ShadersAndPipelinesAreKeptOnDisk) {
    Folder cache;
    std::string error;
    for (int run = 0; run < 3; ++run) {
        auto d = open_device(Api::Vulkan, {.cache_dir = cache.path, .validation = true}, error);
        ASSERT_TRUE(d) << error;
        if (run == 1) SDL_Delay(300);             // the worker makes the pipelines of the first run
        EXPECT_COLOR(draw(*d), kGreen);
        d.reset();
        size_t shaders = 0, others = 0;
        for (const auto& f : std::filesystem::recursive_directory_iterator(cache.path)) {
            if (f.path().extension() == ".spv") ++shaders;
            if (f.path().extension() == ".bin" || f.path().extension() == ".keys") ++others;
            // The last run finds only damaged files.
            if (run == 1 && f.is_regular_file()) std::ofstream(f.path(), std::ios::binary | std::ios::in) << "damaged beyond repair";
        }
        EXPECT_EQ(shaders, 2u);
        EXPECT_EQ(others, 2u);
    }
}

TEST_P(Vk, PipelinesOfEarlierRunsAreMadeAhead) {
    if (std::getenv("XMN_VK_DISABLE")) GTEST_SKIP();
    Folder cache;
    std::string error;
    draw(*open_device(Api::Vulkan, {.cache_dir = cache.path}, error));
    auto d = open_device(Api::Vulkan, {.cache_dir = cache.path}, error);
    SDL_Delay(500);
    draw(*d);
    EXPECT_EQ(d->statistics().pipelines_created, 0u);
}

TEST_P(Vk, WorksWithoutOptionalExtensions) {
    for (const char* list : {"all", "blend", "input", "push"}) {
        const Environment e("XMN_VK_DISABLE", list);
        std::string error;
        auto d = open_device(Api::Vulkan, {.validation = true}, error);
        ASSERT_TRUE(d) << error;
        EXPECT_COLOR(draw(*d), kGreen) << list;
    }
}

TEST_P(Vk, ALostDeviceDoesNotCrash) {
    for (const char* after : {"0", "1", "2"}) {
        const Environment e("XMN_VK_LOSE_AFTER", after);
        std::string error;
        auto d = open_device(Api::Vulkan, {.validation = true}, error);
        ASSERT_TRUE(d) << error;
        Ref<Texture> t = d->create_texture({.width = 8, .height = 8, .levels = 2, .target = true});
        Ref<Buffer> b = d->create_buffer({.size = 1024, .uniform = true});
        Ref<Program> p = d->create_program({kFullScreen, kColor, "test"});
        for (int frame = 0; frame < 6; ++frame) {
            d->begin_frame();
            d->begin_scope("scope");
            d->update_buffer(b.get(), 0, bytes_of(kRed));
            d->generate_mips(t.get());
            PassDesc pass;
            pass.color[0] = {.texture = t.get(), .load = Load::Clear};
            d->begin_pass(pass);
            const uint32_t q = d->begin_query();
            d->set_uniforms(0, {b.get(), 0, 16});
            d->set_pipeline({.program = p.get()});
            d->draw(0, 3);
            d->end_query(q);
            d->end_pass();
            EXPECT_EQ(d->read_texture(t.get(), {.width = 8, .height = 8}).size(), 256u);
            uint64_t n;
            EXPECT_TRUE(d->query_result(q, n, true));
            d->flush();
            d->end_scope();
            d->end_frame();
        }
        EXPECT_TRUE(d->lost());
    }
}

TEST_P(Vk, OverlappingQueriesAndInterruptedPasses) {
    Ref<Texture> t = make_target(8, 8), other = make_target(1, 1);
    dev().clear_texture(other.get(), kGreen);
    begin(t.get());
    const uint32_t a = dev().begin_query();
    dev().set_scissor({0, 0, 4, 1});
    rectangle(-1, -1, 1, 1, kRed);
    const uint32_t b = dev().begin_query();
    rectangle(-1, -1, 1, 1, kRed);
    dev().end_query(a);
    // A texture that was never used needs a barrier: the backend has to leave the pass and to come back.
    Ref<Texture> fresh = make_texture({.width = 1, .height = 1});
    dev().set_texture(0, fresh.get(), {});
    dev().set_scissor({0, 1, 2, 1});
    full_screen("layout(XMN_TEX(0)) uniform sampler2D s; layout(location = 0) out vec4 o; void main() { o = texture(s, vec2(0.5)) * 0.0 + vec4(0, 1, 0, 1); }");
    dev().end_query(b);
    dev().end_pass();
    uint64_t n = 0;
    ASSERT_TRUE(dev().query_result(a, n, true));
    EXPECT_EQ(n, 8u);
    ASSERT_TRUE(dev().query_result(b, n, true));
    EXPECT_EQ(n, 6u);
    EXPECT_COLOR(pixel(t.get(), 0, 0), kRed);     // survived the interruption
    EXPECT_COLOR(pixel(t.get(), 1, 1), kGreen);
}

TEST_P(Vk, StorageImagesInFragmentShaders) {
    Ref<Texture> t = make_target(4, 4), image = make_texture({.format = Format::R32F, .width = 4, .height = 4, .storage = true});
    dev().clear_texture(image.get(), {});
    begin(t.get());
    dev().set_image(2, image.get());
    full_screen("layout(XMN_IMG(2), r32f) uniform image2D i; layout(location = 0) out vec4 o; void main() { imageStore(i, ivec2(gl_FragCoord.xy), vec4(gl_FragCoord.x)); o = vec4(1); }");
    dev().end_pass();
    begin(t.get());
    dev().set_texture(5, image.get(), {.min = Filter::Nearest, .mag = Filter::Nearest});
    full_screen("layout(XMN_TEX(5)) uniform sampler2D s; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { o = texture(s, uv) / 4.0; }");
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 2, 1), {2.5f / 4, 0, 0, 0.25f});
}

TEST_P(Vk, RayQueries) {
    RayTracing* rays = dev().ray_tracing();
    if (!rays) GTEST_SKIP() << "no ray query on this device";
    const float vertices[6][3]{{-1, -1, 0}, {1, -1, 0}, {-1, 1, 0}, {-1, -1, 0}, {1, -1, 0}, {-1, 1, 0}};
    const uint16_t indices[3]{0, 1, 2};
    Ref<Buffer> buffer = make_buffer({.size = sizeof vertices, .acceleration_input = true}, bytes_of(vertices));
    const RayGeometry plain{.vertices = {buffer.get(), 0, sizeof vertices}, .stride = 12, .vertex_count = 3};
    const RayGeometry indexed{.vertices = {buffer.get(), 36, 36}, .stride = 12, .vertex_count = 3, .indices = dev().upload(bytes_of(indices)), .index_count = 3};
    Ref<AccelerationStructure> a = rays->build_geometry({&plain, 1}, false), b = rays->build_geometry({&indexed, 1}, true);
    ASSERT_TRUE(a && b) << dev().last_error();
    const RayInstance instances[2]{{.geometry = a.get(), .transform = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 5}, .id = 7},
                                   {.geometry = b.get(), .transform = {1, 0, 0, 10, 0, 1, 0, 0, 0, 0, 1, 3}, .id = 9, .mask = 2}};
    Ref<Texture> t = make_texture({.format = Format::RGBA32F, .width = 3, .height = 1, .storage = true});
    Ref<Program> p = compute(R"(
        layout(local_size_x = 3) in;
        layout(XMN_TLAS) uniform accelerationStructureEXT scene;
        layout(XMN_IMG(0), rgba32f) writeonly uniform image2D to;
        void main() {
            const vec3 from[3] = vec3[3](vec3(-0.5, -0.5, 0), vec3(9.5, -0.5, 0), vec3(5, 0, 0));
            uint i = gl_LocalInvocationID.x;
            rayQueryEXT q;
            rayQueryInitializeEXT(q, scene, gl_RayFlagsOpaqueEXT, 0xff, from[i], 0.0, vec3(0, 0, 1), 100.0);
            while (rayQueryProceedEXT(q)) {}
            bool hit = rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionTriangleEXT;
            imageStore(to, ivec2(i, 0), hit ? vec4(rayQueryGetIntersectionTEXT(q, true), rayQueryGetIntersectionInstanceCustomIndexEXT(q, true), 0, 1) : vec4(-1));
        })");
    for (int frame = 0; frame < 3; ++frame) {     // the scene is built again for every picture
        Ref<AccelerationStructure> scene = rays->build_scene(instances);
        ASSERT_TRUE(scene);
        rays->set_scene(scene.get());
        dev().set_image(0, t.get());
        dev().dispatch(p.get(), 1, 1, 1);
        const Image image = read(t.get());
        EXPECT_COLOR(image.color(0, 0), {5, 7, 0, 1});
        EXPECT_COLOR(image.color(1, 0), {3, 9, 0, 1});
        EXPECT_COLOR(image.color(2, 0), {-1, -1, -1, -1});
        dev().end_frame();
        dev().begin_frame();
    }
    Ref<AccelerationStructure> empty = rays->build_scene({});
    rays->set_scene(empty.get());
    dev().set_image(0, t.get());
    dev().dispatch(p.get(), 1, 1, 1);
    EXPECT_COLOR(pixel(t.get(), 0, 0), {-1, -1, -1, -1});
}

TEST_P(Vk, PresentsToAWindow) {
    // SDL's offscreen driver gives a surface through VK_EXT_headless_surface, which lavapipe has.
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) GTEST_SKIP() << SDL_GetError();
    SDL_Window* window = SDL_CreateWindow("test", 64, 48, prepare_window(Api::Vulkan) | SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << SDL_GetError();
    }
    for (const bool hdr : {false, true}) {
        std::string error;
        auto d = open_device(Api::Vulkan, {.window = window, .hdr = hdr, .validation = true}, error);
        if (!d) { SDL_DestroyWindow(window); SDL_QuitSubSystem(SDL_INIT_VIDEO); GTEST_SKIP() << error; }
        uint32_t shown = 0;
        for (int frame = 0; frame < 30; ++frame) {
            if (frame == 8) SDL_SetWindowSize(window, 80, 60), SDL_SyncWindow(window), d->window_resized(80, 60);
            if (frame == 14) d->set_vsync(false);
            if (frame == 18) d->window_resized(0, 0);
            if (frame == 22) d->window_resized(80, 60);
            d->begin_frame();
            Texture* t = d->acquire_backbuffer();
            EXPECT_EQ(t != nullptr, frame < 18 || frame >= 22) << frame;
            if (t) {
                EXPECT_EQ(d->acquire_backbuffer(), t);
                if (frame == 10) d->flush();      // the first submission is not the last one of the frame
                PassDesc p;
                p.color[0] = {.texture = t, .load = Load::Clear};
                p.clear_color[0] = kRed;
                d->begin_pass(p);
                d->end_pass();
                if (frame == 11) {
                    const auto bytes = d->read_texture(t, {.width = 1, .height = 1});
                    EXPECT_EQ(bytes.size(), block_bytes(t->desc().format));
                }
                ++shown;
            }
            d->end_frame();
            if (frame != 12) d->present();        // forgotten once
        }
        EXPECT_EQ(shown, 26u);
        EXPECT_FALSE(d->lost());
    }
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace
} // namespace xmn::gpu::test
