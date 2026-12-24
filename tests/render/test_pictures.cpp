// Pictures from both interfaces, read back and compared with what Direct3D 9 would show. Software drivers unless
// XMN_TEST_HARDWARE=1, as in tests/gpu.
#include "frames.h"
#include "render/clock.h"
#include "render/renderer.h"
#include <SDL3/SDL.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

using namespace xmn;
using namespace xmn::render;
using namespace xmn::render::test;

namespace {
bool hardware() { return std::getenv("XMN_TEST_HARDWARE") != nullptr; }

class PictureTest : public ::testing::TestWithParam<gpu::Api> {
protected:
    static constexpr uint32_t W = 64, H = 48;
    void open(Settings s = {}) {
        if (GetParam() == gpu::Api::Vulkan && !hardware() && !std::getenv("XMN_TEST_LAVAPIPE")) GTEST_SKIP() << "no lavapipe; set LVP_ICD";
        std::string error;
        RendererDesc d;
        d.api = GetParam();
        d.settings = s;
        d.cache_dir = cache;
        d.validation = true;
        renderer = Renderer::create(d, error);
        if (!renderer) GTEST_SKIP() << error;
        if (!hardware() && !renderer->info().software) { renderer.reset(); GTEST_SKIP() << "not a software driver"; }
        back = scene.target(W, H);
    }
    void TearDown() override { renderer.reset(); std::filesystem::remove_all(cache); }
    std::vector<uint32_t> read(d3d9::TextureResource* t) {
        std::promise<std::vector<std::byte>> p;
        auto f = p.get_future();
        FrameBuilder b(0, 0);
        b.read(t, &p);
        renderer->submit(b.finish(nullptr));
        const auto bytes = f.get();
        std::vector<uint32_t> out(bytes.size() / 4);
        std::memcpy(out.data(), bytes.data(), out.size() * 4);
        out.resize(size_t(t->desc.width) * t->desc.height);
        return out;
    }
    static ::testing::AssertionResult close(uint32_t got, uint32_t want, int tolerance = 1) {
        for (int c = 0; c < 32; c += 8)
            if (std::abs(int(got >> c & 255) - int(want >> c & 255)) > tolerance) return ::testing::AssertionFailure() << std::hex << got << " instead of " << want;
        return ::testing::AssertionSuccess();
    }
    std::vector<uint32_t> load(const std::filesystem::path& file, int& width, int& height) {
        SDL_Surface* s = SDL_LoadPNG(file.c_str());
        if (!s) { width = height = 0; return {}; }
        SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888);
        width = c->w; height = c->h;
        std::vector<uint32_t> out(size_t(c->w) * size_t(c->h));
        for (int y = 0; y < c->h; ++y) std::memcpy(&out[size_t(y) * size_t(c->w)], static_cast<std::byte*>(c->pixels) + y * c->pitch, size_t(c->w) * 4);
        SDL_DestroySurface(c);
        SDL_DestroySurface(s);
        return out;
    }
    std::filesystem::path cache = std::filesystem::temp_directory_path() / ("xmn-pictures-" + std::to_string(getpid()));
    Scene scene;
    std::unique_ptr<Renderer> renderer;
    d3d9::TextureResource* back = nullptr;
};
#define OPEN(...) open(__VA_ARGS__); if (!renderer) return

TEST_P(PictureTest, TexturesBlendingAndClears) {
    OPEN();
    auto* t = scene.texture(2, 2);
    FrameBuilder b(1, 1);
    b.create(back).create(t).fill(t, 0xff80ff40).targets(back).clear(0xff0000ff);
    b.rectangle(scene.flat(true), 8, 8, 24, 24, 0xffffffff, t);
    b.rectangle(scene.flat(false, false, true), 16, 8, 32, 24, 0x80ff0000);
    b.clear(0xff112233, 1, {.x = 40, .y = 40, .width = 8, .height = 4});
    renderer->submit(b.finish(back));
    const auto p = read(back);
    const auto at = [&](uint32_t x, uint32_t y) { return p[y * W + x]; };
    EXPECT_TRUE(close(at(0, 0), 0xff0000ff));
    EXPECT_TRUE(close(at(8, 8), 0xff80ff40));
    EXPECT_TRUE(close(at(15, 23), 0xff80ff40));
    EXPECT_TRUE(close(at(20, 10) & 0xffffff, 0xc07f20, 2)); // half red over the texture
    EXPECT_TRUE(close(at(30, 10) & 0xffffff, 0x80007f, 2));
    EXPECT_TRUE(close(at(32, 10), 0xff0000ff));
    EXPECT_TRUE(close(at(44, 41), 0xff112233));
    EXPECT_TRUE(close(at(39, 41), 0xff0000ff));
}

