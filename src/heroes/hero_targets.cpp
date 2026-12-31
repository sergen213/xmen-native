// What heroes see, aim at and touch.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/memory.h"
#include "zge/runtime_types.h"
#include <algorithm>

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void* cast(Entity* e, addr type) { return zge::dynamic_cast_to(e, kEntityType, type); }
Entity* entity_at(Collidable* c) { return guest::ptr<Entity>(entity_of(c)); }
// Whatever has physical properties of its own can say that Iceman flies through it.
bool stops_iceman(addr body) {
    constexpr uint32_t kStopsIceman = 4;
    const uint32_t properties = properties_of_group(object_behind(body));
    return !properties || zge::has_property(properties, 1, kStopsIceman);
}
Collidable* outermost(Collidable* c) {
    while (Collidable* const parent = c->parent.get()) c = parent;
    return c;
}
struct AimTuning {
    static constexpr Tuning<float> box{0x8c65c0}, cone{0x8c65d8}, beyond{0x8c65f0}, gravity{0x8cc310};
};
float dot(const Vector& a, const Vector& b) { return a.z * b.z + (a.y * b.y + a.x * b.x); }
}

// ---- physics ---------------------------------------------------------------------------------------------------------------------
void meet_ice_wall(uint8_t* phantom, Collidable* c) {
    if (!c || c->kind != Collidable::Body || !c->owner()) return;
    if (Entity* const e = entity_at(c); e && cast(e, type_of(Kind::Destructible))) return;
    if (stops_iceman(c->owner())) add_to_phantom(phantom, c);
}
void add_ray_hit(NearestHit* collector, Collidable* c, const RayHit* hit) {
    if (!(hit->distance < collector->hit.distance)) return;
    Collidable* const whole = outermost(c);
    if (whole->kind != Collidable::Body || !whole->owner() || !tells_touch(whole->owner())) return;
    if (cast(entity_at(whole), type_of(Kind::Destructible)) || !stops_iceman(whole->owner())) return;
    collector->hit = *hit;
    collector->what = guest::to_guest(whole);
    collector->least = hit->distance;       // farther ones do not count any more
}
void find_ledge(void*, LedgeQuery* q) {
    constexpr uint32_t kGrinding = 0xd, kLedge = 5;
    const uint32_t about = properties_of_shape(object_behind(q->other.get()));
    if (!about) return;
    const uint32_t properties = guest::ref<uint32_t>(about + 0x67); // not aligned in the file
    if (!properties) return;
    for (uint32_t i = 0; i < guest::ref<uint16_t>(properties + 0xe); ++i)
        if (zge::flag_property(zge::property(properties, i), 2, kGrinding) == kLedge) {
            q->found = 1;
            return;
        }
}
uint32_t is_visible(Iceman* i, Entity* target) {
    const StackObject<Vector> there, here;
    if (auto* const t = static_cast<Targetable*>(cast(target, kTargetableType))) t->read_place(there.get());
    else read_position(target, there.get());
    read_bone_place(i, "Neck"_id, here.get());
    const StackObject<Ray> ray;
    ray->from = {here->x, here->y, here->z, 0};
    ray->to = {there->x, there->y, there->z, 0};
    ray->filter = 0xe;
    const StackObject<RayHits> hits;
    make_ray_hits(hits.get());
    cast_ray(physics(), ray.get(), hits.get());
    const uint32_t count = uint32_t(hits->found.count);
    uint32_t visible = 1;
    if (count) sort_ray_hits(hits.get());
    for (uint32_t k = 0; k < count; ++k) {
        Collidable* const c = hits->found.data.get()[k].what.get();
        const Entity* const e = entity_at(c);
        if (e == i || (!e && (c->kind != Collidable::Body || !c->owner()))) continue;
        visible = e == target;
        break;
    }
    hits->end();
    return visible;
}
// Somebody whom the hero holds is not in the way of his capsule: the bodies of `e` join what it ignores, or leave that list. `Fits` is how
// many the list takes before it needs memory; `then` is done while it still has it.
namespace {
template <uint32_t Fits, class Then> void ignore_bodies_of(Hero* h, Entity* e, bool ignore, Then then) {
    struct Room { PhysicsArray<addr> bodies; addr room[Fits]; };
    const port::Temporary<Room> r;
    r->bodies = {{guest::to_guest(&r->room[0])}, 0, 0x80000000 | Fits};
    port::virtual_call<void>(e, 100, &r->bodies);
    for (int32_t i = 0; i < r->bodies.count; ++i) {
        const addr body = r->bodies.data.get()[i];
        auto* const capsule = port::virtual_call<Capsule*>(h, 59);
        if (ignore) {
            ignore_body(capsule, body);
            continue;
        }
        auto& ignored = capsule->ignored;
        for (int32_t k = 0; k < ignored.count; ++k)
            if (ignored.data.get()[k] == body) {
                ignored.data.get()[k] = ignored.data.get()[--ignored.count];
                break;
            }
    }
    then();
    free_array(r->bodies);
}
}
void share_bodies(Hero* h, Entity* e, uint8_t with) {
    set_held(e, with);
    ignore_bodies_of<8>(h, e, !with, [] {});
}

