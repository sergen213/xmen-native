#include "../formats/builder.h"
#include "app/autopilot.h"
#include "app/path_grid.h"
#include <algorithm>
#include <gtest/gtest.h>
#include <span>
#include <sstream>

using namespace xmn;
namespace {
std::string problem(const std::string& order) {
    std::istringstream in(order);
    std::vector<std::string> words;
    for (std::string word; in >> word;) words.push_back(word);
    std::string error;
    return app::autopilot::check(words, error) ? "" : error;
}
// One grid of 10 squares along x and 7 along z, with a wall at x = 5 that is open only at z = gap.
test::Data level(int gap) {
    test::Builder b;
    b.u16(1).u16(1).floats({0, 0, 0, 10, 3, 7, 1}).u32(9);
    uint8_t bits[9]{};
    for (int x = 0; x < 10; ++x) for (int z = 0; z < 7; ++z) if (x != 5 || z == gap) bits[(x * 7 + z) / 8] |= uint8_t(1 << ((x * 7 + z) % 8));
    for (const uint8_t v : bits) b.u8(v);
    return test::chunk("FORM", test::chunk("SDNM", b));
}
} // namespace

TEST(Autopilot, MistakesInOrdersAreFoundBeforeTheGameStarts) {
    for (const char* good : {"goto 1 -2.5 3 within 2 steps 90", "goto Door fighting until won", "goto objective", "fight with X.Y until complete Goal", "jump 1 2 3 run 4", "wait until step 2", "invincible", "destroy Crystal hunt 200 retreat 40", "heal retreat 40", "use Button unbroken fighting until won"})
        EXPECT_EQ(problem(good), "") << good;
    for (const char* bad : {"goto", "jump 1 2", "use", "sing", "wait", "play", "fight with Q", "goto 1 2 3 steps 0", "goto 1 2 3 banana 4", "wait until state asleep", "wait until step x", "fight until"})
        EXPECT_NE(problem(bad), "") << bad;
}
TEST(PathGrid, TheWayLeadsThroughTheGap) {
    const auto file = level(6);
    app::PathGrid grid;
    ASSERT_TRUE(grid.add(std::as_bytes(std::span(file))));
    const auto way = grid.path({0.5f, 1, 0.5f}, {9.5f, 1, 0.5f});
    ASSERT_FALSE(way.empty());
    EXPECT_NEAR(way.back().x, 9.5f, 0.6f);
    EXPECT_NEAR(way.back().z, 0.5f, 0.6f);
    EXPECT_TRUE(std::ranges::any_of(way, [](game::Vec v) { return v.z > 5; }));
    EXPECT_TRUE(grid.floor({9.5f, 1, 0.5f}));
    EXPECT_FALSE(grid.floor({5.5f, 1, 0.5f}));    // in the wall
    EXPECT_FALSE(grid.floor({10.5f, 1, 0.5f}));   // beside the grid
    EXPECT_FALSE(grid.floor({9.5f, 9, 0.5f}));    // above it
}
TEST(PathGrid, NoWayAndDamagedFiles) {
    const auto file = level(-1);
    app::PathGrid grid;
    EXPECT_FALSE(grid.add(std::as_bytes(std::span("FORMnonsense"))));
    ASSERT_TRUE(grid.add(std::as_bytes(std::span(file))));
    EXPECT_TRUE(grid.path({0.5f, 1, 0.5f}, {9.5f, 1, 0.5f}).empty());
}
