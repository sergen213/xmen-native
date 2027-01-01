#include "world/aiming.h"
#include "world/rays.h"
#include "zge/physics_world.h"
#include "world/paths.h"
#include "world/entity.h"
#include "world/entity_life.h"
#include "world/sights.h"
#include "world/movement_tools.h"
#include "zge/runtime_types.h"
#include <cstring>
#include <utility>

namespace xmn::world {
namespace {
using original::BodyPlace;
constexpr Vec kUp{0, 1, 0, 0}, kRight{1, 0, 0, 0}, kAhead{0, 0, 1, 0};
Vec cross(const Vec& a, const Vec& b) {
    return {float(x87(a.y) * b.z - x87(b.y) * a.z), float(x87(a.z) * b.x - x87(b.z) * a.x), float(x87(a.x) * b.y - x87(b.x) * a.y), 0};
}
void put(Vec& to, const Vec& v) { to.x = v.x, to.y = v.y, to.z = v.z; }
bool is_parallel(float cosine) { return near_zero(float(absolute(cosine) - x87(1))); }
void normalize_xyz(Vec& v) { normalize(v, root(squared_xyz(v.x, v.y, v.z))); }
x87 radians(float degrees) { return angle_steps(degrees * x87(kStepsPerDegree)) * x87(kRadiansPerStep); }
x87 tangent(x87 v) {
    x87 one;
    asm volatile("fptan" : "=t"(one), "=u"(v) : "0"(v) : "fpsr");
    return v;
}
x87 clamped(x87 v, float most) {                           // between 0 and most
    if (!((v < most ? v : x87(most)) > 0)) return 0;
    return v < most ? v : x87(most);
}
}

// ---- directions
void basis_with_up(Matrix* to, const Vec* direction) {
    Vec up = *direction;
    normalize_xyz(up);
    put(to->up, up);
    const float slope = to->up.y * x87(kRight.y) + kRight.z * x87(up.z) + up.x * x87(kRight.x);
    put(to->right, is_parallel(slope) ? kAhead : kRight);
    to->forward = cross(to->right, to->up);
    normalize_xyz(to->forward);
    to->right = cross(to->up, to->forward);
}
void level_basis(Matrix* to, const Vec* direction) {
    Vec& forward = to->forward;
    put(forward, *direction);
    normalize_xyz(forward);
    const float slope = forward.x * x87(kUp.x) + kUp.z * x87(forward.z) + forward.y * x87(kUp.y);
    put(to->up, is_parallel(slope) ? kRight : kUp);
    to->right = cross(to->up, forward);
    normalize_xyz(to->right);
    forward = cross(to->right, to->up);
}
void random_place_around(Vec* to, const Vec* center, float radius) {
    const float part = x87(int32_t(next_random() & 0x7fffffff)) * 0x1p-31f;
    Vec v;
    zge::random_vector(reinterpret_cast<zge::Vector*>(&v));
    const x87 length = root(v.z * x87(v.z) + v.x * x87(v.x) + v.y * x87(v.y));
    x87 z;
    if (length <= 0) {
        normalize(v, length);
        z = v.z;
    } else {
        const x87 factor = 1 / length;
        v.x = v.x * factor;
        v.y = v.y * factor;
        z = v.z * factor;
    }
    const x87 distance = part * x87(radius);
    const float y = distance * v.y, ahead = z * distance;
    to->x = v.x * distance + center->x;
    to->y = y + x87(center->y);
    to->z = ahead + x87(center->z);
}
void face(void* entity, const Vec* place, uint32_t level) {
    AIEntity* const e = static_cast<AIEntity*>(entity);
    Local<Matrix> looks;
    Vec here;
    if (const Vec* const p = e->call<const Vec*>(13)) put(here, *p);
    e->transform(&*looks);
    Local<Vec> way;
    *way = difference(*place, here);
    if (level) across(&*way, &looks->up, &*way);
    const float length = length_zyx(*way);
    if (near_zero(length)) return;
    const x87 factor = 1 / x87(length);
    way->x = way->x * factor, way->y = way->y * factor, way->z = way->z * factor;
    basis_along(&*looks, &*way);
    e->call<void>(3, &*looks);
}
int turn_towards(Vec* to, const Vec* from, const Vec* towards, float degrees) {
    Vec a{from->x, from->y, from->z, 0}, b{towards->x, towards->y, towards->z, 0};
    normalize_xyz(a);
    normalize(b, root(b.y * x87(b.y) + b.z * x87(b.z) + b.x * x87(b.x)));
    const float cosine = b.z * x87(a.z) + b.y * x87(a.y) + b.x * x87(a.x);
    const x87 between = int16_t(zge::angle_of_cosine(cosine)) * x87(kDegreesPerStep);
    const float angle = between;
    if (between <= degrees) {
        put(*to, b);
        return 0;
    }
    if (degrees <= 0 || near_zero(degrees)) {
        put(*to, a);
        return !near_zero(angle);
    }
    Vec up, right;                                         // up is the axis
    if (!near_zero(float(1 - absolute(cosine)))) {
        up = cross(a, b);
        normalize(up, root(squared_zyx(up.x, up.y, up.z)));
        right = cross(a, up);
        if (right.z * x87(b.z) + right.y * x87(b.y) + b.x * x87(right.x) < 0) degrees = degrees * x87(-1);
    } else {
        if (near_zero(a.x) && near_zero(a.y)) up = {a.z, a.y, a.x, 0};
        else up = {a.y, a.x, a.z, 0};
        right = cross(a, up);
    }
    *to = {};
    zge::rotate_y(reinterpret_cast<zge::Vector*>(to), reinterpret_cast<const zge::Vector*>(&kAhead), angle_steps(degrees * x87(kStepsPerDegree)));
    const x87 x = to->x, y = to->y, z = to->z;
    to->x = x * right.x + y * up.x + z * a.x;
    to->y = right.y * x + y * up.y + z * a.y;
    to->z = right.z * x + y * up.z + z * a.z;
    return 1;
}
void rotate_about(Vec* to, const Vec* v, const Vec* axis, float degrees) {
    const float angle = radians(degrees);
    const float cosine = zge::cosine(angle);
    const x87 sine = zge::sine(angle);
    const float rest = 1 - x87(cosine);
    const float xy = axis->y * x87(axis->x) * rest, sz = sine * axis->z;
    const float xz = axis->z * x87(axis->x) * rest, sy = sine * axis->y;
    const float x = (axis->x * x87(axis->x) * rest + cosine) * v->x + 0.0f + (xy - x87(sz)) * v->y + (sy + x87(xz)) * v->z;
    const float yz = axis->y * x87(axis->z) * rest, sx = sine * axis->x;
    const x87 y = (axis->y * x87(axis->y) * rest + cosine) * v->y + ((sz + x87(xy)) * v->x + 0.0f) + (yz - x87(sx)) * v->z;
    const x87 z = (xz - x87(sy)) * v->x + 0.0f + (sx + x87(yz)) * v->y + (axis->z * x87(axis->z) * rest + cosine) * v->z;
    to->x = x, to->y = y, to->z = z;
}

// Where a shot of constant speed meets a target of constant velocity: the time t with |target + velocity t - from| = speed t.
void lead_target(const Shot* shot, Vec* to) {
    const Vec &p = shot->target, &v = shot->velocity, &s = shot->from;
    const auto arrive = [&](x87 seconds) {
        to->x = v.x * seconds, to->y = v.y * seconds, to->z = v.z * seconds;
        to->x = p.x + x87(to->x), to->y = to->y + x87(p.y), to->z = p.z + x87(to->z);
    };
    const auto square = [](float a) { return a * x87(a); };
    const float c2 = square(shot->speed);
    const float twice = (-square(v.x) + -square(v.y) + -square(v.z) + c2) * 2;
    if (!near_zero(twice)) {
        const x87 sx = square(s.x), sy = square(s.y), sz = square(s.z), px = square(p.x), py = square(p.y), pz = square(p.z);
        const float vx = square(v.x), vy = square(v.y), vz = square(v.z);
        const float sy_c = sy * c2, px_c = px * c2, py_c = py * c2, pz_c = c2 * pz;
        const float of_from = sz * c2 + sy_c + sx * c2;
        const float vz_sz = v.z * x87(s.z), vy_sy = v.y * x87(s.y), vy_py = v.y * x87(p.y), px_sx = p.x * x87(s.x), vz_pz = v.z * x87(p.z);
        const float pz_sz = p.z * x87(s.z), sy_py = s.y * x87(p.y);
        // The discriminant, multiplied out. The order of the terms decides about the last bits.
        x87 d = x87(pz_c) + py_c + px_c + of_from;
        const auto add = [&](x87 term) { d += term + term; };
        const auto subtract = [&](x87 term) { d -= term + term; };
        d -= vz * sy;
        d -= vy * px;
        d -= vx * sz;
        d -= sz * vy;
        d -= py * vx;
        d -= py * vz;
        d -= vx * sy;
        d -= sx * vy;
        d -= pz * vy;
        add(vz_sz * x87(v.x) * s.x);
        add(vy_sy * x87(v.x) * s.x);
        add(v.z * x87(v.y) * p.z * p.y);
        subtract(v.z * x87(v.y) * s.z * p.y);
        subtract(vy_py * x87(v.x) * s.x);
        subtract(vz_sz * x87(v.x) * p.x);
        subtract(vy_sy * x87(v.x) * p.x);
        add(vy_py * x87(v.x) * p.x);
        add(v.z * x87(v.y) * s.z * s.y);
        add(px_sx * x87(vy));
        subtract(vz_pz * x87(v.y) * s.y);
        add(pz_sz * x87(vy));
        add(pz_sz * x87(vx));
        add(sy_py * x87(vz));
        add(sy_py * x87(vx));
        subtract(px_sx * x87(c2));
        subtract(pz_sz * x87(c2));
        subtract(sy_py * x87(c2));
        add(vz_pz * x87(v.x) * p.x);
        subtract(vz_pz * x87(v.x) * s.x);
        add(px_sx * x87(vz));
        d -= sx * vz;
        d -= pz * vx;
        d -= px * vz;
        if (const float discriminant = d; !(discriminant < 0)) {
            x87 r = root(absolute(discriminant));
            const float b = (v.z * x87(p.z) + v.y * x87(p.y) + v.x * x87(p.x) - v.x * x87(s.x) - v.y * x87(s.y) - v.z * x87(s.z)) * 2;
            r += r;
            const x87 part = 1 / x87(twice);
            const float later = (b + r) * part;
            const x87 sooner = (b - r) * part;
            if (!(later < 0) && !(sooner < 0)) return arrive(later < sooner ? x87(later) : sooner);
            if (!(later < 0)) return arrive(later);
            if (!(sooner < 0)) return arrive(sooner);
        }
    }
    if (near_zero(shot->speed)) return put(*to, p);
    to->x = p.x - x87(s.x);
    to->y = p.y - x87(s.y);
    const x87 z = p.z - x87(s.z);
    to->z = z;
    arrive(root(to->x * x87(to->x) + to->y * x87(to->y) + z * z) / shot->speed);
}
int is_on_screen(const Vec* place) {
    struct Point { float x, y; };
    void* const camera = port::virtual_call<zge::SceneObject*>(guest::ptr(original::camera()), 6)->target.get();
    port::Temporary<Point> at;
    if (!original::on_screen_place(camera, place, &at->x, 0)) return 0;
    return !(absolute(at->x) > 0.899999976f) && !(absolute(at->y) > 0.899999976f);
}
x87 follow_path(addr path, const Vec* place, uint32_t* segment, Vec* last_place, float jump) {
    const x87 x = place->x - x87(last_place->x), y = place->y - x87(last_place->y), z = place->z - x87(last_place->z);
    put(*last_place, *place);
    const bool jumped = root(z * z + x * x + y * y) > jump;
    if (jumped) *segment = nearest_segment(path_at(path), place);
    const float at = progress_near(path_at(path), place, segment);
    if (jumped) return at;
    const Vec& there = path_place(path, at);
    const float dx = there.x - x87(place->x);
    const x87 dy = there.y - x87(place->y), dz = there.z - x87(place->z);
    if (!(root(dz * dz + dy * dy + dx * x87(dx)) > jump)) return at;
    *segment = nearest_segment(path_at(path), place);
    return progress_near(path_at(path), place, segment);
}

// ---- what is there
void* entity_of_place(addr at) {
    const auto& place = guest::ref<BodyPlace>(at);
    if (place.kind != BodyPlace::OfPhantom || !place.owner()) return zge::entity_behind(guest::ptr<void>(at));
    const int kind = original::kind_of_phantom(place.owner());
    return kind == original::PhantomOfEntity || kind == original::ProxyPhantom ? original::entity_of_phantom(place.owner()) : nullptr;
}
namespace {
struct Box { Vec low, high; };
// The bodies and phantoms whose own boxes touch this one.
class Touching {
    port::Temporary<original::PhysicsArray> pairs_;
    original::PlacePair* items() const { return reinterpret_cast<original::PlacePair*>(pairs_->items.get()); }
public:
    explicit Touching(const void* box) {
        *pairs_ = {{}, 0, 0x80000000};
        original::find_in_box(guest::to_guest(zge::physics_world()), box, &*pairs_);
    }
    ~Touching() { if (!(pairs_->room & 0x80000000)) original::release_physics(pairs_->items.value, (pairs_->room & 0x3fffffff) * sizeof(original::PlacePair)); }
    int32_t count() const { return pairs_->count; }
    BodyPlace* operator[](int32_t i) const { return guest::ptr<BodyPlace>(zge::owner_of_collidable(items()[i].second)); }
    void drop(int32_t i) { items()[i] = items()[--pairs_->count]; }
};
bool is_strange_phantom(const BodyPlace& p) {
    if (p.kind != BodyPlace::OfPhantom || !p.owner()) return false;
    const int kind = original::kind_of_phantom(p.owner());
    return kind != original::PhantomOfEntity && kind != original::ProxyPhantom;
}
float sum_yxz(float x, float y, float z) { return z + (y + x); } // as the vector instructions add
float squared_yxz(const Vec& v) { return sum_yxz(v.x * v.x, v.y * v.y, v.z * v.z); }
bool dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
bool refuses(Accepts accepts, void* entity, void* context) {
    return accepts && !port::Original<uint8_t(void*, void*)>::call(accepts, port::Convention::Cdecl, entity, context);
}
} // namespace

// Adds to `push` what keeps it off every other that stands close and before it, the hero excepted; the closer, the stronger.
void keep_off_others(AIEntity* e, Vec* push) {
    Local<Vec> way;
    const Vec& wanted = e->velocity_wanted;
    moves::put(*way, wanted);
    normalize(*way, root(squared_xyz(wanted.x, wanted.y, wanted.z)));
    const float margin = original::ally_distance();
    Vec mine{};
    if (const Vec* const place = port::virtual_call<const Vec*>(e, 13)) moves::put(mine, *place);
    Local<Box> box;
    box->low = {mine.x + -margin, mine.y + -margin, mine.z + -margin, -margin};
    box->high = {mine.x + margin, mine.y + margin, mine.z + margin, margin};
    const Touching near(&*box);
    const int32_t count = near.count();
    Vec theirs = mine;                             // kept from the one before when one has no place
    for (int32_t i = 0; i < count; ++i) {
        BodyPlace* const touched = near[i];
        if (!touched) continue;
        void* const other = entity_of_place(guest::to_guest(touched));
        const bool hero = original::cast<void>(other, original::kCharacterType) != nullptr;
        if (!other || hero || other == e) continue;
        if (const Vec* const place = port::virtual_call<const Vec*>(other, 13)) moves::put(theirs, *place);
        Local<Vec> from;
        from->x = float(x87(mine.x) - theirs.x), from->y = float(x87(mine.y) - theirs.y), from->z = float(x87(mine.z) - theirs.z);
        float nearness = 1;
        if (is_nowhere(*from)) from->x = 0, from->y = 0, from->z = 1;
        else nearness = float(1 / normalize(*from, root(squared_zyx(from->x, from->y, from->z))));
        if (x87(way->z) * from->z + x87(way->y) * from->y + x87(way->x) * from->x > 0) continue;
        const x87 by = x87(original::ally_push()) * nearness;
        moves::scale(*from, by);
        push->x = from->x + push->x, push->y = from->y + push->y, push->z = from->z + push->z;
    }
}
uint8_t is_blocked(const Vec* from, const Vec* direction, float length, uint32_t phantoms_too, Vec* to, const void* entity) {
    constexpr uint32_t kRayLayer = 4, kPhantom = 2;
    Vec way{};
    const x87 size = root(squared_xyz(direction->x, direction->y, direction->z));
    if (size <= 0) {
        const Vec ones{1, 1, 1, 1};
        zge::normalize(reinterpret_cast<zge::Vector*>(&way), reinterpret_cast<const zge::Vector*>(&ones));
    } else {
        const x87 factor = 1 / size;
        way.x = factor * direction->x;
        way.y = factor * direction->y;
        way.z = factor * direction->z;
    }
    const x87 reach_x = way.x * x87(length);
    const float reach_y = way.y * x87(length), reach_z = way.z * x87(length);
    Local<Ray> ray;
    *ray = {};
    ray->from = {from->x, from->y, from->z, 0};
    ray->to = {float(reach_x + from->x), float(reach_y + x87(from->y)), float(reach_z + x87(from->z)), 0};
    ray->filter = entity ? guest::ref<uint32_t>(guest::to_guest(entity) + 0xd60) << 16 | kRayLayer : 0;
    Local<RayHit> hit;
    *hit = {};
    hit->part = 1;
    original::cast_ray_nearest(zge::physics_world(), &*ray, &*hit);
    if (!hit->body || (guest::ptr<original::BodyPlace>(hit->body)->kind == kPhantom && !uint8_t(phantoms_too))) return 0;
    if (!to) return 1;
    const x87 x = way.x * x87(hit->part), y = way.y * x87(hit->part);
    const float z = way.z * x87(hit->part);
    to->x = x, to->y = y, to->z = z;
    to->x = x + from->x;
    to->y = y + from->y;
    to->z = z + x87(from->z);
    return 1;
}
namespace {
constexpr float kWorst = -9999, kFar = 1e8f;
// The two ends of the view, at least `half` apart in every direction.
void widen(float& low, float& high, float half) {
    const x87 length = absolute(float(low - x87(high)));
    if (low > high) std::swap(low, high);
    if (!(length < half)) return;
    const x87 more = (half - length) * 0.5f;
    low = low - more;
    high = more + high;
}
}
void* choose_victim(const Vec* eye, const Vec* direction, float range, float degrees, uint32_t by, uint32_t what, float* distance, void* without, Accepts accepts, void* context) {
    const Vec lift{0, -original::victim_height(), 0, 0};
    Local<Vec> from;                                       // a little higher
    *from = {eye->x, float(eye->y - x87(0.200000003f)), eye->z, 0};
    const float most = range * x87(range), angle = radians(degrees);
    const float least_cosine = zge::cosine(angle), half = tangent(angle) * range;
    float best = kWorst;
    void* found = nullptr;
    Vec way{direction->x, direction->y, direction->z, 0};
    const x87 length = root(squared_xyz(way.x, way.y, way.z));
    x87 z;
    if (length <= 0) {
        normalize(way, length);
        z = way.z;
    } else {
        const x87 factor = 1 / length;
        way.x = factor * direction->x;
        way.y = factor * direction->y;
        z = factor * direction->z;
    }
    const x87 reach = half + x87(range);
    way.y = way.y * reach;
    way.z = z * reach;
    Local<Box> box;
    box->low = {eye->x, eye->y, eye->z, 0};
    box->high = {float(way.x * reach + eye->x), float(way.y + x87(eye->y)), float(way.z + x87(eye->z)), 0};
    widen(box->low.x, box->high.x, half);
    widen(box->low.y, box->high.y, half);
    widen(box->low.z, box->high.z, half);
    const Touching touching(&*box);
    for (int32_t i = 0, count = touching.count(); i < count; ++i) {
        const BodyPlace* const place = touching[i];
        if (!place || !place->shape) continue;
        const Vec at = place->transform->position;
        if (is_strange_phantom(*place)) continue;
        void* const entity = entity_of_place(guest::to_guest(place));
        if (!entity || entity == without) continue;
        const Vec to{at.x + lift.x - eye->x, at.y + lift.y - eye->y, at.z + lift.z - eye->z, 0};
        const float squared = squared_yxz(to);
        if (squared > most) continue;
        const float estimate = zge::inverse_root_estimate(squared);
        const float part = 0.5f * estimate * (3.0f - squared * estimate * estimate);
        const float cosine = sum_yxz(part * to.x * direction->x, part * to.y * direction->y, part * to.z * direction->z);
        if (cosine < least_cosine) continue;
        if (refuses(accepts, entity, context)) return entity;
        if (what & Choice::Seen && is_blocked(&*from, direction, range, 0, nullptr, nullptr)) continue;
        const auto fits = [&] {
            if (what & Choice::Enemies)
                if (AIEntity* const enemy = original::cast<AIEntity>(entity, original::kAIEntityType); enemy && !dead(enemy)) return true;
            if (what & Choice::Destructibles && original::cast<void>(entity, original::kDestructibleType)) return true;
            return what & Choice::Buttons && original::cast<void>(entity, original::kButtonType);
        };
        if (!fits()) continue;
        const x87 score = by == Choice::Nearest ? kFar - x87(squared) : by == Choice::Straightest ? x87(cosine) : 0;
        if (!(score > best)) continue;
        best = score;
        found = entity;
        if (distance) *distance = root(absolute(squared));
    }
    return found;
}
void* find_victim(const Vec* eye, const Vec* direction, float range, float degrees, uint32_t by, uint32_t what, float* distance, void* without) {
    return choose_victim(eye, direction, range, degrees, by, what, distance, without, 0, nullptr);
}
void* find_accepted(const Vec* eye, const Vec* direction, float range, float degrees, void* without, Accepts accepts, void* context) {
    return choose_victim(eye, direction, range, degrees, Choice::Nearest, Choice::Enemies | Choice::Destructibles | Choice::Buttons, nullptr, without, accepts, context);
}
void* nearest_enemy_in_view(void* viewer, const Vec* place, float radius, float height, float degrees, Accepts accepts, void* context) {
    const x87 half = height * x87(0.5f);
    Local<Box> box;
    box->low = {float(place->x - x87(radius)), float(place->y - half), float(place->z - x87(radius)), 0};
    box->high = {float(place->x + x87(radius)), float(half + place->y), float(place->z + x87(radius)), 0};
    const Touching touching(&*box);
    float best = kWorst;
    void* found = nullptr;
    for (int32_t i = 0; i < touching.count(); ++i) {
        const BodyPlace* const there = touching[i];
        if (!there || !there->shape) continue;
        const Vec at = there->transform->position;
        if (is_strange_phantom(*there)) continue;
        void* const entity = entity_of_place(guest::to_guest(there));
        if (!entity) continue;
        AIEntity* const enemy = original::cast<AIEntity>(entity, original::kAIEntityType);
        if (!enemy || dead(enemy)) continue;
        // The height was probably to be left out, but the mask of the original takes z.
        const float squared = squared_yxz({at.x - place->x, at.y - place->y, 0, 0});
        if (radius * x87(radius) < squared) continue;
        Local<Vec> room;
        const Vec way = *target_local_direction(target_manager(), &*room, viewer, enemy);
        const x87 angle = degrees_between(way.x, way.z);
        if (angle > degrees || angle < -degrees) continue;
        if (refuses(accepts, entity, context)) return entity;
        const x87 score = kFar - x87(squared);
        if (!(score > best)) continue;
        best = score;
        found = entity;
    }
    return found;
}
int room_in_physics(const void* box, uint32_t filter, uint32_t by_shape, const void* shape_place, void* without) {
    const addr world = guest::to_guest(zge::physics_world());
    const Touching touching(box);
    void* const layers = zge::dynamic_cast_to(guest::ptr(original::filter_of_world(world)), original::kCollisionFilterType, original::kGroupFilterType);
    for (int32_t i = 0, count = touching.count(); i < count; ++i) {
        const BodyPlace* const place = touching[i];
        if (!place) continue;
        port::Temporary<uint32_t> collide;
        if (!*original::layers_collide(layers, reinterpret_cast<uint8_t*>(&*collide), filter, place->filter)) continue;
        const addr at = guest::to_guest(place);
        const auto is_trigger = [](void* entity) { return original::cast<void>(entity, original::kTriggerType) != nullptr; };
        if (place->kind == BodyPlace::OfPhantom) {
            if (is_strange_phantom(*place)) continue;
            void* const entity = entity_of_place(at);
            if (entity && entity != without && !is_trigger(entity)) return 0;
            continue;
        }
        const addr body = place->body();
        if (!body || (!by_shape && original::body_is_fixed(body))) continue;
        void* const entity = entity_of_place(at);
        if (is_trigger(entity) || (entity && entity == without)) continue;
        if (!original::body_is_fixed(body) || !shape_place) return 0;
        Local<TouchedPlaces> touched;
        Local<original::CollisionInput> input;
        TouchedPlaces::construct(&*touched);
        *input = original::collision_input_of(world);
        original::collect_touched(guest::ptr(world), shape_place, &*input, &*touched);
        bool touches = false;
        for (int32_t k = 0; k < touched->count && !touches; ++k) touches = touched->items.get()[k].place == at;
        TouchedPlaces::destruct(&*touched);
        if (touches) return 0;
    }
    return 1;
}

// ---- explosions
namespace {
constexpr uint32_t kWhereToHit = 0x17b87cc;                // message: fills in the place
constexpr Vec kUpwards{0, -1, 0, 0};
struct Blast { const Vec& center; float radius, most; };
// Turns `to`, the way from the center, into a direction; its length.
x87 distance_of(Vec& to, float squared) {
    if (near_zero(squared)) {
        put(to, kUpwards);
        return 0;
    }
    return root(absolute(squared));
}
void hit_victim(const Blast& b, const BodyPlace* place, AIEntity* entity, void* victim, Damage* d, Push* own, float force, bool force_fades, bool damage_fades) {
    if (!d->push) d->push = guest::to_guest(own);          // stays there for the next victims
    Push* const push = guest::ptr<Push>(d->push);
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the victim is the same object, and the caller found one
    if (!entity->call<int>(8, kWhereToHit, push))
        if (const Vec* const p = entity->call<const Vec*>(13)) put(push->place, *p);
    Vec& way = push->direction;
    way.x = push->place.x - x87(b.center.x), way.y = push->place.y - x87(b.center.y), way.z = push->place.z - x87(b.center.z);
    const float squared = squared_xyz(way.x, way.y, way.z);
    if (squared > b.most) return;
    if (!push->touched) push->touched = guest::to_guest(place);
    const x87 distance = distance_of(way, squared);
    if (!near_zero(squared)) {
        const x87 factor = 1 / distance;
        way.x = way.x * factor, way.y = way.y * factor, way.z = way.z * factor;
    }
    const x87 part = clamped(b.radius - distance, b.radius) / b.radius;
    const x87 strength = force_fades ? force * part : x87(force);
    push->force.x = strength * way.x, push->force.y = strength * way.y, push->force.z = strength * way.z;
    if (damage_fades) d->amount = part * d->amount;
    port::virtual_call<void>(victim, 0, d, 0);
}
void push_body(const Blast& b, addr body, float force, bool fades) {
    const Vec there = original::place_of_motion(body);
    Vec way{float(there.x - x87(b.center.x)), float(there.y - x87(b.center.y)), 0, 0};
    const x87 z = there.z - x87(b.center.z);
    way.z = z;
    const x87 squared = z * way.z + way.y * x87(way.y) + way.x * x87(way.x);
    if (squared > b.most) return;
    const float distance = distance_of(way, float(squared));
    if (!near_zero(float(squared))) {
        const x87 factor = 1 / x87(distance);
        way.x = way.x * factor, way.y = way.y * factor, way.z = way.z * factor;
    }
    if (fades) force = clamped(b.radius - x87(distance), b.radius) / b.radius * force;
    if (near_zero(force)) return;
    original::wake_body(body);
    Local<Vec> impulse;
    *impulse = {force * way.x, force * way.y, force * way.z, 0};
    original::wake_body(body);
    original::apply_impulse(body, &*impulse);
}
}
void TouchedPlaces::construct(TouchedPlaces* c) {
    c->table = original::kPairCollectorTable;
    c->items = to_ptr(c->own);
    c->count = 0;
    c->room = 0x80000000 | 16;                             // the memory is its own
    c->stops = 0;
}
void TouchedPlaces::destruct(TouchedPlaces* c) {
    c->table = original::kPairCollectorTable;
    if (!(c->room & 0x80000000)) original::release_physics(c->items.value, (c->room & 0x3fffffff) * uint32_t(sizeof(Item)));
    c->table = original::kPairCollectorBaseTable;
}
void* clear_push(void* push) {
    *static_cast<Push*>(push) = {};
    static_cast<Push*>(push)->always_minus_1 = -1;
    return push;
}
void explode(const Vec* center, float radius, Damage* d, float force, uint32_t hurts_owner, uint32_t force_fades, uint32_t damage_fades) {
    constexpr uint32_t kUntouched = 6;                     // layer
    const Blast blast{*center, radius, float(radius * x87(radius))};
    Local<Box> box;
    box->low = {-radius + center->x, -radius + center->y, -radius + center->z, -radius};
    box->high = {radius + center->x, radius + center->y, radius + center->z, radius};
    Local<Push> own;
    Touching touching(&*box);
    for (int32_t i = 0; i < touching.count();)
        if ((touching[i]->filter & 0xffff) == kUntouched) touching.drop(i);
        else ++i;
    for (int32_t i = 0, count = touching.count(); i < count; ++i) {
        const BodyPlace* const place = touching[i];
        void* const entity = entity_of_place(guest::to_guest(place));
        if (!hurts_owner && entity && entity == d->from.get()) continue;
        if (void* const victim = original::cast<void>(entity, original::kDamageableType)) {
            clear_push(&*own);
            hit_victim(blast, place, static_cast<AIEntity*>(entity), victim, d, &*own, force, force_fades, damage_fades);
        } else if (const addr body = place->body(); body && !original::body_is_fixed(body) && original::kind_of_motion(body) != original::kKeyframed) push_body(blast, body, force, force_fades);
    }
}

// ---- small ones
const char* file_name(const char* path) {
    const char* const slash = std::strrchr(path, '/') ? std::strrchr(path, '/') : std::strrchr(path, '\\');
    return slash ? slash + 1 : path;
}
addr play_director(uint32_t name, uint32_t stays) {
    struct Effect { uint8_t unknown_00[0x3c]; uint32_t goes; };
    const addr definition = original::find_effect(name);
    if (!definition) return 0;
    const addr effect = original::construct_effect(original::effect_memory(0xb0), definition, 1);
    guest::ref<Effect>(effect).goes = !stays;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
    return effect;
}
addr mesh_of_model(zge::SceneObject* o) {
    return o->kind() == zge::SceneObject::Model && o->target.get() ? original::mesh_of_skeleton(o->target.value) : 0;
}
void* emitter_of_object(zge::SceneObject* o) { return o->kind() == zge::SceneObject::Emitter ? o->target.get() : nullptr; }
} // namespace xmn::world
