// Our shapes beside Havok's (XMN_BODIES_COMPARE=FILE). For each shape that Havok makes, ours is made from the same input and compared field by
// field. Each box that Havok computes is computed by us from the same object; each ray that Havok casts at a shape, and 48 rays of our own at each new
// shape, are cast through Jolt. What Havok answers is never changed; ours live in the general heap, not in the game's physics memory.
#include "bodies/shape_compare.h"
#include "bodies/shape.h"
#include "port/port.h"
#include "runtime/guest.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_set>
#include <vector>

namespace xmn::bodies::compare {
using guest::ref;
namespace {
struct Count {
    uint64_t made = 0, field_differences = 0, fields = 0, parts = 0, part_differences = 0, boxes = 0, box_differences = 0, point_asks = 0, point_differences = 0,
             keys = 0, key_differences = 0, children = 0, child_differences = 0, queries = 0, query_missing = 0, query_extra = 0,
             query_keys = 0, rays = 0, ray_hits = 0, ray_one_side = 0, probes = 0, probe_hits = 0, probe_one_side = 0, objects = 0;
    uint64_t ray_ends = 0, ray_original_only = 0, far_rays = 0, far_beyond_edge = 0;
    double ray_distance = 0, probe_distance = 0, query_gap = 0;
    std::string first_field, first_box, first_ray, first_probe, first_other, first_one_side, second_one_side, first_far;
};
Count g_counts[kKinds + 1];
std::mutex g_lock;
thread_local int t_inside = 0;                             // our own calls of Havok's functions are not counted
struct Inside {
    Inside() { ++t_inside; }
    ~Inside() { --t_inside; }
};
std::unordered_set<uint64_t> g_seen;                       // shapes that have had their rays

Count& count_of(Kind k) { return g_counts[uint32_t(k)]; }
Count& count_of(const Shape* s) { return count_of(kind_of(s)); }
Shape* shape(addr a) { return guest::ptr<Shape>(a); }
const TreeShape& as_tree(const Shape* s) { return *static_cast<const TreeShape*>(s); }
void note(std::string& first, const std::string& text) {
    if (first.empty()) first = text;
}
std::string hex(const void* data, size_t bytes) {
    std::ostringstream o;
    for (size_t i = 0; i < bytes; i += 4) {
        uint32_t word;
        std::memcpy(&word, static_cast<const char*>(data) + i, 4);
        o << std::hex << word << ' ';
    }
    return o.str();
}

uint32_t size_of(Kind k) {
    constexpr uint32_t kSizes[kKinds] = {0x10, 0x20, 0x30, 0x60, 0x50, 0x30, 0x60, 0x60, 0x1c, 0x40, 0x14, 0x40, 0x14};
    return kSizes[uint32_t(k)];
}

// ---- constructors ----------------------------------------------------------------------------------------------------------------------
// The words of an object that point to arrays of its own: their contents are compared, not the words.
void arrays_of(Kind k, std::vector<std::pair<uint32_t, uint32_t>>& at) { // word offset, bytes of an item
    if (k == Kind::Points) at = {{0x30, sizeof(PointBlock)}, {0x40, sizeof(Vector)}};
    if (k == Kind::List) at = {{0x10, sizeof(ListItem)}};
    if (k == Kind::Mesh) at = {{0x24, sizeof(MeshPart)}};
}
void compare_fields(Kind kind, const Shape* theirs, const Shape* ours) {
    Count& n = count_of(kind);
    const uint32_t size = size_of(kind);
    std::vector<std::pair<uint32_t, uint32_t>> arrays;
    arrays_of(kind, arrays);
    const uint8_t* const a = reinterpret_cast<const uint8_t*>(theirs);
    const uint8_t* const b = reinterpret_cast<const uint8_t*>(ours);
    for (uint32_t i = 4; i < size; i += 4) {
        bool pointer = false;
        for (const auto& [at, item] : arrays) pointer |= at == i;
        if (pointer) continue;
        ++n.fields;
        if (std::memcmp(a + i, b + i, 4) != 0) {
            ++n.field_differences;
            note(n.first_field, "offset " + std::to_string(i) + " original " + hex(a, size) + "ours " + hex(b, size));
        }
    }
    for (const auto& [at, item] : arrays) {
        uint32_t pointer_a, pointer_b, count;
        std::memcpy(&pointer_a, a + at, 4), std::memcpy(&pointer_b, b + at, 4), std::memcpy(&count, a + at + 4, 4);
        if (std::memcmp(a + at + 4, b + at + 4, 4) != 0) continue; // counted above
        const uint32_t bytes = count * item;
        n.fields += bytes / 4;
        if (bytes && std::memcmp(guest::ptr(pointer_a), guest::ptr(pointer_b), bytes) != 0) {
            ++n.field_differences;
            note(n.first_field, "array at " + std::to_string(at) + " original " + hex(guest::ptr(pointer_a), std::min(bytes, 96u)) + "ours " +
                                    hex(guest::ptr(pointer_b), std::min(bytes, 96u)));
        }
    }
}
template <class Make> void constructed(guest::Call& c, Kind kind, Make make) {
    const addr memory = c.r.ecx;
    const uint32_t size = size_of(kind);
    std::vector<uint8_t> before(size);
    std::memcpy(before.data(), guest::ptr(memory), size);
    std::vector<uint32_t> args(c.args, c.args + 5);
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    Count& n = count_of(kind);
    ++n.made;
    Shape* const theirs = shape(memory);
    if (kind_of(theirs) != kind) {
        ++n.field_differences;
        note(n.first_field, "the original's table is " + std::to_string(theirs->table));
        return;
    }
    const addr twin = guest::alloc(std::max(size, 0x60u));
    std::memcpy(guest::ptr(twin), before.data(), size);
    Shape* const ours = make(twin, args.data());
    ref<uint16_t>(twin + 4) = theirs->bytes;               // the allocator's, as theirs
    compare_fields(kind, theirs, ours);
    destroy(ours, false);
    guest::free(twin);
}
Vector* vector(uint32_t a) { return guest::ptr<Vector>(a); }

// ---- bounds ------------------------------------------------------------------------------------------------------------------------------
void compare_box(const Shape* s, const Matrix* place, float tolerance, const Box& theirs) {
    Count& n = count_of(s);
    ++n.boxes;
    Box ours;
    bounds(s, place, tolerance, &ours);
    if (std::memcmp(&ours, &theirs, sizeof ours) != 0) {
        ++n.box_differences;
        note(n.first_box, "tolerance " + std::to_string(tolerance) + " place " + hex(place, sizeof *place) + "shape " + hex(s, size_of(kind_of(s))) + "original " +
                              hex(&theirs, sizeof theirs) + "ours " + hex(&ours, sizeof ours));
    }
}

// ---- rays --------------------------------------------------------------------------------------------------------------------------------
struct RayInput { Vector from, to; uint32_t filter; addr shape_filter; uint32_t unused[2]; };
struct RayOutput { Vector normal; uint32_t key; float fraction; uint32_t unused[2]; };
double length_of(const RayInput& r) { return std::hypot(double(r.to.x) - r.from.x, double(r.to.y) - r.from.y, double(r.to.z) - r.from.z); }
// The original takes a triangle's plane and then allows the place to lie up to a ten thousandth of the triangle outside of its edges
// (0x6d9f60). Whether `fraction` of the way is such a place of the triangle: how far outside, in that measure.
bool beyond_edge(const Shape* s, uint32_t key, const RayInput& r, float fraction) {
    TriangleShape room;
    const TriangleShape* t = &room;
    if (kind_of(s) == Kind::Tree) s = as_tree(s).inner.get();
    if (kind_of(s) == Kind::Triangle) t = static_cast<const TriangleShape*>(s);
    else if (kind_of(s) == Kind::Mesh && key != kNoKey) child(s, key, &room);
    else return false;
    double p[3], v[3][3];
    for (int k = 0; k < 3; ++k) {
        p[k] = (&r.from.x)[k] + double(fraction) * ((&r.to.x)[k] - (&r.from.x)[k]);
        for (int i = 0; i < 3; ++i) v[i][k] = (&t->corners[i].x)[k];
    }
    const auto cross = [](const double (&a)[3], const double (&b)[3], double (&to)[3]) {
        to[0] = a[1] * b[2] - a[2] * b[1], to[1] = a[2] * b[0] - a[0] * b[2], to[2] = a[0] * b[1] - a[1] * b[0];
    };
    double a[3], b[3], n[3], least = 1;
    for (int k = 0; k < 3; ++k) a[k] = v[1][k] - v[0][k], b[k] = v[2][k] - v[0][k];
    cross(a, b, n);
    const double square = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
    for (int i = 0; i < 3; ++i) {
        double m[3];
        for (int k = 0; k < 3; ++k) a[k] = v[(i + 1) % 3][k] - p[k], b[k] = v[(i + 2) % 3][k] - p[k];
        cross(a, b, m);
        least = std::min(least, (n[0] * m[0] + n[1] * m[1] + n[2] * m[2]) / square);
    }
    return least < 1e-6 && least > -1.5e-4;                // on an edge or just outside
}
// theirs: the original answered with a hit at `fraction`; before: what the answer was allowed to be below.
void compare_hit(const Shape* s, const RayInput& ray, float before, bool theirs, float fraction, uint32_t key, bool probe) {
    Count& n = count_of(s);
    RayInput r = ray;
    // A mirrored mesh or tree gets the ray turned round and turns its children: together as if nothing was turned. Ours turns the children only.
    const Kind kind = kind_of(s);
    if (mirrored(s) && (kind == Kind::Mesh || kind == Kind::List || kind == Kind::Tree)) r.from.x = -r.from.x, r.to.x = -r.to.x;
    const auto hit = cast_ray(s, r.from, r.to);
    const bool ours = hit && hit->fraction < before;
    (probe ? n.probes : n.rays) += 1;
    (probe ? n.probe_hits : n.ray_hits) += theirs;
    std::ostringstream what;
    what << "from " << r.from.x << ' ' << r.from.y << ' ' << r.from.z << " to " << r.to.x << ' ' << r.to.y << ' ' << r.to.z << " original " << theirs << ' ' << fraction
         << " ours " << ours << ' ' << (hit ? hit->fraction : -1) << " shape " << hex(s, size_of(kind));
    if (theirs != ours) {
        ++(probe ? n.probe_one_side : n.ray_one_side);
        // A way that ends on the surface itself: the last bit of the fraction decides.
        if ((theirs && fraction > 0.999f) || (hit && hit->fraction > 0.999f)) ++n.ray_ends;
        else if (theirs && beyond_edge(s, key, r, fraction)) ++n.far_rays, ++n.far_beyond_edge;
        else {
            ++n.far_rays;
            n.ray_original_only += theirs;
            note(theirs ? n.first_one_side : n.second_one_side, what.str());
        }
        return;
    }
    if (!theirs) return;
    const double distance = std::fabs(double(fraction) - hit->fraction) * length_of(r);
    if (distance > 0.01) {
        ++n.far_rays;
        if (hit->fraction > fraction && beyond_edge(s, key, r, fraction)) ++n.far_beyond_edge;
        else note(n.first_far, what.str());
    }
    double& largest = probe ? n.probe_distance : n.ray_distance;
    if (distance > largest) {
        largest = distance;
        (probe ? n.first_probe : n.first_ray) = what.str();
    }
}
bool cast_original(Shape* s, const RayInput& ray, float* fraction, uint32_t* key) {
    const port::Temporary<RayInput> input;
    const port::Temporary<RayOutput> output;
    const port::Temporary<uint32_t> flag;
    *input = ray;
    *output = {{}, ~0u, 1.0f, {}};
    *flag = 0;
    port::virtual_call<void>(s, 5, &*flag, &*input, &*output);
    *fraction = output->fraction;
    *key = output->key;
    return *flag & 0xff;
}
// A number in 0 to 1, the same in every run.
float next(uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 8) / float(1u << 24);
}
void probe(Shape* s) {
    const Matrix at{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}};
    Box box;
    bounds(s, &at, 0, &box);
    const float* const low = &box.low.x;
    const float* const high = &box.high.x;
    float middle[3], half[3], size = 0;
    for (int k = 0; k < 3; ++k) {
        middle[k] = 0.5f * (low[k] + high[k]);
        half[k] = 0.5f * (high[k] - low[k]);
        size += half[k] * half[k];
    }
    size = std::sqrt(size) + 0.25f;
    if (!std::isfinite(size) || size > 1e6f) return;
    uint32_t seed = 12345;
    Count& n = count_of(s);
    ++n.objects;
    for (int i = 0; i < 48; ++i) {
        float through[3], way[3], length = 0;
        for (int k = 0; k < 3; ++k) through[k] = middle[k] + half[k] * (1.8f * next(seed) - 0.9f);
        for (int k = 0; k < 3; ++k) way[k] = 2 * next(seed) - 1, length += way[k] * way[k];
        length = std::sqrt(length);
        if (length < 1e-3f) continue;
        RayInput r{};
        const bool inside = i % 12 == 0;                   // some begin inside
        for (int k = 0; k < 3; ++k) {
            (&r.from.x)[k] = inside ? through[k] : through[k] - way[k] / length * 2 * size;
            (&r.to.x)[k] = through[k] + way[k] / length * 2 * size;
        }
        float fraction = 1;
        uint32_t key = kNoKey;
        const bool hit = cast_original(s, r, &fraction, &key);
        compare_hit(s, r, 1.0f, hit, fraction, key, true);
    }
}
// ---- what a shape holds -------------------------------------------------------------------------------------------------------------------
void check_children(Shape* s) {
    Count& n = count_of(s);
    const int32_t theirs = port::virtual_call<int32_t>(s, 7);
    ++n.keys;
    if (child_count(s) != theirs) ++n.key_differences, note(n.first_other, "count " + std::to_string(theirs) + " ours " + std::to_string(child_count(s)));
    uint32_t key = port::virtual_call<uint32_t>(s, 8), mine = first_key(s);
    const port::Temporary<std::array<uint8_t, 0x200>> room;
    TriangleShape ours;
    for (;;) {
        ++n.keys;
        if (key != mine) {
            ++n.key_differences;
            note(n.first_other, "key " + std::to_string(key) + " ours " + std::to_string(mine));
            return;
        }
        if (key == kNoKey) return;
        const Shape* const their_child = guest::ptr<Shape>(port::virtual_call<addr>(s, 10, key, &*room));
        const Shape* const our_child = child(s, key, &ours);
        ++n.children;
        bool same = their_child == our_child;
        if (kind_of(s) == Kind::Mesh) {                    // a triangle made for the question: all but the table and what the room held
            const auto& a = *static_cast<const TriangleShape*>(their_child);
            same = a.users == ours.users && a.data == ours.data && std::memcmp(&a.radius, &ours.radius, sizeof a.radius + sizeof a.corners) == 0;
        }
        if (!same) {
            ++n.child_differences;
            note(n.first_other, "child of key " + std::to_string(key) + " original " + hex(their_child, 0x40) + "ours " + hex(our_child, 0x40));
        }
        key = port::virtual_call<uint32_t>(s, 9, key);
        mine = next_key(s, mine);
    }
}
void first_sight(Shape* s) {
    const uint64_t id = (uint64_t(guest::to_guest(s)) << 32) | (uint64_t(s->table) ^ (s->data << 1));
    if (!g_seen.insert(id).second) return;
    const Kind kind = kind_of(s);
    if (mirrored(s)) return;                               // the game's own objects, made for a moment
    if (kind == Kind::Mesh || kind == Kind::List) check_children(s);
    if (kind != Kind::Trigger && kind != Kind::Triangle) probe(s);
}
} // namespace

