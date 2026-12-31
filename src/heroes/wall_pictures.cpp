#include "heroes/wall_pictures.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "zge/memory.h"

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
const float kNothing = 9.99999975e-06f, kOne = 1, kHalf = 0.5f;
template <class T> T* make() { return static_cast<T*>(zge::operator_new(sizeof(T))); }
Patch* patch_of(zge::Link* l) { return static_cast<Patch*>(l); }
// The product with one axis of the matrix after the other, as SSE code.
Vector moved(const Matrix& m, float x, float y, float z) {
    const auto sum = [&](float Vector::* n) { return (m.row[0].*n * x + m.row[1].*n * y) + (m.row[2].*n * z + m.row[3].*n); };
    return {sum(&Vector::x), sum(&Vector::y), sum(&Vector::z), sum(&Vector::w)};
}
x87 dot(const Vector& a, const Vector& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
void release_buffers(Patch* p) {
    for (auto& v : p->vertices) zge::destroy(v.get());
    zge::destroy(p->list.get());
}
}

// ---- the ring of corners --------------------------------------------------------------------------------------------------------------
Corner* CornerRange::at(uint32_t i) const {
    if (!parts) return nullptr;
    if (parts == 1) return data.get() + (i < count ? i : count - 1);
    return i < count ? data.get() + i : rest.get() + (i - count < rest_count ? i - count : rest_count - 1);
}
void CornerRange::add(const CornerRange* o) {
    constexpr uint32_t kBoth = 2;
    if (parts == kBoth) rest_count += o->count;
    else {
        count = parts == 1 ? count + o->count : o->count;
        if (parts != 1) {
            data = o->data;
            parts = o->parts;
            first = o->first;
        }
        if (o->parts == kBoth) {
            parts = kBoth;
            rest_count = o->rest_count;
            rest = o->rest;
        }
    }
    total += o->total;
}
bool CornerRing::take(uint32_t wanted, CornerRange* to) {
    to->first = next;
    const bool ahead = next >= oldest;             // of the oldest one: it may still go once over the end
    const uint32_t end = next + wanted;
    const bool wraps = end >= size;
    const uint32_t after = wraps ? end - size : end;
    if (oldest == after || (oldest < after) != (wraps ? !ahead : ahead)) {
        to->parts = 0;
        return false;
    }
    to->data = keep(data.get() + next);
    to->count = wraps ? size - next : wanted;
    to->parts = wraps ? 2 : 1;
    if (wraps) {
        to->rest_count = after;
        to->rest = data;
    }
    next = after;
    to->total = wanted;
    free -= wanted;
    return true;
}

