#include "world/navigation.h"
#include "world/original.h"
#include "zge/original.h"
#include <cmath>

namespace xmn::world {
using guest::ptr;
using guest::ref;
using zge::NavMap;
using zge::NavPoint;
using zge::PointerArray;
using zge::QueueEntry;
using zge::SearchQueue;
namespace {
namespace engine = zge::original;
constexpr uint32_t kNoStamp = 0xffffffff, kNoDeadline = 0xffffffff;
constexpr int32_t kUnreached = 0x7fffffff;

NavPoint& node_at(addr a) { return *ptr<NavPoint>(a); }
const Vec& middle(const NavPoint& p) { return *reinterpret_cast<const Vec*>(p.position); }
// The number of a node in the graph, -1 if it is none of it.
int32_t index_of(const PointerArray* points, addr node) {
    for (int32_t i = 0; i < points->count; ++i)
        if (points->items.get()[i].value == node) return i;
    return -1;
}
addr node_number(const PointerArray* points, int32_t i) { return i < points->count ? points->items.get()[i].value : 0; }
int32_t* words(addr global) { return ptr<int32_t>(ref<addr>(global)); }
uint32_t& search_stamp() { return ref<uint32_t>(engine::kSearchStamp); }

template <auto Question> addr nearest(const Vec* place, uint8_t kind) {
    const port::Temporary<zge::NearestPoint> request;
    *request = {{guest::to_guest(place)}, {}, 3.40282347e+38f, kind};
    if (const PointerArray* const points = zge::nav_points())
        for (int32_t i = 0, count = points->count; i < count; ++i) Question(static_cast<NavPoint*>(points->items.get()[i].get()), &*request);
    return request->point.value;
}
// Is `v` the zero vector, up to 0.00001 in each part?
bool is_zero(float x, float y, float z) {
    static const float kNear = 1e-5f;
    const Vec& zero = original::zero_place();
    return kNear > zge::float_absolute(x - zero.x) && kNear > zge::float_absolute(y - zero.y) && kNear > zge::float_absolute(z - zero.z);
}
// place * matrix, added up as the original's vector instructions do
Vec transformed(const zge::Matrix& m, float x, float y, float z) {
    const zge::Vector* const r = m.row;
    const auto part = [&](float zge::Vector::*c) { return (x * r[0].*c + y * r[1].*c) + (z * r[2].*c + r[3].*c); };
    return {part(&zge::Vector::x), part(&zge::Vector::y), part(&zge::Vector::z), part(&zge::Vector::w)};
}
int32_t cells_along_z(const NavMap& m) { return int32_t(zge::whole_towards_zero((x87(m.high.z) - m.low.z) / m.cell)); }
int bit_of(const NavMap& m, uint32_t index) { return (m.walkable.get()[index >> 5] & 1u << (index & 31)) != 0; }
} // namespace

// ---- nodes --------------------------------------------------------------------------------------------
addr nearest_nav_node(const Vec* place) { return nearest<&zge::nearer_point>(place, 0); }
addr nav_node_near(const Vec* place, uint8_t kind) { return nearest<&zge::nearer_point_of_kind>(place, kind); }
float nav_node_height(const NavPoint* p) { return p->height; }
addr nav_node_values(const NavPoint* p) { return p->values.value; }
int nav_node_holds(const NavPoint* p, const Vec* place) {
    const float dy = p->position[1] - place->y;
    if (dy > p->height || place->y > p->position[1]) return 0;
    const float dz = p->position[2] - place->z, dx = p->position[0] - place->x;
    return p->radius * p->radius > dz * dz + dy * dy + dx * dx;
}
addr find_nav_node_named(uint32_t name) {
    if (const PointerArray* const points = zge::nav_points())
        for (int32_t i = 0; i < points->count; ++i)
            if (const addr node = points->items.get()[i].value; node_at(node).name == name) return node;
    return 0;
}
void for_each_nav_node(zge::Callback<int(addr, void*)> visit, void* context) {
    const PointerArray* const points = zge::nav_points();
    for (uint32_t i = 0, count = points ? points->count : 0; i < count; ++i)
        if (!visit.at_depth(0x1c, node_number(zge::nav_points(), int32_t(i)), context)) break;
}
addr nav_neighbour(const NavPoint* p, uint32_t index) {
    const uint16_t number = zge::nav_links()[p->first_link + index];
    return node_number(zge::nav_points(), number);
}
int second_neighbour_count(const NavPoint* p) { return p->second_link_count + 1; }
addr second_neighbour(NavPoint* p, int32_t index) {
    if (index >= p->second_link_count) return guest::to_guest(p);
    return node_number(zge::nav_points(), zge::nav_second_links()[p->first_second_link + index]);
}

int find_nav_node(addr start, const Vec* place, addr* ends, int32_t most_steps) {
    struct Ends { addr node[2]; };
    const port::Temporary<Ends> own;
    if (!ends) {
        if (zge::nav_maps()) return can_stand(place);
        ends = own->node;
    }
    addr node = start;
    ends[0] = 0;
    ends[1] = 0;
    if (!node) node = nearest_nav_node(place);
    if (nav_node_holds(&node_at(node), place)) {
        ends[0] = node;
        ends[1] = node;
        return 1;
    }
    if (++search_stamp() == kNoStamp) {                    // the counter starts again: forget all stamps
        const PointerArray* const points = zge::nav_points();
        for (uint32_t i = 0, count = points ? points->count : 0; i < count; ++i) reset_search_stamp(&node_at(node_number(points, int32_t(i))));
        search_stamp() = 1;
    }
    struct Search { LinkSearch search; addr start; };
    const port::Temporary<Search> s;
    *s = {{{place->x, place->y, place->z}, 0, 0, 0, most_steps > 4 ? 4 : most_steps, {guest::to_guest(ends)}}, node};
    search_link(&s->search, &s->start);
    return s->search.found;
}
void search_link(LinkSearch* search, const addr* start) {
    SearchQueue& queue = ref<SearchQueue>(engine::kLinkQueue);
    const PointerArray* points = zge::nav_points();
    const uint32_t count = points->count;
    const int32_t first = index_of(points, *start);
    for (uint32_t i = 0; i < count; ++i) words(engine::kLinkDepths)[i] = kUnreached;
    words(engine::kLinkDepths)[first] = 0;                 // the links between the node and the start
    queue.used = 0;
    original::add_to_queue(0, ptr(*start), &queue);
    while (queue.used) {
        const addr node = ref<QueueEntry>(original::take_from_queue(&queue)).item;
        const int32_t index = index_of(zge::nav_points(), node);
        NavPoint& p = node_at(node);
        for (uint32_t i = 0; i < p.link_count; ++i) {
            points = zge::nav_points();
            const addr next = nav_neighbour(&p, i);
            const int32_t at = index_of(points, next);
            const int32_t steps = int32_t(uint32_t(words(engine::kLinkDepths)[index]) + 1);
            if (steps > search->most_steps) continue;
            words(engine::kLinkDepths)[at] = steps;
            search->ends.get()[0] = node;
            search->ends.get()[1] = next;
            check_link(search);
            if (search->found) return;
            original::remove_from_queue(ptr(next), &queue);
            original::add_to_queue(uint32_t(steps), ptr(next), &queue);
        }
        p.search_stamp = search_stamp();
    }
}
void check_link(LinkSearch* search) {
    addr* const ends = search->ends.get();
    const NavPoint& b = node_at(ends[1]);
    const float height = search->place[1];
    if (b.search_stamp == search_stamp()) {                // done already
        search->found = 0;
        return;
    }
    const NavPoint& a = node_at(ends[0]);
    const Vec at{search->place[0], search->place[1], search->place[2]};
    if (nav_node_holds(&a, &at)) {
        ends[1] = ends[0];
        search->found = 1;
        return;
    }
    if (nav_node_holds(&b, &at)) {
        ends[0] = ends[1];
        search->found = 1;
        return;
    }
    // Between the two the radius goes over from one to the other; measured on the ground, from the smaller node to the larger one.
    const NavPoint &large = b.radius > a.radius ? b : a, &small = b.radius > a.radius ? a : b;
    const float small_radius = small.radius, large_radius = large.radius;
    const float dz = large.position[2] - small.position[2], dx = large.position[0] - small.position[0];
    search->place[1] = 0.0f;
    const auto none = [&] {
        search->place[1] = height;
        search->ends.get()[0] = 0;
        search->ends.get()[1] = 0;
        search->found = 0;
    };
    if (is_zero(dx, 0.0f, dz)) return none();
    const x87 distance = root(x87(dz) * dz + x87(dx) * dx);
    float length = float(distance);
    zge::Vector along;
    if (0 >= distance) {
        const zge::Vector ones{1.0f, 1.0f, 1.0f, 1.0f};
        length = zge::normalize(&along, &ones);
    } else {
        const float inverse = 1.0f / length;
        along = {inverse * dx, inverse * 0.0f, inverse * dz, 0};
    }
    const float t = (search->place[2] - small.position[2]) * along.z + search->place[1] * along.y + along.x * (search->place[0] - small.position[0]);
    const float x = along.x * t + small.position[0], z = along.z * t + small.position[2], y = along.y * t;
    const float part = t / length;
    if (!(part >= 0.0f) || !(1.0f >= part)) return none();
    const float radius = (large_radius - small_radius) * part + small_radius;
    const float from_z = z - search->place[2], from_y = y - search->place[1], from_x = x - search->place[0];
    if (!(radius * radius >= from_z * from_z + from_y * from_y + from_x * from_x)) return none();
    search->place[1] = height;
    search->found = 1;
}
int reset_search_stamp(NavPoint* p) {
    p->search_stamp = 0;
    return 1;
}

void closest_point(const NavPoint* p, Vec* to, const Vec* from) {
    to->x = from->x;
    to->y = from->y;
    to->z = from->z;
    if (nav_node_holds(p, from)) return;
    zge::Matrix axes{}, into{};
    zge::set_axes(&axes, p->orientation);
    axes.row[3] = {p->position[0], p->position[1], p->position[2], 0};
    zge::invert_rigid(&into, &axes);
    const Vec local = transformed(into, from->x, from->y, from->z);
    float x = local.x, z = local.z;
    // Up and down: between the ground of the node and its height.
    const float below = p->height > local.y ? local.y : p->height;
    const float y = below > 0.0f ? below : 0.0f;
    // Sideways: not further from the axis than its radius.
    const float square = z * z + x * x, radius = p->radius;
    if (square > radius * radius) {
        const x87 scale = radius / root(zge::float_absolute(square));
        x = float(x * scale);
        z = float(z * scale);
    }
    *to = transformed(axes, x, y, z);                      // the fourth number: stack leftovers in the original
}

// ---- navigation maps ----------------------------------------------------------------------------------
NavMap* find_nav_map(const Vec* place) {
    PointerArray* maps = zge::nav_maps();
    if (!maps) return nullptr;
    if (!maps->count) {
        maps->current = -1;
        return nullptr;
    }
    maps->current = 0;
    auto* map = static_cast<NavMap*>(maps->items.get()[0].get());
    while (map) {
        if (place->y >= map->low.y && map->high.y > place->y) {
            const bool inside = place->x >= map->low.x && map->high.x >= place->x && place->z >= map->low.z && map->high.z >= place->z;
            return inside ? map : nullptr;                 // the first map of this height decides
        }
        maps = zge::nav_maps();
        if (maps->current < 0 || ++maps->current >= maps->count) {
            maps->current = -1;
            break;
        }
        map = static_cast<NavMap*>(maps->items.get()[maps->current].get());
    }
    return nullptr;
}
int can_stand(const Vec* place) {
    const NavMap* const map = find_nav_map(place);
    if (!map) return 0;
    const x87 squares_per_unit = 1.0f / x87(map->cell);
    const int32_t rows = cells_along_z(*map);
    const int32_t column = int32_t(zge::whole_towards_zero((place->x - x87(map->low.x)) * squares_per_unit));
    const int32_t first = int32_t(uint32_t(rows) * uint32_t(column));
    const int32_t row = int32_t(zge::whole_towards_zero((place->z - x87(map->low.z)) * squares_per_unit));
    return bit_of(*map, uint32_t(first) + uint32_t(row));
}
int is_way_free(const Vec* from, const Vec* way, float length, float step) {
    const NavMap* map = find_nav_map(from);
    if (!map) return 0;
    const x87 size = root(x87(way->x) * way->x + x87(way->y) * way->y + x87(way->z) * way->z);
    const float size_kept = float(size);
    zge::Vector direction;
    if (0 >= size) {
        const zge::Vector ones{1.0f, 1.0f, 1.0f, 1.0f};
        zge::normalize(&direction, &ones);
    } else {
        const float inverse = 1.0f / size_kept;
        direction = {way->x * inverse, way->y * inverse, way->z * inverse, 0};
    }
    const float step_x = direction.x * step, step_y = direction.y * step, step_z = direction.z * step;
    uint32_t left = uint32_t(zge::whole_towards_zero(std::floor(double(x87(length) / step)))) + 1;
    Vec at{from->x, from->y, from->z};
    int32_t rows = cells_along_z(*map);
    int free = 1;
    while (left) {
        if (at.x >= map->low.x && map->high.x >= at.x && at.z >= map->low.z && map->high.z >= at.z) {
            const int32_t column = int32_t(zge::whole_towards_zero((at.x - x87(map->low.x)) / map->cell));
            const uint32_t first = uint32_t(column) * uint32_t(rows);
            const int32_t row = int32_t(zge::whole_towards_zero((at.z - x87(map->low.z)) / map->cell));
            free = bit_of(*map, first + uint32_t(row));
        } else {
            free = 0;
        }
        at = {step_x + at.x, step_y + at.y, step_z + at.z};
        --left;
        if (!free || !left) break;
        if (!(map->low.y > at.y) && !(at.y >= map->high.y)) continue;
        map = find_nav_map(&at);                           // up or down into another map
        if (!map) return 0;
        rows = cells_along_z(*map);
    }
    return free;
}

// ---- the search for a way ------------------------------------------------------------------------------
int way_cost(const NavPoint* from, const NavPoint* to) {
    static const float kTen = 10.0f;
    const Vec &a = middle(*from), &b = middle(*to);
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return int32_t(zge::whole_towards_zero(root(x87(dz) * dz + x87(dy) * dy + x87(dx) * dx) * kTen));
}
int run_way_search(Way* way, uint32_t deadline) {
    SearchQueue& open = ref<SearchQueue>(engine::kOpenPoints);
    const PointerArray* points = zge::nav_points();
    const uint32_t count = points->count;
    if (ref<addr>(engine::kPausedSearch) == guest::to_guest(way)) {
        ref<addr>(engine::kPausedSearch) = 0;              // the queue and the costs are still this search's
    } else {
        const int32_t first = index_of(points, way->from);
        if (node_at(way->from).kind != node_at(way->to).kind) {
            way->count = -1;
            return 0;
        }
        for (uint32_t i = 0; i < count; ++i) words(engine::kSearchCosts)[i] = kUnreached;
        words(engine::kSearchCosts)[first] = 0;
        words(engine::kSearchSources)[first] = 0;          // over which node each one is reached the cheapest way
        open.used = 0;
        original::add_to_queue(0, ptr(way->from), &open);
    }
    while (open.used) {
        if (deadline != kNoDeadline && ref<uint32_t>(engine::kClock) >= deadline) {
            ref<addr>(engine::kPausedSearch) = guest::to_guest(way);
            return 1;
        }
        const addr node = ref<QueueEntry>(original::take_from_queue(&open)).item;
        points = zge::nav_points();
        const int32_t index = index_of(points, node);
        if (node == way->to) {
            // Walk back from the goal: first to count the nodes, then to store them.
            const addr to = way->to, from = way->from;
            uint32_t steps = 0;
            const auto before = [](addr n) { return addr(words(engine::kSearchSources)[index_of(zge::nav_points(), n)]); };
            if (to != from) {
                for (addr n = to; n != from; n = before(n)) ++steps;
                uint32_t at = steps;
                addr n = to;
                do {
                    if (--at < way->room) ptr<addr>(way->nodes)[at] = n;
                    n = before(n);
                } while (n != way->from);
            }
            way->count = int32_t(steps < way->room ? steps : way->room);
            return 0;
        }
        const NavPoint& p = node_at(node);
        for (uint32_t i = 0; i < p.link_count; ++i) {
            points = zge::nav_points();
            const addr next = nav_neighbour(&p, i);
            const int32_t at = index_of(points, next);
            const int32_t step = way->cost(node, next);
            const int32_t cost = int32_t(uint32_t(step) + uint32_t(words(engine::kSearchCosts)[index]));
            if (words(engine::kSearchCosts)[at] <= cost) continue;
            words(engine::kSearchSources)[at] = int32_t(node);
            words(engine::kSearchCosts)[at] = cost;
            original::remove_from_queue(ptr(next), &open);
            const int32_t rest = way->estimate(next, way->to);
            original::add_to_queue(uint32_t(rest) + uint32_t(words(engine::kSearchCosts)[at]), ptr(next), &open);
        }
    }
    way->count = -1;
    return 0;
}
uint32_t run_way_searches(uint32_t budget, addr* finished, uint32_t most, uint32_t lowest) {
    const uint32_t deadline = budget == kNoDeadline ? budget : ref<uint32_t>(engine::kClock) + budget;
    SearchQueue& waiting = ref<SearchQueue>(engine::kWaitingSearches);
    uint32_t done = 0;
    while (waiting.used) {
        QueueEntry& entry = waiting.entries.get()[1];
        const uint32_t priority = entry.key;
        const addr way = entry.item;
        if (priority < lowest) break;
        if (priority != 0xffffffff) entry.key = 0xfffffffe; // it stays the first until it is finished
        if (run_way_search(ptr<Way>(way), deadline)) break;
        original::take_from_queue(&waiting);
        if (finished) finished[done] = way;
        if (++done == most) break;
    }
    return done;
}
void search_way(Way* way, uint32_t priority) {
    way->count = -2;
    original::add_to_queue(priority, way, &ref<SearchQueue>(engine::kWaitingSearches));
}
int stop_way_search(Way* way) {
    if (guest::to_guest(way) == ref<addr>(engine::kPausedSearch)) ref<addr>(engine::kPausedSearch) = 0;
    return original::remove_from_queue(way, &ref<SearchQueue>(engine::kWaitingSearches));
}
} // namespace xmn::world
