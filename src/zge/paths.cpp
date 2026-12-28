#include "zge/paths.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr uint32_t kRoom = 128;                          // paths that a level can have

Tree& paths() { return ref<Tree>(original::kPathTree); }
NamedPath* slots() { return ptr<NamedPath>(original::kPathSlots); }
void start_tree() {
    std::memset(static_cast<void*>(slots()), 0, kRoom * sizeof(NamedPath));
    create(&paths(), original::kKeyLess, 0);
}
template <class T> T* allocate_zeroed(uint32_t bytes) {
    if (!bytes) return nullptr;
    void* const p = engine_heap().allocate(16, bytes);
    std::memset(p, 0, bytes);
    return static_cast<T*>(p);
}
void copy_xyz(Vector& to, const float from[3]) {
    to = {from[0], from[1], from[2], 1.0f};
}
void subtract(Vector& v, const Vector& by) {
    v.x = v.x - by.x;
    v.y = v.y - by.y;
    v.z = v.z - by.z;
}
// The four points of a curve weighed with k0 to k3; the fourth number stays as it is.
void write_result(Vector& to, const Vector (&p)[4], float k0, float k1, float k2, float k3) {
    to.x = p[1].x * k1 + p[2].x * k2 + p[3].x * k3 + k0 * p[0].x;
    to.y = p[1].y * k1 + p[2].y * k2 + p[3].y * k3 + k0 * p[0].y;
    to.z = p[1].z * k1 + p[2].z * k2 + p[3].z * k3 + k0 * p[0].z;
}
} // namespace

int start_paths() {
    start_tree();
    add_chunk_handler(chunk_id("SPLN"), original::kLoadPath);
    return 1;
}
int forget_paths() {
    if (paths().root.get() != tree_end()) visit_leaves_first(&paths(), paths().root.get(), {original::kDeletePath}, nullptr);
    start_tree();
    return 1;
}

int load_path(ChunkReader* r) {
    struct Header { uint32_t bytes, name, flags, points; }; // bytes: of this header, in its low half
    const port::Temporary<Header> header;
    *header = {};
    r->read(&*header, sizeof(Header));
    const uint32_t records = header->points, closed = header->flags & 1, points = records + closed;

    Path* const path = allocate_zeroed<Path>(sizeof(Path));
    path->point = ptr_to(allocate_zeroed<PathPoint>(points * sizeof(PathPoint)));
    path->flags = header->flags;
    path->points = int32_t(points);
    path->name = header->name;
    path->point_value_bytes = 0;
    path->point_values = {};

    struct Record { uint32_t file_word; float place[3], in[3], out[3]; }; // in, out: places, not steps
    static_assert(sizeof(Record) == 40);
    const uint32_t bytes = records * sizeof(Record);
    auto* const record = bytes ? static_cast<Record*>(engine_heap().allocate_high(16, bytes)) : nullptr;
    if (bytes) r->read(record, bytes);
    PathPoint* const point = path->point.get();
    for (uint32_t i = 0; i < points; ++i) {
        PathPoint& p = point[i];
        if (i == points - 1 && closed) {                 // the last one of a closed path repeats the first
            p.file_word = point[0].file_word;
            p.place = point[0].place;
            p.in = point[0].in;
            p.out = point[0].out;
            continue;
        }
        // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): no records, no point that reads one; without memory the original fails, too
        const Record& from = record[i];
        p.file_word = from.file_word;
        copy_xyz(p.place, from.place);
        copy_xyz(p.in, from.in);
        copy_xyz(p.out, from.out);
        subtract(p.in, p.place);
        subtract(p.out, p.place);
    }
    if (record) engine_heap().release(record);

    const uint32_t header_bytes = uint16_t(header->bytes);
    if (r->level->child_bytes != header_bytes) {         // values of the points and of the whole path follow
        struct Sizes { uint32_t point_bytes, each; };    // point_bytes: of the two numbers and the values of the points
        const port::Temporary<uint32_t> skipped;
        const port::Temporary<Sizes> sizes;
        *sizes = {};
        r->read(&*skipped, 4);
        r->read(&*sizes, sizeof(Sizes));
        if (const uint32_t n = sizes->point_bytes - 8) {
            path->point_value_bytes = sizes->each;
            uint8_t* const values = allocate_zeroed<uint8_t>(n);
            path->point_values = ptr_to(values);
            r->read(values, n);
        }
        if (const uint32_t n = r->level->child_bytes - header_bytes - sizes->point_bytes - 4) {
            path->values = ptr_to(static_cast<uint8_t*>(engine_heap().allocate(16, n)));
            path->values_bytes = n;
            r->read(path->values.get(), n);
        }
    }
    return add_path(path);
}

