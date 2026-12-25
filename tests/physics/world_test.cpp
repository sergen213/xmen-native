#include "physics/physics.h"

#include <gtest/gtest.h>

#include <cmath>

using namespace xmn::physics;
namespace {
constexpr float kStep = 1.0f / 30;
BodyId ground(World& w, Filter filter = {}) {
    const Vec3 points[]{{-50, 0, -50}, {50, 0, -50}, {50, 0, 50}, {-50, 0, 50}};
    const Triangle faces[]{{0, 2, 1, 7}, {0, 3, 2, 9}};
    return w.add({.shape = mesh(points, faces), .filter = filter});
}
BodyId ball(World& w, Vec3 at, Motion motion = Motion::Free, Filter filter = {}) {
    return w.add({.shape = sphere(0.5f), .place = {at, {}}, .motion = motion, .filter = filter});
}
} // namespace

TEST(World, FallenBodyRestsOnTheGround) {
    World w({});
    ground(w);
    const BodyId b = ball(w, {0, 3, 0});
    for (int i = 0; i < 150; ++i) ASSERT_TRUE(w.step(kStep));
    EXPECT_NEAR(w.place(b).position.y, 0.5f, 0.03f);
    EXPECT_NEAR(w.velocity(b).y, 0, 0.01f);
}
TEST(World, EqualInputsGiveEqualRuns) {
    const auto run = [] {
        World w({});
        ground(w);
        std::vector<BodyId> all;
        for (int i = 0; i < 40; ++i)
            all.push_back(w.add({.shape = box({0.3f, 0.2f, 0.4f}), .place = {{std::sin(float(i)), 1 + 0.5f * float(i), std::cos(float(i))}, {}}, .motion = Motion::Free}));
        for (int i = 0; i < 200; ++i) w.step(kStep);
        std::vector<float> out;
        for (const BodyId b : all) {
            const Place p = w.place(b);
            out.insert(out.end(), {p.position.x, p.position.y, p.position.z, p.turn.x, p.turn.y, p.turn.z, p.turn.w});
        }
        return out;
    };
    EXPECT_EQ(run(), run());
}
TEST(World, RayFindsTheNearestSurfaceAndItsPart) {
    World w({});
    const BodyId floor = ground(w), b = ball(w, {0, 3, 0}, Motion::Fixed);
    const auto hit = w.cast_ray({0, 10, 0}, {0, -10, 0});
    ASSERT_TRUE(hit);
    EXPECT_EQ(hit->body, b);
    EXPECT_NEAR(hit->fraction, 6.5f / 20, 1e-4f);
    EXPECT_NEAR(hit->normal.y, 1, 1e-4f);
    const auto all = w.cast_ray_all({20, 10, -20}, {20, -10, -20});
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].body, floor);
    EXPECT_EQ(all[0].part, 7u);
    EXPECT_EQ(w.cast_ray({-20, 10, 20}, {-20, -10, 20})->part, 9u);
    EXPECT_EQ(w.cast_ray_all({0, 10, 0}, {0, -10, 0}).size(), 2u);
    const auto below = w.cast_ray({5, -1, 5}, {5, 1, 5}); // from below: the normal faces the ray
    ASSERT_TRUE(below);
    EXPECT_NEAR(below->normal.y, -1, 1e-4f);
}
TEST(World, RayFromInsideABodyDoesNotHitIt) {
    World w({});
    ball(w, {0, 3, 0}, Motion::Fixed);
    EXPECT_FALSE(w.cast_ray({0, 3, 0}, {0, 10, 0}));
}
TEST(World, LayersGroupsAndTheGameDecideWhatIsHit) {
    World w({});
    const BodyId b = ball(w, {0, 0, 0}, Motion::Moved, {.layer = 3, .group = 5});
    const Vec3 from{0, 5, 0}, to{0, -5, 0};
    EXPECT_TRUE(w.cast_ray(from, to, {.layer = 3}));
    EXPECT_FALSE(w.cast_ray(from, to, {.layer = 4, .group = 5})); // the same group
    w.set_filter(b, {.layer = 3, .group = 5, .part = 2, .avoids = 1});
    EXPECT_FALSE(w.cast_ray(from, to, {.layer = 4, .group = 5, .part = 1, .avoids = 0}));
    EXPECT_TRUE(w.cast_ray(from, to, {.layer = 4, .group = 5, .part = 3, .avoids = 1}));
    w.set_touching(3, 4, false);
    EXPECT_FALSE(w.cast_ray(from, to, {.layer = 4}));
    EXPECT_FALSE(w.cast_ray(from, to, {}, [&](BodyId x) { return x != b; }));
    w.set_filter(b, {.layer = 6});
    EXPECT_TRUE(w.cast_ray(from, to, {.layer = 4, .group = 5}));
}
TEST(World, SweptCapsuleStopsAtAWall) {
    World w({});
    w.add({.shape = box({0.5f, 5, 5}), .place = {{3, 0, 0}, {}}});
    const auto hit = w.cast_shape(capsule({0, -0.5f, 0}, {0, 0.5f, 0}, 0.4f), {}, {10, 0, 0});
    ASSERT_TRUE(hit);
    EXPECT_NEAR(hit->fraction, 0.21f, 0.002f);
    EXPECT_NEAR(hit->normal.x, -1, 1e-3f);
    EXPECT_NEAR(hit->place.x, 2.5f, 0.01f);
}
TEST(World, AreaNoticesButDoesNotStop) {
    World w({.gravity = {}});
    const BodyId area = w.add({.shape = box({1, 1, 1}), .area = true});
    const BodyId b = ball(w, {-4, 0, 0});
    w.set_velocity(b, {6, 0, 0}, {});
    int entered = 0;
    w.on_contact([&](const Contact& c) { entered += c.begins && (c.first == area || c.second == area); });
    for (int i = 0; i < 60; ++i) w.step(kStep);
    EXPECT_EQ(entered, 1);
    EXPECT_GT(w.place(b).position.x, 5);
    EXPECT_FALSE(w.cast_ray({0, 5, 0}, {0, -5, 0}));
    EXPECT_TRUE(w.overlaps(box({1, 1, 1}), {}).empty());
}
TEST(World, OverlapsNameEachBodyOnce) {
    World w({});
    const BodyId floor = ground(w), b = ball(w, {0, 0.5f, 0}, Motion::Fixed);
    ball(w, {9, 5, 0}, Motion::Fixed);
    EXPECT_EQ(w.overlaps(sphere(1), {}), (std::vector{std::min(floor, b), std::max(floor, b)}));
}
TEST(World, MovedBodyArrivesAndPushes) {
    World w({.gravity = {}});
    const BodyId pusher = ball(w, {-2, 0, 0}, Motion::Moved), b = ball(w, {0, 0, 0});
    for (int i = 1; i <= 30; ++i) {
        w.move_to(pusher, {{-2 + float(i) / 10, 0, 0}, {}}, kStep);
        w.step(kStep);
    }
    EXPECT_NEAR(w.place(pusher).position.x, 1, 1e-3f);
    EXPECT_GT(w.place(b).position.x, 1.9f);
}
TEST(World, BodyChangesItsMotion) {
    World w({});
    const BodyId b = ball(w, {0, 5, 0}, Motion::Fixed);
    w.step(kStep);
    EXPECT_EQ(w.place(b).position.y, 5);
    w.set_motion(b, Motion::Free);
    for (int i = 0; i < 10; ++i) w.step(kStep);
    EXPECT_LT(w.place(b).position.y, 4.8f);
}
TEST(World, RefusesWhatItCannotSimulate) {
    World w({.most_bodies = 1});
    const Vec3 points[]{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}};
    const Triangle good[]{{0, 1, 2, 0}}, bad[]{{0, 1, 3, 0}};
    EXPECT_FALSE(mesh(points, bad));
    EXPECT_FALSE(convex(std::span(points, 1)));
    EXPECT_EQ(w.add({}), kNoBody);
    EXPECT_EQ(w.add({.shape = mesh(points, good), .motion = Motion::Free}), kNoBody);
    const BodyId b = ball(w, {});
    EXPECT_NE(b, kNoBody);
    EXPECT_EQ(ball(w, {}), kNoBody);
    w.remove(b);
    w.remove(b);
    EXPECT_NE(ball(w, {}), kNoBody);
}
