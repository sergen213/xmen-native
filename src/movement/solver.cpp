#include "movement/solver.h"
#include "movement/rotations.h"
#include <algorithm>
#include <utility>

namespace xmn::movement {
namespace {
const float kOne = 1, kZero = 0, kHalf = 0.5f, kTiny = 1.1920929e-07f, kThousandth = 0.00100000005f;
bool goes_into(const Vector& speed, const Surface& s) {
    static const float kInto = -0.00100000005f;
    const x87 x = x87(speed.x) - s.speed.x, y = x87(speed.y) - s.speed.y, z = x87(speed.z) - s.speed.z;
    return !(z * s.plane.z + y * s.plane.y + x * s.plane.x >= kInto);
}
}
void Solver::sort() {
    const auto square = [](const Vector& v) { return x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z; };
    for (int32_t i = 0; i < count - 1; ++i)
        for (int32_t j = i + 1; j < count; ++j) {
            const Surface &a = *planes[i].surface, &b = *planes[j].surface;
            const auto rank = int32_t(a.priority), other = int32_t(b.priority);
            if (rank < other || (rank == other && square(b.speed) > square(a.speed))) continue;
            std::swap(planes[i], planes[j]);
        }
}
SurfaceTouch& Solver::touch_of(const Surface& s) const { return out->touches.get()[&s - in->surfaces.get()]; }
bool Solver::is_too_fast(const Vector& v) const {
    const Vector& most = in->most_speed;
    return !(zge::absolute(v.x) < most.x && zge::absolute(v.y) < most.y && zge::absolute(v.z) < most.z);
}

// Along one plane the speed towards it is lost; friction stops him when he does not slide fast enough.
void Solver::along_one(const Vector* wanted, const Surface& s, Vector* to) const {
    const Vector &n = s.plane, &up = in->up;
    x87 x = x87(wanted->x) - s.speed.x;
    float y = float(x87(wanted->y) - s.speed.y), z = float(x87(wanted->z) - s.speed.z), w = float(x87(wanted->w) - s.speed.w);
    const float into = float(x87(y) * n.y + x87(z) * n.z + x * n.x), square = float(x87(z) * z + x87(y) * y + x * x);
    const auto move = [&](const Vector& way, x87 far) {
        x = way.x * far + x;
        y = float(way.y * far + y);
        z = float(way.z * far + z);
        w = float(way.w * far + w);
    };
    move(n, -into);
    const x87 pressed = x87(into) * into;
    const auto stand = [&] { *to = s.speed; };

    const x87 extra = x87(z) * up.z + x87(y) * up.y + x * up.x > 0 ? s.extra_up : s.extra_down;
    if (extra > 0) {
        // What leads aside on a slope is stopped by the plain friction, the rest also by the extra one.
        Vector side = cross(up, n);
        float aside = 0;
        if (const x87 length = dot_zyx(side, side); length > kTiny) {
            const x87 k = kOne / zge::square_root(length);
            side = {float(side.x * k), float(side.y * k), float(side.z * k), float(k * kZero)};
            aside = float(x87(side.z) * z + x87(side.y) * y + side.x * x);
            if (x87(aside) * aside <= x87(s.friction) * s.friction * pressed) {
                const x87 back = -x87(aside);
                aside = 0;
                move(side, back);
            }
        }
        const x87 total = extra + s.friction;
        if (square - x87(aside) * aside - pressed <= total * total * pressed) {
            if (aside == 0) return stand();
            x = x87(side.x) * aside;
            y = float(x87(side.y) * aside);
            z = float(x87(side.z) * aside);
            w = float(x87(side.w) * aside);
        }
    } else if ((x87(s.friction) * s.friction + kOne) * pressed >= square) return stand();

    if (s.loss < kOne) {                           // he keeps a part of the speed that he has lost
        const x87 left = x87(z) * z + x87(y) * y + x * x;
        const float left_ = float(left);
        if (left >= kTiny && x87(square) * kThousandth < left_) {
            const x87 longer = zge::square_root(x87(square) / left_) * (kOne - x87(s.loss)) + s.loss;
            const float longer_ = float(longer);
            x = longer * x;
            y = float(x87(y) * longer_);
            z = float(x87(z) * longer_);
            w = float(x87(w) * longer_);
            const x87 back = -(x87(y) * n.y + x87(z) * n.z + x * n.x);
            const float back_ = float(back);
            x = back * n.x + x;
            y = float(x87(back_) * n.y + y);
            z = float(x87(back_) * n.z + z);
            w = float(x87(back_) * n.w + w);
        }
    }
    *to = {float(x + s.speed.x), float(x87(y) + s.speed.y), float(x87(z) + s.speed.z), float(x87(w) + s.speed.w)};
}
// Two planes leave the line in which they meet.
void Solver::along_two(const Vector* wanted, const Surface& a, const Surface& b, Vector* to) {
    const Vector &n = a.plane, &m = b.plane;
    const x87 way_x = x87(n.z) * m.y - x87(m.z) * n.y;
    Vector way{0, float(x87(m.z) * n.x - x87(n.z) * m.x), float(x87(n.y) * m.x - x87(n.x) * m.y), 0};
    const x87 length = x87(way.y) * way.y + x87(way.z) * way.z + way_x * way_x;
    if (!(length <= kTiny)) {
        const float k = float(kOne / zge::square_root(length));
        way = {float(way_x * k), float(x87(way.y) * k), float(x87(way.z) * k), 0};
        const x87 none = x87(k) * kZero;
        way.w = float(none);
        // A speed that both planes have, and nothing along the line but the mean of theirs.
        const x87 line_x = x87(n.z) * m.y - x87(m.z) * n.y, line_y = x87(m.z) * n.x - x87(n.z) * m.x;
        const float line_z = float(x87(n.y) * m.x - x87(n.x) * m.y);
        const x87 first_x = x87(way.z) * n.y - x87(way.y) * n.z;
        const float first_y = float(x87(way.x) * n.z - x87(way.z) * n.x), first_z = float(x87(way.y) * n.x - x87(way.x) * n.y);
        const x87 second_x = x87(way.y) * m.z - x87(way.z) * m.y;
        const float second_y = float(x87(way.z) * m.x - x87(way.x) * m.z), second_z = float(x87(way.x) * m.y - x87(way.y) * m.x);
        const float sum_y = float(x87(a.speed.y) + b.speed.y), sum_z = float(x87(a.speed.z) + b.speed.z);
        const float mean = float((x87(sum_y) * way.y + x87(sum_z) * way.z + (x87(b.speed.x) + a.speed.x) * way.x) * kHalf);
        const float of_b = float(dot_zyx(b.speed, m)), of_a = float(dot_zyx(a.speed, n));
        const float all_x = float(first_x * of_b + second_x * of_a + line_x * mean);
        const x87 all_y = x87(second_y) * of_a + x87(first_y) * of_b + line_y * mean, all_z = x87(first_z) * of_b + x87(line_z) * mean + x87(second_z) * of_a;
        const Vector shared{float(x87(all_x) * k), float(all_y * k), float(all_z * k), 0};
        if (!is_too_fast(shared)) {
            const x87 x = x87(wanted->x) - shared.x, y = x87(wanted->y) - shared.y, z = x87(wanted->z) - shared.z;
            const float square = float(x * x + z * z + y * y);
            const float upwards = float(x87(way.y) * in->up.y + x87(way.z) * in->up.z + x87(way.x) * in->up.x);
            x87 along = y * way.y + z * way.z + x * way.x;
            const x87 friction = x87(b.friction) + a.friction;
            const x87 extra = along * upwards > 0 ? x87(b.extra_up) + a.extra_up : x87(b.extra_down) + a.extra_down;
            const x87 holds = (extra * upwards + friction) * kHalf;
            const float loss = float((x87(b.loss) + a.loss) * kHalf);
            const x87 along_square = along * along;
            const float along_square_ = float(along_square);
            if ((x87(square) - along_square) * (holds * holds) >= along_square) {
                *to = {shared.x, shared.y, shared.z, float(none)};
                return;
            }
            if (loss < kOne && x87(square) * kThousandth < along_square_)
                along = along * (zge::square_root(square) * zge::absolute(kOne / along) * (kOne - x87(loss)) + loss);
            *to = {float(x87(way.x) * along + shared.x), float(x87(way.y) * along + shared.y), float(x87(way.z) * along + shared.z), float(x87(way.w) * along + none)};
            return;
        }
    }
    // They are nearly parallel: one after the other, the more important one last.
    sort();
    touch_of(b).dropped = 2;
    touch_of(a).dropped = 2;
    if (int32_t(b.priority) > int32_t(a.priority)) {
        along_one(to, a, to);
        along_one(wanted, b, to);
    } else {
        along_one(wanted, b, to);
        along_one(to, a, to);
    }
}
// Three planes leave one point: he moves as they do.
void Solver::along_three(const Vector* wanted, const Surface* a, const Surface* b, const Surface* c, bool sorts, Vector* to) {
    {
        const Vector &n = a->plane, &m = b->plane, &o = c->plane;
        const x87 first_x = x87(o.z) * m.y - x87(m.z) * o.y;
        const float first_y = float(x87(m.z) * o.x - x87(o.z) * m.x);
        const x87 first_z = x87(m.x) * o.y - x87(o.x) * m.y;
        const float second_x = float(x87(o.y) * n.z - x87(o.z) * n.y), second_y = float(x87(o.z) * n.x - x87(o.x) * n.z);
        const x87 second_z = x87(n.y) * o.x - x87(n.x) * o.y;
        const float third_x = float(x87(m.z) * n.y - x87(n.z) * m.y), third_y = float(x87(m.x) * n.z - x87(m.z) * n.x), third_z = float(x87(n.x) * m.y - x87(m.x) * n.y);
        const x87 volume = first_x * n.x + first_z * n.z + x87(first_y) * n.y;
        const float volume_ = float(volume);
        if (!(zge::absolute(volume) < kTiny)) {
            const x87 of_a = dot_zyx(a->speed, n), of_b = dot_zyx(b->speed, m), of_c = dot_zyx(c->speed, o);
            const float x = float(of_c * third_x + of_b * second_x + first_x * of_a), y = float(of_c * third_y + of_b * second_y + of_a * first_y);
            const x87 z = of_c * third_z + second_z * of_b + first_z * of_a, k = kOne / x87(volume_), none = k * kZero;
            const Vector shared{float(x * k), float(y * k), float(z * k), 0};
            if (!is_too_fast(shared)) {
                *to = {shared.x, shared.y, shared.z, float(none)};
                return;
            }
        }
    }
    if (sorts) {
        sort();
        a = planes[0].surface.get();
        b = planes[1].surface.get();
        c = planes[2].surface.get();
    }
    for (const Surface* const s : {a, b, c}) touch_of(*s).dropped = 1;
    along_two(wanted, *b, *a, to);
    along_two(to, *c, *a, to);
    along_two(to, *c, *b, to);
}
// Leaves only the planes that he would go through, and chooses the speed that goes through none of them.
void Solver::choose_speed() {
    const Vector* const wanted = &in->speed;
    Vector* const to = &out->speed;
    Vector tried;
    for (;;) {
        const int32_t before = count;
        switch (count) {
        case 1: return along_one(wanted, *planes[0].surface, to);
        case 2:
            along_one(wanted, *planes[1].surface, &tried);
            if (goes_into(tried, *planes[0].surface)) return along_two(wanted, *planes[1].surface, *planes[0].surface, to);
            *to = tried;
            planes[0] = planes[1];
            count = 1;
            return;
        case 3:
            along_one(wanted, *planes[2].surface, &tried);
            if (!goes_into(tried, *planes[0].surface) && !goes_into(tried, *planes[1].surface)) {
                *to = tried;
                planes[0] = planes[2];
                count = 1;
                return;
            }
            for (uint32_t i = 0; i < 2 && count == before; ++i) {
                along_two(wanted, *planes[2].surface, *planes[i].surface, &tried);
                if (goes_into(tried, *planes[1 - i].surface)) continue;
                planes[1 - i] = planes[1];         // the last one is always needed
                planes[1] = planes[2];
                count = 2;
            }
            if (count == before) return along_three(wanted, planes[0].surface.get(), planes[1].surface.get(), planes[2].surface.get(), true, to);
            break;
        case 4: {
            sort();
            for (uint32_t i = 0; i < 3 && count == before; ++i) {
                along_three(wanted, planes[(i + 1) % 3].surface.get(), planes[(i + 2) % 3].surface.get(), planes[3].surface.get(), false, &tried);
                if (goes_into(tried, *planes[i].surface)) continue;
                planes[i] = planes[2];
                planes[2] = planes[3];
                count = 3;
            }
            if (count != before) break;
            const Surface *const a = planes[0].surface.get(), *const b = planes[1].surface.get(), *const c = planes[2].surface.get(), *const d = planes[3].surface.get();
            tried = *wanted;
            along_three(&tried, a, b, c, false, &tried);
            along_three(&tried, a, b, d, false, &tried);
            along_three(&tried, a, c, d, false, &tried);
            along_three(&tried, b, c, d, false, &tried);
            *to = tried;
            // One has to go: the first of those that contradicted the most others.
            int32_t most = 0;
            for (const Plane& p : planes) most = std::max(most, int32_t(p.touch->dropped));
            for (Plane& p : planes)
                if (int32_t(p.touch->dropped) == most) {
                    p = planes[3];
                    break;
                }
            --count;
            for (int32_t i = 0; i < 3; ++i) planes[i].touch->dropped = 0;
            return;
        }
        default: return;
        }
    }
}
void solve(const SolverInput* in, SolverOutput* out) {
    static const float kShortest = 9.99999975e-05f;
    constexpr uint32_t kMostExact = 3;             // of a fourth one he may touch the plane again
    float left = in->seconds;
    out->speed = in->speed;
    out->place = in->place;
    Solver s{};
    s.in = {guest::to_guest(in)};
    s.out = {guest::to_guest(out)};
    SurfaceTouch* const touches = out->touches.get();
    for (int32_t i = 0; i < in->count; ++i) {
        touches[i].is_touched = touches[i].unknown_01 = 0;
        touches[i].seconds = touches[i].extra_distance = 0;
        touches[i].dropped = 0;
    }
    while (left >= 0) {
        float step = left;
        int32_t first = -1;
        for (int32_t i = 0; i < in->count; ++i) {
            bool stops = false;
            for (int32_t k = 0; k < std::min(s.count, int32_t(kMostExact)); ++k) stops |= s.planes[k].index == i;
            if (stops || touches[i].dropped) continue;
            const Surface& plane = in->surfaces.get()[i];
            const Vector& n = plane.plane;
            const x87 x = x87(out->speed.x) - plane.speed.x, y = x87(out->speed.y) - plane.speed.y, z = x87(out->speed.z) - plane.speed.z;
            const x87 towards = -(z * n.z + x * n.x + y * n.y);
            if (towards <= 0) continue;
            const float towards_ = float(towards);
            // His place when the plane is thought to stand still.
            const x87 back = -x87(s.seconds);
            const float back_ = float(back), at_x = float(back * plane.speed.x + out->place.x);
            const x87 at_y = x87(back_) * plane.speed.y + out->place.y, at_z = x87(back_) * plane.speed.z + out->place.z;
            x87 distance = at_z * n.z + x87(at_x) * n.x + at_y * n.y + n.w;
            if (distance <= kTiny) distance = kZero;
            distance = distance + touches[i].extra_distance;
            if (!(distance < x87(towards_) * step)) continue;
            step = float(distance / towards_);
            first = i;
        }
        if (step > kShortest) {
            const x87 now = x87(step) + s.seconds;
            s.seconds = float(now);
            left = float(x87(left) - step);
            Vector &p = out->place, &v = out->speed;
            p = {float(x87(step) * v.x + p.x), float(x87(step) * v.y + p.y), float(x87(step) * v.z + p.z), float(x87(step) * v.w + p.w)};
            for (int32_t i = 0; i < s.count; ++i) {
                SurfaceTouch& t = *s.planes[i].touch;
                t.seconds = float(x87(step) + t.seconds);
                t.is_touched = 1;
            }
            out->seconds = float(now);
            if (now > in->least_seconds) return;
        }
        if (first < 0) {
            out->seconds = in->seconds;
            return;
        }
        SurfaceTouch& t = touches[first];
        s.planes[s.count++] = {first, {guest::to_guest(in->surfaces.get() + first)}, {guest::to_guest(&t)}};
        const x87 extra = x87(t.extra_distance) + kTiny; // the next time he turns away a little earlier
        t.extra_distance = float(extra + extra);
        s.choose_speed();
    }
}
} // namespace xmn::movement