// ---- patches ----------------------------------------------------------------------------------------------------------------------------
Patch* Patch::take_over(const Patch* from) {
    seconds = from->seconds;
    fades_in = from->fades_in;
    fades_out = from->fades_out;
    all_fades_in = from->all_fades_in;
    all_fades_out = from->all_fades_out;
    size = from->size;
    alpha = from->alpha;
    material = from->material;
    frame = from->frame;
    for (auto [to, at] : {std::pair{&place, &from->place}, std::pair{&normal, &from->normal}}) {
        to->x = at->x;
        to->y = at->y;
        to->z = at->z;
    }
    flags = from->flags;
    polygons = from->polygons;
    return this;
}
Patch* Patch::create() {
    seconds = fades_in = fades_out = all_fades_in = all_fades_out = size = 0;
    alpha = 0;
    material = 0;
    corners.total = 0;
    frame = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    place = normal = {};
    flags = 0;
    polygons = 0;
    return this;
}
void reset_patch(Patch* p) {
    p->seconds = 0;
    p->flags &= ~Patch::Goes;
    p->polygons = 0;
    p->crowded = 1;
    p->corners.parts = p->corners.first = p->corners.total = 0;
    p->vertex_count = p->ready = p->has_corners[0] = p->has_corners[1] = 0;
}
PatchPool* PatchPool::create(uint32_t count) {
    constexpr uint32_t kHeader = 16;
    patches = {};
    if (uint8_t* const room = static_cast<uint8_t*>(zge::operator_new(kHeader + count * sizeof(Patch)))) {
        *reinterpret_cast<uint32_t*>(room) = count;
        patches = keep(reinterpret_cast<Patch*>(room + kHeader));
        for (uint32_t i = 0; i < count; ++i) patches.get()[i].create();
    }
    zge::clear(&used);
    zge::clear(&unused);
    for (uint32_t i = 0; i < count; ++i) zge::push_front(&unused, patches.get() + i);
    return this;
}
void PatchPool::destroy() {
    if (!patches) return;
    uint32_t* const room = reinterpret_cast<uint32_t*>(patches.get()) - 4;
    for (uint32_t i = *room; i--;) {
        Patch& p = patches.get()[i];
        p.seconds = p.fades_in = p.fades_out = p.size = 0;
        p.alpha = 0;
        p.material = p.polygons = 0;
    }
    zge::operator_delete(room);
}
// Its corners become free only when it is the oldest one or lies in front of all others; then those between go, too.
void forget_patch(Patch* p) {
    CornerRing& ring = *corner_ring->get();
    PatchPool& pool = *patch_pool->get();
    const auto over = [&](uint32_t i) { return i < ring.size ? i : i - ring.size; };
    const uint32_t first = p->corners.first, total = p->corners.total, oldest = ring.oldest;
    if (first == oldest && total) {
        ring.free += total;
        ring.oldest = over(first + total);
    } else if (total) {
        const uint32_t next = ring.next < oldest ? ring.next + ring.size : ring.next;
        uint32_t end = first + total;
        if (oldest > end) end += ring.size;
        if (oldest < end && end <= next) {
            const uint32_t gone = end - oldest;
            ring.oldest = over(oldest + gone);
            ring.free += gone;
            const auto lies_within = [&](uint32_t i) { return oldest <= i && i <= end; };
            for (zge::Link* l = pool.used.last.get(); l && l != p && l != pool.used.first.get(); l = l->previous.get()) {
                Patch* const other = patch_of(l);
                if (lies_within(other->corners.first) && lies_within(other->corners.first + other->corners.total)) other->flags |= Patch::Goes;
            }
        }
    }
    zge::remove(&pool.used, p);
    zge::push_front(&pool.unused, p);
    if (p->ready) release_buffers(p);
}
bool forget_oldest_patch(const Patch* besides) {
    const zge::List& used = (*patch_pool)->used;
    for (zge::Link* l = used.last.get(); l && l != used.first.get(); l = l->previous.get())
        if (patch_of(l)->corners.first == (*corner_ring)->oldest) {
            forget_patch(patch_of(l));
            return true;
        }
    if (besides == used.last.get()) return false;
    forget_patch(patch_of(used.last.get()));
    return true;
}
void start_wall_pictures() {
    constexpr uint32_t kCorners = 2000, kLine = 0x5f8, kAfterLevel = 0x3f;
    auto* const pool = make<PatchPool>();
    *patch_pool = keep(pool ? pool->create(PatchPool::kPatches) : nullptr);
    auto* const ring = make<CornerRing>();
    if (ring) {
        *ring = {0, kCorners, 0, 0, kCorners, {}};
        ring->data = keep(static_cast<Corner*>(zge::operator_new(kCorners * sizeof(Corner))));
    }
    *corner_ring = keep(ring);
    *wall_picture_listener = add_level_listener(1, kDrawWallPictures, nullptr, kAfterLevel, kWallPictureSource, kLine);
}
void end_wall_pictures() {
    for (zge::Link* l = (*patch_pool)->used.first.get(); l; l = l->next.get())
        if (patch_of(l)->ready) release_buffers(patch_of(l));
    if (*wall_picture_listener) {
        remove_level_listener(*wall_picture_listener);
        *wall_picture_listener = 0;
    }
    if (PatchPool* const pool = patch_pool->get()) {
        pool->destroy();
        zge::operator_delete(pool);
    }
    if (CornerRing* const ring = corner_ring->get()) {
        zge::operator_delete(ring->data.get());
        zge::operator_delete(ring);
    }
}
void update_wall_pictures(float seconds) {
    static const float kFew = 0.100000001f, kNone = 0.00999999978f, kPerShare = 11.1111107f, kSixteenth = 0.0625f, kForEver = 604800;
    constexpr uint32_t kAlwaysSeen = 48;
    const CornerRing& ring = *corner_ring->get();
    uint32_t index = 0;
    for (zge::Link *l = (*patch_pool)->used.first.get(), *next; l; l = next) {
        Patch& p = *patch_of(l);
        next = l->next.get();
        if (p.corners.first == ring.oldest) {
            const x87 exact = x87(ring.free) / x87(ring.size);
            const float share = float(exact);
            if (exact < kFew) {
                if (share < kNone) p.flags |= Patch::Goes;
                else p.crowded = float((x87(share) - kNone) * kPerShare);
            }
        }
        if (p.flags & Patch::Goes) {
            forget_patch(&p);
            continue;
        }
        const float whole = p.alpha;
        x87 light = whole;
        if (p.seconds > 0) {
            if (p.seconds != kForEver) p.seconds = float(x87(p.seconds) - seconds);
            const auto count_down = [&](float* left) {
                x87 v = x87(*left) - seconds;
                if (v < 0) v = 0;
                *left = float(v);
                return v;
            };
            if (p.fades_in > 0) light = (kOne - count_down(&p.fades_in) / p.all_fades_in) * whole;
            if (p.seconds < p.all_fades_out) light = count_down(&p.fades_out) / p.all_fades_out * whole;
            if (index > kAlwaysSeen) light = (kOne - x87(index - kAlwaysSeen) * kSixteenth) * light;
            p.color[3] = uint8_t(int64_t(light * p.crowded));
        } else if (p.seconds < 0) {
            p.flags |= Patch::Goes;
            p.seconds = 0;
            p.color[3] = 0;
        }
        ++index;
    }
}
uint32_t draw_wall_pictures(uint32_t) {
    static const float kFar = 100, kPerMeter = 0.0199999996f;
    const auto packed = [](const uint8_t* c) { return uint32_t(c[3]) << 24 | uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2]; };
    for (zge::Link* l = (*patch_pool)->used.first.get(); l; l = l->next.get()) {
        Patch& p = *patch_of(l);
        if (!(p.seconds > 0) || !p.ready) continue;
        Vector eye{};
        GameCamera* const view = the_camera();
        if (const Vector* const v = view->position()) put(&eye, *v);
        const x87 x = x87(eye.x) - p.place.x, y = x87(eye.y) - p.place.y, z = x87(eye.z) - p.place.z;
        const x87 distance = z * p.normal.z + y * p.normal.y + x * p.normal.x;
        // The farther away, the higher above the wall.
        const Vector& n = p.normal;
        Vector above{float(x87(n.x) + n.x), float(x87(n.y) + n.y), float(x87(n.z) + n.z), 0};
        if (!(distance > kFar)) {
            const x87 height = distance * kPerMeter;
            above = {float(height * n.x), float(x87(float(height)) * n.y), float(x87(float(height)) * n.z), 0};
        }
        const StackObject<Matrix> frame;
        *frame = p.frame;
        frame->row[3] = moved(p.frame, above.x, above.y, above.z);
        zge::DrawVertices* const to = p.vertices[p.which].get();
        p.filled = p.vertices[p.which];
        if (p.has_corners[p.which])
            for (uint32_t i = 0; i < p.vertex_count; ++i) zge::set_vertex_colour(to, i, p.color);
        else {
            uint32_t done = 0, next = 0;
            const auto write = [&](const Corner* c) { to->vertex[done++] = {c->x, c->y, c->z, packed(c->color), c->u, c->v}; };
            for (uint32_t i = 0; i < p.polygons; ++i) {
                const Corner* const first = p.corners.at(next);
                if (!first->count) continue;
                const uint32_t end = done + (first->count - 2u) * 3;
                const Corner* second = p.corners.at(++next);
                ++next;
                while (done < end && done < p.vertex_count - 2) {
                    const Corner* const third = p.corners.at(next++);
                    write(first);
                    write(second);
                    write(third);
                    second = third;
                }
            }
            p.has_corners[p.which] = 1;
        }
        zge::DrawList* const list = p.list.get();
        if (zge::begin(list)) {
            zge::use_texture(list, p.material);
            zge::place(list, frame.get());
            zge::add(list, p.filled.get());
            zge::end(list);
        }
        zge::draw(list);
        p.which = !p.which;
    }
    return 1;
}

