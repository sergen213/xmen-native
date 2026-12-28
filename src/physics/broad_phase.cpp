#include "physics/broad_phase.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>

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

float of(Vec3 v, uint32_t axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
constexpr float kRounding = -1.0f / 256;                   // a step of the grid begins this far in front of its whole number
constexpr float kFlat = 0x1p-23f;                          // a way along an axis below this share of its place does not move on it

// How far along a way the ends of one axis come.
struct Along {
    float per_step = 0, start = -2;                        // as they are, "never" (2) for a way that does not move on this axis
    float at(uint16_t end) const { return float(end) * per_step - start; }
};
// The axis whose next end comes first; of equal ones the later axis.
uint32_t first_of(const std::array<float, 3>& at) {
    if (!(at[0] < at[1])) return at[1] < at[2] ? 1 : 2;
    return at[0] < at[2] ? 0 : 2;
}
float nearer(float so_far, float answer) { return so_far < answer ? so_far : answer; }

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
size_t BroadPhase::memory() const {
    size_t bytes = sizeof *this + nodes_.capacity() * sizeof(Node) + node_of_.capacity() * sizeof(uint16_t) + free_.capacity() * sizeof(Id);
    for (const std::vector<End>& axis : axes_) bytes += axis.capacity() * sizeof(End);
    return bytes;
}

// A box is met as long as the way is inside its range on all three axes: one bit for each. The ways of all three axes are walked together, end after
// end. The world's node holds the first and the last end of each axis; there an axis is done.
void BroadPhase::ray(Vec3 from, Vec3 to, const Met& met) const {
    std::vector<uint8_t> inside(nodes_.size());
    std::array<uint32_t, 3> next{};
    for (uint32_t k = 0; k < 3; ++k) {
        const std::vector<End>& axis = axes_[k];
        const uint16_t start = steps((of(from, k) + of(grid_.lower, k)) * of(grid_.scale, k));
        uint32_t i = 1;
        for (; axis[i].value <= start; ++i) inside[axis[i].node] ^= uint8_t(1u << k);
        next[k] = i;
    }
    float most = 1;
    for (size_t n = 1; n < nodes_.size(); ++n)
        if (inside[n] == 7) most = nearer(most, met(nodes_[n].id));
    std::array<Along, 3> along;
    std::array<int32_t, 3> step{1, 1, 1};
    std::array<float, 3> at{};
    for (uint32_t k = 0; k < 3; ++k) {
        const float lower = of(grid_.lower, k), scale = of(grid_.scale, k);
        const float begins = (lower + of(from, k)) * scale, way = (of(to, k) - of(from, k)) * scale;
        if (!(std::abs(way) < begins * kFlat || std::abs(way) < (of(to, k) + lower) * scale * kFlat)) {
            if (way < 0) step[k] = -1, --next[k];
            const float per_step = 1.0f / way;
            along[k] = {per_step, (begins - kRounding) * per_step};
        }
        at[k] = along[k].at(axes_[k][next[k]].value);
    }
    inside[0] = 8;
    for (uint32_t k = first_of(at); !(at[k] > most); k = first_of(at)) {
        for (;;) {                                         // ends of equal value together
            const End e = axes_[k][next[k]];
            uint8_t& bits = inside[e.node];
            bits ^= uint8_t(1u << k);
            if (bits >= 7) {
                if (e.node == 0) {
                    at[k] = 2;
                    break;
                }
                most = nearer(most, met(nodes_[e.node].id));
            }
            next[k] = uint32_t(int32_t(next[k]) + step[k]);
            const uint16_t value = axes_[k][next[k]].value;
            if (value != e.value) {
                at[k] = along[k].at(value);
                break;
            }
        }
    }
}

// The same with two points on each axis: the front of the box, which enters others, and its back, which leaves them.
void BroadPhase::cast(Vec3 from, Vec3 to, Vec3 half_size, const Met& met) const {
    std::vector<uint8_t> inside(nodes_.size());
    std::array<uint32_t, 3> back{}, front{};
    for (uint32_t k = 0; k < 3; ++k) {
        const std::vector<End>& axis = axes_[k];
        const float lower = of(grid_.lower, k), scale = of(grid_.scale, k);
        const uint16_t least = steps((of(from, k) - of(half_size, k) + lower) * scale), most_end = steps((of(half_size, k) + of(from, k) + lower) * scale);
        uint32_t i = 1;
        for (; axis[i].value <= least; ++i) inside[axis[i].node] ^= uint8_t(1u << k);
        back[k] = i;
        for (; axis[i].value <= most_end; ++i)
            if (!upper_end(axis[i].value)) inside[axis[i].node] ^= uint8_t(1u << k);
        front[k] = i;
    }
    float most = 1;
    for (size_t n = 1; n < nodes_.size(); ++n)
        if (inside[n] == 7) most = nearer(most, met(nodes_[n].id));
    std::array<Along, 3> behind, ahead;
    std::array<int32_t, 3> step{1, 1, 1};
    std::array<uint8_t, 3> backwards{};
    std::array<float, 3> at_back{}, at_front{};
    for (uint32_t k = 0; k < 3; ++k) {
        const float lower = of(grid_.lower, k), scale = of(grid_.scale, k), way = (of(to, k) - of(from, k)) * scale;
        float trails = of(from, k) - of(half_size, k), leads = of(half_size, k) + of(from, k);
        if (way <= 0) {
            step[k] = -1, backwards[k] = 1;
            std::swap(back[k], front[k]);
            std::swap(trails, leads);
            --back[k], --front[k];
        }
        if (!(std::abs(way) < (lower + trails) * scale * kFlat || std::abs(way) < (of(to, k) + lower) * scale * kFlat)) {
            const float per_step = 1.0f / way;
            behind[k] = {per_step, ((lower + trails) * scale - kRounding) * per_step};
            ahead[k] = {per_step, ((leads + lower) * scale - kRounding) * per_step};
        }
        at_back[k] = behind[k].at(axes_[k][back[k]].value);
        at_front[k] = ahead[k].at(axes_[k][front[k]].value);
    }
    inside[0] = 8;
    uint32_t b = first_of(at_back), f = first_of(at_front);
    for (;;) {
        if (!(at_front[f] < at_back[b])) {                 // the back leaves boxes; at the same place first
            if (most < at_back[b]) return;
            for (;;) {
                const End e = axes_[b][back[b]];
                uint8_t& bits = inside[e.node];
                bits ^= uint8_t((uint8_t(upper_end(e.value)) ^ backwards[b]) << b);
                if (bits > 8) {
                    at_back[b] = 2;
                    break;
                }
                back[b] = uint32_t(int32_t(back[b]) + step[b]);
                const uint16_t value = axes_[b][back[b]].value;
                if (value != e.value) {
                    at_back[b] = behind[b].at(value);
                    break;
                }
            }
            b = first_of(at_back);
            continue;
        }
        if (most < at_front[f]) return;
        for (;;) {                                         // the front enters boxes. An end of the other kind names a box that it is in once more
            const End e = axes_[f][front[f]];
            uint8_t& bits = inside[e.node];
            bits ^= uint8_t((uint8_t(upper_end(e.value)) ^ backwards[f] ^ 1) << f);
            if (bits > 6) {
                if (e.node == 0) {
                    at_front[f] = 2;
                    break;
                }
                most = nearer(most, met(nodes_[e.node].id));
            }
            front[f] = uint32_t(int32_t(front[f]) + step[f]);
            const uint16_t value = axes_[f][front[f]].value;
            if (value != e.value) {
                at_front[f] = ahead[f].at(value);
                break;
            }
        }
        f = first_of(at_front);
    }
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
