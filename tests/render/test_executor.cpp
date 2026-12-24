// Pass building and resource handling, on a device that checks the rules of gpu.h.
#include "fake_device.h"
#include "frames.h"
#include "render/executor.h"
#include <gtest/gtest.h>

using namespace xmn;
using namespace xmn::render;
using namespace xmn::render::test;

namespace {
class ExecutorTest : public ::testing::Test {
protected:
    ExecutorTest() : cache("", 1), executor(cache) { cache.set_device(&device); executor.set_device(&device); }
    ~ExecutorTest() override {
        executor.set_device(nullptr);
        cache.set_device(nullptr);
        EXPECT_EQ(device.violations, 0);
    }
    void run(FrameBuilder& b, d3d9::TextureResource* back, ExecuteOptions o = {}) {
        frame = b.finish(back);
        again(o);
    }
    void again(ExecuteOptions o = {}) {
        device.calls.clear();
        device.begin_frame();
        executor.execute(*frame, o);
        device.end_frame();
    }
    size_t passes() const { return device.count("begin_pass game"); }

    FakeDevice device{true};
    PipelineCache cache;
    Executor executor;
    Scene scene;
    std::unique_ptr<d3d9::Frame> frame;
};

TEST_F(ExecutorTest, ClearOfTheWholeTargetBecomesTheLoadOperation) {
    auto *back = scene.target(64, 64), *depth = scene.target(64, 64, gpu::Format::D24S8);
    auto* p = scene.flat(false);
    FrameBuilder b(1, 1);
    b.create(back).create(depth).targets(back, depth).clear(0xff102030);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    run(b, back);
    EXPECT_EQ(device.count("begin_pass"), 1u);
    EXPECT_EQ(device.count("begin_pass game color=1 depth=1"), 1u); // Load::Clear
    EXPECT_EQ(device.count("draw"), 2u);
    EXPECT_EQ(device.count("clear_attachments"), 0u);
}

TEST_F(ExecutorTest, PartialClearStaysInsideThePass) {
    auto* back = scene.target(64, 64);
    auto* p = scene.flat(false);
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.clear(~0u, 1, {.x = 5, .y = 5, .width = 10, .height = 10});
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    run(b, back);
    EXPECT_EQ(passes(), 1u);
    EXPECT_EQ(device.count("clear_attachments"), 1u);
}

TEST_F(ExecutorTest, RecordingTheSameTargetsTwiceDoesNotEndThePass) {
    auto* back = scene.target(64, 64);
    auto* p = scene.flat(false);
    FrameBuilder b(1, 1);
    b.create(back).targets(back);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.targets(back);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    run(b, back);
    EXPECT_EQ(passes(), 1u);
}

TEST_F(ExecutorTest, UpdatesBetweenDrawsMoveInFrontOfThePass) {
    auto* back = scene.target(64, 64);
    auto* buffer = scene.buffer(4096, false, true);
    auto* unused = scene.texture(4, 4);
    auto* p = scene.flat(false);
    const auto v = rectangle_vertices(0, 0, 10, 10, ~0u);
    const auto bytes = std::as_bytes(std::span(v));
    FrameBuilder b(1, 1);
    b.create(back).create(buffer).create(unused).targets(back);
    for (uint32_t n = 0; n < 4; ++n) {             // the game appends and draws in turns
        b.update(buffer, n * uint32_t(bytes.size()), bytes);
        b.from_buffer(p, buffer, n * uint32_t(bytes.size()), 6);
    }
    b.fill(unused, 0);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    run(b, back);
    EXPECT_EQ(passes(), 1u);
    EXPECT_EQ(device.count("update_buffer"), 4u);
    EXPECT_EQ(device.count("update_texture"), 1u);
}

TEST_F(ExecutorTest, OverwritingUsedVerticesNeedsDiscardToKeepThePass) {
    auto* back = scene.target(64, 64);
    auto* buffer = scene.buffer(1024, false, true);
    auto* p = scene.flat(false);
    const auto v = rectangle_vertices(0, 0, 10, 10, ~0u);
    for (const bool discard : {true, false}) {
        FrameBuilder b(1, 1);
        if (discard) b.create(back).create(buffer);
        b.targets(back);
        for (int n = 0; n < 3; ++n) {
            b.update(buffer, 0, std::as_bytes(std::span(v)), discard);
            b.from_buffer(p, buffer, 0, 6);
        }
        run(b, back);
        EXPECT_EQ(passes(), discard ? 1u : 3u);
        EXPECT_EQ(executor.stats().renamed_buffers, discard ? 2u : 0u);
        EXPECT_EQ(executor.stats().draws, 3u);
    }
}

TEST_F(ExecutorTest, ChangingATextureThatWasDrawnEndsThePass) {
    auto *back = scene.target(64, 64), *t = scene.texture(4, 4);
    auto* p = scene.flat(true);
    FrameBuilder b(1, 1);
    b.create(back).create(t).targets(back).fill(t, 1);
    b.rectangle(p, 0, 0, 10, 10, ~0u, t);
    b.fill(t, 2);
    b.rectangle(p, 0, 0, 10, 10, ~0u, t);
    run(b, back);
    EXPECT_EQ(passes(), 2u);
    // A replay has to do both updates again, because the texture ends with the second content.
    again({.replay = true});
    EXPECT_EQ(device.count("update_texture"), 2u);
}

TEST_F(ExecutorTest, ReplayDrawsWithoutRepeatingResourceWork) {
    auto *back = scene.target(64, 64), *t = scene.texture(4, 4);
    auto* p = scene.flat(true);
    std::promise<std::vector<std::byte>> result;
    auto future = result.get_future();
    FrameBuilder b(1, 1);
    b.create(back).create(t).fill(t, 1).targets(back).clear(0);
    b.rectangle(p, 0, 0, 10, 10, ~0u, t);
    b.read(back, &result).destroy(t);
    executor.hold_destroys(true);
    run(b, back);
    EXPECT_EQ(future.get().size(), 64u * 64 * 4);
    again({.replay = true});
    EXPECT_EQ(device.count("create_texture") + device.count("update_texture") + device.count("read_texture"), 0u);
    EXPECT_EQ(executor.stats().draws, 1u);
    EXPECT_EQ(executor.textures().size(), 2u);
    executor.release_held();
    EXPECT_EQ(executor.textures().size(), 1u);
}

TEST_F(ExecutorTest, ReadingTheBoundTargetUsesACopy) {
    auto* back = scene.target(64, 64);
    auto* p = scene.flat(true);
    FrameBuilder b(1, 1);
    b.create(back).targets(back).clear(0);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.rectangle(p, 0, 0, 10, 10, ~0u, back);
    run(b, back);
    EXPECT_EQ(executor.stats().feedback_copies, 1u);
    EXPECT_EQ(passes(), 2u);
}

TEST_F(ExecutorTest, MultisampledTargetIsResolvedOnceBeforeItIsRead) {
    auto *back = scene.target(64, 64), *scene_target = scene.target(64, 64, gpu::Format::BGRA8, 4);
    auto *p = scene.flat(false), *q = scene.flat(true);
    FrameBuilder b(1, 1);
    b.create(back).create(scene_target).targets(scene_target).clear(0);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.targets(back);
    b.rectangle(q, 0, 0, 10, 10, ~0u, scene_target);
    b.rectangle(q, 0, 0, 10, 10, ~0u, scene_target);
    run(b, back);
    EXPECT_EQ(device.count("resolve_texture"), 1u);
    EXPECT_EQ(passes(), 2u);
}

TEST_F(ExecutorTest, TargetSharingAMultisampledDepthBufferBecomesMultisampled) {
    auto *back = scene.target(64, 64, gpu::Format::BGRA8, 4), *depth = scene.target(64, 64, gpu::Format::D24S8, 4), *mask = scene.target(64, 64);
    FrameBuilder b(1, 1);
    b.create(back).create(depth).create(mask).targets(back, depth).clear(0);
    b.rectangle(scene.flat(false), 0, 0, 10, 10, ~0u);
    b.targets(mask, depth).clear(0, 1, {.width = 32, .height = 32});
    b.rectangle(scene.flat(false), 0, 0, 10, 10, ~0u);
    b.targets(back, depth);
    b.rectangle(scene.flat(true), 0, 0, 10, 10, ~0u, mask);
    run(b, back);                                  // the device complains about unequal targets
    EXPECT_EQ(samples_of(*mask), 4u);
    EXPECT_EQ(mask->desc.samples, 1u);             // the front end reads this one
    EXPECT_EQ(executor.stats().draws, 3u);
    EXPECT_EQ(executor.stats().resolves, 1u);
}

TEST_F(ExecutorTest, ClearOfAnotherTargetWaitsUntilItIsUsed) {
    auto *back = scene.target(64, 64), *other = scene.target(32, 32);
    auto* p = scene.flat(false);
    FrameBuilder b(1, 1);
    b.create(back).create(other);
    b.targets(back).clear(0);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.targets(other).clear(~0u);
    b.targets(back);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    b.targets(other);
    b.rectangle(p, 0, 0, 10, 10, ~0u);
    run(b, back);
    EXPECT_EQ(passes(), 2u);
    EXPECT_EQ(device.count("begin_pass game color=1"), 2u);
    EXPECT_EQ(device.count("begin_pass"), 2u);
}

TEST_F(ExecutorTest, OverlappingQueriesAddUpTheirParts) {
    auto *back = scene.target(64, 64), *other = scene.target(64, 64);
    auto* p = scene.flat(false);
    auto *a = scene.query(), *c = scene.query();
    FrameBuilder b(1, 1);
    b.create(back).create(other).targets(back);
    b.query(a, true);
    b.rectangle(p, 0, 0, 10, 10, ~0u);             // a
    b.query(c, true);
    b.rectangle(p, 0, 0, 10, 10, ~0u);             // a and c
    b.targets(other);
    b.rectangle(p, 0, 0, 10, 10, ~0u);             // a and c, another pass
    b.query(a, false);
    b.rectangle(p, 0, 0, 10, 10, ~0u);             // c
    b.query(c, false);
    run(b, back);
    executor.poll_queries(true);
    ASSERT_TRUE(a->ready && c->ready);
    EXPECT_EQ(a->samples, 300u);                   // the fake device says 100 for every part
    EXPECT_EQ(c->samples, 300u);
    FrameBuilder last(2, 1);
    last.destroy(a).destroy(c);
    run(last, back);
}

TEST_F(ExecutorTest, LargePayloadsAreNotUploadedTwice) {
    auto *back = scene.target(64, 64), *big = scene.texture(512, 512);
    auto* p = scene.flat(true);
    FrameBuilder b(1, 1);
    b.create(back).create(big).targets(back);
    b.rectangle(p, 0, 0, 10, 10, ~0u, big);
    b.fill(big, 1);
    b.rectangle(p, 0, 0, 10, 10, ~0u, big);
    device.calls.clear();
    frame = b.finish(back);
    device.begin_frame();
    executor.execute(*frame, {});
    EXPECT_LT(device.statistics().uploaded_bytes, 65536u);
    device.end_frame();
    EXPECT_EQ(executor.stats().draws, 2u);
}

TEST_F(ExecutorTest, ResourcesReturnWithTheirContentAfterALoss) {
    auto *back = scene.target(64, 64), *t = scene.texture(4, 4);
    auto* buffer = scene.buffer(256);
    FrameBuilder b(1, 1);
    const std::vector<uint32_t> words(16, 7);
    b.create(back).create(t).create(buffer).fill(t, 0x11223344).update(buffer, 16, std::as_bytes(std::span(words)));
    run(b, back);
    executor.set_device(nullptr);
    cache.set_device(nullptr);
    EXPECT_FALSE(t->gpu);
    FakeDevice second(true);
    FakeControl::get().reset();
    cache.set_device(&second);
    executor.set_device(&second);
    EXPECT_TRUE(back->gpu && t->gpu && buffer->gpu);
    EXPECT_EQ(FakeControl::get().texture_bytes, 64u);
    EXPECT_GE(FakeControl::get().buffer_bytes, 256u);
    EXPECT_EQ(second.violations, 0);
    executor.set_device(nullptr);
    cache.set_device(nullptr);
}

TEST_F(ExecutorTest, SceneLayoutFindsTheEndOfOpaqueAndTheHud) {
    auto* glow = scene.target(32, 32);
    auto *back = scene.target(64, 64), *depth = scene.target(64, 64, gpu::Format::D24S8);
    auto *solid = scene.solid(), *flat = scene.flat(false);
    d3d9::PipelineState glass = *solid;
    glass.desc.blend[0].enable = true;
    glass.desc.depth_write = false;
    auto* blended = scene.copy(glass);
    auto* mesh = scene.buffer(72);
    FrameBuilder first(0, 0);
    first.create(glow);
    run(first, nullptr);
    FrameBuilder b(1, 1);
    b.create(back).create(depth).create(mesh).targets(back, depth).clear(0); // commands 0 to 3
    b.square(solid, mesh, placed(0, 0, 5), {1, 1, 1, 1}); // 4
    b.square(solid, mesh, placed(1, 0, 5), {1, 1, 1, 1}); // 5
    b.square(blended, mesh, placed(0, 0, 4), {1, 1, 1, 1}); // 6
    b.stretch(back, glow);                         // 7
    b.rectangle(scene.flat(true), 0, 0, 64, 64, ~0u, glow); // 8: laid over the scene
    b.rectangle(flat, 0, 0, 10, 10, ~0u);          // 9
    run(b, back);
    const SceneLayout s = analyse_scene(*frame);
    EXPECT_EQ(s.first, 4u);
    EXPECT_EQ(s.opaque_end, 6u);
    EXPECT_EQ(s.scene_end, 7u);
    EXPECT_EQ(s.hud, 9u);

    struct Count : Hooks {
        int opaque = 0, scene = 0, hud = 0;
        void opaque_done(const ScenePoint& p) override { ++opaque; EXPECT_EQ(p.command, 6u); EXPECT_NE(p.targets, nullptr); }
        void scene_done(const ScenePoint& p) override { ++scene; EXPECT_EQ(p.command, 7u); }
        void before_hud(const ScenePoint& p) override { ++hud; EXPECT_EQ(p.command, 9u); }
    } hooks;
    again({.hooks = &hooks});
    EXPECT_EQ(hooks.opaque, 1);
    EXPECT_EQ(hooks.scene, 1);
    EXPECT_EQ(hooks.hud, 1);
    EXPECT_EQ(executor.stats().draws, 5u);
}
} // namespace
