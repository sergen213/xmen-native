#include "physics/broad_phase.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

using namespace xmn::physics;
namespace {
using Id = BroadPhase::Id;
using Pair = BroadPhase::Pair;
using Set = std::set<std::pair<Id, Id>>;

// Boxes of up to 6 m in a room of 100 m: many of them overlap, and some stick out of the world.
struct Boxes {
    uint32_t seed = 1;
    float next(float below) {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / float(1u << 24) * below;
    }
    Box box() {
        const Vec3 at{next(104) - 52, next(104) - 52, next(104) - 52};
        return {at, {at.x + next(6), at.y + next(6), at.z + next(6)}};
    }
};
std::pair<Id, Id> either(Pair p) { return std::minmax(p.first, p.second); }
// All pairs of living boxes that overlap on the grid: the answer by looking at every pair.
Set by_hand(const BroadPhase& phase, const std::vector<Id>& living) {
    Set all;
    for (size_t i = 0; i < living.size(); ++i)
        for (size_t j = i + 1; j < living.size(); ++j) {
            const auto a = phase.cell(living[i]), b = phase.cell(living[j]);
            bool meets = true;
            for (uint32_t k = 0; k < 3; ++k) meets = meets && a.least[k] < b.most[k] && b.least[k] < a.most[k];
            if (meets) all.insert(std::minmax(living[i], living[j]));
        }
    return all;
}
// What a listener keeps from the two lists of a call: what both name is taken out of both.
void follow(Set& kept, const std::vector<Pair>& begin, const std::vector<Pair>& end) {
    std::multiset<std::pair<Id, Id>> in, out;
    for (const Pair& p : begin) in.insert(either(p));
    for (const Pair& p : end) out.insert(either(p));
    for (auto it = out.begin(); it != out.end();) {
        const auto found = in.find(*it);
        if (found != in.end()) in.erase(found), it = out.erase(it);
        else ++it;
    }
    for (const auto& p : out) EXPECT_EQ(kept.erase(p), 1u) << "a pair ends that had not begun";
    for (const auto& p : in) EXPECT_TRUE(kept.insert(p).second) << "a pair begins twice";
}
} // namespace

TEST(BroadPhase, PairsThatBeginAndEndAddUpToTheOverlapsOfNow) {
    BroadPhase phase(BoxGrid::around({{-50, -50, -50}, {50, 50, 50}}));
    Boxes random;
    std::vector<Id> living;
    Set kept;
    std::vector<Pair> begin, end;
    const auto check = [&](int round) {
        follow(kept, begin, end);
        begin.clear(), end.clear();
        ASSERT_EQ(kept, by_hand(phase, living)) << "round " << round;
    };
    for (int round = 0; round < 400; ++round) {
        const auto choice = uint32_t(random.next(8));
        const auto pick = [&] { return size_t(random.next(float(living.size()))); };
        if (choice == 0 || living.size() < 20) living.push_back(phase.add(random.box(), begin));
        else if (choice == 1) {                            // several at once, among them some that meet each other
            std::vector<Box> boxes;
            for (int i = 0; i < 9; ++i) boxes.push_back(random.box());
            boxes.push_back(boxes.front());
            std::vector<Id> ids(boxes.size());
            phase.add(boxes, ids, begin);
            living.insert(living.end(), ids.begin(), ids.end());
        } else if (choice == 2) {
            const size_t at = pick();
            phase.remove(living[at], end);
            living.erase(living.begin() + ptrdiff_t(at));
        } else if (choice == 3) {
            std::vector<Id> ids;
            for (int i = 0; i < 6 && !living.empty(); ++i) {
                const size_t at = pick();
                ids.push_back(living[at]);
                living.erase(living.begin() + ptrdiff_t(at));
            }
            phase.remove(ids, end);
        } else {                                           // some move far, past whole other boxes, some barely
            std::vector<Id> ids;
            std::vector<Box> boxes;
            for (int i = 0; i < 12; ++i) {
                const Id id = living[pick()];
                ids.push_back(id), boxes.push_back(random.box());
            }
            phase.move(ids, boxes, begin, end);
        }
        check(round);
    }
    // The other questions agree with what is kept.
    for (const Id id : living) {
        std::vector<Pair> found;
        phase.overlaps(id, found);
        Set mine;
        for (const Pair& p : found) mine.insert(either(p));
        EXPECT_EQ(mine.size(), found.size());
        EXPECT_EQ(mine.size(), size_t(std::ranges::count_if(kept, [&](const auto& p) { return p.first == id || p.second == id; })));
        for (const auto& p : mine) EXPECT_TRUE(kept.contains(p));
    }
}
// Every corner is rounded outwards to a grid of 65,532 steps: boxes that only touch are a pair, boxes two steps apart are not.
TEST(BroadPhase, TouchingBoxesArePairedAndBoxesTwoStepsApartAreNot) {
    constexpr float kStep = 655.32f / 65532;               // 1 cm
    BroadPhase phase(BoxGrid::around({{0, 0, 0}, {655.32f, 655.32f, 655.32f}}));
    std::vector<Pair> begin;
    const Id first = phase.add({{10, 10, 10}, {11, 11, 11}}, begin);
    const Id touching = phase.add({{11, 10, 10}, {12, 11, 11}}, begin);
    ASSERT_EQ(begin.size(), 1u);
    EXPECT_EQ(begin[0].first, touching);
    EXPECT_EQ(begin[0].second, first);
    begin.clear();
    phase.add({{10, 11 + 3 * kStep, 10}, {11, 12, 11}}, begin);
    EXPECT_TRUE(begin.empty());
    std::vector<Id> found;
    phase.overlaps(Box{{-100, 10, 10}, {10.5f, 10.5f, 10.5f}}, found); // a corner outside of the world moves onto its border
    EXPECT_EQ(found, std::vector<Id>{first});
}