// ---- cutting ----------------------------------------------------------------------------------------------------------------------------
void Clipper::change(uint32_t kept) {
    const Polygon& from = now();
    which ^= 1;
    now().count = kept;
    for (uint32_t i = 0; i < kept; ++i) put(&now().points[i], from.points[i]);
}
void Clipper::normal(Vector* to) const {
    const Polygon& p = polygons[which];
    *to = cross(between(p.points[0], p.points[1]), between(p.points[0], p.points[p.count - 1]));
    make_unit(to, x87(to->x) * to->x + x87(to->y) * to->y + x87(to->z) * to->z);
}
void make_sides(Side* to, const Vector* low, const Vector* high, const Matrix* axes) {
    struct Kind { uint32_t axis; bool back; };
    static constexpr Kind kKinds[] = {{1, false}, {1, true}, {0, true}, {0, false}, {2, false}, {2, true}};
    for (const Kind& k : kKinds) {
        const Vector& a = axes->row[k.axis];
        put(&to->normal, k.back ? Vector{-a.x, -a.y, -a.z, 0} : a);
        to->distance = float(dot(to->normal, *(k.back ? high : low)));
        ++to;
    }
}
void clip(Clipper* c, const Side* side) {
    const Clipper::Polygon& from = c->now();
    Clipper::Polygon& to = c->polygons[c->which ^ 1];
    const Vector& n = side->normal;
    const uint32_t count = from.count;
    bool changed = false;
    const auto begin = [&](uint32_t kept) {
        if (!changed) c->change(kept);
        changed = true;
    };
    const auto keep_corner = [&](const Vector& v) { put(&to.points[to.count++], v); };
    for (uint32_t i = 0; i < count; ++i) {
        const Vector &here = from.points[i], &there = from.points[i + 1 < count ? i + 1 : 0];
        const x87 height = x87(here.z) - there.z;
        Vector way{float(x87(here.x) - there.x), float(x87(here.y) - there.y), float(height), 0};
        const float along = float(height * n.z + x87(way.y) * n.y + x87(way.x) * n.x);
        const float inside = float(x87(n.z) * here.z + x87(n.y) * here.y + x87(here.x) * n.x - side->distance);
        const x87 next = x87(there.z) * n.z + x87(there.y) * n.y + x87(n.x) * there.x - side->distance;
        const float next_inside = float(next);
        if (next * inside < 0 && !(zge::absolute(along) < kNothing)) {
            begin(i);
            scale(&way, zge::absolute(float(x87(next_inside) / along)));
            const Vector edge{float(x87(way.x) + there.x), float(x87(way.y) + there.y), float(x87(way.z) + there.z), 0};
            if (inside < 0) keep_corner(here);
            keep_corner(edge);
        } else if (inside > 0) begin(i);
        else if (changed) keep_corner(here);
    }
}
uint32_t cut_out(Patch* p, Vector* normals, const Side* sides, const Vector* direction, uint8_t* triangles, const PhysicsArray<uint32_t>* keys) {
    static const float kBend = 0.899999976f, kSteep = 0.300000012f, kNumber = 100;
    constexpr uint32_t kMostPolygons = 100, kMostVertices = 99, kSides = 6, kTriangle = 6, kCorners = 3;
    struct ShapeRoom { uint8_t bytes[0x200]; };
    p->vertex_count = p->ready = 0;
    uint32_t has_edge = 0;
    const StackObject<Clipper> clipper;
    const StackObject<Vector> normal;
    const StackObject<ShapeRoom> room;
    const StackObject<CornerRange> range;
    Vector before{};
    bool room_left = true, is_first = true;
    for (int32_t k = 0; k < keys->count && room_left; ++k) {
        uint8_t* const triangle = port::virtual_call<uint8_t*>(triangles, 10, keys->data.get()[k], room.get());
        if (port::virtual_call<uint32_t>(triangle, 2) != kTriangle) continue;
        if (p->polygons >= kMostPolygons) break;
        clipper->which = 0;
        clipper->polygons[0].count = kCorners;
        clipper->polygons[1].count = 0;
        for (uint32_t i = 0; i < kCorners; ++i) put(&clipper->polygons[0].points[i], guest::ref<Vector>(guest::to_guest(triangle) + 0x10 + i * 0x10));
        clipper->normal(normal.get());
        if (!is_first && !(zge::absolute(float(dot(*normal, before))) > kBend)) has_edge = 1;
        is_first = false;
        put(&before, *normal);
        if (!(zge::absolute(float(dot(*normal, *direction))) > kSteep)) continue;
        for (uint32_t i = 0; i < kSides; ++i) clip(clipper.get(), &sides[i]);
        const Clipper::Polygon& left = clipper->now();
        if (!left.count) continue;
        while (room_left && !(*corner_ring)->take(left.count, range.get())) room_left = forget_oldest_patch(p);
        if (!room_left) break;
        for (uint32_t i = 0; i < left.count; ++i) {
            Corner* const c = range->at(i);
            c->x = left.points[i].x;
            c->y = left.points[i].y;
            c->z = left.points[i].z;
        }
        normals[p->polygons] = {normal->x, normal->y, normal->z, 0};
        range->at(0)->count = uint8_t(left.count);
        p->corners.add(range.get());
        ++p->polygons;
        p->vertex_count += left.count * 3 - 6;
    }
    p->vertex_count = std::min(p->vertex_count, kMostVertices);
    if (p->vertex_count > 2) {
        p->which = 0;
        for (auto& v : p->vertices) v = keep(zge::create_vertices(zge::DrawVertices::Triangles, 0, p->vertex_count));
        for (auto& v : p->vertices) zge::set_vertices_number(v.get(), kNumber);
        p->list = keep(zge::create_draw_list(1, 1, 1, 0, 1));
        p->ready = 1;
        p->has_corners[0] = p->has_corners[1] = 0;
    }
    return has_edge;
}

