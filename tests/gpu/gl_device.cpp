// What only the OpenGL backend has: state shadows and caches, the program files, the measured bias unit and the window context.
#include "gpu/gl/gl_debug.h"
#include "harness.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unistd.h>

namespace xmn::gpu::test {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view kColorOutput = "layout(location = 0) out vec4 color;\n";

// Only one OpenGL device can be current on a thread, so these tests keep their own away from the shared one of the harness.
class Gl : public ::testing::Test {
protected:
    void SetUp() override {
        before_ = validation_messages(Api::OpenGL);
        folder_ = fs::temp_directory_path() / std::format("xmn-gl-{}", ::getpid());
        fs::remove_all(folder_);
    }
    void TearDown() override {
        fs::remove_all(folder_);
        EXPECT_EQ(validation_messages(Api::OpenGL), before_) << "OpenGL errors, see the log";
    }
    // Runs on a thread of its own, as in the game.
    template <class F> void with_device(F body, DeviceDesc d = {}) {
        std::string error;
        bool opened = false;
        std::thread([&] {
            d.validation = true;
            d.vsync = false;
            if (std::unique_ptr<Device> device = open_device(Api::OpenGL, d, error)) { opened = true; body(*device); }
        }).join();
        if (!opened) GTEST_SKIP() << error;
    }
    fs::path folder_;
    uint64_t before_ = 0;
};

Ref<Texture> target(Device& d, uint32_t size = 4, Format f = Format::RGBA8) { return d.create_texture({.format = f, .width = size, .height = size, .target = true}); }
std::array<uint8_t, 4> first_pixel(Device& d, Texture* t) {
    std::array<uint8_t, 4> p{};
    const auto data = d.read_texture(t, {.width = 1, .height = 1});
    if (data.size() == 4) std::memcpy(p.data(), data.data(), 4);
    return p;
}
using Pixel = std::array<uint8_t, 4>;

void fill(Device& d, Texture* to, Program* p) {
    PassDesc pass;
    pass.color[0] = {.texture = to, .load = Load::Clear};
    d.begin_pass(pass);
    PipelineDesc state;
    state.program = p;
    d.set_pipeline(state);
    d.draw(0, 3);
    d.end_pass();
}

TEST_F(Gl, ProgramsComeBackFromDiskAndDamagedFilesAreReplaced) {
    const std::string fragment = std::string(kColorOutput) + "void main() { color = vec4(0, 1, 0, 1); }";
    DeviceDesc desc;
    desc.cache_dir = folder_.string();
    const auto run = [&] {
        uint32_t loaded = 0;
        with_device([&](Device& d) {
            d.begin_frame();
            const uint32_t at_start = gl::internals(d).programs_from_disk;
            const Ref<Program> p = d.create_program({.vertex = kFullScreen, .fragment = fragment, .name = "green"});
            ASSERT_TRUE(p) << d.last_error();
            loaded = gl::internals(d).programs_from_disk - at_start;
            const Ref<Texture> t = target(d);
            fill(d, t.get(), p.get());
            EXPECT_EQ(first_pixel(d, t.get()), (Pixel{0, 255, 0, 255}));
            d.end_frame();
        }, desc);
        return loaded;
    };
    EXPECT_EQ(run(), 0u);
    if (IsSkipped()) return;
    if (!fs::exists(folder_ / "opengl")) GTEST_SKIP() << "the driver gives no program binaries";
    EXPECT_EQ(run(), 1u);
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder_ / "opengl")) files.push_back(e.path());
    ASSERT_FALSE(files.empty());
    const auto damage = [&](std::streamoff at) {
        for (const fs::path& path : files) {
            std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
            f.seekg(at);
            const char c = char(f.get() ^ 0x55);
            f.seekp(at);
            f.put(c);
        }
    };
    damage(8);   // the driver's hash, as after a driver update
    EXPECT_EQ(run(), 0u);
    EXPECT_EQ(run(), 1u);
    damage(60);  // in the driver's data
    EXPECT_EQ(run(), 0u);
    EXPECT_EQ(run(), 1u);
}