TEST_P(PictureTest, RenderTargetsAreUprightWhenSampledStretchedAndRead) {
    OPEN();
    for (const uint32_t samples : {1u, 4u}) {
        if (samples > renderer->info().max_samples) continue;
        auto *target = scene.target(32, 32, gpu::Format::BGRA8, samples), *half = scene.target(16, 16);
        FrameBuilder b(1, 1);
        if (samples == 1) b.create(back);
        b.create(target).create(half).targets(target).clear(0xff000000);
        b.rectangle(scene.flat(false), 0, 0, 32, 16, 0xffff0000);  // red above
        b.rectangle(scene.flat(false), 0, 16, 32, 32, 0xff00ff00); // green below
        b.stretch(target, half);
        b.targets(back).clear(0xff000000);
        b.rectangle(scene.flat(true), 0, 0, 32, 32, 0xffffffff, target);
        b.rectangle(scene.flat(true), 32, 0, 48, 16, 0xffffffff, half);
        renderer->submit(b.finish(back));
        const auto p = read(back);
        EXPECT_TRUE(close(p[2 * W + 5], 0xffff0000)) << samples;
        EXPECT_TRUE(close(p[30 * W + 5], 0xff00ff00)) << samples;
        EXPECT_TRUE(close(p[2 * W + 40], 0xffff0000)) << samples;
        EXPECT_TRUE(close(p[14 * W + 40], 0xff00ff00)) << samples;
        EXPECT_TRUE(close(read(target)[3 * 32], 0xffff0000)) << samples;
    }
}

TEST_P(PictureTest, ReadingTheTargetThatIsBound) {
    OPEN();
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0xff204060);
    b.rectangle(scene.flat(false), 0, 0, W / 2, H, 0xffffffff);
    b.rectangle(scene.flat(true), 0, 0, W, H, 0xff808080, back);
    renderer->submit(b.finish(back));
    const auto p = read(back);
    EXPECT_TRUE(close(p[10], 0xff808080, 2));
    EXPECT_TRUE(close(p[W - 10], 0xff102030, 2));
}

TEST_P(PictureTest, BufferContentBelongsToTheDrawThatFollowsIt) {
    OPEN();
    auto* buffer = scene.buffer(sizeof(Vertex) * 6, false, true);
    auto* p = scene.flat(false);
    FrameBuilder b(1, 1);
    b.create(back).create(buffer).targets(back).clear(0);
    const std::array<uint32_t, 4> colors{0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffff00};
    for (size_t n = 0; n < colors.size(); ++n) {   // the first two discard, the others overwrite
        const auto v = rectangle_vertices(float(n) * 16, 0, float(n + 1) * 16, H, colors[n]);
        b.update(buffer, 0, std::as_bytes(std::span(v)), n < 2);
        b.from_buffer(p, buffer, 0, 6);
    }
    renderer->submit(b.finish(back));
    const auto got = read(back);
    for (size_t n = 0; n < colors.size(); ++n) EXPECT_TRUE(close(got[H / 2 * W + n * 16 + 8], colors[n])) << n;
}

TEST_P(PictureTest, DepthAndVertexShader) {
    OPEN();
    auto* depth = scene.target(W, H, gpu::Format::D24S8);
    auto* mesh = scene.buffer(72);
    const auto square = square_vertices();
    FrameBuilder b(1, 1);
    b.create(back).create(depth).create(mesh).update(mesh, 0, std::as_bytes(std::span(square))).targets(back, depth).clear(0xff000000);
    b.square(scene.solid(), mesh, placed(0, 0, 1), {1, 0, 0, 1});  // near: the middle half of the picture
    b.square(scene.solid(), mesh, placed(1, 0, 2), {0, 1, 0, 1});  // behind it, to the right
    renderer->submit(b.finish(back));
    const auto p = read(back);
    EXPECT_TRUE(close(p[H / 2 * W + W / 2], 0xffff0000));
    EXPECT_TRUE(close(p[H / 2 * W + W / 2 + 14], 0xffff0000)); // the near one hides the far one
    EXPECT_TRUE(close(p[H / 2 * W + W / 2 + 20], 0xff00ff00));
    EXPECT_TRUE(close(p[H / 2 * W + 4], 0xff000000));
}

TEST_P(PictureTest, OcclusionQueryCountsPixels) {
    OPEN();
    auto* q = scene.query();
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0).query(q, true);
    b.rectangle(scene.flat(false), 0, 0, 10, 10, ~0u);
    b.query(q, false);
    renderer->submit(b.finish(back));
    for (int n = 0; n < 1000 && !q->ready; ++n) SDL_Delay(1);
    ASSERT_TRUE(q->ready);
    EXPECT_EQ(q->samples, 100u);
    FrameBuilder last(2, 1);
    last.destroy(q);
    renderer->submit(last.finish(nullptr));
}

