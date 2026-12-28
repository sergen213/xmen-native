#pragma once
// Which boxes overlap, with the pairs that begin and end: a sweep and prune along the three axes on a grid of 16 bits, with the order of its answers
// fixed by the calls alone. What it hands out and in which order: docs/physics.md, "The broad phase".
#include "physics/physics.h"
#include <cstdint>
#include <span>
#include <vector>

namespace xmn::physics {
struct Box { Vec3 least, most; };

// The grid that boxes are rounded to: 65,532 steps across the world box along each axis. Corners outside of it move onto its border.
struct BoxGrid {
    Vec3 lower, upper, scale;  // lower, upper: what is added to the lower and upper corner of a box before scaling
    static BoxGrid around(const Box& world);
    struct Cell { uint16_t least[3], most[3]; };
    // Lower corners go down to an even step, upper ones up to the next odd step, at least one step beyond. So a lower and an upper end are
    // never equal, and boxes overlap or not by the steps alone.
    Cell cell(const Box&) const;
};

// Up to 32,766 boxes.
class BroadPhase {
public:
    using Id = uint32_t;                                   // stays for the life of a box, and is given out again after
    static constexpr Id kNone = 0xffffffff;
    struct Pair { Id first, second; };

    explicit BroadPhase(const BoxGrid&);
    Id add(const Box&, std::vector<Pair>& begin);          // {new, other}, others in the order of their places
    void add(std::span<const Box>, std::span<Id> ids, std::vector<Pair>& begin); // in one sweep along x, new ones against new ones as well
    void remove(Id, std::vector<Pair>& end);               // {removed, other}
    void remove(std::span<const Id>, std::vector<Pair>& end);
    // One box after the other. A pair can begin and end in the same call: whoever listens takes out those that both lists name.
    void move(std::span<const Id>, std::span<const Box>, std::vector<Pair>& begin, std::vector<Pair>& end);
    void overlaps(Id, std::vector<Pair>&) const;           // {asked, other}: all that overlap this box now
    void overlaps(const Box&, std::vector<Id>&) const;

    BoxGrid::Cell cell(Id) const;
    const BoxGrid& grid() const { return grid_; }

private:
    struct End { uint16_t value, node; };                  // a lower (even value) or upper (odd) end on one axis
    struct Node { uint16_t at[3][2]; Id id; };             // where its lower and upper end stand on each axis
    // Node 0 is the world: it holds the first and the last end of each axis and is in no pair.
    bool overlap(const Node& a, const Node& b) const;
    void place(uint32_t axis, uint32_t from);              // writes the places of the ends from here on into their nodes
    void move_one(uint16_t n, const BoxGrid::Cell&, std::vector<Pair>& begin, std::vector<Pair>& end);
    void sweep(const std::vector<uint8_t>& chosen, std::vector<Pair>& found) const;
    uint16_t take_node();                                  // a new last node with a free id

    BoxGrid grid_;
    std::vector<End> axes_[3];
    std::vector<Node> nodes_;                              // the order in which single calls find others
    std::vector<uint16_t> node_of_;                        // by id
    std::vector<Id> free_;
};
} // namespace xmn::physics