// The finishers of Wolverine have functions of their own: room for four bodies, and the body is held again only after it has left the list.
void let_through(Entity* e, Hero* h) {
    set_held(e, 0);
    ignore_bodies_of<4>(h, e, true, [] {});
}
void release_body_of(Hero* h, Entity* e) {
    ignore_bodies_of<4>(h, e, false, [e] { set_held(e, 1); });
}
void clear_ignored_bodies(Hero* h) { port::virtual_call<Capsule*>(h, 59)->ignored.count = 0; }

void add_modifier(CameraBehaviour* b, CameraModifier* m) {
    auto& running = b->modifiers;
    if (running.count == int32_t(running.room & 0x3fffffff)) grow_array(&running, 4);
    running.data.get()[running.count++] = keep(m);
    port::virtual_call<void>(m, 5, b);
}

// ---- throwing somebody at somebody --------------------------------------------------------------------------------------------------
// Looks in a cone for the nearest one who can be hit, and turns the speed so that a ballistic throw ends a little behind him.
uint32_t aim_throw(const Vector* from, const Vector* way, const Vector* speed, Vector* to) {
    static const float kHalf = 0.5f, kPerDegree = 182.044449f, kPerUnit = 9.58738019e-05f, kOne = 1, kShort = 0.00100000005f;
    static const volatile float kMinus = -1;
    const float half = float(x87(float(AimTuning::box)) * kHalf);
    const int16_t angle = int16_t(int32_t(float(x87(float(AimTuning::cone)) * kPerDegree)));
    const float cosine = float(zge::cosine(float(x87(int32_t(angle)) * kPerUnit)));
    const Vector start{from->x, from->y, from->z, 0}, ahead{way->x, way->y, way->z, 0};
    const Vector middle{ahead.x * half + start.x, ahead.y * half + start.y, ahead.z * half + start.z, 0};
    const StackObject<zge::Box> box;
    *box = {{-half + middle.x, -4 + middle.y, -half + middle.z, 0}, {half + middle.x, 1 + middle.y, half + middle.z, 0}};
    const port::Temporary<PhysicsArray<Pair>> pairs;
    *pairs = {{}, 0, 0x80000000};
    find_in_box(physics(), box.get(), &*pairs);

    float nearest = 1e8f;
    Vector target{};
    uint32_t found = 0;
    const int32_t count = pairs->count;
    for (int32_t i = 0; i < count; ++i) {
        const addr c = zge::owner_of_collidable(pairs->data.get()[i].collidable);
        if (!c || !guest::ref<uint32_t>(c)) continue;
        const Vector place = place_of(c);
        Entity* const e = entity_at(guest::ptr<Collidable>(c));
        if (!e || (!cast(e, kDamageableType) && !cast(e, type_of(Kind::Fighter)))) continue;
        const Vector d{place.x - start.x, place.y - start.y, place.z - start.z, place.w - start.w};
        const float distance = dot(d, d);
        if (!(distance < nearest) || !(distance > kHalf)) continue;
        const float estimate = zge::inverse_root_estimate(distance);
        const float inverse = 0.5f * estimate * (3 - distance * estimate * estimate);
        const Vector unit{inverse * d.x, inverse * d.y, inverse * d.z, 0};
        if (!(x87(kOne) - cosine < dot(unit, ahead))) continue;
        nearest = distance;
        target = place;
        found = 1;
    }
    if (found) {
        const Vector v{speed->x, speed->y, speed->z, 0};
        const x87 inverse = x87(kOne) / zge::square_root_sse(dot(v, v));
        Vector d{target.x - start.x, 0, target.z - start.z, 0};
        const float distance = zge::square_root_sse(dot(d, d));
        const x87 fall = zge::square_root(x87(float(AimTuning::beyond)) + nearest) * float(AimTuning::gravity);
        const x87 rise = kMinus * inverse * v.y;
        const x87 slope = rise * (inverse * v.z);
        const x87 factor = zge::square_root(fall / (slope + slope));
        if (distance > kShort) {
            const float part = float(x87(kOne) / distance);
            d = {part * d.x, 0 * part, part * d.z, 0};
        }
        const float along = v.z, shrink = float(inverse), grow = float(factor);
        *to = {grow * (shrink * (0 + along * d.x)), grow * (shrink * (v.y + along * d.y)), grow * (shrink * (0 + along * d.z)), to->w};
    }
    free_array(*pairs);
    return found;
}

