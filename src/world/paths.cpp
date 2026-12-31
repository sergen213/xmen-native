#include "world/paths.h"
#include "world/original.h"
#include <algorithm>
#include <array>

namespace xmn::world {
using guest::ptr;
using zge::Path;
using zge::PathPoint;
namespace {
// Squares of the distance, added in the order that the caller says.
struct Apart { float x, y, z; };
Apart apart(const Vec& place, const PathPoint& p) { return {place.x - p.place.x, place.y - p.place.y, place.z - p.place.z}; }

// The nearest place of the curves from `first` up to before `end`.
float nearest_on_curves(const Vec* place, const Path* path, uint32_t first, uint32_t end, float* distance) {
    struct Work { zge::Vector curve[4]; float distance; };
    const port::Temporary<Work> work;
    const PathPoint* const point = path->point.get();
    float best_part = 0, best = 3.40282347e+38f;
    for (uint32_t s = first; s < end; ++s) {
        zge::control_points(path, s, work->curve);
        const uint32_t steps = original::curve_steps();
        const float t = original::nearest_on_curve(work->curve, steps ? steps : 10, place, &work->distance);
        if (!(best > work->distance)) continue;
        const float part = (point[s + 1].at - point[s].at) * t + point[s].at;
        best_part = !(1.0f > part) ? 1.0f : !(part > 0.0f) ? 0.0f : part;
        best = work->distance;
    }
    if (distance) *distance = best;
    return best_part;
}
} // namespace

uint32_t nearest_segment(const Path* path, const Vec* place) {
    float best = 3.40282347e+38f;
    uint32_t nearest = 0;
    for (int32_t i = 0; i < path->points; ++i) {
        const Apart d = apart(*place, path->point.get()[i]);
        const float square = d.x * d.x + d.z * d.z + d.y * d.y;
        if (best > square) {
            best = square;
            nearest = uint32_t(i);
        }
    }
    return nearest;
}
float nearest_on_path_from(const Vec* place, uint32_t* segment, const Path* path, float* distance) {
    const uint32_t last = uint32_t(path->points) - 1;
    if (*segment > last) *segment = last;
    const PathPoint* const point = path->point.get();
    const Apart start = apart(*place, point[*segment]);
    float best = start.y * start.y + start.x * start.x + start.z * start.z;
    while (*segment < last) {                              // forwards
        const Apart d = apart(*place, point[*segment + 1]);
        const float square = d.y * d.y + d.z * d.z + d.x * d.x;
        if (!(best > square)) break;
        best = square;
        ++*segment;
    }
    while (*segment > 0) {                                 // and backwards
        const Apart d = apart(*place, point[*segment - 1]);
        const float square = d.z * d.z + d.y * d.y + d.x * d.x;
        if (!(best > square)) break;
        best = square;
        --*segment;
    }
    const uint32_t first = *segment > 0 ? *segment - 1 : 0, end = *segment < last ? *segment + 1 : last;
    return nearest_on_curves(place, path, first, end, distance);
}
float nearest_on_whole_path(const Vec* place, const Path* path, float* distance) {
    return nearest_on_curves(place, path, 0, uint32_t(path->points) - 1, distance);
}
x87 progress_near(const Path* path, const Vec* place, uint32_t* segment) {
    float distance;
    return nearest_on_path_from(place, segment, path, &distance);
}
x87 nearest_on_path(const Path* path, const Vec* place) {
    float distance;
    return nearest_on_whole_path(place, path, &distance);
}

FastPathPlace* nearest_on_fast_path(const FastPath* path, const Vec* place, FastPathPlace* to) {
    const FastPathPoint* const points = path->points.begin();
    const auto from = [&](int32_t i) { return std::array<x87, 3>{x87(place->x) - points[i].place.x, x87(place->y) - points[i].place.y, x87(place->z) - points[i].place.z}; };
    float best = 3.40282347e+38f;
    int32_t at = 0;
    for (int32_t i = 0; i < path->points.count; ++i) {
        const auto d = from(i);
        const float far = float(root(d[2] * d[2] + d[1] * d[1] + d[0] * d[0]));
        if (best > far) best = far, at = i;
    }
    // The straight piece that begins at the nearest point; at the end, the one that ends there.
    int32_t next = at + 1;
    if (at == path->points.count - 1) next = at, at = at - 1;
    const auto a = from(at);
    const x87 x = x87(points[next].place.x) - points[at].place.x, y = x87(points[next].place.y) - points[at].place.y, z = x87(points[next].place.z) - points[at].place.z;
    const x87 dot = z * a[2] + y * a[1] + x * a[0];
    const float kept_z = float(z);                       // its square is taken of the stored number
    // Lengths along the piece, not parts of it, although it is used as one.
    const float along = float(dot / root(x87(kept_z) * kept_z + y * y + x * x));
    to->path = {guest::to_guest(path)};
    to->list = {{guest::to_guest(to->list_room)}, 0, movement::Array<uint32_t>::kForeign | 4};
    to->point = uint32_t(at);
    to->part = !(1.0f > along) ? 1.0f : along > 0 ? along : 0.0f;
    return to;
}
Vec* fast_path_position(const FastPathPlace* place, Vec* to) {
    const FastPath* const path = place->path.get();
    const FastPathPoint* const points = path->points.begin();
    const int32_t count = path->points.count, point = int32_t(place->point);
    const int32_t first = point > count ? count : point;
    const int32_t next = point < count - 1 ? std::min(point + 1, count) : std::min(point, count);
    const Vec a = points[first].place, b = points[next].place;
    const float x = (b.x - a.x) * place->part + a.x, y = (b.y - a.y) * place->part + a.y, z = (b.z - a.z) * place->part + a.z;
    *to = {x, y, z, b.w};                                 // the fourth word is that of the point behind
    return to;
}
FastPathPlace* find_fast_path_place(const Vec* place, LevelObjects* objects, FastPathPlace* result, uint8_t asker) {
    const movement::ObjectMap& paths = objects->npsp;
    struct Work { FastPathPlace best, other, found; Vec at; };
    const port::Temporary<Work> work;
    // The nearest place of one path, and how far it is.
    const auto look = [&](int32_t i, FastPathPlace& into) -> x87 {
        const FastPathPlace* const near = nearest_on_fast_path(ptr<FastPath>(paths.value(i)), place, &work->found);
        into.path = near->path;
        into.point = near->point;
        into.part = near->part;
        const Vec* const at = fast_path_position(&into, &work->at);
        const x87 x = place->x - x87(at->x), y = place->y - x87(at->y), z = place->z - x87(at->z);
        return root(z * z + y * y + x * x);
    };
    const auto take = [&] {
        work->best.path = work->other.path;
        work->best.point = work->other.point;
        work->best.part = work->other.part;
    };
    int32_t i = paths.first();
    float best = float(look(i, work->best));
    i = paths.next(i);
    const uint32_t bit = 1u << ((uint32_t(asker) - 1) & 31);
    bool barred = work->best.path->askers && !(bit & work->best.path->askers);
    bool more;
    for (; *paths.has(&more, i); i = paths.next(i)) {
        const x87 distance = look(i, work->other);
        const uint32_t askers = ptr<FastPath>(paths.value(i))->askers;
        if ((best > distance && (bit & askers || !askers)) || barred) {
            take();
            best = float(distance);
            barred = false;
        }
    }
    result->path = work->best.path;
    result->list.items = {guest::to_guest(result->list_room)};
    result->list.count = 0;
    result->list.room = 0x80000004;                        // borrowed, four numbers
    result->point = work->best.point;
    result->part = work->best.part;
    return result;
}
} // namespace xmn::world
