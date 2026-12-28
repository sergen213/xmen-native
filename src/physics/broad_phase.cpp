#include "physics/broad_phase.h"
#include <algorithm>
#include <bit>
#include <cassert>

namespace xmn::physics {
namespace {
constexpr float kSteps = 65532;
constexpr uint16_t kWorldsUpper = 0xfffd;                  // behind every end of a box

// The whole steps of a place on the grid, 0 to 65532: behind 65536 the mantissa of a float holds them, in front of 7 bits of 1/128.
uint16_t steps(float at) {
    at = at < kSteps ? at : kSteps;                        // no number goes to the far border
    at = at > 0 ? at : 0;
    return uint16_t(std::bit_cast<uint32_t>(at + 65536.0f) >> 7);
}
bool upper_end(uint16_t value) { return value & 1; }

// A quicksort by value around the middle one: ends of equal value come out in an order that the input alone decides, and pairs follow it.
template <class End> void sort_ends(std::vector<End>& ends, int32_t from, int32_t to) {
    for (;;) {
        const uint16_t middle = ends[size_t((from + to) >> 1)].value;
        int32_t i = from, j = to;
        do {
            while (ends[size_t(i)].value < middle) ++i;
            while (middle < ends[size_t(j)].value) --j;
            if (j < i) break;
            if (i != j) std::swap(ends[size_t(i)], ends[size_t(j)]);
            --j, ++i;
        } while (i <= j);
        if (from < j) sort_ends(ends, from, j);
        if (to <= i) return;
        from = i;
    }
}
void drop(std::vector<uint16_t>& from, uint16_t n) {
    *std::ranges::find(from, n) = from.back();
    from.pop_back();
}
} // namespace

BoxGrid BoxGrid::around(const Box& world) {
    const auto [least, most] = world;
    const Vec3 size{most.x - least.x, most.y - least.y, most.z - least.z};
    constexpr float kStep = 1.0f / kSteps;
    const Vec3 lower{-least.x, -least.y, -least.z};
    return {lower, {size.x * kStep + lower.x, size.y * kStep + lower.y, size.z * kStep + lower.z},
        {1.0f / size.x * kSteps, 1.0f / size.y * kSteps, 1.0f / size.z * kSteps}};
}
BoxGrid::Cell BoxGrid::cell(const Box& b) const {
    const auto down = [](float v, float add, float times) { return uint16_t(steps((v + add) * times) & 0xfffe); };
    const auto up = [](float v, float add, float times) { return uint16_t(steps((v + add) * times) | 1); };
    return {{down(b.least.x, lower.x, scale.x), down(b.least.y, lower.y, scale.y), down(b.least.z, lower.z, scale.z)},
        {up(b.most.x, upper.x, scale.x), up(b.most.y, upper.y, scale.y), up(b.most.z, upper.z, scale.z)}};
}

BroadPhase::BroadPhase(const BoxGrid& grid) : grid_(grid) {
    for (std::vector<End>& axis : axes_) axis = {{0, 0}, {kWorldsUpper, 0}};
    nodes_.push_back({{{0, 1}, {0, 1}, {0, 1}}, kNone});
}
BoxGrid::Cell BroadPhase::cell(Id id) const {
    const Node& n = nodes_[node_of_[id]];
    BoxGrid::Cell c;
    for (uint32_t k = 0; k < 3; ++k) c.least[k] = axes_[k][n.at[k][0]].value, c.most[k] = axes_[k][n.at[k][1]].value;
    return c;
}
// Places order like values, and a lower and an upper end never have the same value.
bool BroadPhase::overlap(const Node& a, const Node& b) const {
    for (uint32_t k = 0; k < 3; ++k)
        if (a.at[k][1] < b.at[k][0] || b.at[k][1] < a.at[k][0]) return false;
    return true;
}
void BroadPhase::place(uint32_t k, uint32_t from) {
    const std::vector<End>& axis = axes_[k];
    for (uint32_t i = from; i < axis.size(); ++i) nodes_[axis[i].node].at[k][upper_end(axis[i].value)] = uint16_t(i);
}
uint16_t BroadPhase::take_node() {
    assert(nodes_.size() < 0x8000);
    Id id;
    if (free_.empty()) id = Id(node_of_.size()), node_of_.push_back(0);
    else id = free_.back(), free_.pop_back();
    const auto n = uint16_t(nodes_.size());
    node_of_[id] = n;
    nodes_.push_back({{}, id});
    return n;
}

BroadPhase::Id BroadPhase::add(const Box& box, std::vector<Pair>& begin) {
    const BoxGrid::Cell c = grid_.cell(box);
    const uint16_t n = take_node();
    for (uint32_t k = 0; k < 3; ++k) {
        std::vector<End>& axis = axes_[k];
        // The upper end goes in front of all equal ones, the lower end behind them.
        const auto upper = std::ranges::lower_bound(axis, c.most[k], {}, &End::value) - axis.begin();
        axis.insert(axis.begin() + upper, {c.most[k], n});
        const auto lower = std::ranges::upper_bound(axis, c.least[k], {}, &End::value) - axis.begin();
        axis.insert(axis.begin() + lower, {c.least[k], n});
        place(k, uint32_t(lower));
    }
    const Node& node = nodes_[n];
    for (uint16_t other = 1; other < n; ++other)
        if (overlap(node, nodes_[other])) begin.push_back({node.id, nodes_[other].id});
    return node.id;
}

void BroadPhase::add(std::span<const Box> boxes, std::span<Id> ids, std::vector<Pair>& begin) {
    assert(boxes.size() == ids.size());
    if (boxes.empty()) return;
    const size_t first = nodes_.size();
    std::vector<BoxGrid::Cell> cells;
    cells.reserve(boxes.size());
    for (size_t i = 0; i < boxes.size(); ++i) {
        cells.push_back(grid_.cell(boxes[i]));
        ids[i] = nodes_[take_node()].id;
    }
    std::vector<End> added, merged;
    added.reserve(2 * boxes.size());
    for (uint32_t k = 0; k < 3; ++k) {
        added.clear();
        for (size_t i = 0; i < boxes.size(); ++i)
            added.push_back({cells[i].least[k], uint16_t(first + i)}), added.push_back({cells[i].most[k], uint16_t(first + i)});
        sort_ends(added, 0, int32_t(added.size()) - 1);
        std::vector<End>& axis = axes_[k];
        merged.clear();
        merged.reserve(axis.size() + added.size());
        merged.push_back(axis.front());
        // New ends go in front of equal old ones, lower ends too.
        std::ranges::merge(added, std::span(axis).subspan(1), std::back_inserter(merged), {}, &End::value, &End::value);
        axis.swap(merged);
        place(k, 1);
    }
    std::vector<uint8_t> chosen(nodes_.size());
    std::fill(chosen.begin() + ptrdiff_t(first), chosen.end(), 1);
    sweep(chosen, begin);
}

void BroadPhase::sweep(const std::vector<uint8_t>& chosen, std::vector<Pair>& found) const {
    std::vector<uint16_t> open_chosen, open_others;
    const std::vector<End>& x = axes_[0];
    for (size_t i = 1; i + 1 < x.size(); ++i) {
        const uint16_t n = x[i].node;
        if (upper_end(x[i].value)) {
            drop(chosen[n] ? open_chosen : open_others, n);
            continue;
        }
        const Node& node = nodes_[n];
        const auto meet = [&](const std::vector<uint16_t>& open) {
            for (const uint16_t o : open) {
                const Node& other = nodes_[o];
                if (node.at[1][1] > other.at[1][0] && other.at[1][1] > node.at[1][0] && node.at[2][1] > other.at[2][0] && other.at[2][1] > node.at[2][0])
                    found.push_back({other.id, node.id});
            }
        };
        meet(open_chosen);
        if (chosen[n]) meet(open_others), open_chosen.push_back(n);
        else open_others.push_back(n);
    }
}

void BroadPhase::remove(Id id, std::vector<Pair>& end) {
    const uint16_t n = node_of_[id], last = uint16_t(nodes_.size() - 1);
    const Node gone = nodes_[n];
    for (uint16_t other = 1; other <= last; ++other)
        if (other != n && overlap(gone, nodes_[other])) end.push_back({id, nodes_[other].id});
    for (uint32_t k = 0; k < 3; ++k) {
        std::vector<End>& axis = axes_[k];
        axis.erase(axis.begin() + gone.at[k][1]);
        axis.erase(axis.begin() + gone.at[k][0]);
        place(k, gone.at[k][0]);
    }
    if (n != last) {                                       // the last one takes its place
        nodes_[n] = nodes_[last];
        node_of_[nodes_[n].id] = n;
        for (uint32_t k = 0; k < 3; ++k)
            for (const uint16_t at : nodes_[n].at[k]) axes_[k][at].node = n;
    }
    nodes_.pop_back();
    free_.push_back(id);
}

void BroadPhase::remove(std::span<const Id> ids, std::vector<Pair>& end) {
    std::vector<uint8_t> chosen(nodes_.size());
    for (const Id id : ids) chosen[node_of_[id]] = 1;
    sweep(chosen, end);
    // The places of those that go are filled from the back.
    constexpr uint16_t kGone = 0xffff;
    std::vector<uint16_t> to(nodes_.size(), kGone);
    size_t front = 0, back = nodes_.size();                // those in front of front are settled, those from back on are free
    while (front < back) {
        if (chosen[back - 1]) --back;
        else if (chosen[front]) {
            nodes_[front] = nodes_[--back];
            to[back] = uint16_t(front);
            node_of_[nodes_[front].id] = uint16_t(front);
            ++front;
        } else to[front] = uint16_t(front), ++front;
    }
    nodes_.resize(back);
    for (uint32_t k = 0; k < 3; ++k) {
        std::vector<End>& axis = axes_[k];
        size_t kept = 0;
        for (const End e : axis)
            if (to[e.node] != kGone) axis[kept++] = {e.value, to[e.node]};
        axis.resize(kept);
        place(k, 0);
    }
    free_.insert(free_.end(), ids.begin(), ids.end());
}

// One axis after the other, each end by steps past its neighbours: first the box grows, then it shrinks. A pair begins or ends where an end passes
// one of the other kind and the two other axes overlap at that moment.
void BroadPhase::move_one(uint16_t n, const BoxGrid::Cell& c, std::vector<Pair>& begin, std::vector<Pair>& end) {
    Node& node = nodes_[n];
    for (uint32_t k = 0; k < 3; ++k) {
        std::vector<End>& axis = axes_[k];
        const uint32_t a = (k + 1) % 3, b = (k + 2) % 3;
        const auto pass = [&](uint32_t at, uint32_t from, bool meets_upper, std::vector<Pair>& to) {
            const End e = axis[from];
            axis[at] = e;
            Node& other = nodes_[e.node];
            other.at[k][upper_end(e.value)] = uint16_t(at);
            if (upper_end(e.value) == meets_upper && node.at[a][1] > other.at[a][0] && other.at[a][1] > node.at[a][0]
                && node.at[b][1] > other.at[b][0] && other.at[b][1] > node.at[b][0])
                to.push_back({node.id, other.id});
        };
        const auto put = [&](uint32_t at, uint16_t value) {
            axis[at] = {value, n};
            node.at[k][upper_end(value)] = uint16_t(at);
        };
        uint32_t i = node.at[k][0];
        for (; c.least[k] < axis[i - 1].value; --i) pass(i, i - 1, true, begin);
        put(i, c.least[k]);
        i = node.at[k][1];
        for (; axis[i + 1].value < c.most[k]; ++i) pass(i, i + 1, false, begin);
        for (; c.most[k] < axis[i - 1].value; --i) pass(i, i - 1, false, end);
        put(i, c.most[k]);
        i = node.at[k][0];
        for (; axis[i + 1].value < c.least[k]; ++i) pass(i, i + 1, true, end);
        put(i, c.least[k]);
    }
}
void BroadPhase::move(std::span<const Id> ids, std::span<const Box> boxes, std::vector<Pair>& begin, std::vector<Pair>& end) {
    assert(ids.size() == boxes.size());
    for (size_t i = 0; i < ids.size(); ++i) move_one(node_of_[ids[i]], grid_.cell(boxes[i]), begin, end);
}

void BroadPhase::overlaps(Id id, std::vector<Pair>& found) const {
    const uint16_t n = node_of_[id];
    const Node& node = nodes_[n];
    for (size_t other = 1; other < nodes_.size(); ++other)
        if (other != n && overlap(node, nodes_[other])) found.push_back({id, nodes_[other].id});
}
void BroadPhase::overlaps(const Box& box, std::vector<Id>& found) const {
    const BoxGrid::Cell c = grid_.cell(box);
    for (size_t n = 1; n < nodes_.size(); ++n) {
        const Node& node = nodes_[n];
        bool meets = true;
        for (uint32_t k = 0; meets && k < 3; ++k) meets = axes_[k][node.at[k][0]].value < c.most[k] && c.least[k] < axes_[k][node.at[k][1]].value;
        if (meets) found.push_back(node.id);
    }
}
} // namespace xmn::physics
