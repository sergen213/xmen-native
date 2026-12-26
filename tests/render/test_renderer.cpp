// The render thread with several callers, on the fake device. Also the target of the ThreadSanitizer run.
#include "fake_device.h"
#include "frames.h"
#include "render/clock.h"
#include "render/present.h"
#include "render/renderer.h"
#include <SDL3/SDL_events.h>
#include <algorithm>
#include <filesystem>
#include <format>
#include <gtest/gtest.h>
#include <thread>

using namespace xmn;
using namespace xmn::render;
using namespace xmn::render::test;

namespace {
class RendererTest : public ::testing::Test {
protected:
    void SetUp() override {
        FakeControl::get().reset();
        folder = std::filesystem::temp_directory_path() / ("xmn-render-" + std::to_string(getpid()));
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        back = scene.target(64, 48);
        mesh = scene.buffer(72);
        flat = scene.flat(false);
        solid = scene.solid();
    }
    void TearDown() override {
        renderer.reset();
        EXPECT_EQ(FakeControl::get().violations, 0);
        std::filesystem::remove_all(folder);
    }
    // The fake device never looks at the window; the renderer only asks whether there is one.
    void open(Settings s = {}, bool window = false) {
        std::string error;
        RendererDesc d;
        if (window) d.window = reinterpret_cast<SDL_Window*>(this);
        d.settings = s;
        d.cache_dir = folder;
        renderer = Renderer::create(d, error);
        ASSERT_TRUE(renderer) << error;
    }
    void submit(uint64_t number, uint64_t step) {
        FrameBuilder b(number, step);
        if (!created) { b.create(back).create(mesh).update(mesh, 0, std::as_bytes(std::span(square))); created = true; }
        b.targets(back).clear(0);
        for (int n = 0; n < 20; ++n) b.square(solid, mesh, placed(float(n) + float(step) * 0.1f, 0, 20), {1, 1, 1, 1});
        b.rectangle(flat, 0, 0, 10, 10, ~0u);
        auto f = b.finish(back);
        f->recorded_ns = now_ns();
        renderer->submit(std::move(f));
    }
    Scene scene;
    const std::vector<float> square = square_vertices();
    d3d9::TextureResource* back = nullptr;
    d3d9::BufferResource* mesh = nullptr;
    d3d9::PipelineState *flat = nullptr, *solid = nullptr;
    bool created = false;
    std::filesystem::path folder;
    std::unique_ptr<Renderer> renderer;
};

TEST_F(RendererTest, AnswersReadBacksInOrder) {
    open();
    for (uint64_t n = 1; n <= 20; ++n) {
        submit(n, n);
        std::promise<std::vector<std::byte>> p;
        auto f = p.get_future();
        FrameBuilder b(n, n);
        b.read(back, &p);
        renderer->submit(b.finish(nullptr));
        ASSERT_EQ(f.wait_for(std::chrono::seconds(10)), std::future_status::ready);
        EXPECT_EQ(f.get().size(), 64u * 48 * 4);
    }
    EXPECT_GE(renderer->take_stats().game_frames, 19u);
}

TEST_F(RendererTest, EverythingAtOnce) {
    Settings s;
    s.customize().frame_interpolation = true;
    open(s, true);
    std::atomic<bool> stop{false};
    std::atomic<int> turns{0};                     // a fast machine shows 300 frames before the pictures below are asked for
    std::thread game([&] { for (uint64_t n = 1; n <= 300 || turns < 40; ++n) submit(n, n / 4 + 1); stop = true; });
    std::thread loading([&] { while (!stop) { auto f = renderer->recycle(); f->number = 0; renderer->submit(std::move(f)); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } });
    while (!stop) {
        const int turn = ++turns;
        renderer->window_resized(640 + turn % 7, 480);
        renderer->set_active(turn % 5 != 0, turn % 3 != 0);
        s.customize().frame_interpolation = turn % 11 < 6;
        s.background_fps = 2000;
        renderer->set_settings(s);
        renderer->picture();
        renderer->take_stats();
        renderer->set_status_text(std::to_string(turn));
        if (turn % 9 == 0) renderer->toggle_overlay();
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = float(turn % 600);
        renderer->overlay_event(&e);
        if (turn == 20) { EXPECT_TRUE(renderer->save_picture(folder / "a.png", false)); EXPECT_TRUE(renderer->save_picture(folder / "b.png", true)); }
        if (turn == 30) { EXPECT_TRUE(renderer->dump_frame(folder / "dump")); }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    game.join();
    loading.join();
    EXPECT_TRUE(std::filesystem::exists(folder / "a.png"));
    EXPECT_TRUE(std::filesystem::exists(folder / "b.png"));
}

TEST_F(RendererTest, FrozenFrameIsRepeatedAndHoldsTheGame) {
    open({}, true);
    renderer->toggle_overlay();
    std::atomic<uint64_t> submitted{0};
    std::atomic<bool> stop{false};
    std::thread game([&] { for (uint64_t n = 1; !stop; ++n) { submit(n, n); submitted = n; } });
    const auto wait_for = [](auto done) { for (int n = 0; n < 5000 && !done(); ++n) std::this_thread::sleep_for(std::chrono::milliseconds(1)); return done(); };
    const auto click = [&] {                       // on "Freeze frame", the first box of the overlay's window
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = 25;
        e.motion.y = 85;
        renderer->overlay_event(&e);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (const bool down : {true, false}) {
            e = {};
            e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.down = down;
            EXPECT_EQ(renderer->overlay_event(&e), down);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    };
    ASSERT_TRUE(wait_for([&] { return submitted > 20; }));
    click();
    uint64_t held = 0;
    EXPECT_TRUE(wait_for([&] { const uint64_t now = submitted; std::this_thread::sleep_for(std::chrono::milliseconds(20)); held = submitted; return held == now; }));
    const int shown = FakeControl::get().presents;
    EXPECT_TRUE(wait_for([&] { return FakeControl::get().presents > shown + 20; }));
    EXPECT_EQ(submitted, held);
    click();
    EXPECT_TRUE(wait_for([&] { return submitted > held + 20; }));
    stop = true;
    game.join();
}

TEST_F(RendererTest, HdrIsUsedOnlyWhenAskedForAndOffered) {
    for (const Preset preset : {Preset::Classic, Preset::Ultra})
        for (const bool asked : {false, true}) for (const bool offered : {false, true}) {
            SCOPED_TRACE(std::format("preset {} asked {} offered {}", int(preset), asked, offered));
            auto& control = FakeControl::get();
            control.reset();
            control.hdr = offered;
            scene = {};                            // the objects belong to one renderer
            back = scene.target(64, 48);
            mesh = scene.buffer(72);
            flat = scene.flat(false);
            solid = scene.solid();
            created = false;
            Settings s;
            s.preset = preset;
            s.hdr = asked;
            open(s, true);
            renderer->window_resized(100, 60);
            for (uint64_t n = 1; n <= 5; ++n) submit(n, n);
            EXPECT_TRUE(renderer->save_picture(folder / "w.png", true));
            renderer.reset();
            EXPECT_GT(control.presents, 0);
            EXPECT_EQ(control.hdr_programs > 0, asked && offered);
            EXPECT_EQ(control.violations, 0);
        }
}

TEST_F(RendererTest, RepairsALostDevice) {
    open();
    FakeControl::get().lose_after = 5;
    for (uint64_t n = 1; n <= 30; ++n) submit(n, n);
    std::promise<std::vector<std::byte>> p;
    auto f = p.get_future();
    FrameBuilder b(31, 31);
    b.read(back, &p);
    renderer->submit(b.finish(nullptr));
    EXPECT_EQ(f.get().size(), 64u * 48 * 4);
    EXPECT_EQ(FakeControl::get().devices, 2);
    EXPECT_FALSE(renderer->lost());
}

TEST_F(RendererTest, KeepsAnsweringWhenTheDeviceIsGone) {
    open();
    submit(1, 1);
    FakeControl::get().refuse = 100;
    FakeControl::get().lose_after = 0;
    for (uint64_t n = 2; n <= 6; ++n) submit(n, n);
    std::promise<std::vector<std::byte>> p;
    auto f = p.get_future();
    FrameBuilder b(9, 9);
    b.read(back, &p);
    renderer->submit(b.finish(nullptr));
    EXPECT_TRUE(f.get().empty());
    EXPECT_TRUE(renderer->lost());
}

TEST_F(RendererTest, ReportsADeviceThatCannotBeOpened) {
    FakeControl::get().refuse = 1;
    std::string error;
    RendererDesc d;
    EXPECT_FALSE(Renderer::create(d, error));
    EXPECT_EQ(error, "refused");
}

TEST_F(RendererTest, LimitsTheFrameRateEvenly) {
    Settings s;
    s.fps_limit = 100;
    open(s);
    submit(1, 1);
    renderer->take_stats();
    for (uint64_t n = 2; n <= 41; ++n) submit(n, n);
    std::promise<std::vector<std::byte>> p;
    auto f = p.get_future();
    FrameBuilder b(50, 50);
    b.read(back, &p);
    renderer->submit(b.finish(nullptr));
    f.get();
    auto times = renderer->take_stats().present_ms;
    ASSERT_GE(times.size(), 30u);
    std::ranges::sort(times);
    EXPECT_NEAR(times[times.size() / 2], 10, 0.5);
}

TEST(Pacer, CatchesUpSmallDelaysAndForgetsLongOnes) {
    Pacer p;
    const int64_t start = 1'000'000'000, step = 10'000'000;
    EXPECT_EQ(p.next(start, step), start);
    EXPECT_EQ(p.next(start + 2'000'000, step), start + step);
    EXPECT_EQ(p.next(start + 23'000'000, step), start + 2 * step); // late by 3 ms: shown at once, the raster stays
    EXPECT_EQ(p.next(start + 24'000'000, step), start + 3 * step);
    EXPECT_EQ(p.next(start + 500'000'000, step), start + 500'000'000);
}

TEST(Layout, FitsWithBarsAndFillsRoundingGaps) {
    PictureRect r = fit_picture(1920, 1080, 800, 600);
    EXPECT_EQ(r.x, 240); EXPECT_EQ(r.width, 1440); EXPECT_EQ(r.y, 0); EXPECT_EQ(r.height, 1080);
    r = fit_picture(1000, 1000, 1280, 720);
    EXPECT_EQ(r.width, 1000); EXPECT_EQ(r.height, 563); EXPECT_EQ(r.y, 218);
    r = fit_picture(1366, 768, 1280, 720);         // 16:9 exactly would be 1365 wide
    EXPECT_EQ(r.x, 0); EXPECT_EQ(r.width, 1366); EXPECT_EQ(r.height, 768);
}
} // namespace
