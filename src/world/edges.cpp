#include "zge/geometry.h"
#include "zge/drawable.h"
#include "zge/library_math.h"
#include "world/edges.h"
#include "world/aiming.h"
#include "world/movement_tools.h"
#include <algorithm>

namespace xmn::world {
namespace {
namespace old = original;
constexpr int kFlags = 1, kBytes = 2, kNumbers = 4;        // kinds of properties
constexpr float kNothing = 1e-5f;
constexpr Vec kOnes{1, 1, 1, 1};

struct Way { Vec v; x87 z; };                              // from one place to another; the original goes on with the unrounded z
Way way_between(const Vec& from, const Vec& to) {
    const x87 z = x87(to.z) - from.z;
    return {{float(x87(to.x) - from.x), float(x87(to.y) - from.y), float(z), 0}, z};
}
x87 length_of(const Way& w) { return root(w.z * w.v.z + w.v.y * x87(w.v.y) + w.v.x * x87(w.v.x)); }
x87 dot_zyx(const Vec& a, const Vec& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
bool is_near(const Vec& a, const Vec& b, float most) {     // in each direction
    const auto near = [most](float x, float y) { return absolute(float(x87(x) - y)) < most; };
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}
void scale_or_ones(Vec& v, x87 length) {                   // to the length 1; a vector without a length gets the one of (1, 1, 1)
    if (length <= 0) {
        Local<Vec> to, ones;
        *ones = kOnes;
        *to = v;
        xmn::zge::normalize(reinterpret_cast<zge::Vector*>(&*to), reinterpret_cast<const zge::Vector*>(&*ones));
        v = *to;
        return;
    }
    const x87 factor = 1 / length;
    v.x = factor * v.x, v.y = factor * v.y, v.z = factor * v.z;
}
Vec turned(const Matrix& m, const Vec& v, const Vec& offset) {
    const auto part = [&](float r, float u, float f, float o) { return (v.x * r + v.y * u) + (v.z * f + o); };
    return {part(m.right.x, m.up.x, m.forward.x, offset.x), part(m.right.y, m.up.y, m.forward.y, offset.y), part(m.right.z, m.up.z, m.forward.z, offset.z), part(m.right.w, m.up.w, m.forward.w, offset.w)};
}
const Matrix& place_of(addr object) { return guest::ref<Matrix>(object + 0x60); }
template <class T> T& at_offset(addr object, uint32_t offset) { return guest::ref<T>(object + offset); } // a mesh has words that are not on a boundary
addr mesh_of(addr object) {
    if (!object) return 0;
    const addr part = at_offset<addr>(object, 0x18) + 4;
    return part && at_offset<uint8_t>(part, 0) & 1 ? at_offset<addr>(part, 4) : 0;
}
addr unaligned_word(addr mesh, uint32_t offset) {
    addr v;
    std::memcpy(&v, guest::ptr<const uint8_t>(mesh + offset), sizeof v);
    return v;
}
struct MeshParts {
    static constexpr uint32_t kTriangles = 0x5f, kLines = 0x67, kCorners = 0x6b;
};
struct CornerLock {
    addr corners;
    bool is_needed;
    explicit CornerLock(addr mesh) : corners(unaligned_word(mesh, MeshParts::kCorners)), is_needed(corners && !(at_offset<uint8_t>(corners, 0x54) & 1)) {
        if (is_needed) old::lock_corners(corners, 0);
    }
    void release() const { if (corners && !(at_offset<uint8_t>(corners, 0x54) & 1)) old::unlock_corners(corners, 0); }
};
uint32_t property_count(addr all) { return at_offset<uint16_t>(all, 0xe); }
Vec corner(addr object, addr mesh, uint32_t number) {
    Local<Vec> v;
    old::read_corner(mesh, number, &*v);
    return turned(place_of(object), *v, place_of(object).position);
}
Vec normal_of(addr object, addr mesh, uint32_t triangle) {
    Local<Vec> n;
    xmn::zge::normal_of_face(guest::ptr<const zge::Mesh>(mesh), triangle, reinterpret_cast<zge::Vector*>(&*n));
    return turned(place_of(object), *n, {0, 0, 0, 1});
}
void read_triangle(addr object, addr mesh, uint32_t triangle, Vec* to) {
    Local<Ptr<const uint16_t>> corners;
    corners_of_triangle(mesh, triangle, &*corners);
    for (uint32_t i = 0; i < 3; ++i) to[i] = corner(object, mesh, (*corners).get()[i]);
}
void copy_three(Vec& to, const Vec& from) { to.x = from.x, to.y = from.y, to.z = from.z; }

bool has_flag(addr properties, uint32_t bit) { return zge::has_property(properties, kFlags, bit) != 0; }
struct FlagKind { uint32_t wanted, bit; };
constexpr FlagKind kFlagKinds[] = {{EdgeSearch::Flag60, 0x60}, {EdgeSearch::Flag61, 0x61}, {EdgeSearch::Flag62, 0x62}, {EdgeSearch::Flag63, 0x63}, {EdgeSearch::Flag64, 0x64}};
constexpr uint32_t kKinds[] = {EdgeSearch::Kind1, EdgeSearch::Kind2, EdgeSearch::Kind3, EdgeSearch::Kind4, EdgeSearch::Kind5, EdgeSearch::Kind6}; // from 1 on
bool is_wanted(uint32_t kinds, addr properties, uint32_t kind) {
    if (kind - 1 < std::size(kKinds) && kinds & kKinds[kind - 1]) return true;
    return std::any_of(std::begin(kFlagKinds), std::end(kFlagKinds), [&](const FlagKind& f) { return kinds & f.wanted && has_flag(properties, f.bit); });
}
Vec way_ahead(const Movement& m, bool rounds_length) {     // where he goes; where he looks if he stands
    const Vec& v = m.velocity;
    const x87 length = root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z);
    if (absolute(float(length)) < kNothing) return m.axes.forward;
    Vec way = v;
    if (rounds_length) {
        const x87 factor = 1 / x87(float(length));
        way.x = factor * v.x, way.y = factor * v.y, way.z = factor * v.z;
    } else scale_or_ones(way, length);
    return way;
}

// One line of a mesh, with what the search needs to know of it.
struct Candidate {
    uint32_t kind;
    uint16_t is_60 = 0, is_61 = 0, is_62 = 0, is_63 = 0, is_64 = 0;
    Vec first, second, direction, nearest;
    Vec way;                                               // to the nearest place
    float distance;
};
// Several flags may make one line interesting, each measures from a height of its own. The nearest one counts.
void measure(const EdgeSearch& s, const Movement& m, addr properties, Candidate& c) {
    const float too_far = s.distance + x87(1.0f);
    Local<Vec> first, second, direction, nearest, here;
    *first = c.first, *second = c.second, *direction = c.direction, *here = m.place;
    old::nearest_on_line(&*first, &*second, &*direction, &*here, &*nearest);
    c.nearest = *nearest;
    const Way way = way_between(m.place, c.nearest);
    const auto from_height = [&](float higher) {
        const Vec from{s.place.x, float(x87(s.place.y) + higher), s.place.z, 0};
        return float(length_of(way_between(from, c.nearest)));
    };
    const auto flag = [&](uint32_t wanted, uint32_t bit) { return s.kinds & wanted && has_flag(properties, bit); };
    const float above = old::edge_above(), below = -old::edge_below();
    const float by_60 = flag(EdgeSearch::Flag60, 0x60) ? from_height(above) : too_far;
    const float by_61 = flag(EdgeSearch::Flag61, 0x61) ? from_height(below) : too_far;
    const float by_62 = flag(EdgeSearch::Flag62, 0x62) ? from_height(below) : too_far;
    const bool only_flags = c.kind == 0, is_64 = only_flags && flag(EdgeSearch::Flag64, 0x64);
    const float by_63 = only_flags && flag(EdgeSearch::Flag63, 0x63) && !is_64 ? from_height(above) : too_far;
    const float by_64 = is_64 ? from_height(below) : too_far;
    c.way = way.v;
    c.distance = only_flags ? too_far : float(length_of(way));
    const auto prefer = [&](float distance, uint16_t& mark) {
        if (!(distance < c.distance) || !(distance < s.distance)) return;
        c.distance = distance;
        c.kind = 0;
        mark = 1;
    };
    prefer(by_60, c.is_60);
    prefer(by_61, c.is_61);
    prefer(by_62, c.is_62);
    prefer(by_64, c.is_64);
    prefer(by_63, c.is_63);
}
// Where his way comes closest to the line.
bool measure_along_way(const EdgeSearch& s, const Movement& m, Candidate& c) {
    const Vec &place = m.place, &v = m.velocity;
    const Vec end{float(x87(v.x) + place.x), float(x87(v.y) + place.y), float(x87(v.z) + place.z), 0};
    Vec on_way;
    float unused[2];
    if (!closest_points(&c.first, &c.second, &place, &end, &c.nearest, &on_way, &unused[0], &unused[1])) return false;
    if (is_near(on_way, place, kNothing)) return false;
    const Vec ahead = way_ahead(m, false);
    Way towards = way_between(place, on_way);
    scale_or_ones(towards.v, length_of(towards));
    if (dot_zyx(ahead, towards.v) < s.least_ahead) return false;
    const Way way = way_between(place, c.nearest);
    c.way = way.v;
    c.distance = float(length_of(way));
    return true;
}
void look_at_line(EdgeSearch* s, const Movement& m, addr object, addr mesh, addr properties) {
    const float tolerance = old::edge_tolerance();
    Candidate c{};
    c.kind = zge::flag_property(properties, kBytes, 0xd);
    if (!is_wanted(s->kinds, properties, c.kind)) return;
    {
        Local<Ptr<const uint16_t>> corners;
        old::corners_of_line(mesh, zge::whole_property(properties, kNumbers, 4), &*corners);
        c.first = corner(object, mesh, (*corners).get()[0]);
        c.second = corner(object, mesh, (*corners).get()[1]);
    }
    if (is_near(c.second, c.first, kNothing)) {            // no line at all
        zge::set_flag_byte(properties, kFlags, 0x60, 0);
        return;
    }
    const auto is_end = [&](const Vec& v) { return is_near(v, c.first, tolerance) || is_near(v, c.second, tolerance); };
    if (is_end(m.rail.first) && is_end(m.rail.second)) return; // he holds it now
    {
        const Vec d = way_between(c.first, c.second).v;
        c.direction = d;
        scale_or_ones(c.direction, root(x87(d.x) * d.x + x87(d.z) * d.z + x87(d.y) * d.y));
    }
    if (s->along_way == 1) {
        if (!measure_along_way(*s, m, c)) return;
    } else measure(*s, m, properties, c);
    if (!(c.distance < s->distance)) return;
    const Vec ahead = way_ahead(m, true);
    const Way way{c.way, c.way.z};
    if (const float length = float(length_of(way)); absolute(length) < kNothing) copy_three(c.way, ahead);
    else {
        const x87 factor = 1 / x87(length);
        c.way.x = factor * c.way.x, c.way.y = factor * c.way.y, c.way.z = factor * c.way.z;
    }
    const Vec normal = normal_of(object, mesh, zge::whole_property(properties, kNumbers, 8));
    if ((c.kind == 3 || c.kind == 4) && dot_zyx(normal, old::middle_offset()) > old::steepest_edge()) return;
    if (dot_zyx(ahead, c.way) < s->least_towards && !is_near(c.first, s->last_place, tolerance) && !is_near(c.second, s->last_place, tolerance)) return;
    if (s->along_way != 1 && absolute(float(dot_zyx(ahead, c.direction))) < s->least_along) return;
    s->distance = c.distance;
    Rail& e = s->edge;
    e.number = zge::whole_property(properties, kNumbers, 4);
    e.is_60 = c.is_60, e.is_61 = c.is_61, e.is_62 = c.is_62, e.is_63 = c.is_63, e.is_64 = c.is_64;
    e.kind = uint16_t(c.kind);
    e.object = object;
    e.mesh = mesh;
    copy_three(e.first, c.first);
    copy_three(e.second, c.second);
    copy_three(e.direction, c.direction);
    copy_three(e.normal, normal);
    copy_three(e.place, c.nearest);
    s->found = Found::Edge;
}
void look_at_triangles(EdgeSearch* s, const Movement& m, addr object, addr mesh, addr held_object) {
    constexpr uint32_t kWall = 1;
    constexpr float kFaces = 0.75f;                        // cosine
    const addr all = unaligned_word(mesh, MeshParts::kTriangles);
    if (!all) return;
    float nearest_yet = s->distance * x87(s->distance);    // squared
    for (uint32_t i = 0; i < property_count(all); ++i) {
        const addr properties = zge::property(all, i);
        const uint32_t kind = zge::flag_property(properties, kBytes, 0x10), number = zge::whole_property(properties, kNumbers, 0xc);
        if (m.held_wall[0] == number && held_object == object) continue;
        if (!(s->kinds & EdgeSearch::Walls) || kind != kWall) continue;
        Local<Vec> place, nearest;
        struct Corners { Vec v[3]; };
        Local<Corners> corners;
        port::Temporary<float> squared;
        read_triangle(object, mesh, number, corners->v);
        *place = m.place;
        nearest_on_triangle(&*place, &corners->v[0], &corners->v[1], &corners->v[2], &*nearest, &*squared);
        if (!(*squared < nearest_yet)) continue;
        const Vec normal = normal_of(object, mesh, number);
        Way way = way_between(m.place, *nearest);
        scale_or_ones(way.v, length_of(way));
        if (!(absolute(float(dot_zyx(way.v, m.axes.forward))) > kFaces)) continue;
        nearest_yet = *squared;
        WallPart& w = s->wall;
        w.number = number;
        w.kind = kind;
        w.object = object;
        for (uint32_t k = 0; k < 3; ++k) copy_three(w.corners[k], corners->v[k]);
        copy_three(w.normal, normal);
        copy_three(w.place, *nearest);
        s->found = Found::Wall;
    }
}
// Tells what the physics finds around a phantom.
struct Around {
    Local<TouchedPlaces> places;
    explicit Around(addr phantom) {
        TouchedPlaces::construct(&*places);
        port::virtual_call<void>(guest::ptr(phantom), 14, &*places);
    }
    ~Around() { TouchedPlaces::destruct(&*places); }
    std::span<const TouchedPlaces::Item> items() const { return {places->items.get(), uint32_t(std::max(places->count, 0))}; }
};
// The original copies its local variables whole: these words are never set.
void mark_unset(Rail* r) {
    port::garbage(r->padding_18, sizeof r->padding_18);
    for (Vec* v : {&r->first, &r->second, &r->direction, &r->normal, &r->place}) port::garbage(&v->w, 4);
}
void mark_unset(WallPart* w) {
    port::garbage(&w->padding_0c, 4);
    for (Vec* v : {&w->corners[0], &w->corners[1], &w->corners[2], &w->normal, &w->place}) port::garbage(&v->w, 4);
}
}

// David Eberly, "Distance between point and triangle in 3D": the parameters s and t of the point along the sides from the first corner, found
// by the region of the parameter plane in which the nearest point of the plane lies. A triangle without an area keeps the parameters unscaled,
// and the distance is then not written.
void nearest_on_triangle(const Vec* place, const Vec* first, const Vec* second, const Vec* third, Vec* found, float* squared) {
    static const float kOne = 1, kTwo = 2, kNoArea = 1e-5f;
    const float ax = second->x - first->x, ay = second->y - first->y, az = second->z - first->z;
    const float bx = third->x - first->x, by = third->y - first->y, bz = third->z - first->z;
    const float dx = first->x - place->x, dy = first->y - place->y, dz = first->z - place->z;
    const float aa = (az * az + ax * ax) + ay * ay;
    const float ab = (bz * az + by * ay) + bx * ax;
    const float bb = (bz * bz + by * by) + bx * bx;
    const float da = (dz * az + dy * ay) + dx * ax;
    const float db = (dz * bz + dy * by) + dx * bx;
    const float dd = (dz * dz + dy * dy) + dx * dx;
    const float area = absolute(float(bb * aa - ab * ab));
    float s = db * ab - da * bb, t = da * ab - db * aa;

    const auto write = [squared](float value) { if (squared) *squared = value; };
    const auto at_first = [&] { s = 0, t = 0, write(dd); };
    const auto at_second = [&] { s = 1, t = 0, write(da * kTwo + dd + aa); };
    const auto at_third = [&] { s = 0, t = 1, write(db * kTwo + dd + bb); };
    const auto on_first_side = [&] { s = 0 - da / aa, t = 0, write(s * da + dd); };  // from the first corner to the second
    const auto on_second_side = [&] { s = 0, t = 0 - db / bb, write(t * db + dd); }; // from the first corner to the third
    const auto at = [&](float to_second, float to_third) {                            // inside, or on the side across from the first corner
        s = to_second, t = to_third;
        write(((t * bb + s * ab) + db * kTwo) * t + ((t * ab + s * aa) + da * kTwo) * s + dd);
    };

    if (area > kNoArea) {
        if (area >= s + t) {
            if (0 > s) {
                if (0 > t && 0 > da) {
                    if (0 - da >= aa) at_second();
                    else on_first_side();
                } else if (db >= 0) at_first();
                else if (0 - db >= bb) at_third();
                else on_second_side();
            } else if (0 > t) {
                if (da >= 0) at_first();
                else if (0 - da >= aa) at_second();
                else on_first_side();
            } else {
                const float scale = kOne / area;
                at(scale * s, scale * t);
            }
        } else if (0 > s) {
            const float low = da + ab, high = db + bb;
            if (high > low) {
                const float over = high - low, under = aa - ab * kTwo + bb;
                if (over >= under) at_second();
                else at(over / under, kOne - over / under);
            } else if (0 >= high) at_third();
            else if (db >= 0) at_first();
            else on_second_side();
        } else if (0 > t) {
            const float low = db + ab, high = da + aa;
            if (high > low) {
                const float over = high - low, under = aa - ab * kTwo + bb;
                if (!(over < under)) at_third();
                else at(kOne - over / under, over / under);
            } else if (0 >= high) at_second();
            else if (da >= 0) at_first();
            else on_first_side();
        } else {
            const float over = ((db + bb) - ab) - da;
            if (0 >= over) at_third();
            else {
                const float under = aa - ab * kTwo + bb;
                if (!(over < under)) at_second();
                else at(over / under, kOne - over / under);
            }
        }
    }
    if (!found) return;
    const float x = bx * t + ax * s, y = by * t + ay * s, z = bz * t + az * s;
    found->x = x, found->y = y, found->z = z;
    found->x = x + first->x, found->y = y + first->y, found->z = z + first->z;
}
int look_at_object(EdgeSearch* s, addr object) {
    constexpr int kLines = 1;
    const Movement& m = *s->hero->movement;
    const addr mesh = mesh_of(object);
    if (!mesh || !xmn::zge::has_part(guest::ptr<const zge::Mesh>(mesh), kLines)) return 0;
    const addr held_object = m.held_wall[2];
    if (const addr all = unaligned_word(mesh, MeshParts::kLines)) {
        const uint32_t count = property_count(all);
        const CornerLock lock(mesh);
        for (uint32_t i = 0; i < count; ++i) look_at_line(s, m, object, mesh, zge::property(all, i));
        lock.release();
    }
    look_at_triangles(s, m, object, mesh, held_object);
    return 0;
}
int find_edge(MovingHero* h, Rail* edge, WallPart* wall, addr phantom, float least_along, float least_ahead, float least_towards, uint32_t kinds, uint32_t along_way) {
    const Movement& m = *h->movement;
    Local<EdgeSearch> s;
    s->hero = to_ptr(h);
    s->distance = old::reach_of_edges();
    s->least_along = least_along;
    s->least_ahead = least_ahead;
    s->least_towards = least_towards;
    s->kinds = kinds;
    s->along_way = along_way;
    if (!is_near(m.rail.first, m.rail.second, kNothing)) old::nearest_on_line(&m.rail.first, &m.rail.second, nullptr, &m.place, &s->last_place);
    edge->mesh = 0;
    copy_three(s->place, old::transform_of_phantom(phantom).position);
    {
        const Around around(phantom);
        for (const auto& item : around.items())
            if (const addr object = old::material_owner(item.place)) look_at_object(&*s, object);
    }
    if (s->found == Found::Edge) {
        *edge = s->edge;
        mark_unset(edge);
    } else if (s->found == Found::Wall) {
        *wall = s->wall;
        mark_unset(wall);
    }
    return int(s->found);
}

// ---- the next wall for Nightcrawler. No mission has walls with these names: what stands behind that question has never run beside the original.
int find_next_wall(MovingHero* h, WallPart* to, addr phantom, float most_ahead, float most_slope, uint32_t not_the_same) {
    constexpr float kLeastArea = 0.200000003f, kMore = 0.0500000007f;
    constexpr uint32_t kNoPart = 0xffffffff;
    const Movement& m = *h->movement;
    if (!to) return 0;
    float reach = 5;
    WallPart best{};
    bool found = false;
    const Around around(phantom);
    for (const auto& item : around.items()) {
        if (item.unknown_0c == kNoPart) continue;
        const uint32_t part = uint32_t(zge::part_of_key(0, int32_t(item.unknown_0c)));
        const addr object = old::material_owner(item.place), mesh = mesh_of(object);
        if (!mesh) continue;
        const addr asset = at_offset<addr>(object, 0x180);
        const uint32_t name = asset ? zge::kind_of_properties(asset) : 0;
        if (name != old::wall_names()[0] && name != old::wall_names()[1]) continue;
        if (not_the_same && m.held_wall[0] == part && m.held_wall[2] == object) continue;
        const CornerLock lock(mesh);
        const Vec normal = normal_of(object, mesh, part), &axis = old::level_axis();
        const float slope = float(x87(normal.y) * axis.y + x87(normal.z) * axis.z + x87(normal.x) * axis.x);
        if (!(absolute(slope) < most_slope)) continue;     // the corners stay locked: so it was
        struct Corners { Vec v[3]; };
        Local<Corners> corners;
        read_triangle(object, mesh, part, corners->v);
        const float area = float(area_of_triangle(corners->v));
        lock.release();
        if (area < kLeastArea) continue;
        Local<Vec> place, nearest;
        port::Temporary<float> squared;
        *place = m.place;
        nearest_on_triangle(&*place, &corners->v[0], &corners->v[1], &corners->v[2], &*nearest, &*squared);
        if (!(reach * x87(reach) > *squared)) continue;
        Vec flat{normal.x, 0, normal.z, 0};
        scale_or_ones(flat, root(x87(normal.x) * normal.x + x87(normal.z) * normal.z));
        Way ahead{{m.velocity.x, 0, m.velocity.z, 0}, m.velocity.z};
        const auto shorten = [](Way& w, float length) {
            if (absolute(length) < kNothing) return;
            const x87 factor = 1 / x87(length);
            w.v.x = factor * w.v.x, w.v.y = factor * w.v.y, w.z = factor * w.v.z;
        };
        shorten(ahead, float(root(x87(ahead.v.x) * ahead.v.x + x87(ahead.v.z) * ahead.v.z)));
        const x87 along = x87(flat.x) * ahead.v.x + flat.z * ahead.z + x87(flat.y) * ahead.v.y;
        if (!(x87(most_ahead) + kMore > along)) continue;
        Way towards = way_between(m.place, *nearest);
        towards.z = towards.v.z;
        shorten(towards, float(root(x87(towards.v.x) * towards.v.x + x87(towards.v.z) * towards.v.z + x87(towards.v.y) * towards.v.y)));
        if (!(normal.z * towards.z + x87(towards.v.x) * normal.x + x87(towards.v.y) * normal.y < kMore)) continue;
        reach = root(absolute(*squared));
        best = {part, 0, object, 0, {corners->v[0], corners->v[1], corners->v[2]}, normal, *nearest};
        found = true;
    }
    if (found) {
        *to = best;
        port::garbage(&to->kind, 4);
        mark_unset(to);
    }
    return found;
}
x87 area_of_triangle(const Vec* c) {
    const x87 ux = x87(c[1].x) - c[0].x, uy = x87(c[1].y) - c[0].y, uz = x87(c[1].z) - c[0].z;
    const Vec v = way_between(c[0], c[2]).v;
    const float x = float(v.z * uy - v.y * uz), y = float(v.x * uz - v.z * ux), z = float(v.y * ux - v.x * uy);
    return root(x87(z) * z + x87(y) * y + x87(x) * x) * 0.5f;
}
bool closest_points(const Vec* a, const Vec* b, const Vec* c, const Vec* d, Vec* on_ab, Vec* on_cd, float* s, float* t) {
    const auto is_nothing = [](const Vec& v) { return near_zero(v.x) && near_zero(v.y) && near_zero(v.z); };
    const Vec w = way_between(*c, *a).v, v = way_between(*c, *d).v, u = way_between(*a, *b).v;
    if (is_nothing(v) || is_nothing(u)) return false;
    const float wv = float(dot_zyx(w, v)), uv = float(dot_zyx(u, v)), wu = float(dot_zyx(w, u)), vv = float(dot_zyx(v, v));
    const float divisor = float(dot_zyx(u, u) * vv - x87(uv) * uv);
    if (near_zero(divisor)) return false;
    const x87 part = (x87(uv) * wv - x87(vv) * wu) / divisor;
    *s = part;
    *t = (part * uv + wv) / vv;
    const auto between = [](Vec* to, const Vec& from, const Vec& way, float p) {
        to->x = x87(way.x) * p + from.x, to->y = x87(way.y) * p + from.y, to->z = x87(way.z) * p + from.z;
    };
    // Beyond an end the original takes the other one.
    if (*s > 1) copy_three(*on_ab, *a);
    else if (*s < 0) copy_three(*on_ab, *b);
    else between(on_ab, *a, u, *s);
    if (*t > 1) copy_three(*on_cd, *c);
    else if (*t < 0) copy_three(*on_cd, *d);
    else between(on_cd, *c, v, *t);
    return true;
}
uint32_t corners_of_triangle(addr mesh, uint32_t triangle, Ptr<const uint16_t>* corners) {
    const addr entry = guest::ref<addr>(mesh + 0xe) + triangle * 8 + 0x20;
    *corners = {entry + 2};
    return guest::ref<uint8_t>(entry + 1) & 0xf;
}
} // namespace xmn::world