// OpenGL gives the name of a deleted object to the next one. A shadow that compares names would then skip the binding.
TEST_F(Gl, NewObjectsWithReusedNamesAreBound) {
    with_device([&](Device& d) {
        const Ref<Program> p = d.create_program({.vertex = R"(layout(location = 0) in vec2 position;
            void main() { gl_Position = vec4(position, 0, 1); })",
            .fragment = std::string(kColorOutput) + R"(layout(XMN_TEX(3)) uniform sampler2D t; layout(XMN_UBO(1), std140) uniform B { vec4 add; };
            void main() { color = texture(t, vec2(0.5)) + add; })", .name = "sum"});
        ASSERT_TRUE(p) << d.last_error();
        for (int n = 1; n < 12; ++n) {
            d.begin_frame();
            const uint8_t red = uint8_t(n * 10), green = uint8_t(n * 20);
            const Ref<Texture> source = d.create_texture({});
            d.update_texture(source.get(), {.width = 1, .height = 1}, bytes_of(Pixel{red, 0, 0, 255}), 4);
            const std::array<float, 4> add{0, float(green) / 255, 0, 0};
            const Ref<Buffer> constants = d.create_buffer({.size = 256, .uniform = true});
            d.update_buffer(constants.get(), 0, bytes_of(add));
            const Ref<Buffer> corners = d.create_buffer({.size = 24, .vertex = true});
            d.update_buffer(corners.get(), 0, bytes_of(std::array<float, 6>{-1, 3, 3, -1, -1, -1}));
            const Ref<Buffer> order = d.create_buffer({.size = 6, .index = true});
            d.update_buffer(order.get(), 0, bytes_of(std::array<uint16_t, 3>{0, 1, 2}));
            const Ref<Texture> to = target(d);
            PassDesc pass;
            pass.color[0] = {.texture = to.get(), .load = Load::Clear};
            d.begin_pass(pass);
            PipelineDesc state;
            state.program = p.get();
            state.attributes[0] = {.location = 0, .stream = 0, .format = VertexFormat::Float2, .offset = 0};
            state.attribute_count = 1;
            state.strides[0] = 8;
            d.set_pipeline(state);
            d.set_vertex_buffer(0, corners.get(), 0);
            d.set_index_buffer(order.get(), 0, false);
            d.set_uniforms(1, {constants.get(), 0, 16});
            d.set_texture(3, source.get(), {});
            d.draw_indexed(0, 3, 0);
            d.end_pass();
            EXPECT_EQ(first_pixel(d, to.get()), (Pixel{red, green, 0, 255})) << "round " << n;
            d.end_frame();
        }
        EXPECT_EQ(gl::internals(d).vertex_arrays, 2u); // the one without attributes from the start, and this one
        d.begin_frame();
        d.end_frame();
        EXPECT_LE(gl::internals(d).framebuffers, 1u);   // they go with their textures
    });
}

// References may go while something is still bound.
TEST_F(Gl, ReleasedObjectsWorkUntilTheEndOfTheFrame) {
    with_device([&](Device& d) {
        d.begin_frame();
        const Ref<Texture> to = target(d);
        {
            const Ref<Program> p = d.create_program({.vertex = kFullScreen, .fragment = std::string(kColorOutput) +
                "layout(XMN_TEX(0)) uniform sampler2D t; void main() { color = texture(t, vec2(0.5)); }", .name = "copy"});
            ASSERT_TRUE(p) << d.last_error();
            const Ref<Texture> source = d.create_texture({});
            d.update_texture(source.get(), {.width = 1, .height = 1}, bytes_of(Pixel{1, 2, 3, 4}), 4);
            PassDesc pass;
            pass.color[0] = {.texture = to.get(), .load = Load::Clear};
            d.begin_pass(pass);
            PipelineDesc state;
            state.program = p.get();
            d.set_pipeline(state);
            d.set_texture(0, source.get(), {});
        }
        d.draw(0, 3);
        d.end_pass();
        EXPECT_EQ(first_pixel(d, to.get()), (Pixel{1, 2, 3, 4}));
        d.end_frame();
    });
}

