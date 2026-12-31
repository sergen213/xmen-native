#include "heroes/trail_element.h"
#include "effects/definitions.h"
#include "heroes/original.h"
#include "zge/memory.h"
#include <algorithm>
#include <cstring>

namespace xmn::heroes {
namespace {
constexpr uint32_t kFewestPoints = 2, kMostKept = 64;
const float kOne = 1.0f, kPerSpacing = -60.0f, kShortestStep = 0.01f, kNothing = 1e-05f;

void clear(StripPoint& p, float width) {
    std::memset(&p.place, 0, sizeof p.place);
    p.width = width;
}
bool nothing(float v) { return zge::float_absolute(v) < kNothing; }
}

StripPoint* TrailRing::next() {
    if (++cursor >= capacity) cursor = 0;
    return cursor == newest_read ? nullptr : places.get() + cursor;
}

TrailElement* TrailElement::create(const void* from) {
    zge::VfxElement::create(from);
    table = original::kTrailElementTable;
    const auto& d = *reinterpret_cast<const effects::TrailDefinition*>(part()->definition.get());
    max_length = d.max_length;
    min_length = d.min_length;
    const float spacing = kOne <= d.spacing ? d.spacing : kOne;
    // As many as 60ths of the spacing fit into the longest way, and one more.
    capacity = 1u - uint32_t(zge::whole_towards_zero(x87(max_length) / spacing * kPerSpacing));
    ring = {};
    count = write = 0;
    point_count = std::max(d.points, kFewestPoints);
    const float step = float(x87(min_length) / x87(capacity));
    min_step = kShortestStep <= step ? step : kShortestStep;
    start_width = d.start_width;
    end_width = d.end_width;
    shrink = d.shrink;
    last[0] = last[1] = last[2] = last[3] = 0;
    capacity = std::max(std::min(capacity, kMostKept), point_count);
    auto* const r = static_cast<TrailRing*>(zge::operator_new(sizeof(TrailRing)));
    r->unused_04 = r->capacity = capacity;          // without memory the original stops here too
    r->newest_read = r->newest = r->cursor = 0;
    r->places = keep(static_cast<StripPoint*>(zge::operator_new(capacity * sizeof(StripPoint))));
    ring = keep(r);
    r->cursor = r->newest;
    clear(r->places.get()[r->cursor], 0);
    while (StripPoint* const p = r->next()) clear(*p, 0);
    r->unused_04 = 0;
    points = keep(static_cast<StripPoint*>(zge::operator_new(point_count * sizeof(StripPoint))));
    for (uint32_t i = 0; i < point_count; ++i) clear(points.get()[i], start_width);
    SpriteStrip* const made = new_sprite_strip();
    strip = keep(made ? made->create(point_count, SpriteStrip::Stretched, SpriteStrip::Flags(SpriteStrip::Fades | 2), d.passes, d.turns, 1, 1, 0, d.texture, 1, nullptr)
                      : nullptr);
    source = {0, d.picture_right, 0, d.picture_bottom, uint32_t(0)};
    std::memcpy(&source.repeats, &d.repeats, sizeof source.repeats);
    for (size_t i = 0; i < 4; ++i) color[i] = uint8_t(zge::whole_towards_zero(d.color[i]));
    strip->set_color(reinterpret_cast<const uint32_t*>(color));
    return this;
}

void TrailElement::update(float seconds) {
    if (!part()->is_on()) return;
    update_modifiers(seconds);
    port::Temporary<Matrix> place;
    port::virtual_call<void>(this, 12, &*place);
    const Vector& here = place->row[3];
    const float x = here.x, y = here.y, z = here.z;
    const float dx = float(x87(x) - last[0]), dy = float(x87(y) - last[1]), dz = float(x87(z) - last[2]);
    const x87 moved = zge::square_root(x87(dz) * dz + x87(dy) * dy + x87(dx) * dx);
    const float way = float(moved);
    if (moved < min_step) return;
    last[0] = x, last[1] = y, last[2] = z;

    TrailRing* const r = ring.get();
    StripPoint& newest = r->places.get()[write];
    if (count == capacity) length = float(x87(length) - newest.width);
    newest.place.x = x, newest.place.y = y, newest.place.z = z;
    newest.width = way;
    length = float(x87(way) + length);
    if (count < capacity) ++count;
    r->newest_read = write;
    r->newest = write;
    write = write == 0 ? capacity - 1 : write - 1;
    if (count < 2) return;

    length = length < max_length ? length : max_length;
    if (nothing(way)) length = float(x87(length) - x87(seconds) * shrink);
    length = length <= min_length ? min_length : length;
    if (nothing(length)) return;

    // The drawn points lie at even distances along the way, from the newest place backwards.
    const float step = float(x87(length) / x87(int32_t(point_count - 1)));
    r->cursor = r->newest;
    StripPoint* at = r->places.get() + r->cursor;
    StripPoint* const out = points.get();
    out[0].place.x = at->place.x, out[0].place.y = at->place.y, out[0].place.z = at->place.z;
    StripPoint* next = r->next();
    if (!next) return;
    float section = at->width, covered = section, distance = step;
    const float width_step = float((x87(end_width) - start_width) / x87(point_count - 1));
    uint32_t used = 1;
    for (uint32_t i = 1; i < point_count; ++i) {
        while (covered < distance && used < count) {
            at = next;
            next = r->next();
            section = at->width;
            covered = float(x87(covered) + section);
            ++used;
        }
        StripPoint& p = out[i];
        if (nothing(section) || used == count) {
            p.place.x = at->place.x, p.place.y = at->place.y, p.place.z = at->place.z;
            p.width = end_width;
        } else {
            port::Temporary<Vector> towards;
            towards->x = float(x87(next->place.x) - at->place.x);
            towards->y = float(x87(next->place.y) - at->place.y);
            towards->z = float(x87(next->place.z) - at->place.z);
            const x87 l = zge::square_root(x87(towards->z) * towards->z + x87(towards->y) * towards->y + x87(towards->x) * towards->x);
            x87 forwards;
            if (l <= 0) {
                port::Temporary<Vector> ones;
                ones->x = ones->y = ones->z = ones->w = 1.0f;
                zge::normalize(&*towards, &*ones);
                forwards = towards->z;
            } else {
                const x87 per = x87(kOne) / l;
                towards->x = float(x87(towards->x) * per);
                towards->y = float(x87(towards->y) * per);
                forwards = per * towards->z;
            }
            const x87 along = x87(section) - covered + distance;
            towards->x = float(x87(towards->x) * along);
            towards->y = float(x87(towards->y) * along);
            towards->z = float(forwards * along);
            p.place.x = float(x87(towards->x) + at->place.x);
            p.place.y = float(x87(towards->y) + at->place.y);
            p.place.z = float(x87(towards->z) + at->place.z);
            p.width = float(x87(i) * width_step + start_width);
        }
        distance = float(x87(distance) + step);
    }
}

void TrailElement::draw() {
    if (!part()->is_on()) return;
    const uint32_t camera = *original::current_camera;
    if (strip->set_source(&source, points.get(), point_count, 0, 0)) strip->draw_stretched(camera);
}

void TrailElement::end_trail() {
    table = original::kTrailElementTable;
    if (TrailRing* const r = ring.get()) {
        zge::operator_delete(r->places.get());
        zge::operator_delete(r);
    }
    zge::operator_delete(points.get());
    if (SpriteStrip* const s = strip.get()) {
        s->destroy();
        free_sprite_strip(s);
    }
    zge::VfxElement::end();
}
TrailElement* TrailElement::release(uint32_t how) {
    end_trail();
    if (how & 1) {
        auto& pool = guest::ref<zge::ClassPool>(original::kTrailElementPool);
        *reinterpret_cast<zge::AnyPtr*>(this) = pool.unused;
        pool.unused = {guest::to_guest(this)};
    }
    return this;
}
} // namespace xmn::heroes
