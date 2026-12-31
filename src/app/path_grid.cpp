#include "app/path_grid.h"
#include "formats/scene.h"
#include <algorithm>
#include <cmath>
#include <queue>

namespace xmn::app {
using game::Vec;
bool PathGrid::add(std::span<const std::byte> file) {
    const auto grids = formats::read_navigation_file({reinterpret_cast<const std::uint8_t*>(file.data()), file.size()});
    if (!grids) return false;
    for (const auto& g : *grids) {
        if (g.cell <= 0 || !g.width || !g.depth) continue;
        Grid n{{g.min.x, g.min.y, g.min.z}, {g.max.x, g.max.y, g.max.z}, g.cell, int(g.width), int(g.depth), std::vector<uint8_t>(size_t(g.width) * g.depth), squares_};
        for (uint32_t z = 0; z < g.depth; ++z) for (uint32_t x = 0; x < g.width; ++x) n.free[size_t(z) * g.width + x] = g.walkable(x, z);
        squares_ += int(n.free.size());
        grids_.push_back(std::move(n));
    }
    return true;
}
bool PathGrid::walkable(const Grid& g, int x, int z) const { return x >= 0 && z >= 0 && x < g.width && z < g.depth && g.free[size_t(z) * size_t(g.width) + size_t(x)]; }
Vec PathGrid::centre(const Square& s) const {
    const Grid& g = grids_[size_t(s.grid)];
    return {g.min.x + (float(s.x) + 0.5f) * g.cell, (g.min.y + g.max.y) / 2, g.min.z + (float(s.z) + 0.5f) * g.cell};
}
bool PathGrid::floor(Vec v) const {
    return std::ranges::any_of(grids_, [&](const Grid& g) {
        return std::max({g.min.y - v.y, v.y - g.max.y, 0.f}) <= 2.5f && walkable(g, int(std::floor((v.x - g.min.x) / g.cell)), int(std::floor((v.z - g.min.z) / g.cell)));
    });
}
// The free square closest to a place, at most three squares away and in a layer at about its height.
PathGrid::Square PathGrid::nearest(Vec v) const {
    Square best;
    float distance = 1e9f;
    for (int i = 0; i < int(grids_.size()); ++i) {
        const Grid& g = grids_[size_t(i)];
        const float off = std::max({g.min.y - v.y, v.y - g.max.y, 0.f});
        if (off > 2.5f) continue;
        const int cx = int(std::floor((v.x - g.min.x) / g.cell)), cz = int(std::floor((v.z - g.min.z) / g.cell));
        for (int z = cz - 3; z <= cz + 3; ++z) for (int x = cx - 3; x <= cx + 3; ++x) {
            if (!walkable(g, x, z)) continue;
            const Square s{i, x, z};
            const float d = flat_distance(centre(s), v) + off;
            if (d < distance) { distance = d; best = s; }
        }
    }
    return best;
}

std::vector<Vec> PathGrid::path(Vec from, Vec to) const {
    const Square start = nearest(from), goal = nearest(to);
    if (start.grid < 0 || goal.grid < 0) return {};
    const auto number = [&](const Square& s) { const Grid& g = grids_[size_t(s.grid)]; return g.first + s.z * g.width + s.x; };
    std::vector<float> cost(size_t(squares_), 1e9f);
    std::vector<Square> before(size_t(squares_), Square{});
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    std::vector<Square> known(size_t(squares_), Square{});
    const Vec end = centre(goal);
    const auto reach = [&](const Square& s, float c, const Square& previous) {
        const auto n = size_t(number(s));
        if (c >= cost[n] - 1e-4f) return;
        cost[n] = c; before[n] = previous; known[n] = s;
        open.emplace(c + flat_distance(centre(s), end), int(n));
    };
    // Squares beside walls cost more, so that a way keeps off corners.
    const auto toll = [&](const Grid& g, int x, int z) {
        int walls = 0;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) walls += !walkable(g, x + dx, z + dz);
        return walls ? 1.f : 0.f;
    };
    reach(start, 0, {});
    const int last = number(goal);
    while (!open.empty()) {
        const auto [estimate, n] = open.top();
        open.pop();
        const Square s = known[size_t(n)];
        const float c = cost[size_t(n)];
        if (estimate > c + flat_distance(centre(s), end) + 1e-3f) continue;
        if (n == last) break;
        const Grid& g = grids_[size_t(s.grid)];
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            if ((!dx && !dz) || !walkable(g, s.x + dx, s.z + dz)) continue;
            if (dx && dz && (!walkable(g, s.x + dx, s.z) || !walkable(g, s.x, s.z + dz))) continue;
            reach({s.grid, s.x + dx, s.z + dz}, c + (dx && dz ? 1.414f : 1.f) * g.cell + toll(g, s.x + dx, s.z + dz), s);
        }
        // Layers above and below, and grids that begin where this one ends.
        const Vec here = centre(s);
        for (int i = 0; i < int(grids_.size()); ++i) {
            const Grid& o = grids_[size_t(i)];
            if (i == s.grid || o.min.y > g.max.y + 0.5f || o.max.y < g.min.y - 0.5f) continue;
            const int x = int(std::floor((here.x - o.min.x) / o.cell)), z = int(std::floor((here.z - o.min.z) / o.cell));
            for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
                if (walkable(o, x + dx, z + dz)) reach({i, x + dx, z + dz}, c + 1.5f, s);
        }
    }
    if (cost[size_t(last)] >= 1e9f) return {};
    std::vector<Vec> way;
    for (Square s = goal; s.grid >= 0; s = before[size_t(number(s))]) way.push_back(centre(s));
    std::ranges::reverse(way);
    way.push_back(to);
    // Keep only corners: drop points on straight pieces.
    std::vector<Vec> corners;
    for (size_t i = 1; i < way.size(); ++i) {
        if (i + 1 < way.size()) {
            const Vec a = way[i] - way[i - 1], b = way[i + 1] - way[i];
            if (std::abs(a.x * b.z - a.z * b.x) < 0.01f && a.x * b.x + a.z * b.z > 0) continue;
        }
        corners.push_back(way[i]);
    }
    return corners;
}
} // namespace xmn::app