TEST_F(Gl, ObjectsMayOutliveTheDevice) {
    Ref<Texture> t;
    Ref<Buffer> b;
    with_device([&](Device& d) { t = target(d); b = d.create_buffer({.size = 16}); });
    t = {};
    b = {};
}

// A unit can hold a cube and a 2D texture at once; replacing one kind by another must not leave the old one readable.
TEST_F(Gl, ReplacedKindsReadAsBlack) {
    with_device([&](Device& d) {
        const Ref<Program> p = d.create_program({.vertex = kFullScreen, .fragment = std::string(kColorOutput) +
            "layout(XMN_TEX(0)) uniform sampler2D t; void main() { color = texture(t, vec2(0.5)); }", .name = "copy"});
        ASSERT_TRUE(p) << d.last_error();
        d.begin_frame();
        const Ref<Texture> flat = d.create_texture({}), cube = d.create_texture({.kind = TextureKind::Cube}), to = target(d);
        d.clear_texture(flat.get(), {1, 1, 1, 1});
        d.clear_texture(cube.get(), {1, 0, 1, 1});
        d.set_texture(0, flat.get(), {});
        fill(d, to.get(), p.get());
        EXPECT_EQ(first_pixel(d, to.get()), (Pixel{255, 255, 255, 255}));
        d.set_texture(0, cube.get(), {});
        fill(d, to.get(), p.get());
        EXPECT_EQ(first_pixel(d, to.get()), (Pixel{0, 0, 0, 255}));
        d.set_texture(0, flat.get(), {});
        d.end_frame();
        d.begin_frame(); // forgets all bindings
        fill(d, to.get(), p.get());
        EXPECT_EQ(first_pixel(d, to.get()), (Pixel{0, 0, 0, 255}));
        d.end_frame();
    });
}

TEST_F(Gl, ConstantDepthBiasIsPlainDepth) {
    with_device([&](Device& d) {
        const Ref<Program> p = d.create_program({.vertex = "void main() { gl_Position = vec4(VERTEX_INDEX == 1 ? 3 : -1, VERTEX_INDEX == 2 ? 3 : -1, 0.75, 1); }", .fragment = {}, .name = "depth"});
        ASSERT_TRUE(p) << d.last_error();
        for (const Format f : {Format::D16, Format::D24S8, Format::D32F, Format::D32FS8})
            for (const float bias : {-0.01f, 0.001f, 0.0f}) {
                d.begin_frame();
                const Ref<Texture> depth = target(d, 4, f);
                PassDesc pass;
                pass.depth = {.texture = depth.get(), .load = Load::Clear};
                d.begin_pass(pass);
                PipelineDesc state;
                state.program = p.get();
                state.depth_test = state.depth_write = true;
                d.set_pipeline(state);
                d.set_depth_bias(bias, 0);
                d.draw(0, 3);
                d.end_pass();
                float z = 0;
                const auto data = d.read_texture(depth.get(), {.width = 1, .height = 1});
                ASSERT_EQ(data.size(), 4u);
                std::memcpy(&z, data.data(), 4);
                EXPECT_NEAR(z, 0.75f + bias, f == Format::D16 ? 3e-5f : 1e-6f) << "format " << int(f) << ", bias " << bias;
                d.end_frame();
            }
    });
}