// ---- the functions that are watched ------------------------------------------------------------------------------------------------------
void sphere(guest::Call& c) { constructed(c, Kind::Sphere, [](addr m, const uint32_t* a) { return make_sphere(m, std::bit_cast<float>(a[0])); }); }
void box(guest::Call& c) { constructed(c, Kind::Box, [](addr m, const uint32_t* a) { return make_box(m, vector(a[0]), std::bit_cast<float>(a[1])); }); }
void capsule(guest::Call& c) {
    constructed(c, Kind::Capsule, [](addr m, const uint32_t* a) { return make_capsule(m, vector(a[0]), vector(a[1]), std::bit_cast<float>(a[2])); });
}
void cylinder(guest::Call& c) {
    constructed(c, Kind::Cylinder, [](addr m, const uint32_t* a) { return make_cylinder(m, vector(a[0]), vector(a[1]), std::bit_cast<float>(a[2]), std::bit_cast<float>(a[3])); });
}
void points(guest::Call& c) {
    constructed(c, Kind::Points, [](addr m, const uint32_t* a) {
        return make_points(m, a[0], int32_t(a[1]), int32_t(a[2]), guest::ptr<zge::PhysicsArray<Vector>>(a[3]), std::bit_cast<float>(a[4]));
    });
}
void shifted(guest::Call& c) { constructed(c, Kind::Shifted, [](addr m, const uint32_t* a) { return make_shifted(m, shape(a[0]), vector(a[1])); }); }
void placed(guest::Call& c) { constructed(c, Kind::Placed, [](addr m, const uint32_t* a) { return make_placed(m, shape(a[0]), guest::ptr<Matrix>(a[1])); }); }
void transform(guest::Call& c) { constructed(c, Kind::Transform, [](addr m, const uint32_t* a) { return make_transform(m, shape(a[0]), guest::ptr<Matrix>(a[1])); }); }
void list(guest::Call& c) {
    constructed(c, Kind::List, [](addr m, const uint32_t* a) { return make_list(m, guest::ptr<guest::Ptr<Shape>>(a[0]), int32_t(a[1])); });
}
void mesh(guest::Call& c) { constructed(c, Kind::Mesh, [](addr m, const uint32_t* a) { return make_mesh(m, std::bit_cast<float>(a[0]), a[1]); }); }
void tree(guest::Call& c) { constructed(c, Kind::Tree, [](addr m, const uint32_t* a) { return make_tree(m, shape(a[0]), a[1]); }); }
void add_part_to(guest::Call& c) {                         // on a copy of the mesh with an array of its own
    const addr memory = c.r.ecx, part = c.args[0];
    MeshShape before = *guest::ptr<MeshShape>(memory);
    std::vector<MeshPart> parts(before.parts.begin(), before.parts.end());
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    Count& n = count_of(Kind::Mesh);
    ++n.parts;
    const addr twin = guest::alloc(sizeof(MeshShape)), room = guest::alloc(uint32_t(std::max<size_t>(parts.size(), 1) * sizeof(MeshPart)));
    auto& ours = *guest::ptr<MeshShape>(twin);
    ours = before;
    if (!parts.empty()) std::memcpy(guest::ptr(room), parts.data(), parts.size() * sizeof(MeshPart));
    ours.parts = {{room}, int32_t(parts.size()), uint32_t(parts.size()) | zge::PhysicsArray<MeshPart>::kForeign};
    add_part(&ours, guest::ptr<MeshPart>(part));
    const auto& theirs = *guest::ptr<MeshShape>(memory);
    if (theirs.parts.count != ours.parts.count || std::memcmp(theirs.parts.items.get(), ours.parts.items.get(), size_t(ours.parts.count) * sizeof(MeshPart)) != 0) {
        ++n.part_differences;
        note(n.first_field, "part original " + hex(&theirs.parts[theirs.parts.count - 1], sizeof(MeshPart)) + "ours " + hex(&ours.parts[ours.parts.count - 1], sizeof(MeshPart)));
    }
    guest::free(ours.parts.items.value), guest::free(twin);
}
void bounds_of(guest::Call& c) {
    const addr s = c.r.ecx, place = c.args[0], to = c.args[2];
    const float tolerance = std::bit_cast<float>(c.args[1]);
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    if (kind_of(shape(s)) == Kind::Unknown) return;
    compare_box(shape(s), guest::ptr<Matrix>(place), tolerance, *guest::ptr<Box>(to));
    first_sight(shape(s));
}
void ray_of(guest::Call& c) {
    const addr s = c.r.ecx, flag = c.args[0], input = c.args[1], output = c.args[2];
    const float before = ref<float>(output + 0x14);
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    if (kind_of(shape(s)) == Kind::Unknown) return;
    const bool hit = ref<uint8_t>(flag);
    compare_hit(shape(s), *guest::ptr<RayInput>(input), before, hit, ref<float>(output + 0x14), ref<uint32_t>(output + 0x10), false);
}
void points_asked(guest::Call& c) {
    const addr s = c.r.ecx, to = c.args[0];
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    Count& n = count_of(shape(s));
    ++n.point_asks;
    const addr mine = guest::alloc(sizeof(zge::PhysicsArray<Vector>));
    auto& ours = *guest::ptr<zge::PhysicsArray<Vector>>(mine);
    ours = {{}, 0, zge::PhysicsArray<Vector>::kForeign};
    points_of(shape(s), &ours);
    const auto& theirs = *guest::ptr<zge::PhysicsArray<Vector>>(to);
    if (theirs.count != ours.count || std::memcmp(theirs.items.get(), ours.items.get(), size_t(ours.count) * sizeof(Vector)) != 0) ++n.point_differences;
    if (!(ours.room & ours.kForeign)) guest::free(ours.items.value);
    guest::free(mine);
}
void query(guest::Call& c) {
    const addr s = c.r.ecx, box_at = c.args[0], keys = c.args[1];
    const int32_t had = guest::ptr<zge::PhysicsArray<uint32_t>>(keys)->count;
    port::run_original(c);
    if (t_inside) return;
    const std::lock_guard guard(g_lock);
    const Inside inside;
    Count& n = count_of(Kind::Tree);
    ++n.queries;
    const addr mine = guest::alloc(sizeof(zge::PhysicsArray<uint32_t>));
    auto& ours = *guest::ptr<zge::PhysicsArray<uint32_t>>(mine);
    ours = {{}, 0, zge::PhysicsArray<uint32_t>::kForeign};
    keys_in(shape(s), guest::ptr<Box>(box_at), &ours);
    const auto& theirs = *guest::ptr<zge::PhysicsArray<uint32_t>>(keys);
    const std::set<uint32_t> a(theirs.begin() + had, theirs.end()), b(ours.begin(), ours.end());
    n.query_keys += a.size();
    for (const uint32_t k : a) {
        if (b.contains(k)) continue;
        ++n.query_missing;
        // How far the box of a triangle that the original names and ours does not lies from the box that was asked.
        const Shape* const mesh = as_tree(shape(s)).inner.get();
        if (kind_of(mesh) != Kind::Mesh) continue;
        TriangleShape triangle;
        child(mesh, k, &triangle);
        const Box& asked = *guest::ptr<Box>(box_at);
        double gap = 0;
        for (int i = 0; i < 3; ++i) {
            const float x = (&triangle.corners[0].x)[i], y = (&triangle.corners[1].x)[i], z = (&triangle.corners[2].x)[i];
            gap = std::max(gap, double(std::min({x, y, z}) - triangle.radius - (&asked.high.x)[i]));
            gap = std::max(gap, double((&asked.low.x)[i] - std::max({x, y, z}) - triangle.radius));
        }
        n.query_gap = std::max(n.query_gap, gap);
    }
    for (const uint32_t k : b) {
        if (a.contains(k)) continue;
        ++n.query_extra;
        if (n.first_other.empty()) {
            const Shape* const inner = as_tree(shape(s)).inner.get();
            TriangleShape room;
            const Shape* const one = child(inner, k, &room);
            note(n.first_other, "extra key " + std::to_string(k) + " of " + std::to_string(a.size()) + " in a " + name_of(kind_of(inner)) + ", box " +
                                    hex(guest::ptr(box_at), sizeof(Box)) + "child a " + name_of(kind_of(one)));
        }
    }
    if (!(ours.room & ours.kForeign)) guest::free(ours.items.value);
    guest::free(mine);
}
void start() {
    // Ours lie apart from the game's physics memory, so that its blocks stay where they would be.
    use_heap({[](uint32_t bytes, uint32_t) { return guest::alloc(bytes, false); }, [](addr block, uint32_t, uint32_t) { guest::free(block); }});
}
void write(const char* path) {
    std::ostringstream o;
    o << "Our shapes beside Havok's. distance: metres between the two hits of a ray\n";
    for (uint32_t i = 0; i < kKinds; ++i) {
        const Count& n = g_counts[i];
        if (!n.made && !n.boxes && !n.rays && !n.queries && !n.point_asks) continue;
        o << name_of(Kind(i)) << ": made " << n.made << ", fields " << n.fields << " differing " << n.field_differences << ", parts " << n.parts << " differing "
          << n.part_differences << ", boxes " << n.boxes << " differing " << n.box_differences << ", points asked " << n.point_asks << " differing "
          << n.point_differences << ", keys " << n.keys << " differing " << n.key_differences
          << ", children " << n.children << " differing " << n.child_differences << ", queries " << n.queries << " keys " << n.query_keys << " missing "
          << n.query_missing << " (at most " << n.query_gap << " outside) extra " << n.query_extra << ", rays asked " << n.rays << " hits " << n.ray_hits << " one side only " << n.ray_one_side
          << " distance " << n.ray_distance << ", shapes probed " << n.objects << " rays " << n.probes << " hits " << n.probe_hits << " one side only "
          << n.probe_one_side << " distance " << n.probe_distance << "; one side only at the end of the way " << n.ray_ends << ", elsewhere only the original "
          << n.ray_original_only << ", rays apart by more than a centimetre or one sided " << n.far_rays << " of which at an edge the original allows " << n.far_beyond_edge << "\n";
        for (const auto& [what, text] : {std::pair{"field", &n.first_field}, {"box", &n.first_box}, {"farthest ray", &n.first_ray}, {"farthest probe", &n.first_probe},
                                         {"only the original", &n.first_one_side}, {"only ours", &n.second_one_side}, {"apart", &n.first_far}, {"other", &n.first_other}})
            if (!text->empty()) o << "  " << what << ": " << *text << "\n";
    }
    std::ofstream(path, std::ios::app) << o.str();
}
} // namespace xmn::bodies::compare
