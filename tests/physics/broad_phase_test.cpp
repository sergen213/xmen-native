#include "physics/broad_phase.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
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
// Where along the way from `from` to `to`, 0 to 1, a point first is inside a box grown by `grow` on every side; above 1: never.
float enters(const Box& box, Vec3 from, Vec3 to, Vec3 grow) {
    float first = 0, last = 1;
    const auto axis = [&](float least, float most, float a, float b) {
        if (a == b) {
            if (a < least || a > most) last = -1;
            return;
        }
        const float x = (least - a) / (b - a), y = (most - a) / (b - a);
        first = std::max(first, std::min(x, y)), last = std::min(last, std::max(x, y));
    };
    axis(box.least.x - grow.x, box.most.x + grow.x, from.x, to.x);
    axis(box.least.y - grow.y, box.most.y + grow.y, from.y, to.y);
    axis(box.least.z - grow.z, box.most.z + grow.z, from.z, to.z);
    return first <= last ? first : 2;
}

TEST(BroadPhase, WalksMeetEveryBoxOnTheWayAsTheyEnterItAndNoneBeyondWhatStillMatters) {
    BroadPhase phase(BoxGrid::around({{-50, -50, -50}, {50, 50, 50}}));
    Boxes random;
    std::vector<Box> boxes;
    std::vector<Id> ids;
    std::vector<Pair> begin;
    for (int i = 0; i < 300; ++i) {
        const Vec3 at{random.next(80) - 40, random.next(80) - 40, random.next(80) - 40};
        boxes.push_back({at, {at.x + 1 + random.next(12), at.y + 1 + random.next(12), at.z + 1 + random.next(12)}});
        ids.push_back(phase.add(boxes.back(), begin));
    }
    constexpr float kStep = 100.0f / 65532, kNear = 4 * kStep;
    for (int round = 0; round < 200; ++round) {
        const auto point = [&] { return Vec3{random.next(90) - 45, random.next(90) - 45, random.next(90) - 45}; };
        const Vec3 from = point();
        Vec3 to = point();
        if (round % 5 == 0) to.y = from.y;                 // ways that stay on an axis
        const float half = round % 2 ? 0 : random.next(3);
        const float until = round % 3 ? 1 : random.next(1);
        std::vector<Id> met;                               // in the order of the walk
        const auto walk = [&](Id id) {
            met.push_back(id);
            return until;
        };
        if (half == 0) phase.ray(from, to, walk);
        else phase.cast(from, to, {half, half, half}, walk);
        // The order is that of the boxes as the grid holds them: an end stands 1/256 of a step in front of its whole number.
        const auto held = [&](Id id) {
            const BoxGrid& g = phase.grid();
            const auto c = phase.cell(id);
            const auto at = [](uint16_t end, float lower, float scale) { return (float(end) - 1.0f / 256) / scale - lower; };
            return Box{{at(c.least[0], g.lower.x, g.scale.x), at(c.least[1], g.lower.y, g.scale.y), at(c.least[2], g.lower.z, g.scale.z)},
                {at(c.most[0], g.lower.x, g.scale.x), at(c.most[1], g.lower.y, g.scale.y), at(c.most[2], g.lower.z, g.scale.z)}};
        };
        constexpr float kSlack = 1e-4f;
        float latest = 0;
        std::set<Id> named;
        for (const Id id : met) {
            if (!named.insert(id).second) continue;        // a box along a moving box can be named again
            const float at = enters(held(id), from, to, {half + kStep, half + kStep, half + kStep});
            // The limit is known once something has answered: the first box may be anywhere on the way.
            ASSERT_LE(at, (named.size() == 1 ? 1 : until) + kSlack) << "round " << round << ": a box that the way does not reach";
            const float exact = enters(held(id), from, to, {half, half, half});
            if (exact > 1) continue;                       // only grazed
            ASSERT_GE(exact + kSlack, latest) << "round " << round << ": not in the order of entry";
            latest = std::max(latest, exact);
        }
        for (size_t i = 0; i < boxes.size(); ++i) {        // clearly inside before the way stops mattering
            if (enters(boxes[i], from, to, {half - kNear, half - kNear, half - kNear}) > until - kSlack) continue;
            ASSERT_TRUE(named.contains(ids[i])) << "round " << round << ": a box on the way is missed";
        }
    }
}
// Places decide the order of answers, and the program reads them in the handles: they stay 1 to the number of boxes, whatever is taken out.
TEST(BroadPhase, PlacesStayWithoutGapsWhenBoxesAreTakenOut) {
    BroadPhase phase(BoxGrid::around({{-50, -50, -50}, {50, 50, 50}}));
    Boxes random;
    std::vector<Pair> pairs;
    std::vector<Id> living;
    for (int i = 0; i < 40; ++i) living.push_back(phase.add(random.box(), pairs));
    const Id last = living.back();
    phase.remove(living[3], pairs);
    EXPECT_EQ(phase.place_of(last), 4u);                   // the last one takes the gap
    living.erase(living.begin() + 3);
    const std::vector<Id> gone{living[0], living[20], living[37]};
    phase.remove(gone, pairs);
    for (const Id id : gone) std::erase(living, id);
    ASSERT_EQ(phase.count(), living.size());
    for (const Id id : living) EXPECT_EQ(phase.at_place(phase.place_of(id)), id);
    for (uint32_t place = 1; place <= phase.count(); ++place) EXPECT_TRUE(std::ranges::contains(living, phase.at_place(place)));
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

namespace {
using Pairs = std::vector<std::pair<int, int>>;
struct Named { int first, second; };
Pairs cancelled(Pairs begin, Pairs end) {
    std::vector<Named> b, e;
    for (const auto& [x, y] : begin) b.push_back({x, y});
    for (const auto& [x, y] : end) e.push_back({x, y});
    const auto [begun, ended] = drop_named_in_both(std::span(b), std::span(e));
    b.resize(begun), e.resize(ended);
    Pairs out;
    for (const Named& p : b) out.push_back({p.first, p.second});
    for (const Named& p : e) out.push_back({-p.first, -p.second}); // the ends, marked
    return out;
}
}

// The order of what is left decides the order of lists.
TEST(PairsNamedTwice, FewAreTakenOutWithTheLastInTheirPlace) {
    EXPECT_EQ(cancelled({{1, 2}, {1, 3}, {1, 4}, {1, 5}}, {{2, 1}}), (Pairs{{1, 5}, {1, 3}, {1, 4}}));
    // One end takes one beginning; a second of the same stays.
    EXPECT_EQ(cancelled({{1, 2}, {1, 2}}, {{1, 2}, {1, 9}}), (Pairs{{1, 2}, {-1, -9}}));
}
TEST(PairsNamedTwice, ManyKeepTheirOrderAndOneOfEach) {
    Pairs begin, end, left;
    for (int i = 1; i <= 40; ++i) begin.push_back({100, i});
    begin.push_back({100, 1});                              // named twice as beginning: one stays at most
    for (int i = 1; i <= 33; ++i) end.push_back({i, 100});
    end.push_back({100, 90});
    for (int i = 34; i <= 40; ++i) left.push_back({100, i});
    // {100, 1} is named twice as beginning and once as ending: the first of the two stays.
    left.insert(left.begin(), {100, 1});
    left.push_back({-100, -90});
    EXPECT_EQ(cancelled(begin, end), left);
}
