#include "heroes/sprite_strip.h"
#include "heroes/geometry.h"
#include "heroes/original.h"

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
const float kOne = 1, kShortest = 0.00999999978f;
// The compiler does float(x87(a) + b) with SSE, which gives the same number, except when both are none: SSE hands on the first one, x87 the
// one with the greater digits, and a positive one when only the signs differ. A strip that was never placed can have such points.
x87 in_x87(float v) {
    x87 r = v;
    asm volatile("" : "+t"(r));
    return r;
}
Vector sum(const Vector& a, const Vector& b) { return {float(in_x87(a.x) + b.x), float(in_x87(a.y) + b.y), float(in_x87(a.z) + b.z), 0}; }
Vector difference(const Vector& a, const Vector& b) { return {float(in_x87(a.x) - b.x), float(in_x87(a.y) - b.y), float(in_x87(a.z) - b.z), 0}; }
void unit_or_zero(Vector* v, x87 square) {         // what is shorter than a centimetre has no direction
    const x87 length = zge::square_root(square);
    if (length < kShortest) *v = {};
    else scale(v, kOne / length);
}
template <class T> void move_first(zge::List* from, zge::List* to, T* e) {
    zge::remove(from, e);
    zge::push_front(to, e);
}
}
SpriteStrip* new_sprite_strip() { return static_cast<SpriteStrip*>(sprite_strips->take()); }
void free_sprite_strip(SpriteStrip* s) {
    *reinterpret_cast<zge::AnyPtr*>(s) = sprite_strips->unused;
    sprite_strips->unused = {guest::to_guest(s)};
}
zge::DrawVertices* SpriteStrip::new_vertices() const {
    return kind == Stretched ? zge::create_vertices(zge::DrawVertices::Strip, 0, vertex_count) : zge::create_vertices(zge::DrawVertices::Quads, 0, steps * 4);
}
SpriteStrip* SpriteStrip::create(uint32_t most_, Kind kind_, uint8_t flags, uint32_t passes_, uint32_t turns_, uint32_t columns_, uint32_t rows_, uint32_t uses_alpha, uint32_t texture_, uint32_t faces, VertexPool* from) {
    struct Size { Ptr<zge::ClassPool> pool; uint32_t most; };
    constexpr uint32_t kSizes = 3, kLine = 0x616, kAfterLevel = 0x3f, kStretchedLine = 0xfe, kTiledLine = 0x102;
    static const float kNumber = 100;
    texture = texture_;
    for (uint8_t& c : color) c = 0xff;
    alpha = 0xff;
    faces_eye = faces;
    points = {};
    fades = flags & Fades ? 1 : 0;
    fade_per_step = 0;
    uses_alpha_of_points = uses_alpha;
    source = {0, 1, 0, 1, 1};
    columns = int32_t(std::max(columns_, 1u));
    rows = int32_t(std::max(rows_, 1u));
    set_only_48 = set_only_60 = set_only_6c[0] = set_only_6c[1] = 0;
    lengths = sums = {};
    starts = {};
    most = count = std::min(most_, kMost);
    vertex_count = count * 2;
    steps = count - 1;
    passes = passes_;
    turns = turns_;
    memory = {};
    const Size* const sizes = guest::ptr<const Size>(kStripPools);
    for (uint32_t i = 0; i < kSizes; ++i) {
        if (count > sizes[i].most) continue;
        memory = {guest::to_guest(sizes[i].pool->take())};
        memory_pool = sizes[i].pool;
        break;
    }
    if (!memory) {
        memory_pool = {};
        memory = {allocate_draw_memory(count * sizeof(Start), kLine, kSpriteStripText)};
    }
    kind = kind_;
    if (kind == Stretched) {
        lengths.value = memory.value;
        sums.value = memory.value + count * 4;
    } else if (kind == Tiled) {
        if (turns > 1) turns = 2;
        starts.value = memory.value;
        choose_pictures();
    }
    listener = 0;
    if (flags & Listens && kind <= Tiled) {
        const bool tiled = kind == Tiled;
        listener = add_level_listener(2, tiled ? kDrawTiled : kDrawStretched, this, kAfterLevel, kSpriteStripSource, tiled ? kTiledLine : kStretchedLine);
    }
    which = 0;
    pool = keep(from);
    if (pool) take_vertices();
    else
        for (auto& v : vertices) v = keep(new_vertices());
    for (auto& v : vertices) zge::set_vertices_number(v.get(), kNumber);
    list = keep(zge::create_draw_list(1, 1, turns, 0, turns * passes));
    return this;
}
void SpriteStrip::destroy() {
    if (pool) return_vertices();
    else
        for (auto& v : vertices) zge::destroy(v.get());
    zge::destroy(list.get());
    if (memory) {
        if (zge::ClassPool* const p = memory_pool.get()) {
            *static_cast<zge::AnyPtr*>(memory.get()) = p->unused;
            p->unused = {memory.value};
        } else free_draw_memory(memory.value);
    }
    if (listener) remove_level_listener(listener);
}
void SpriteStrip::take_vertices() {
    if (!pool) return;
    for (uint32_t i = 0; i < std::size(pooled); ++i) {
        auto* const e = static_cast<VertexPool::Element*>(pool->unused.first.get());
        move_first(&pool->unused, &pool->used, e);          // the pool has two for each strip; the original needs them as well
        pooled[i] = keep(e);
        if (!e->vertices) e->vertices = keep(new_vertices());
        vertices[i] = e->vertices;
    }
}
void SpriteStrip::return_vertices() {
    if (!pool) return;
    for (auto& e : pooled) {
        if (!e) continue;
        move_first(&pool->used, &pool->unused, e.get());
        e = {};
    }
}
void SpriteStrip::set_color(const uint32_t* c) {
    if (!c) return;
    std::memcpy(color, c, sizeof color);
    alpha = color[3];
    if (steps) fade_per_step = float(x87(int32_t(alpha)) / x87(int32_t(steps)));
}
uint32_t SpriteStrip::set_source(const SpriteSource* s, StripPoint* p, uint32_t count_, uint32_t, uint32_t) {
    if (count_ < 2) return 0;
    count = std::min(count_, most);
    points = keep(p);
    vertex_count = count * 2;
    steps = count - 1;
    fade_per_step = float(x87(int32_t(alpha)) / x87(int32_t(steps)));
    source = *s;
    if (!source.repeats) source.repeats = 1;
    // Without repeats in the settings it stays 1; the original divides by zero here.
    if (kind == Stretched && s->repeats) source.repeats = s->repeats - steps % s->repeats;
    return 1;
}
uint32_t SpriteStrip::choose_pictures() {
    if (!starts) return 0;
    const float wide = float(kOne / x87(columns)), high = float(kOne / x87(rows));
    for (uint32_t i = 0; i < steps; ++i) {
        const uint32_t column = next_random() % uint32_t(columns), row = next_random() % uint32_t(rows);
        starts.get()[i] = {float(x87(column) * wide), float(x87(row) * high)};
    }
    return 1;
}