// ---- new ones ---------------------------------------------------------------------------------------------------------------------------
Patch* lay_patch(uint8_t* shape, const Matrix* frame, const WallPicture* w, const Vector* low, const Vector* high) {
    static const float kPerRandom = 4.65661287e-10f, kFullTurn = 360, kBinaryDegrees = 182.044449f;
    constexpr uint32_t kSides = 6, kMostPolygons = 101, kUsualFlags = 0x14, kKeptFlags = ~0x2au;
    struct Normals { Vector all[kMostPolygons]; };
    struct Sides { Side all[kSides]; };
    if (!shape) return nullptr;
    PatchPool& pool = *patch_pool->get();
    if (!pool.unused.first) forget_patch(patch_of(pool.used.last.get()));
    Patch* const p = patch_of(pool.unused.first.get());    // one is unused now
    zge::remove(&pool.unused, p);
    zge::push_front(&pool.used, p);
    reset_patch(p);
    p->size = w->size;
    p->fades_in = p->all_fades_in = w->fades_in;
    p->fades_out = p->all_fades_out = w->fades_out;
    put(&p->place, w->place);
    std::copy_n(w->color, 3, p->color);
    p->color[3] = 0;

    // In the space of the body.
    const StackObject<PhysicsArray<uint32_t>> keys;
    keys->room = PhysicsArray<uint32_t>::kBorrowed;
    const StackObject<Matrix> back;
    const StackObject<Vector> corner, corner_2, direction;
    const StackObject<zge::Box> box;
    const StackObject<Sides> sides;
    const StackObject<Normals> normals;
    invert_matrix(back.get(), frame);
    *corner = moved(*back, low->x, low->y, low->z);
    *corner_2 = moved(*back, high->x, high->y, high->z);
    const auto less = [](float a, float b) { return a < b ? a : b; };
    const auto more = [](float a, float b) { return a > b ? a : b; };
    const Vector &a = *corner, &b = *corner_2;
    box->low = {less(a.x, b.x), less(a.y, b.y), less(a.z, b.z), 0};
    box->high = {more(a.x, b.x), more(a.y, b.y), more(a.z, b.z), 0};
    port::virtual_call<void>(shape, 9, box.get(), keys.get());
    make_sides(sides->all, corner_2.get(), corner.get(), back.get());
    const Vector &d = w->direction, (&r)[4] = back->row;
    *direction = {float(x87(r[0].x) * d.x + x87(r[2].x) * d.z + x87(r[1].x) * d.y), float(x87(r[2].y) * d.z + x87(r[1].y) * d.y + x87(r[0].y) * d.x), float(x87(r[2].z) * d.z + x87(r[1].z) * d.y + x87(r[0].z) * d.x), 0};
    make_unit(direction.get(), x87(direction->z) * direction->z + x87(direction->x) * direction->x + x87(direction->y) * direction->y);
    put(&p->normal, *direction);
    cut_out(p, normals->all, sides->all, direction.get(), guest::ref<Ptr<uint8_t>>(guest::to_guest(shape) + 0xc).get(), keys.get());
    if (!p->polygons) {
        forget_patch(p);
        free_array(*keys);
        return p;
    }

    // The picture lies across the wall, turned at random if wanted.
    p->frame = *frame;
    for (Vector& row : p->frame.row) port::garbage(&row.w, 4); // the original's frame comes from Havok without its padding
    const float turn = float(x87(int32_t(next_random() & 0x7fffffff)) * kPerRandom * kFullTurn);
    uint32_t next = 0;
    for (uint32_t i = 0; i < p->polygons; ++i) {
        const Vector &n = normals->all[i], (&f)[4] = frame->row;
        const StackObject<Vector> outward;
        const StackObject<Matrix> axes;
        const auto turned = [&](float Vector::* c) { return float(x87(n.z) * (f[2].*c) + x87(n.y) * (f[1].*c) + x87(n.x) * (f[0].*c)); };
        put(outward.get(), {turned(&Vector::x), turned(&Vector::y), turned(&Vector::z), 0});
        matrix_along(axes.get(), outward.get());
        for (uint32_t left = p->corners.at(next)->count; left; --left) {
            Corner& c = *p->corners.at(next++);
            const Vector at = moved(*frame, c.x, c.y, c.z);
            const x87 x = x87(at.x) - w->place.x, y = x87(at.y) - w->place.y, z = x87(at.z) - w->place.z;
            const auto along = [&](const Vector& axis) { return float(axis.z * z + axis.y * y + axis.x * x); };
            c.u = float(x87(along(axes->row[0])) / p->size + kHalf);
            c.v = float(x87(along(axes->row[1])) / p->size + kHalf);
            std::copy_n(w->color, 3, c.color);
            c.color[3] = 0;
            if (!w->turned) continue;
            const StackObject<Matrix> around_middle;
            Matrix& m = *around_middle;
            m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-kHalf, -kHalf, 0, 1}}};
            zge::turn_z(&m, &m, int16_t(int64_t(x87(turn) * kBinaryDegrees)));
            m.row[3].x = float(x87(m.row[3].x) + kHalf);
            m.row[3].y = float(x87(m.row[3].y) + kHalf);
            const Vector uv = moved(m, c.u, c.v, 0);
            c.u = uv.x;
            c.v = uv.y;
        }
    }
    p->material = w->material;
    p->seconds = w->seconds;
    p->alpha = w->color[3];
    p->flags = (p->flags & kKeptFlags) | kUsualFlags;
    if (w->taken_over) {
        guest::ptr<Patch>(w->taken_over)->take_over(p);
        p->seconds = 0;
    }
    free_array(*keys);
    return p;
}
bool is_wall_picture_valid(WallPicture* w) {
    if (!(w->seconds < 0) && !(w->fades_in < 0) && !(w->fades_out > w->seconds) && w->size > 0 && w->material) {
        const Vector& d = w->direction;
        const float length = float(zge::square_root(x87(d.x) * d.x + x87(d.y) * d.y + x87(d.z) * d.z));
        if (!(zge::absolute(length) < kNothing) && w->color[3]) return true;
    }
    w->scatter = w->scatter > 0 ? w->scatter > kOne ? 1 : w->scatter : 0;
    return false;
}
void add_wall_picture(WallPicture* w) {
    static const float kForEver = 604800;           // a week
    constexpr uint32_t kMoppShape = 0x18, kTransformShape = 0x16, kMeshShape = 0x10, kMostBodies = 128;
    struct Found { uint32_t unknown_00, what; };
    struct Bodies { PhysicsArray<Found> found; Found room[kMostBodies]; };
    if (!(w->seconds > 0)) w->seconds = kForEver;
    if (!is_wall_picture_valid(w)) return;
    Vector& d = w->direction;
    put(&d, {-d.x, -d.y, -d.z, 0});
    make_unit(&d, x87(d.x) * d.x + x87(d.y) * d.y + x87(d.z) * d.z);
    if (w->scatter > 0) {
        const StackObject<Vector> aside;
        zge::random_vector(aside.get());
        make_unit(aside.get());
        scale(aside.get(), x87(w->size) * kHalf * w->scatter);
        put(&w->place, {float(x87(aside->x) + w->place.x), float(x87(aside->y) + w->place.y), float(x87(aside->z) + w->place.z), 0});
    }
    const x87 half = x87(w->size) * kHalf;
    const StackObject<zge::Box> box;
    box->low = {float(w->place.x - half), float(w->place.y - half), float(w->place.z - half), 0};
    box->high = {float(half + w->place.x), float(half + w->place.y), float(half + w->place.z), 0};
    const StackObject<Bodies> bodies;
    bodies->found = {{guest::to_guest(bodies->room)}, 0, PhysicsArray<Found>::kBorrowed | kMostBodies};
    port::virtual_call<void>(guest::ref<Ptr<uint8_t>>(guest::to_guest(physics()) + 0x64).get(), 10, box.get(), &bodies->found);
    const auto kind = [](uint8_t* shape) { return port::virtual_call<uint32_t>(shape, 2); };
    const auto inner = [](uint8_t* shape) { return guest::ref<Ptr<uint8_t>>(guest::to_guest(shape) + 0xc).get(); };
    for (int32_t i = 0; i < bodies->found.count; ++i) {
        const Collidable* const c = guest::ptr<Collidable>(zge::owner_of_collidable(bodies->found.data.get()[i].what));
        if (c->kind != Collidable::Body || !c->owner_offset) continue;
        const port::addr body = guest::to_guest(c) + c->owner_offset;
        if (!guest::ref<uint8_t>(body + 0x91) || !object_behind(body)) continue;
        uint8_t* shape = guest::ptr<uint8_t>(c->shape);
        if (!shape) continue;
        if (const uint32_t k = kind(shape); k != kMoppShape) {
            if (k != kTransformShape) continue;
            shape = inner(shape);
            if (kind(shape) != kMoppShape) continue;
        }
        if (kind(inner(shape)) != kMeshShape) continue;
        const StackObject<Matrix> frame;
        zge::copy_axes_and_place(frame.get(), guest::ptr<const Matrix>(guest::ref<uint32_t>(body + 0x50) + 0x10));
        lay_patch(shape, frame.get(), w, &box->low, &box->high);
    }
    free_array(bodies->found);
}
} // namespace xmn::heroes