// ---- Nightcrawler -------------------------------------------------------------------------------------------------------------------
TargetPictures* TargetPictures::construct(Nightcrawler* n) {
    table = kTargetPicturesTable;
    hero = keep(n);
    target = {};
    auto* const first = static_cast<ScreenPicture*>(zge::operator_new(sizeof(ScreenPicture)));
    reticule = keep(first ? first->create(guest::ptr<const char>(kReticuleText)) : nullptr);
    auto* const second = static_cast<ScreenPicture*>(zge::operator_new(sizeof(ScreenPicture)));
    tired = keep(second ? second->create(guest::ptr<const char>(kTiredReticuleText)) : nullptr);
    return this;
}
TargetPictures* TargetPictures::destroy(uint32_t release) {
    table = kTargetPicturesTable;
    for (const auto& picture : {reticule, tired})
        if (ScreenPicture* const p = picture.get()) {
            p->destroy();
            zge::operator_delete(p);
        }
    table = kEntityListenerTable;
    if (release & 1) zge::operator_delete(this);
    return this;
}
void TargetPictures::show(uint32_t* t) {
    target = keep(t);
    if (t) {
        const StackObject<Vector> place;
        port::virtual_call<void>(t, 3, place.get());
        reticule->show_from_camera(place.get(), 0xff);
    } else reticule->hide();
    tired->hide();
}
// His way goes on where the camera looks, but level.
void update_nightcrawler_look(Nightcrawler* n, float seconds) {
    static const float kZero = 0;
    constexpr uint8_t kKeepsAxes = 0x10;
    const Frame frame = Frame::aligned(0xa0, 32);
    frame.inside(0, [&] { n->move_phantom(); });
    const Vector& now = n->mover->place;
    Vector* const place = frame.local<Vector>(0x10);
    *place = {now.x, now.y, now.z, 0};
    frame.next_call(2);
    set_phantom_place(guest::ptr<uint8_t>(at(n, 0xf90)), place, 0);
    frame.next_call(3);
    show_move(n, seconds, 1);
    frame.next_call(1);
    port::virtual_call<void>(n, 90, seconds);
    frame.inside(1, [&] { n->refresh_animation(seconds); });
    if (!(at<uint8_t>(n->commands.get(), 0x614) & kKeepsAxes)) {
        Matrix* const view = frame.local<Matrix>(0x60);
        frame.next_call(1);
        port::virtual_call<void>(n->player->view.get(), 14, view);
        const Vector ahead = view->row[2];
        Matrix& m = *frame.local<Matrix>(0x20);
        const x87 none = x87(ahead.y) * kZero;
        m.row[0] = {float(ahead.z - none), float(x87(ahead.x) * kZero - x87(ahead.z) * kZero), float(none - ahead.x), 0};
        m.row[1] = {0, 1, 0, 0};
        const x87 length = zge::square_root(x87(m.row[0].y) * m.row[0].y + x87(m.row[0].z) * m.row[0].z + x87(m.row[0].x) * m.row[0].x);
        if (length <= kZero) {
            const Vector ones{1, 1, 1, 1};
            zge::normalize(&m.row[0], &ones);
        } else {
            const x87 part = 1 / length;
            for (float* const f : {&m.row[0].x, &m.row[0].y, &m.row[0].z}) *f = float(*f * part);
        }
        const Vector &across = m.row[0], &up = m.row[1];
        m.row[2] = {float(x87(across.y) * up.z - x87(across.z) * up.y), float(x87(up.x) * across.z - x87(up.z) * across.x), float(x87(up.y) * across.x - x87(up.x) * across.y), 0};
        m.row[3] = {0, 0, 0, 1};
        frame.inside(1, [&] { n->remember_axes(&m); });
    }
    n->animation_done = 0;
    float& left = at<float>(n->mover.get(), 0x598);
    const x87 rest = x87(left) - seconds;
    left = rest < 0 ? 0 : float(rest);
}
void Nightcrawler::take_health(float amount) {
    constexpr uint32_t kVibrates = 0x20;
    const x87 rest = health.current() - amount;
    const float left = rest < 0 ? 0 : float(health.current() - amount);
    set_health(left);
    const StackObject<Vector> middle;
    port::virtual_call<void>(this, 32, middle.get());
    const PadSettings& pad = pads()[commands->pad];
    if (pad.flags & kVibrates) vibrate(pad.device, 0, 37500, 400, 0);
    play_scene("Nightcrawler_LoseHealth"_id);
    const float part = health.maximum() == 0 ? 0 : float(amount / health.maximum());
    cry(sounds, part, position(), 0);
    restart_steps(health.current() > 0);
    shadow_flags |= WasHurt;
}
const Matrix* frame_of_grab(GrabTarget* g) { return frame_of_node(g->node); }
} // namespace xmn::heroes
