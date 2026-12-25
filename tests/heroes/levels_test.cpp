// Rules of the levels that need no original code: which nest or flock comes next.
#include "heroes/levels.h"
#include "heroes/original.h"
#include <gtest/gtest.h>
#include <set>
#include <sys/mman.h>
#include <tuple>

using namespace xmn;
using namespace xmn::heroes;
namespace {
constexpr port::addr kAnyFlock = 0x8c50b0;         // tuning value: the flock that always comes
class Levels : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        for (const port::addr page : {0x8c4000u, 0x8c5000u, 0x8cf000u, 0x4bdf000u}) // where the program would be
            ASSERT_EQ(mprotect(guest::ptr(page), 0x1000, PROT_READ | PROT_WRITE), 0);
        zge::set_random_state(12345);
    }
};
TEST_F(Levels, EveryNestSendsOneBirdBeforeAnyRepeats) {
    auto& level = guest::ref<NuclearA>(guest::alloc(sizeof(NuclearA)));
    level.free_nests();
    for (int round = 0; round < 3; ++round) {
        std::set<std::tuple<uint32_t, uint32_t, uint32_t>> chosen;
        for (int i = 0; i < 12; ++i) {
            level.choose_nest();
            ASSERT_LT(level.target, 3u);
            ASSERT_LT(level.side, 2u);
            ASSERT_LT(level.nest, 2u);
            level.targets[level.target].nests[level.side][level.nest].free = 0;
            ++level.used_nests;
            chosen.insert({level.target, level.side, level.nest});
        }
        EXPECT_EQ(chosen.size(), 12u);
    }
}
TEST_F(Levels, FlocksOfDestroyedTanksStayAway) {
    auto& level = guest::ref<NuclearD>(guest::alloc(sizeof(NuclearD)));
    guest::ref<uint32_t>(kAnyFlock) = 0xffffffff;
    NuclearD::free_flocks();
    level.clusters[0].destroyed = level.clusters[3].destroyed = 1;
    for (int i = 0; i < 200; ++i) {
        *original::flock_tries = 0;
        level.chosen = 0xffffffff;
        level.choose_flock();
        ASSERT_LT(level.chosen, 10u);
        EXPECT_NE(level.chosen / 2, 0u);
        EXPECT_NE(level.chosen / 2, 3u);
    }
    // After ten tries in the whole level the choice is no longer looked at.
    *original::flock_tries = 10;
    level.chosen = 1;
    level.choose_flock();
    EXPECT_EQ(level.chosen, 1u);
}
} // namespace
