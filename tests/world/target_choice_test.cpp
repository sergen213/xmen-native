// Rules of the target choice that no mission compares with the original: machine code of 0x519440, 0x519480 and 0x519a30.
#include "world/sights.h"
#include <gtest/gtest.h>
#include <limits>

using namespace xmn;
using namespace xmn::world;
namespace {
TargetCandidate candidate(uint32_t kind, float score) { return {0, score, {}, 0, kind}; }

TEST(TargetChoice, SmallerScoreIsBetterAndEqualIsNot) {
    const auto near = candidate(0, 2), far = candidate(0, 5), unknown = candidate(0, std::numeric_limits<float>::quiet_NaN());
    EXPECT_TRUE(by_score(&far, &near));
    EXPECT_FALSE(by_score(&near, &far));
    EXPECT_FALSE(by_score(&near, &near));
    EXPECT_FALSE(by_score(&far, &unknown) || by_score(&unknown, &far));
}
TEST(TargetChoice, KindTwoGoesFirstWhateverItsScore) {
    const auto object = candidate(2, 90), closer = candidate(2, 10), hero = candidate(1, 1), other = candidate(0, 3);
    EXPECT_TRUE(by_kind(&hero, &object));
    EXPECT_FALSE(by_kind(&object, &hero));
    EXPECT_TRUE(by_kind(&object, &closer));
    EXPECT_TRUE(by_kind(&other, &hero));
}
TEST(TargetChoice, GivenTargetTakesOnlyTheOneOfTheScript) {
    ASSERT_TRUE(guest::init_memory());
    AIEntity& self = guest::ref<AIEntity>(guest::alloc(sizeof(AIEntity)));
    AIEntity* const others = guest::ptr<AIEntity>(guest::alloc(2 * sizeof(AIEntity)));
    self.wanted_target = {guest::to_guest(others)};
    auto c = candidate(0, 0);
    c.entity = {guest::to_guest(others)};
    choose_given_target(&self, &c);
    EXPECT_EQ(c.score, 1);
    c.entity = {guest::to_guest(others + 1)};
    choose_given_target(&self, &c);
    EXPECT_EQ(c.score, -1);
}
} // namespace