// Compressed textures cannot be attached, so blits from them are drawn. The state that drawing left behind must not leak.
TEST_F(Gl, BlitFromCompressedTexture) {
    with_device([&](Device& d) {
        d.begin_frame();
        const Ref<Texture> source = d.create_texture({.format = Format::BC1, .width = 8, .height = 4});
        // Two blocks of one colour each: red and blue.
        const std::array<uint16_t, 8> blocks{0xf800, 0xf800, 0, 0, 0x001f, 0x001f, 0, 0};
        d.update_texture(source.get(), {.width = 8, .height = 4}, bytes_of(blocks), 16);
        const Ref<Texture> to = target(d, 4);
        d.clear_texture(to.get(), {0, 1, 0, 1});
        d.blit_texture(source.get(), {.width = 8, .height = 4}, to.get(), {.width = 4, .height = 2}, Filter::Nearest);
        const auto data = d.read_texture(to.get(), {.width = 4, .height = 4});
        std::array<Pixel, 16> p{};
        ASSERT_EQ(data.size(), sizeof p);
        std::memcpy(&p, data.data(), sizeof p);
        EXPECT_EQ(p[0], (Pixel{255, 0, 0, 255}));
        EXPECT_EQ(p[7], (Pixel{0, 0, 255, 255}));
        EXPECT_EQ(p[8], (Pixel{0, 255, 0, 255})); // outside the area
        d.end_frame();
    });
}

// Uploads larger than a block, and many frames of them, neither overlap nor grow without limit.
TEST_F(Gl, UploadMemoryIsReused) {
    with_device([&](Device& d) {
        const Ref<Buffer> big = d.create_buffer({.size = 20u << 20});
        const std::vector<std::byte> data(20u << 20, std::byte{7});
        uint64_t after_warmup = 0;
        for (int n = 0; n < 12; ++n) {
            d.begin_frame();
            const Slice small = d.upload(bytes_of(std::array{n}));
            d.update_buffer(big.get(), 0, data);
            const Slice next = d.upload(bytes_of(std::array{n}));
            EXPECT_EQ(small.offset % 256, 0u);
            EXPECT_EQ(next.offset % 256, 0u);
            EXPECT_TRUE(small.buffer != next.buffer || small.offset != next.offset);
            d.end_frame();
            if (n == 5) after_warmup = d.statistics().video_memory_used;
        }
        EXPECT_EQ(d.statistics().video_memory_used, after_warmup);
    });
}

TEST_F(Gl, ScopesAreTimed) {
    with_device([&](Device& d) {
        const Ref<Texture> t = target(d, 512);
        for (int n = 0; n < 4; ++n) {
            d.begin_frame();
            d.begin_scope("frame");
            d.begin_scope("clear");
            d.clear_texture(t.get(), {1, 0, 0, 1});
            d.end_scope();
            d.end_scope();
            d.end_frame();
        }
        ASSERT_EQ(d.timings().size(), 2u);
        EXPECT_EQ(d.timings()[0].name, "frame");
        EXPECT_EQ(d.timings()[1].name, "clear");
        EXPECT_GE(d.timings()[0].milliseconds, d.timings()[1].milliseconds);
        EXPECT_LT(d.timings()[0].milliseconds, 5000);
    });
}

// Mesa since 22.3 (its commit 1d15dc04): when a clear follows directly after another framebuffer was bound, gl_FragCoord of the next draw can keep the
// direction of the one before. Only the window's own rows run upwards, so a picture could turn over after it was shown.
TEST_F(Gl, RowsKeepTheirDirectionAfterThePictureWasShown) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) GTEST_SKIP() << SDL_GetError();
    SDL_Window* window = SDL_CreateWindow("test", 64, 48, prepare_window(Api::OpenGL) | SDL_WINDOW_HIDDEN);
    if (!window) { const std::string why = SDL_GetError(); SDL_QuitSubSystem(SDL_INIT_VIDEO); GTEST_SKIP() << why; }
    std::atomic<bool> done = false;
    std::string error;
    bool opened = false;
    std::thread render([&] {
        DeviceDesc desc;
        desc.window = window;
        desc.validation = true;
        if (std::unique_ptr<Device> d = open_device(Api::OpenGL, desc, error)) {
            opened = true;
            const Ref<Program> rows = d->create_program({.vertex = kFullScreen, .fragment = std::string(kColorOutput) + "void main() { color = vec4(floor(gl_FragCoord.y) / 255.0, 0, 0, 1); }", .name = "rows"});
            EXPECT_TRUE(rows);
            const Ref<Texture> other = target(*d, 32);
            d->window_resized(64, 48);
            const auto row = [&](Texture* t, uint32_t y) {
                const auto data = d->read_texture(t, {.y = y, .width = 1, .height = 1});
                return data.empty() ? -1 : int(data[0]);
            };
            for (int frame = 0; rows && frame < 6; ++frame) {
                SCOPED_TRACE(frame);
                d->begin_frame();
                Texture* picture = d->acquire_backbuffer();
                if (!picture) { ADD_FAILURE() << "no picture"; break; }
                if (frame % 2) fill(*d, other.get(), rows.get()); // the first target after the window: once this one, once the picture
                fill(*d, picture, rows.get());
                EXPECT_EQ(row(picture, 0), 0);
                EXPECT_EQ(row(picture, 40), 40);
                if (frame % 2) { EXPECT_EQ(row(other.get(), 5), 5); }
                d->end_frame();
                d->present();
            }
        }
        done = true;
    });
    while (!done) { SDL_PumpEvents(); SDL_Delay(1); }
    render.join();
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    if (!opened) GTEST_SKIP() << error;
}

