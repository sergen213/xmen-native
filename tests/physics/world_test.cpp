#include "physics/physics.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace xmn::physics;
namespace {
constexpr float kStep = 1.0f / 30;
BodyId ground(World& w, Filter filter = {}, float bounce = 0) {
    const Vec3 points[]{{-50, 0, -50}, {50, 0, -50}, {50, 0, 50}, {-50, 0, 50}};
    const Triangle faces[]{{0, 2, 1, 7}, {0, 3, 2, 9}};
    return w.add({.shape = mesh(points, faces), .filter = filter, .bounce = bounce});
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
TEST(World, OverlapAtTheStartNamesAPlaceOnBoth) {
    World w({});
    ball(w, {0, 0, 0}, Motion::Fixed);
    const auto hits = w.cast_shape_surfaces(sphere(0.2f), {{-0.6f, 0, 0}, {}}, {0, 0, 0});
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_EQ(hits[0].fraction, 0);
    EXPECT_NEAR(hits[0].place.x, -0.5f, 1e-3f);
    EXPECT_NEAR(hits[0].own.x, -0.4f, 1e-3f);
}
TEST(World, QuestionForAllLooksAtNoLayer) {
    World w({});
    w.set_touching(3, 5, false);
    const BodyId b = ball(w, {0, 0, 0}, Motion::Fixed, {.layer = 5});
    EXPECT_TRUE(w.cast_shape_surfaces(sphere(0.1f), {{-5, 0, 0}, {}}, {5, 0, 0}, {.layer = 3}).empty());
    EXPECT_FALSE(w.cast_shape_surfaces(sphere(0.1f), {{-5, 0, 0}, {}}, {5, 0, 0}, {.layer = 3, .all = true}).empty());
    EXPECT_TRUE(w.cast_shape_surfaces(sphere(0.1f), {{-5, 0, 0}, {}}, {5, 0, 0}, {.layer = 3, .all = true}, [b](BodyId id) { return id != b; }).empty());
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
// A ball on an arm: the second end of a joint in the origin whose first end stands still. Turned with `spin` until the limit holds it.
Quat turned_to_the_limit(Joint j, Vec3 spin) {
    World w({.gravity = {}});
    j.first.body = ball(w, {0, 0, 0}, Motion::Fixed);
    j.second.body = w.add({.shape = sphere(0.1f), .motion = Motion::Free, .angular_damping = 0, .ghost = true}); // the two stand in each other
    EXPECT_NE(w.join(j), kNoJoint);
    for (int i = 0; i < 120; ++i) {
        w.set_velocity(j.second.body, {}, spin);
        w.step(kStep);
    }
    for (int i = 0; i < 30; ++i) w.step(kStep);
    const Place p = w.place(j.second.body);
    EXPECT_NEAR(p.position.x, 0, 0.01f);
    return p.turn;
}
float angle(float part, Quat q) { return 2 * std::atan2(part, q.w); }
TEST(World, HingeStopsAtBothLimits) {
    const Joint j{.first = {.axis = {0, 1, 0}, .side = {1, 0, 0}}, .second = {.axis = {0, 1, 0}, .side = {1, 0, 0}}, .hinge = true, .turn = {-0.3f, 1.1f}};
    const Quat up = turned_to_the_limit(j, {0, 2, 0}), down = turned_to_the_limit(j, {0, -2, 0});
    EXPECT_NEAR(angle(up.y, up), 1.1f, 0.08f);
    EXPECT_NEAR(angle(down.y, down), -0.3f, 0.08f);
}
TEST(World, HingeWhoseLimitsLeaveOutTheStart) {
    const Joint j{.first = {.axis = {0, 1, 0}, .side = {1, 0, 0}}, .second = {.axis = {0, 1, 0}, .side = {1, 0, 0}}, .hinge = true, .turn = {0.4f, 1.f}};
    const Quat up = turned_to_the_limit(j, {0, 2, 0}), down = turned_to_the_limit(j, {0, -2, 0});
    EXPECT_NEAR(angle(up.y, up), 1.f, 0.08f);
    EXPECT_NEAR(angle(down.y, down), 0.4f, 0.08f);
}
TEST(World, ConeTiltAndTurnHaveTheirOwnLimits) {
    // The axis is x, the side y: round z the axis tilts towards the side, round y it only leaves the first axis.
    const Joint j{.turn = {-0.2f, 0.7f}, .cone = 0.9f, .tilt = {-0.1f, 0.5f}};
    EXPECT_NEAR(angle(turned_to_the_limit(j, {0, 0, 2}).z, turned_to_the_limit(j, {0, 0, 2})), 0.5f, 0.08f);
    EXPECT_NEAR(angle(turned_to_the_limit(j, {0, 0, -2}).z, turned_to_the_limit(j, {0, 0, -2})), -0.1f, 0.08f);
    EXPECT_NEAR(angle(turned_to_the_limit(j, {2, 0, 0}).x, turned_to_the_limit(j, {2, 0, 0})), 0.7f, 0.08f);
    EXPECT_NEAR(angle(turned_to_the_limit(j, {-2, 0, 0}).x, turned_to_the_limit(j, {-2, 0, 0})), -0.2f, 0.08f);
}
TEST(World, JointGoesWithItsBody) {
    World w({.gravity = {}});
    const BodyId a = ball(w, {0, 0, 0}), b = ball(w, {2, 0, 0});
    const JointId j = w.join({.first = {.body = a, .at = {1, 0, 0}}, .second = {.body = b, .at = {-1, 0, 0}}});
    w.set_velocity(a, {-3, 0, 0}, {});
    for (int i = 0; i < 60; ++i) w.step(kStep);
    EXPECT_NEAR(w.place(b).position.x - w.place(a).position.x, 2, 0.02f);
    w.remove(a);
    w.part(j);
    EXPECT_TRUE(w.step(kStep));
    EXPECT_EQ(w.join({.first = {.body = a}, .second = {.body = b}}), kNoJoint);
}
TEST(World, SkinHoldsBodiesApartButNoRays) {
    World w({});
    w.add({.shape = box({10, 0.5f, 10}), .place = {{0, -0.5f, 0}, {}}, .skin = 0.05f});
    const BodyId b = w.add({.shape = box({0.5f, 0.5f, 0.5f}), .place = {{0, 0.7f, 0}, {}}, .motion = Motion::Free, .skin = 0.05f});
    const BodyId bare = w.add({.shape = box({0.5f, 0.5f, 0.5f}), .place = {{4, 0.7f, 0}, {}}, .motion = Motion::Free});
    for (int i = 0; i < 90; ++i) w.step(kStep);
    EXPECT_NEAR(w.place(b).position.y, 0.6f, 0.025f);      // Jolt lets surfaces sink into each other by up to 0.02
    EXPECT_NEAR(w.place(bare).position.y, 0.55f, 0.025f);
    const auto hit = w.cast_ray({0, 5, 0}, {0, 0.2f, 0});
    ASSERT_TRUE(hit);
    EXPECT_NEAR(hit->place.y, w.place(b).position.y + 0.5f, 1e-3f);
}
TEST(World, OnlyBodiesNearEnoughBounceInAStep) {
    World w({.gravity = {}, .look_ahead = 0.1f});
    ground(w, {}, 0.5f);                                   // the two bounces are combined as the middle of both, as in the original
    const BodyId b = w.add({.shape = box({0.2f, 0.2f, 0.2f}), .place = {{0, 0.28f, 0}, {}}, .motion = Motion::Free, .bounce = 0.5f, .linear_damping = 0});
    const BodyId away = w.add({.shape = box({0.2f, 0.2f, 0.2f}), .place = {{5, 0.32f, 0}, {}}, .motion = Motion::Free, .bounce = 0.5f, .linear_damping = 0});
    for (const BodyId id : {b, away}) w.set_velocity(id, {0, -20, 0}, {}); // 0.67 m in this step
    w.step(kStep);
    EXPECT_NEAR(w.velocity(b).y, 10, 0.1f);                // 0.08 m from the ground
    EXPECT_NEAR(w.velocity(away).y, -20, 0.1f);            // 0.12 m: it goes on into the ground, as in Havok
}
TEST(World, ATouchNamesItsPointsAndWhatTheyHadBefore) {
    World w({});
    ground(w);
    w.add({.shape = box({0.2f, 0.2f, 0.2f}), .place = {{0, 0.25f, 0}, {}}, .motion = Motion::Free});
    int now = 0;                                           // points that are, followed from the reports alone
    float fastest = 0;
    w.on_touch([&](TouchPhase, const Touch& t) {
        EXPECT_EQ(int(t.before), now);
        now = t.points;
        fastest = std::max(fastest, t.speed);
    });
    for (int i = 0; i < 15; ++i) w.step(kStep);
    EXPECT_EQ(now, 4);                                     // a flat box lies on four corners
    EXPECT_LT(fastest, 1);                                 // it falls 5 cm; gravity of the step under way does not count
}
TEST(World, AsInTheOriginalAResingGroupSleepsAfterFiveLooks) {
    World w({.as_original = true});
    ground(w);
    const BodyId low = w.add({.shape = box({0.2f, 0.2f, 0.2f}), .place = {{0, 0.2f, 0}, {}}, .motion = Motion::Free});
    const BodyId high = w.add({.shape = box({0.2f, 0.2f, 0.2f}), .place = {{0, 0.6f, 0}, {}}, .motion = Motion::Free});
    for (int i = 0; i < 15; ++i) w.step(kStep);            // 0.5 s: not yet five looks
    EXPECT_FALSE(w.sleeping(low) || w.sleeping(high));
    for (int i = 0; i < 30; ++i) w.step(kStep);
    EXPECT_TRUE(w.sleeping(low) && w.sleeping(high));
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
TEST(World, ShapeDeepInsideABoxStillHasADistance) {
    World w({});
    const BodyId b = w.add({.shape = box({4, 1.2f, 4}), .place = {{0, 1.2f, 0}, {}}, .motion = Motion::Moved});
    for (const float height : {0.45f, 0.6f, 0.9f}) {
        const auto found = w.near(capsule({0.3f, height, 0.2f}, {0.3f, height + 0.9f, 0.2f}, 0.4f), {}, 0.15f);
        ASSERT_EQ(found.size(), 1u) << height;
        EXPECT_EQ(found[0].body, b);
        EXPECT_LT(found[0].distance, -1) << height;
        EXPECT_GT(std::abs(found[0].normal.y), 0.99f) << height;
    }
}
TEST(World, TouchingAtTheStartIsFreeUnlessTheShapeMovesAgainstIt) {
    World w({});
    w.add({.shape = box({4, 1, 4}), .motion = Motion::Moved});
    const Place at{{0, 1.49f, 0}, {}};                     // a centimetre inside
    EXPECT_FALSE(w.cast_shape(sphere(0.5f), at, {0, 3, 0}));
    EXPECT_FALSE(w.cast_shape(sphere(0.5f), at, {2, 1.49f, 0}));
    const auto hit = w.cast_shape(sphere(0.5f), at, {2, 1.4f, 0});
    ASSERT_TRUE(hit);
    EXPECT_EQ(hit->fraction, 0);
}
TEST(World, SkinMakesAMeshThickerForShapesButNotForRays) {
    const Vec3 points[]{{-50, 0, -50}, {50, 0, -50}, {50, 0, 50}, {-50, 0, 50}};
    const Triangle faces[]{{0, 2, 1, 7}, {0, 3, 2, 9}};
    World w({});
    w.add({.shape = mesh(points, faces), .motion = Motion::Moved, .skin = 0.05f});
    w.add({.shape = box({1, 0.5f, 1}), .place = {{20, 0, 0}, {}}, .motion = Motion::Moved});
    const auto down = [&](float x) { return w.cast_shape(sphere(0.5f), {{x, 2, 1.5f}, {}}, {x, 0, 1.5f}); };
    ASSERT_TRUE(down(3));
    EXPECT_NEAR(down(3)->fraction, (2 - 0.55f) / 2, 1e-3f);
    EXPECT_NEAR(down(3)->place.y, 0.05f, 1e-3f);
    EXPECT_NEAR(w.cast_ray({3, 2, 1}, {3, 0, 1})->fraction, 1, 1e-4f);
    EXPECT_NEAR(w.cast_shape(sphere(0.5f), {{20, 2, 0}, {}}, {20, 0, 0})->fraction, 0.5f, 1e-3f);
    const auto near = w.near(sphere(0.5f), {{3, 0.6f, 1.5f}, {}}, 0.1f);
    ASSERT_FALSE(near.empty());
    EXPECT_NEAR(near[0].distance, 0.05f, 1e-3f);
}
TEST(World, StartInsideCountsOnlyWhenItGoesDeepEnough) {
    World w({});
    w.add({.shape = box({4, 1, 4}), .motion = Motion::Moved});
    const Place at{{0, 1.45f, 0}, {}};
    const auto cast = [&](float down) { return w.cast_shape(sphere(0.5f), at, {1, 1.45f - down, 0}, {}, {}, 0.01f); };
    EXPECT_FALSE(cast(0.008f));
    EXPECT_TRUE(cast(0.012f));
}
TEST(World, HitsNameTheirPlaceInAList) {
    const auto at = [](float x, ShapeRef s) { return placed(std::move(s), {{x, 0, 0}, {}}); };
    const auto part = [](const ShapeRef& s, float x) {
        World w({});
        w.add({.shape = s, .motion = Motion::Moved});
        const auto ray = w.cast_ray({x, 3, 0}, {x, -3, 0});
        const auto cast = w.cast_shape(sphere(0.1f), {{x, 3, 0}, {}}, {x, -3, 0});
        const auto near = w.near(sphere(0.1f), {{x, 0.65f, 0}, {}}, 0.1f);
        EXPECT_TRUE(ray && cast && !near.empty());
        if (!ray || !cast || near.empty()) return 0xeeeeeeeeu;
        EXPECT_EQ(ray->part, cast->part);
        EXPECT_EQ(ray->part, near[0].part);
        return ray->part;
    };
    const ShapeRef ball = sphere(0.5f), brick = box({0.5f, 0.5f, 0.5f});
    const ShapeRef three[]{at(0, ball), at(2, brick), at(4, ball)}, hole[]{nullptr, at(0, ball), at(2, ball)}, one[]{at(0, brick)}, late[]{nullptr, nullptr, at(0, brick)};
    for (const uint32_t i : {0u, 1u, 2u}) EXPECT_EQ(part(together(three), 2 * float(i)), i);
    EXPECT_EQ(part(together(hole), 0), 1u);
    EXPECT_EQ(part(together(one), 0), 0u);
    EXPECT_EQ(part(together(late), 0), 2u);
    EXPECT_EQ(part(placed(together(one), {{1, 0, 0}, {}}), 1), 0u);
    EXPECT_EQ(part(brick, 0), kNoPart);
}
TEST(World, WeightDecidesHowAPushTurnsABody) {
    World w({.gravity = {0, 0, 0}});
    const BodyId b = w.add({.shape = box({1, 1, 1}), .motion = Motion::Free, .angular_damping = 0, .weight = Weight{.mass = 4, .inertia = {2, 5, 10}, .centre = {1, 0, 0}}});
    w.push(b, {0, 8, 0}, {2, 0, 0});                       // a metre beside the centre of the mass
    EXPECT_NEAR(w.velocity(b).y, 2, 1e-4f);
    EXPECT_NEAR(w.angular_velocity(b).z, 0.8f, 1e-4f);
    EXPECT_NEAR(w.place(b).position.x, 0, 1e-5f);
}
TEST(World, BodiesFallThroughGhosts) {
    World w({});
    ground(w);
    w.add({.shape = box({2, 0.5f, 2}), .place = {{0, 2, 0}, {}}, .motion = Motion::Moved, .ghost = true});
    const BodyId b = ball(w, {0, 4, 0});
    EXPECT_TRUE(w.cast_ray({0, 6, 0}, {0, 2.6f, 0}));      // the ball
    for (int i = 0; i < 150; ++i) w.step(kStep);
    EXPECT_NEAR(w.place(b).position.y, 0.5f, 0.03f);
    EXPECT_NEAR(w.cast_ray({1.5f, 6, 0}, {1.5f, 0.1f, 0})->place.y, 2.5f, 1e-3f);
}
TEST(World, SleepBoundsCentreAndMassComeBack) {
    World w({});
    ground(w);
    const BodyId b = w.add({.shape = box({0.5f, 0.5f, 0.5f}), .place = {{1, 0.5f, 0}, {}}, .motion = Motion::Free, .weight = Weight{.mass = 4, .inertia = {1, 1, 1}, .centre = {0.25f, 0, 0}}});
    EXPECT_NEAR(w.mass(b), 4, 1e-4f);
    EXPECT_NEAR(w.centre_of_mass(b).x, 1.25f, 1e-5f);
    EXPECT_NEAR(w.bounds(b).least.x, 0.5f, 0.06f);
    EXPECT_NEAR(w.bounds(b).most.y, 1, 0.06f);
    EXPECT_FALSE(w.sleeping(b));
    w.put_to_sleep(b);
    EXPECT_TRUE(w.sleeping(b));
    w.wake(b);
    EXPECT_FALSE(w.sleeping(b));
    const BodyId fixed = w.add({.shape = sphere(1)});
    EXPECT_EQ(w.mass(fixed), 0);
    EXPECT_FALSE(w.sleeping(fixed));
}
TEST(World, TouchBeginsOnceLastsAndEndsWhenTheyPart) {
    World w({.gravity = {}});
    const BodyId wall = w.add({.shape = box({0.5f, 2, 2}), .place = {{2, 0, 0}, {}}});
    const BodyId b = ball(w, {0, 0, 0});
    std::vector<TouchPhase> seen;
    w.on_touch([&](TouchPhase phase, const Touch& t) {
        EXPECT_EQ(t.first, wall);                          // it came first
        EXPECT_EQ(t.second, b);
        EXPECT_LT(t.normal.x, -0.9f);                      // from the wall to the ball
        seen.push_back(phase);
    });
    w.set_velocity(b, {6, 0, 0}, {});
    for (int i = 0; i < 12; ++i) w.step(kStep);
    w.set_velocity(b, {-6, 0, 0}, {});
    for (int i = 0; i < 12; ++i) w.step(kStep);
    ASSERT_GE(seen.size(), 2u);
    EXPECT_EQ(seen.front(), TouchPhase::Begins);
    EXPECT_EQ(seen.back(), TouchPhase::Ends);
    EXPECT_EQ(std::ranges::count(seen, TouchPhase::Begins), std::ranges::count(seen, TouchPhase::Ends));
}
TEST(World, ABodyAddedAgainKeepsItsPlaceAmongTheTouchesWhenTheCallerGivesTheOrder) {
    std::vector<BodyId> firsts;                            // the world tells of ends while it ends
    World w({.gravity = {}});
    const BodyId b = w.add({.shape = sphere(0.5f), .motion = Motion::Free, .order = 2});
    BodyId wall = w.add({.shape = box({0.5f, 2, 2}), .place = {{0.9f, 0, 0}, {}}, .order = 1});
    w.remove(wall);                                        // and back, as a body made anew
    wall = w.add({.shape = box({0.5f, 2, 2}), .place = {{0.9f, 0, 0}, {}}, .order = 1});
    w.on_touch([&](TouchPhase, const Touch& t) { firsts.push_back(t.first); });
    w.step(kStep);
    ASSERT_FALSE(firsts.empty());
    EXPECT_EQ(firsts.front(), wall);
    EXPECT_NE(firsts.front(), b);
}
TEST(World, SleepEndsNoTouchAndRemovingEndsItAtOnce) {
    World w({});
    ground(w);
    const BodyId b = ball(w, {0, 0.6f, 0});
    int begins = 0, ends = 0;
    w.on_touch([&](TouchPhase phase, const Touch&) { begins += phase == TouchPhase::Begins, ends += phase == TouchPhase::Ends; });
    for (int i = 0; i < 200; ++i) w.step(kStep);
    ASSERT_TRUE(w.sleeping(b));
    EXPECT_EQ(ends, 0);
    w.wake(b);
    for (int i = 0; i < 5; ++i) w.step(kStep);
    EXPECT_EQ(ends, 0);
    const int touching = begins;
    w.remove(b);
    EXPECT_EQ(ends, touching);
}
TEST(World, ARefusedTouchPassesThroughAndIsAskedAgain) {
    World w({});
    ground(w);
    const BodyId pane = w.add({.shape = box({2, 0.1f, 2}), .place = {{0, 2, 0}, {}}});
    const BodyId b = ball(w, {0, 3, 0});
    int asked = 0, told = 0;
    w.on_ask([&](const Touch& t) {
        if (t.first != pane) return true;
        ++asked;
        return false;
    });
    w.on_touch([&](TouchPhase, const Touch& t) { told += t.first == pane; });
    for (int i = 0; i < 150; ++i) w.step(kStep);
    EXPECT_GT(asked, 1);
    EXPECT_EQ(told, 0);
    EXPECT_NEAR(w.place(b).position.y, 0.5f, 0.03f);       // through the pane onto the ground
}