int add_path(Path* path) {
    if (measure_path(path) != 1) return 0;
    for (uint32_t i = 0; i < kRoom; ++i) {
        NamedPath& slot = slots()[i];
        if (slot.used & 1) continue;
        slot.key = path->name;
        slot.used |= 1;
        slot.path = ptr_to(path);
        if (insert(&paths(), &slot)) return 1;           // a name that exists leaves the slot marked as used
    }
    return 0;
}

int measure_path(Path* path) {
    static const float kPrecision = 1e-5f;
    PathPoint* const point = path->point.get();
    float total = 0;
    uint32_t segment = 0;
    for (; segment < uint32_t(path->points) - 1; ++segment) {
        point[segment].at = total;
        struct Curve { Vector point[4]; };
        const port::Temporary<Curve> curve;
        *curve = {};
        control_points(path, segment, curve->point);
        total = float(original::curve_length(curve->point, kPrecision) + total);
    }
    point[segment].at = total;
    for (uint32_t i = 0; i < uint32_t(path->points); ++i) {
        if (total == 0) point[i].at = float(int32_t(i)) / float(path->points - 1);
        else point[i].at /= total;
    }
    path->length = total;
    path->last_segment = 0;
    return 1;
}

int delete_path(NamedPath* n) {
    const Path* const p = n->path.get();
    if (p->values) engine_heap().release(p->values.get());
    if (p->point_values) engine_heap().release(p->point_values.get());
    if (p->point) engine_heap().release(p->point.get());
    engine_heap().release(n->path.get());
    return 1;
}

Path* find_path(uint32_t name) {
    const NamedPath* const n = find<NamedPath>(paths(), name);
    return n ? n->path.get() : nullptr;
}
uint32_t flags_of_path(const Path* p) { return p->flags; }
x87 length_of_path(const Path* p) { return p->length; }
uint8_t* settings_of_path(const Path* p) { return p->values.get(); }
uint8_t* settings_of_point(const Path* p, uint32_t point) {
    if (point == uint32_t(p->points) - 1 && p->flags & 1) return p->point_values.get();
    return ptr<uint8_t>(p->point_values.value + p->point_value_bytes * point);
}

void control_points(const Path* path, uint32_t segment, Vector four[4]) {
    const PathPoint &from = path->point.get()[segment], &to = path->point.get()[segment + 1];
    four[0].x = from.place.x; four[0].y = from.place.y; four[0].z = from.place.z;
    four[1].x = from.out.x + from.place.x; four[1].y = from.out.y + from.place.y; four[1].z = from.out.z + from.place.z;
    four[2].x = to.place.x + to.in.x; four[2].y = to.place.y + to.in.y; four[2].z = to.place.z + to.in.z;
    four[3].x = to.place.x; four[3].y = to.place.y; four[3].z = to.place.z;
}

void find_on_path(Path* path, float at, uint32_t* segment, float* part) {
    const PathPoint* const point = path->point.get();
    const uint32_t first = path->last_segment;
    if (path->flags & 1) at -= float(_mm_cvtt_ss2si(_mm_set_ss(at))); // only the part behind the point
    uint32_t i = first;
    do {
        if (at >= point[i].at && point[i + 1].at >= at) {
            *segment = i;
            *part = (at - point[i].at) / (point[i + 1].at - point[i].at);
            path->last_segment = i;
            return;
        }
        if (!(++i < uint32_t(path->points) - 1)) i = 0;
    } while (i != first);
    if (point[0].at > at) {                              // before the start
        *segment = 0;
        *part = 0.0f;
    } else {
        *segment = uint32_t(path->points) - 2;
        *part = 1.0f;
    }
}

Vector* place_on_path(Path* path, float at) {
    uint32_t segment;
    float t;
    find_on_path(path, at, &segment, &t);
    Vector p[4];
    control_points(path, segment, p);
    const float u = 1.0f - t, b3 = t * t * t, b2 = u * (t * 3.0f) * t, uu = u * u, b1 = uu * (t * 3.0f), b0 = uu * u;
    Vector& result = ref<Vector>(original::kPathPlace);
    write_result(result, p, b0, b1, b2, b3);
    return &result;
}
Vector* direction_of_path(Path* path, float at) {
    static const float kLowest = 0.0001f, kHighest = 0.999899983f; // at the very ends the derivative may vanish
    uint32_t segment;
    float t;
    find_on_path(path, at, &segment, &t);
    Vector p[4];
    control_points(path, segment, p);
    if (kLowest >= t) t = kLowest;
    else if (t >= kHighest) t = kHighest;
    const float u = 1.0f - t, a = u * u * 3.0f, b = u * t * 6.0f, c = t * t * 3.0f;
    Vector& result = ref<Vector>(original::kPathDirection);
    write_result(result, p, 0.0f - a, a - b, b - c, c);
    return &result;
}
} // namespace xmn::zge
