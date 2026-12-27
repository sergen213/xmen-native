#include "heroes/lightning_strip.h"
#include "heroes/geometry.h"
#include "heroes/original.h"

namespace xmn::heroes {
using namespace original;
using namespace geometry;
struct SpriteStrip { uint8_t unknown_00[0x1c]; float unknown_1c[4]; uint32_t columns; };
namespace {
const float kLeast = 9.99999975e-06f, kOne = 1, kHalf = 0.5f;
struct Bits {                                      // one random number for all steps: each turns it further
    uint32_t bits = next_random();
    x87 at(uint32_t step) const { return x87(int32_t(std::rotl(bits, int(step)) & 0x7fffffff)) * 0x1p-31f; }
    x87 around_0(uint32_t step) const { const x87 v = at(step); return v + v - kOne; }
};
int32_t sign(float v) { return v > kLeast ? 1 : v < -kLeast ? -1 : 0; }
void step_back(float* v, float spread) { const x87 way = x87(sign(*v)) * spread; *v = float(*v - (way + way)); }
}
LightningStrip* new_lightning_strip() { return static_cast<LightningStrip*>(lightning_strips->take()); }
void free_lightning_strip(LightningStrip* s) {
    *reinterpret_cast<zge::AnyPtr*>(s) = lightning_strips->unused;
    lightning_strips->unused = {guest::to_guest(s)};
}
LightningStrip* LightningStrip::create(uint16_t count_, uint32_t unknown_2, uint32_t unknown_3, uint32_t unknown_4, uint32_t columns, uint32_t unknown_6, uint32_t unknown_7, float spread_, uint32_t unknown_9) {
    struct Size { Ptr<zge::ClassPool> pool; uint32_t most; };
    constexpr uint32_t kSizes = 3;
    count = count_;
    steps = {};
    pool = {};
    const Size* const sizes = guest::ptr<const Size>(kStepPools);
    for (uint32_t i = 0; i < kSizes; ++i) {
        if (count > sizes[i].most) continue;
        steps = {guest::to_guest(sizes[i].pool->take())};
        pool = sizes[i].pool;
        break;
    }
    points = {guest::to_guest(steps.get() + count)};
    zge::fill_bytes(steps.get(), 0, count * (sizeof(Step) + sizeof(Point)));
    spread = spread_;
    choose_steps();
    SpriteStrip* const s = new_sprite_strip();
    strip = {guest::to_guest(s ? make_sprite_strip(s, count, 1, 2, unknown_6, unknown_7, unknown_3, unknown_4, 1, unknown_2, 1, unknown_9) : nullptr)};
    const StackObject<SpriteSource> source;       // the original sets nothing but the columns
    source->columns = columns;
    set_sprite_source(strip.get(), source.get(), points.get(), count, 0, 0);
    port::garbage(strip->unknown_1c, sizeof strip->unknown_1c);
    prepare_sprite_strip(strip.get());
    width = 0.0299999993f;
    from = to = {};
    wide_now = high_now = length = unknown_ac = 0;
    wide = high = 1;
    faded_ends = 0;
    flags = 0;
    alpha = 255;
    return this;
}
void LightningStrip::destroy() {
    zge::ClassPool* const p = pool.get();
    *reinterpret_cast<zge::AnyPtr*>(steps.get()) = p->unused;
    p->unused = {guest::to_guest(steps.get())};
    if (SpriteStrip* const s = strip.get()) {
        destroy_sprite_strip(s);
        free_sprite_strip(s);
    }
}
void LightningStrip::set_width(float w) {
    static const float kThinnest = 9.99999975e-05f;
    if (w > kThinnest) width = w;
}
void LightningStrip::set_color(const uint32_t* color) {
    if (!color) return;
    set_sprite_color(strip.get(), color);
    alpha = float(*color >> 24);
}
void LightningStrip::set_ends(const Vector* from_, const Vector* to_) {
    put(&from, *from_);
    put(&to, *to_);
}
void LightningStrip::set_faded_ends(uint32_t n) { faded_ends = uint8_t(std::min(n, uint32_t((count - 1) / 2))); }
void LightningStrip::draw(uint32_t a, uint32_t b, uint32_t c) {
    if (strip) draw_sprite_strip(strip.get(), a, high_now, spread, b, c);
}
void LightningStrip::choose_steps() {
    static const float kUneven = 0.200000003f, kUnevenHalf = 0.100000001f, kWanders = 0.75f;
    const uint32_t last = uint32_t(count) - 1;
    const float part = float(kOne / x87(int32_t(last)));
    Step* const s = steps.get();
    const Bits uneven;
    s[0].along = 0;
    uint32_t i = 1;
    for (; int32_t(i) < int32_t(last); ++i) s[i].along = float((uneven.at(i) * kUneven + x87(int32_t(i)) - kUnevenHalf) * part);
    s[i].along = 1;
    // It wanders for three quarters of the way and then finds back to the middle.
    const int16_t turn = int16_t(int64_t(x87(int32_t(count)) * kWanders));
    s[0].x = s[0].y = 0;
    const Bits aside, above;
    const float most = flags & OnlyBelow && !(flags & OnlyAbove) ? 0 : 1, least = flags & OnlyAbove ? 0 : -1;
    for (i = 1; int32_t(i) < turn; ++i) {
        s[i].x = float(aside.around_0(i) * spread + s[i - 1].x);
        if (s[i].x > most || s[i].x < least) step_back(&s[i].x, spread);
        s[i].y = float(above.around_0(i) * spread + s[i - 1].y);
        if (zge::absolute(s[i].y) > kOne) step_back(&s[i].y, spread);
    }
    for (i = uint16_t(turn); int32_t(i) < int32_t(last); ++i) {
        s[i].x = float(s[i - 1].x - aside.at(i) * x87(sign(s[i - 1].x)) * spread);
        if (flags & OnlyAbove && s[i].x < 0) s[i].x = float(x87(spread) + spread + s[i].x);
        s[i].y = float(s[i - 1].y - above.at(i) * x87(sign(s[i - 1].y)) * spread);
    }
    s[uint16_t(i)].x = s[uint16_t(i)].y = 0;
}
uint32_t LightningStrip::place_points(float seconds, float at, uint32_t grows) {
    static const float kShortest = 0.00100000005f;
    Vector way = between(from, to);
    const x87 distance = zge::square_root(x87(way.y) * way.y + x87(way.x) * way.x + x87(way.z) * way.z);
    length = float(distance);
    if (distance < kShortest) return 0;
    scale(&way, kOne / distance);
    Vector side;
    if (flags & (OnlyAbove | OnlyBelow)) side = cross(way, up);
    else if (kOne - zge::absolute(way.z) < kShortest) side = {0, 1, 0, 0};
    else {
        side = cross(way, {0, 0, 1, 0});
        make_unit(&side);
    }
    Vector other = cross(side, way);
    make_unit(&other);
    if (flags & Unfolds) {
        const x87 part = x87(at) / seconds * kHalf + kHalf;
        wide_now = float(part * wide);
        high_now = float(part * high);
    } else {
        wide_now = wide;
        high_now = high;
    }
    if (grows) {
        wide_now = float(x87(length) * wide_now);
        high_now = float(x87(length) * high_now);
    }
    scale(&other, wide_now);
    scale(&side, high_now);
    scale(&way, length);
    for (uint32_t i = 0; i < count; ++i) {
        Point& p = points.get()[i];
        const Step& s = steps.get()[i];
        const uint32_t to_end = count - i - 1, near = std::min(i, to_end);
        p.width = width;
        p.alpha = near < faded_ends ? float(x87(int32_t(near)) / x87(int32_t(faded_ends)) * alpha) : alpha;
        const auto place = [&](float x, float y, float along, float start) { return (x * s.x + y * s.y) + (along * s.along + start); };
        p.place = {place(other.x, side.x, way.x, from.x), place(other.y, side.y, way.y, from.y), place(other.z, side.z, way.z, from.z), 0};
    }
    return 1;
}
} // namespace xmn::heroes