// The window lives on the main thread, which pumps events while the render thread opens the device and draws.
TEST_F(Gl, WindowContextOnTheRenderThread) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) GTEST_SKIP() << SDL_GetError();
    SDL_Window* window = SDL_CreateWindow("test", 64, 48, prepare_window(Api::OpenGL) | SDL_WINDOW_HIDDEN);
    if (!window) { const std::string why = SDL_GetError(); SDL_QuitSubSystem(SDL_INIT_VIDEO); GTEST_SKIP() << why; }
    const bool offscreen = std::string_view(SDL_GetCurrentVideoDriver()) == "offscreen";
    std::atomic<bool> done = false;
    std::string error;
    bool opened = false;
    std::thread render([&] {
        DeviceDesc desc;
        desc.window = window;
        desc.validation = true;
        if (std::unique_ptr<Device> d = open_device(Api::OpenGL, desc, error)) {
            opened = true;
            std::printf("window on %s with %s\n", SDL_GetCurrentVideoDriver(), d->info().name.c_str());
            for (uint32_t width : {64u, 80u, 0u, 72u}) {
                d->window_resized(width, 48);
                d->begin_frame();
                Texture* picture = d->acquire_backbuffer();
                EXPECT_EQ(picture != nullptr, width != 0);
                if (picture) {
                    EXPECT_EQ(picture->desc().width, width);
                    d->clear_texture(picture, {1, 0, 0, 1});
                    const std::vector<Pixel> green(width * 8, Pixel{0, 255, 0, 255});
                    d->update_texture(picture, {.width = width, .height = 8}, std::as_bytes(std::span(green)), width * 4);
                }
                d->end_frame();
                d->present();
                if (width == 64 && offscreen) { // swapping keeps the content there; OpenGL counts the window's rows from the bottom
                    const auto read = reinterpret_cast<void (*)(int, int, int, int, unsigned, unsigned, void*)>(SDL_GL_GetProcAddress("glReadPixels"));
                    const auto bind = reinterpret_cast<void (*)(unsigned, unsigned)>(SDL_GL_GetProcAddress("glBindFramebuffer"));
                    bind(0x8CA8 /* GL_READ_FRAMEBUFFER */, 0);
                    Pixel top{}, below{};
                    read(5, 47, 1, 1, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, top.data());
                    read(5, 39, 1, 1, 0x1908, 0x1401, below.data());
                    top[3] = below[3] = 255; // the window may have no alpha
                    EXPECT_EQ(top, (Pixel{0, 255, 0, 255}));
                    EXPECT_EQ(below, (Pixel{255, 0, 0, 255}));
                }
            }
            EXPECT_FALSE(d->lost());
        }
        done = true;
    });
    while (!done) { SDL_PumpEvents(); SDL_Delay(1); }
    render.join();
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    if (!opened) GTEST_SKIP() << error;
}
} // namespace
} // namespace xmn::gpu::test
