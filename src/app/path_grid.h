#pragma once
// Ways through a level on its own walk grids (.nav, see docs/formats.md): squares of a metre in layers of three metres.
#include "game/world.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace xmn::app {
class PathGrid {
public:
    bool add(std::span<const std::byte> nav_file);    // false when it is damaged
    // Corners from one place to another, the goal last. Empty when a place is not on a grid or no way is known.
    std::vector<game::Vec> path(game::Vec from, game::Vec to) const;
    bool floor(game::Vec at) const;                   // there is a walkable square at this very place, at about its height
    bool empty() const { return grids_.empty(); }

private:
    struct Grid { game::Vec min, max; float cell; int width, depth; std::vector<uint8_t> free; int first; };
    struct Square { int grid = -1, x = 0, z = 0; };
    bool walkable(const Grid&, int x, int z) const;
    Square nearest(game::Vec) const;
    game::Vec centre(const Square&) const;
    std::vector<Grid> grids_;
    int squares_ = 0;
};
} // namespace xmn::app