TEST_P(PictureTest, WindowPictureHasBarsAndGammaOnlyOnThePicture) {
    OPEN();
    renderer->window_resized(200, 96);             // twice the height; bars of 36 pixels at the sides
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0xff808080);
    auto f = b.finish(back);
    f->has_gamma = true;
    for (uint32_t n = 0; n < 768; ++n) f->gamma[n] = uint16_t(n % 256 * 257 / 2); // half as bright
    renderer->submit(std::move(f));
    ASSERT_TRUE(renderer->save_picture(cache / "window.png", true));
    ASSERT_TRUE(renderer->save_picture(cache / "game.png", false));
    int w, h;
    const auto window = load(cache / "window.png", w, h);
    ASSERT_EQ(w, 200); ASSERT_EQ(h, 96);
    EXPECT_TRUE(close(window[50 * 200 + 35], 0xff000000));
    EXPECT_TRUE(close(window[50 * 200 + 36], 0xff404040, 2));
    EXPECT_TRUE(close(window[50 * 200 + 163], 0xff404040, 2));
    EXPECT_TRUE(close(window[50 * 200 + 164], 0xff000000));
    const auto game = load(cache / "game.png", w, h);
    ASSERT_EQ(w, int(W));
    EXPECT_TRUE(close(game[0], 0xff808080));
}

TEST_P(PictureTest, DownscaledPictureKeepsItsBrightness) {
    OPEN();
    renderer->window_resized(int(W / 2), int(H / 2));
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0xff000000);
    for (uint32_t x = 0; x < W; x += 2) b.rectangle(scene.flat(false), float(x), 0, float(x + 1), H, 0xffffffff);
    renderer->submit(b.finish(back));
    ASSERT_TRUE(renderer->save_picture(cache / "small.png", true));
    int w, h;
    const auto p = load(cache / "small.png", w, h);
    ASSERT_EQ(w, int(W / 2));
    EXPECT_TRUE(close(p[10 * w + 10], 0xffbababa, 2)); // half the light of white, not half its code value
}

TEST_P(PictureTest, InterpolatedPictureLiesBetweenTheSteps) {
    Settings s;
    s.customize().frame_interpolation = true;
    OPEN(s);
    auto* mesh = scene.buffer(72);
    auto* p = scene.solid();
    const auto square = square_vertices();
    const auto submit = [&](uint64_t step, float x) {
        FrameBuilder b(step, step);
        if (step == 1) b.create(back).create(mesh).update(mesh, 0, std::as_bytes(std::span(square)));
        b.targets(back).clear(0xff000000);
        b.square(p, mesh, placed(x, 0, 2), {1, 1, 1, 1});
        auto f = b.finish(back);
        f->recorded_ns = now_ns();
        renderer->submit(std::move(f));
    };
    const auto left_edge = [&] { const auto v = read(back); for (uint32_t x = 0; x < W; ++x) if (v[H / 2 * W + x] == 0xffffffff) return int(x); return -1; };
    submit(1, -0.4f);
    const int first = left_edge();
    submit(2, 0.4f);
    const int between = left_edge();               // at once: close to the first step
    SDL_Delay(100);
    EXPECT_GE(between, first);
    EXPECT_LT(between, first + 8);
    submit(2, 0.4f);                               // long after the step: the end of the way
    EXPECT_EQ(left_edge(), first + 12);
}

TEST_P(PictureTest, DumpAndPipelineListAreWritten) {
    OPEN();
    FrameBuilder a(1, 1);
    a.create(back);
    renderer->submit(a.finish(nullptr));
    std::thread game([&] {
        for (uint64_t n = 2; n < 40; ++n) {
            FrameBuilder b(n, n);
            b.targets(back).clear(0xff204060);
            b.rectangle(scene.flat(false), 0, 0, 10, 10, ~0u);
            renderer->submit(b.finish(back));
            SDL_Delay(5);
        }
    });
    EXPECT_TRUE(renderer->dump_frame(cache / "dump"));
    game.join();
    EXPECT_TRUE(std::filesystem::exists(cache / "dump/frame.json"));
    int w, h;
    const auto p = load(cache / "dump/pass_00_color0.png", w, h);
    ASSERT_EQ(w, int(W));
    EXPECT_TRUE(close(p[20 * W + 20], 0xff204060));
    renderer.reset();                              // the resources of this renderer end here
    ASSERT_TRUE(std::filesystem::exists(cache / "pipelines.bin"));

    // A new start builds the known pipelines while nothing is drawn.
    std::string error;
    renderer = Renderer::create({.api = GetParam(), .cache_dir = cache, .validation = true}, error);
    ASSERT_TRUE(renderer) << error;
    back = scene.target(W, H);
    SDL_Delay(300);
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0xff204060);
    b.rectangle(scene.flat(false), 0, 0, 10, 10, 0xffffffff);
    renderer->submit(b.finish(back));
    EXPECT_TRUE(close(read(back)[5 * W + 5], 0xffffffff));
    EXPECT_EQ(renderer->take_stats().pipelines_created, 0u);
}

INSTANTIATE_TEST_SUITE_P(Both, PictureTest, ::testing::Values(gpu::Api::Vulkan, gpu::Api::OpenGL),
                         [](const auto& i) { return i.param == gpu::Api::Vulkan ? "Vulkan" : "OpenGL"; });
} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    ::testing::InitGoogleTest(&argc, argv);
    setenv("SDL_VIDEO_DRIVER", "offscreen", 0);
    if (!hardware()) {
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
    return RUN_ALL_TESTS();
}