// ---- drawing ----------------------------------------------------------------------------------------------------------------------------
void move_to_eye(uint32_t, StripPoint* p, uint32_t count, const Matrix* eye) {
    const Vector (&r)[4] = eye->row;
    for (uint32_t i = 0; i < count; ++i) {
        Vector& at = p[i].place;
        const Vector v = between(r[3], at);
        put(&at, {float(x87(v.y) * r[0].y + x87(v.z) * r[0].z + x87(v.x) * r[0].x), float(x87(v.y) * r[1].y + x87(v.x) * r[1].x + x87(v.z) * r[1].z), float(x87(v.y) * r[2].y + x87(v.x) * r[2].x + x87(v.z) * r[2].z), 0});
    }
}
void SpriteStrip::write(zge::DrawVertex* to, const Vector& v) const {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
    to->colour = uint32_t(color[3]) << 24 | uint32_t(color[0]) << 16 | uint32_t(color[1]) << 8 | color[2];
}
// Two vertices at every point, at a right angle to the two steps that meet there.
void SpriteStrip::build(const Matrix* eye) {
    move_to_eye(0, points.get(), count, eye);
    if (lengths) *lengths = 0;
    const auto square = [](const Vector& v) { return x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z; };
    Vector side{}, across[2] = {};
    if (!faces_eye) side = across[0] = across[1] = {0, -1, 0, 0};
    zge::DrawVertex* to = filled->vertex;
    for (uint32_t i = 0; i <= steps; ++i) {
        const StripPoint& p = points.get()[i];
        const bool is_last = i == steps;
        if (is_last) side = across[(i & 1) ^ 1];
        else if (faces_eye) {
            const Vector way = difference(points.get()[i + 1].place, p.place);
            Vector& now = across[i & 1];
            const Vector& before = across[(i & 1) ^ 1];
            now = {-way.y, way.x, 0, 0};
            unit_or_zero(&now, square(now));
            side = sum(now, before);
            unit_or_zero(&side, x87(side.z) * side.z + x87(side.y) * side.y + x87(side.x) * side.x);
            if (lengths) lengths.get()[i + 1] = float(zge::square_root(x87(way.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
        }
        Vector half = side;
        scale(&half, p.width);
        const Vector left = sum(half, p.place), right = difference(p.place, half);
        if (fades) color[3] = uint8_t(int64_t(x87(int32_t(alpha)) - x87(i) * fade_per_step));
        else if (uses_alpha_of_points) color[3] = uint8_t(int64_t(p.alpha));
        if (kind == Tiled && i) {                  // the end of the picture before
            write(to++, right);
            write(to++, left);
            if (is_last) break;
        }
        write(to++, left);
        write(to++, right);
    }
}
void SpriteStrip::add_passes() const {
    for (uint32_t i = 0; i < passes; ++i) zge::add(list.get(), filled.get());
}
// The strip in its other directions: turned around the line between its ends, or with one copy that is mirrored there.
void SpriteStrip::finish(const Matrix* eye, Vector way, bool mirrors) const {
    static const float kHalfTurn = 180, kBinaryDegrees = 182.044449f, kRadians = 9.58738019e-05f;
    const Vector origin = points->place;
    for (uint32_t i = 1; i < turns; ++i) {
        make_unit(&way);
        const StackObject<Matrix> frame;
        Vector (&r)[4] = frame->row;
        const x87 x = way.x, y = way.y, z = way.z;
        if (mirrors) {
            const auto twice = [](x87 v) { return v + v; };
            r[0].x = float(twice(x * x) - kOne);
            r[1].y = float(twice(y * y) - kOne);
            r[2].z = float(twice(z * z) - kOne);
            r[1].x = r[0].y = float(twice(y * x));
            r[2].x = r[0].z = float(twice(z * x));
            r[2].y = r[1].z = float(twice(z * y));
        } else {
            const float angle = float(x87(int32_t(int16_t(int64_t(x87(i) * kHalfTurn / x87(turns) * kBinaryDegrees)))) * kRadians);
            const float cosine = float(zge::cosine(angle));
            const x87 sine = zge::sine(angle), rest = kOne - x87(cosine); // the sine keeps all of its digits
            const x87 xy = y * x * rest, zs = z * sine, yz = z * y * rest, xs = x * sine;
            const float xz = float(z * x * rest), ys = float(y * sine);
            r[0].x = float(x * x * rest + cosine);
            r[1].y = float(y * y * rest + cosine);
            r[2].z = float(z * z * rest + cosine);
            r[1].x = float(xy - zs);
            r[0].y = float(xy + zs);
            r[2].x = float(x87(ys) + xz);
            r[0].z = float(x87(xz) - ys);
            r[2].y = float(yz - xs);
            r[1].z = float(yz + xs);
        }
        const auto rest_of = [&](float Vector::* n) { return float(origin.*n - (x87(r[2].*n) * origin.z + x87(r[1].*n) * origin.y + x87(r[0].*n) * origin.x)); };
        put(&r[3], {rest_of(&Vector::x), rest_of(&Vector::y), rest_of(&Vector::z), 0});
        zge::multiply(frame.get(), *frame, *eye);
        zge::place(list.get(), frame.get());
        add_passes();
        if (mirrors) break;
    }
}
uint32_t draw_strip_stretched(SpriteStrip* s) {
    if (s) s->draw_stretched(*current_camera);
    return 1;
}
uint32_t draw_strip_tiled(SpriteStrip* s) {
    if (s) s->draw_tiled(*current_camera, 1, 0.200000003f, nullptr, nullptr);
    return 1;
}
void SpriteStrip::draw_stretched(uint32_t camera) {
    if (count < 2) return;
    filled = vertices[which];
    const Matrix* const eye = matrix_of_camera(camera, 1);
    build(eye);
    const Vector way = between(points->place, points.get()[count - 1].place);
    if (zge::square_root(x87(way.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x) < kShortest) return;
    // The picture goes forth and back, each time over so many steps.
    float* sum = sums.get();
    *sum = 0;
    const uint32_t per_picture = steps / source.repeats;
    if (!per_picture) return;                              // more repeats than steps: the original divides by zero here
    for (uint32_t i = 1; i <= steps; ++i) {
        *sum = float(x87(lengths.get()[i]) + *sum);
        if (i < steps && i % per_picture == 0) *++sum = 0;
    }
    const float high = float(x87(source.bottom) - source.top);
    zge::DrawVertex* const v = filled->vertex;
    const auto set = [&](uint32_t i, float height) {
        v[i].u = source.right;
        v[i + 1].u = source.left;
        v[i].v = v[i + 1].v = height;
    };
    set(0, source.top);
    sum = sums.get();
    float along = 0, start = source.top;
    int32_t direction = 1;
    for (uint32_t i = 2; i < vertex_count; i += 2) {
        const uint32_t step = i / 2;
        along = float(x87(lengths.get()[step]) + along);
        const x87 part = *sum < kShortest ? x87(direction) : x87(direction) / *sum;
        const x87 height = part * along * high + start;
        if (step % per_picture == 0) {
            start = direction > 0 ? source.bottom : source.top;
            direction = direction > 0 ? -1 : 1;
            ++sum;
            along = 0;
        }
        set(i, float(height));
    }
    if (zge::begin(list.get())) {
        zge::use_texture(list.get(), texture);
        zge::place(list.get(), eye);
        add_passes();
        finish(eye, way, false);
        zge::end(list.get());
    }
    zge::draw(list.get());
    which = !which;
}
void SpriteStrip::draw_tiled(uint32_t camera, float, float, const Vector* from, const Vector* to) {
    if (count < 2) return;
    filled = vertices[which];
    const Matrix* const eye = matrix_of_camera(camera, 1);
    build(eye);
    if (from && to) turns = 1;
    const Vector way = between(points->place, points.get()[count - 1].place);
    if (zge::square_root(x87(way.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x) < kShortest) return;
    const float wide = float(kOne / x87(columns)), high = float(kOne / x87(int32_t(rows * source.repeats)));
    zge::DrawVertex* v = filled->vertex;
    uint32_t part = 0;
    float left = 0, top = 0;
    for (uint32_t i = 0; i < vertex_count - 3; i += 2) {
        if (part % source.repeats == 0) {
            const Start& s = starts.get()[i / 2];
            left = s.u;
            top = s.v;
            part = 0;
        }
        const float right = float(x87(wide) + left);
        const auto height = [&](uint32_t n) { return float(x87(n) * high + top); };
        v[0].u = v[3].u = right;
        v[1].u = v[2].u = left;
        v[0].v = v[1].v = height(part);
        ++part;
        v[2].v = v[3].v = height(part);
        v += 4;
    }
    if (zge::begin(list.get())) {
        zge::use_texture(list.get(), texture);
        zge::place(list.get(), eye);
        add_passes();
        finish(eye, way, true);
        zge::end(list.get());
    }
    zge::draw(list.get());
    which = !which;
}
} // namespace xmn::heroes
