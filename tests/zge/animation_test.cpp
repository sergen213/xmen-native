// Poses and running animations without the game: what no mission of the comparison reaches.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "zge/animation_player.h"
#include "zge/original.h"
#include <functional>
#include <gtest/gtest.h>
#include <sys/mman.h>

using namespace xmn;
using namespace xmn::zge;
namespace {
std::function<void()> g_body;
uint32_t body(uint32_t) { g_body(); return 0; }
class Animations : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        guest::init_thunks();
        guest::install_signal_handlers();
        ASSERT_EQ(mprotect(guest::ptr(0x85c000), 0x1000, PROT_READ | PROT_WRITE), 0); // variables of the program
        ASSERT_EQ(mprotect(guest::ptr(original::kEngineHeap & ~0xfffu), 0x4002000, PROT_READ | PROT_WRITE), 0);
        for (const addr page : {original::kEmptyBlocks, original::kEngineHeapReady, original::kPools}) ASSERT_EQ(mprotect(guest::ptr(page & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE), 0);
        *tree_end() = {{original::kTreeEnd}, {original::kTreeEnd}, {original::kTreeEnd}, 0, 0};
        start_pools();
    }
    static void on_guest(std::function<void()> f) {
        g_body = std::move(f);
        static const addr entry = guest::stdcall_thunk<body>("test body");
        const uint32_t threads[] = {guest::create_thread(entry, 0, 0, false, nullptr)};
        ASSERT_EQ(guest::wait_objects(threads, false, 20000), 0u);
    }
    // An object with `bones` bones, whose names are 1, 2, 3...
    static uint32_t count(uint32_t) { return 3; }
    static uint32_t names(uint32_t, uint32_t to) { for (uint32_t i = 0; i < 3; ++i) guest::ref<uint32_t>(to + i * 4) = 3 - i; return 0; }
    static SceneObject* object() {
        auto* const type = guest::ptr<SceneType>(guest::alloc(sizeof(SceneType)));
        type->bone_count.at = guest::cdecl_thunk<count>("bone count");
        type->bone_names.at = guest::cdecl_thunk<names>("bone names");
        auto* const o = guest::ptr<SceneObject>(guest::alloc(sizeof(SceneObject)));
        *o = {};
        o->type = {guest::to_guest(type)};
        return o;
    }
};
TEST_F(Animations, StepsMixTwoPosesByWeight) {
    on_guest([] {
        SceneObject* const o = object();
        o->poses = ptr_to(create_pose(o));
        Pose *const main = o->poses.get(), *const a = add_pose(o, 77), *const b = add_pose(o, 78);
        ASSERT_EQ(main->bone_count, 3u);
        EXPECT_EQ(main->bones.get()[0].bone, 1u);        // sorted
        EXPECT_EQ(find_pose(o, 78), b);
        const Vector one{1, 2, 3, 0}, two{3, 6, 9, 0};
        const Quaternion turned{1, 0, 0, 0};
        set_place(find_bone(a, 2), &one);
        set_place(find_bone(b, 2), &two);
        set_turn(find_bone(b, 3), &turned);
        const int32_t before = engine_heap().blocks;
        PoseStep* const s = add_step(o, 5, main, a, b, 0.25f);
        EXPECT_EQ(main->mode, Pose::BySteps);
        EXPECT_EQ(main->steps.get(), s);
        run(o, s);
        EXPECT_EQ(a->weight, 0.75f);
        EXPECT_EQ(b->weight, 0.25f);
        EXPECT_EQ(find_bone(main, 2)->place.x, 1.5f);
        EXPECT_EQ(find_bone(main, 2)->place.z, 4.5f);
        EXPECT_EQ(find_bone(main, 3)->turn.x, 1.0f);     // the first pose does not turn it, so the second one counts alone
        EXPECT_EQ(find_bone(main, 1)->turn.w, 1.0f);
        set_bone_weight(o, 77, 2, 0.125f);
        EXPECT_EQ(find_bone(a, 2)->weight, 0.125f);
        set_bone_weight(o, 99, 2, 0.5f);                 // no such pose: nothing happens
        EXPECT_EQ(engine_heap().blocks, before + 1);
        release_step(o, s);
        EXPECT_EQ(engine_heap().blocks, before);
    });
}
TEST_F(Animations, TimesOfOneRunMoveBack) {
    on_guest([] {
        Playing* const p = guest::ptr<Playing>(guest::alloc(2 * sizeof(Playing)));
        for (uint32_t i = 0; i < 2; ++i) {
            p[i] = {};
            p[i].start = float(5 + i);
            p[i].end = float(9 - i);
            p[i].id = i + 1;
        }
        p[0].next = ptr_to(p + 1);
        Pose* const pose = guest::ptr<Pose>(guest::alloc(sizeof(Pose)));
        *pose = {};
        pose->playing = ptr_to(p);
        shift_times(nullptr, pose, 2, 1.5f);
        EXPECT_EQ(p[0].start, 5.0f);
        EXPECT_EQ(p[1].start, 4.5f);
        EXPECT_EQ(p[1].end, 6.5f);
        EXPECT_EQ(newest_duration(pose), 4.0f);
    });
}
TEST_F(Animations, SpeedIsThatOfTheMainPose) {
    on_guest([] {
        create(&animated_objects(), original::kKeyLess, 0);
        auto* const a = guest::ptr<AnimatedObject>(guest::alloc(sizeof(AnimatedObject)));
        auto* const layers = guest::ptr<AnimationLayer>(guest::alloc(2 * sizeof(AnimationLayer)));
        auto* const poses = guest::ptr<Pose>(guest::alloc(2 * sizeof(Pose)));
        *a = {};
        a->key = 0x1234;
        for (int i = 0; i < 2; ++i) {
            poses[i] = {};
            poses[i].name = i ? Pose::kMain : 9;
            layers[i] = {};
            layers[i].pose = ptr_to(&poses[i]);
            layers[i].speed = float(i + 2);
            push_back(&a->layers, &layers[i]);
        }
        insert(&animated_objects(), a);
        auto* const o = guest::ptr<SceneObject>(0x1234);
        EXPECT_EQ(speed(o), 3.0f);
        EXPECT_EQ(set_speed(o, 0.5f, 9), 1);
        EXPECT_EQ(speed(o), 3.0f);
        EXPECT_EQ(layers[0].speed, 0.5f);
        EXPECT_EQ(speed(guest::ptr<SceneObject>(0x9999)), 0.0f);

        // Only the pose with this name counts, and it ends when its newest animation is behind the time of the layer.
        auto* const p = guest::ptr<Playing>(guest::alloc(sizeof(Playing)));
        *p = {};
        p->end = 2;
        poses[0].playing = ptr_to(p);
        layers[0].time = 2;
        EXPECT_EQ(has_ended(o, 9), 0);
        EXPECT_EQ(has_ended(o, Pose::kMain), 1);
        layers[0].time = 2.5f;
        EXPECT_EQ(has_ended(o, 9), 1);
    });
}
TEST_F(Animations, EntityGivesItsMemoryBack) {
    on_guest([] {
        engine_heap();
        const int32_t before = engine_heap().blocks;
        auto* const e = static_cast<Entity*>(operator_new(sizeof(Entity)));
        e->create();
        EXPECT_EQ(engine_heap().blocks, before + 1);
        e->destroy_and_free(0);
        EXPECT_EQ(engine_heap().blocks, before + 1);
        e->destroy_and_free(1);
        EXPECT_EQ(engine_heap().blocks, before);
    });
}
} // namespace
