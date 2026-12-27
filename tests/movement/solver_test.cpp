// Where a character may go between planes. No original code is needed; the numbers follow from the geometry.
#include "movement/solver.h"
#include "runtime/guest.h"
#include <gtest/gtest.h>
#include <cmath>
#include <vector>

using namespace xmn;
using namespace xmn::movement;
namespace {
class Solve : public testing::Test {
protected:
    static void SetUpTestSuite() { ASSERT_TRUE(guest::init_memory()); }
    // y points down, as in the game.
    static Surface plane(Vector normal, float distance, float friction = 0) {
        normal.w = distance;
        return {.plane = normal, .speed = {}, .friction = friction, .extra_up = 0, .extra_down = 0, .loss = 1, .priority = 0, .unknown_34 = {}};
    }
    static SolverOutput go(const Vector& speed, const std::vector<Surface>& planes) {
        auto& in = guest::ref<SolverInput>(guest::alloc(sizeof(SolverInput)));
        auto& out = guest::ref<SolverOutput>(guest::alloc(sizeof(SolverOutput)));
        in = {.place = {}, .speed = speed, .most_speed = {100, 100, 100, 100}, .up = {0, -1, 0, 0}, .seconds = 1, .least_seconds = 1, .surfaces = {}, .count = int32_t(planes.size())};
        const auto room = guest::alloc(uint32_t(planes.size() * sizeof(Surface) + 1));
        in.surfaces = {room};
        for (size_t i = 0; i < planes.size(); ++i) in.surfaces.get()[i] = planes[i];
        out = {};
        out.touches = {guest::alloc(uint32_t(planes.size() * sizeof(SurfaceTouch) + 1))};
        solve(&in, &out);
        return out;
    }
};
TEST_F(Solve, NothingInTheWay) {
    const SolverOutput out = go({3, 0, 4, 0}, {});
    EXPECT_FLOAT_EQ(out.place.x, 3);
    EXPECT_FLOAT_EQ(out.place.z, 4);
}
TEST_F(Solve, SlidesAlongAWallAfterReachingIt) {
    const SolverOutput out = go({2, 0, 1, 0}, {plane({-1, 0, 0, 0}, 1)});
    EXPECT_NEAR(out.place.x, 1, 1e-3);
    EXPECT_NEAR(out.place.z, 1, 1e-3);
    EXPECT_NEAR(out.speed.x, 0, 1e-3);
}
TEST_F(Solve, StopsInACorner) {
    const float d = std::sqrt(0.5f);
    const SolverOutput out = go({0, 0, 1, 0}, {plane({d, 0, -d, 0}, 0), plane({-d, 0, -d, 0}, 0)});
    EXPECT_NEAR(out.place.x, 0, 1e-3);
    EXPECT_NEAR(out.place.z, 0, 1e-3);
}
TEST_F(Solve, StopsBetweenThreePlanes) {
    const SolverOutput out = go({1, 1, 1, 0}, {plane({-1, 0, 0, 0}, 0), plane({0, -1, 0, 0}, 0), plane({0, 0, -1, 0}, 0)});
    EXPECT_NEAR(out.place.x, 0, 1e-3);
    EXPECT_NEAR(out.place.y, 0, 1e-3);
    EXPECT_NEAR(out.place.z, 0, 1e-3);
}
TEST_F(Solve, FrictionHoldsHimOnAFlatSlope) {
    const float c = std::cos(0.3f), s = std::sin(0.3f);
    EXPECT_NEAR(go({0, 1, 0, 0}, {plane({s, -c, 0, 0}, 0, 0.5f)}).place.y, 0, 1e-3);
    EXPECT_GT(go({0, 1, 0, 0}, {plane({s, -c, 0, 0}, 0, 0.1f)}).place.y, 0.05f);
}
TEST_F(Solve, IsCarriedByAWallThatMoves) {
    Surface wall = plane({-1, 0, 0, 0}, 0);
    wall.speed = {-2, 0, 0, 0};
    EXPECT_NEAR(go({0, 0, 0, 0}, {wall}).place.x, -2, 1e-3);
}
} // namespace
