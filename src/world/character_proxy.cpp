#include "world/program.h"
#include "world/character_proxy.h"
#include "zge/physics_world.h"
#include "world/aiming.h"
#include "world/movement.h"
#include "zge/runtime_types.h"
#include <algorithm>

namespace xmn::world {
namespace {
namespace old = original;
using old::BodyPlace, old::FoundPoint, old::PlaneOfProxy, old::PointCollector;
constexpr uint32_t kRoom = 0x3fffffff, kOwnMemory = 0x80000000; // of a list of Havok; the second: not from the heap
constexpr uint32_t kTouched = 0x17b87a5;                   // message
struct Touch { float speed; Ptr<SceneEntity> by; };

int32_t index_of(const old::PhysicsArray& list, addr what) {
    for (int32_t i = 0; i < list.count; ++i) if (list.items.get()[i] == what) return i;
    return -1;
}
template <class T> void release_list(Ptr<T> items, uint32_t room) {
    if (!(room & kOwnMemory)) old::release_physics(items.value, (room & kRoom) * sizeof(T));
}
void set_tables(CharacterProxy* p) {
    p->table = old::kCharacterProxyTable;
    p->body_listener = old::kProxyBodyListenerTable;
    p->phantom_listener = old::kProxyPhantomListenerTable;
}
ProxyListener* listener_of(addr inner) { return guest::ptr<ProxyListener>(inner - addr(offsetof(ProxyListener, listener))); }
addr* inner_of(ProxyListener* l) { return l ? &l->listener : nullptr; }
void tell_touched(SceneEntity* who, float speed, SceneEntity* by) {
    port::Temporary<Touch> touch;
    *touch = {speed, to_ptr(by)};
    port::virtual_call<uint32_t>(who, 8, kTouched, &*touch);
}
// How fast the capsule and the body come together at a plane.
float approach(const PlaneOfProxy& plane, addr body, const Vec& velocity) {
    const Vec &middle = old::middle_of_body(body), &speed = old::velocity_of_motion(body), &turn = old::turn_of_motion(body);
    const float x = plane.place.x - middle.x, y = plane.place.y - middle.y, z = plane.place.z - middle.z;
    const float along_x = (turn.y * z - turn.z * y + speed.x - velocity.x) * plane.normal.x;
    const float along_y = (turn.z * x - turn.x * z + speed.y - velocity.y) * plane.normal.y;
    const float along_z = (turn.x * y - turn.y * x + speed.z - velocity.z) * plane.normal.z;
    return along_z + (along_y + along_x);
}
} // namespace

// ---- what a search finds
void begin_collector(PointCollector* c, addr proxy) {
    c->table = old::kPointCollectorTable;
    c->early_out = 3.40282347e+38f;
    c->items = to_ptr(c->own);
    c->count = 0;
    c->room = kOwnMemory | 8;
    c->proxy = proxy;
}
void end_collector(PointCollector* c) { release_list(c->items, c->room); }
void destruct_collector(PointCollector* c) {
    end_collector(c);
    c->table = old::kCollectorTable;
}
void collect_point(PointCollector* c, const FoundPoint* found) {
    if (CharacterProxy::takes(guest::ptr<CharacterProxy>(c->proxy), found)) old::add_point(c, found);
}
void collect_closest_point(old::ClosestCollector* c, const FoundPoint* found) {
    if (CharacterProxy::takes(guest::ptr<CharacterProxy>(c->proxy), found)) old::add_closest_point(c, found);
}

// ---- the capsule
CharacterProxy* CharacterProxy::construct(CharacterProxy* p, const old::ProxyInfo* info, SceneEntity* entity) {
    old::construct_plain_proxy(p, info);
    set_tables(p);
    p->ignored = {to_ptr(p->own_ignored), 0, kOwnMemory | 8};
    p->entity = to_ptr(entity);
    p->shape_offset = {};
    if (auto* const listener = guest::ptr<ProxyListener>(old::proxy_listener())) ProxyListener::join(listener, p);
    p->is_casting = 0;
    return p;
}
void CharacterProxy::destruct(CharacterProxy* p) {
    set_tables(p);
    if (auto* const listener = guest::ptr<ProxyListener>(old::proxy_listener())) ProxyListener::leave(listener, p);
    release_list(p->ignored.items, p->ignored.room);
    old::destruct_plain_proxy(p);
}
CharacterProxy* CharacterProxy::destroy(CharacterProxy* p, uint32_t with_memory) {
    constexpr uint32_t kBodies = 0x31;                     // the kind of memory
    destruct(p);
    if (with_memory & 1) old::release_physics_block(guest::to_guest(p), p->bytes, kBodies);
    return p;
}
void CharacterProxy::step(CharacterProxy* p, const old::StepInfo* info, const Vec* gravity) {
    Local<PointCollector> start, way;
    begin_collector(&*way, guest::to_guest(p));
    begin_collector(&*start, guest::to_guest(p));
    port::call_at_depth(port::AlignedFrame(16, 0x370).depth(16));
    old::slide(p, info, gravity, &*start, &*way);
    end_collector(&*start);
    end_collector(&*way);
}
void CharacterProxy::cast(CharacterProxy* p, const Vec* way, PointCollector* found) {
    p->is_casting = 1;
    old::cast_plain_proxy(p, way, found);
    p->is_casting = 0;
}
uint32_t CharacterProxy::casts(CharacterProxy* p) { return p->is_casting; }
uint32_t CharacterProxy::takes(CharacterProxy* p, const FoundPoint* found) {
    const addr place = old::outer_place(found->other);
    if (old::is_mere_area(guest::ptr<BodyPlace>(place))) return 0;
    return index_of(p->ignored, place) < 0;
}
void CharacterProxy::ignore(CharacterProxy* p, BodyPlace* place) {
    const addr what = guest::to_guest(place);
    if (index_of(p->ignored, what) < 0) {
        if (uint32_t(p->ignored.count) == (p->ignored.room & kRoom)) old::grow_array(&p->ignored, 4);
        p->ignored.items.get()[p->ignored.count] = what;
        ++p->ignored.count;
    }
    forget(p, place);
}
void CharacterProxy::forget(CharacterProxy* p, BodyPlace* place) {
    const uint8_t kind = place->kind;
    if (kind != BodyPlace::OfBody && kind != BodyPlace::OfPhantom) return;
    const addr owner = place->owner();
    if (!owner) return;
    for (int32_t i = p->plane_count - 1; i >= 0; --i) {
        PlaneOfProxy* const planes = p->planes.get();
        const auto& touched = guest::ref<BodyPlace>(planes[i].touched);
        if (touched.kind == kind && touched.owner() == owner) planes[i] = planes[--p->plane_count];
    }
    old::PhysicsArray& owners = kind == BodyPlace::OfBody ? p->bodies : p->phantoms;
    if (index_of(owners, owner) < 0) return;
    if (kind == BodyPlace::OfBody) old::remove_body_listener(owner, &p->body_listener);
    else old::remove_overlap_listener(owner, &p->phantom_listener);
    const int32_t i = index_of(owners, owner);
    --owners.count;
    owners.items.get()[i] = owners.items.get()[owners.count];
}
void CharacterProxy::find_ground(CharacterProxy* p, addr* shape, uint32_t* part, const Vec* up, float least) {
    const Vec direction = *up;
    x87 best = -1;
    *shape = 0;
    *part = 0xffffffff;
    const PlaneOfProxy* const planes = p->planes.get();
    for (int32_t i = 0; i < p->plane_count; ++i) {
        const auto& touched = guest::ref<BodyPlace>(planes[i].touched);
        if (!touched.body()) continue;
        const Vec& normal = planes[i].normal;
        const float slope = normal.z * direction.z + (normal.y * direction.y + normal.x * direction.x);
        if (!(slope > best) || slope < least) continue;
        best = slope;
        *shape = touched.shape;
        *part = planes[i].part;
    }
}
int CharacterProxy::ground_lies_below(CharacterProxy* p, float distance) {
    constexpr int kNoGround = 2;
    const Vec& up = old::middle_offset();
    const Vec& place = guest::ref<Matrix>(p->phantom + 0x70).position;
    Local<old::CastInput> input;
    Local<PointCollector> found;
    input->to = {place.x + distance * -up.x, place.y + distance * -up.y, place.z + distance * -up.z, place.w + distance * -0.0f};
    input->most_overlap = 0.00999999978f;
    input->start_distance = p->keep_distance + x87(0.100000001f);
    begin_collector(&*found, guest::to_guest(p));
    port::call_at_depth(port::AlignedFrame(16, 0x200).depth(16));
    old::cast_shape(zge::physics_world(), old::shape_place_of(p->phantom), &*input, &*found, 0);
    const bool lies = std::any_of(found->items.get(), found->items.get() + std::max(found->count, 0), [](const PlaneOfProxy& f) { return ground_kind(&f) != kNoGround; });
    end_collector(&*found);
    return lies;
}

// ---- the listener
ProxyListener* ProxyListener::construct(ProxyListener* l) {
    old::construct_entity_base(&l->entity);
    l->entity.table = old::kProxyListenerTable;
    l->listener = old::kProxyListenerInnerTable;
    for (Pair& pair : l->pairs) pair = {};
    l->pair_count = 0;
    return l;
}
ProxyListener* ProxyListener::destroy(ProxyListener* l, uint32_t with_memory) {
    l->listener = old::kPlainProxyListenerTable;
    old::destruct_entity(l);
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
void ProxyListener::join(ProxyListener* l, CharacterProxy* p) { old::add_proxy_listener(guest::to_guest(p), inner_of(l)); }
void ProxyListener::leave(ProxyListener* l, CharacterProxy* p) { old::remove_proxy_listener(guest::to_guest(p), inner_of(l)); }
uint32_t ProxyListener::message(ProxyListener* l, uint32_t what, void* data) {
    if (what != 0) return 0;
    update(l, *static_cast<const float*>(data));
    return 1;
}
void ProxyListener::update(ProxyListener* l, float dt) {
    constexpr x87 kRemembered = 1;                         // seconds
    float& now = old::clock_of_proxies();
    now = dt + x87(now);
    for (uint32_t i = 0; i < l->pair_count; ++i)
        if (l->pairs[i].time + kRemembered < now) l->pairs[i--] = l->pairs[--l->pair_count];
}
void ProxyListener::hear_of_planes(addr self, const Planes* planes, const old::ProxyMotion* motion) {
    ProxyListener* const l = listener_of(self);
    for (int32_t i = 0; i < planes->count; ++i) {
        const PlaneOfProxy& plane = planes->items.get()[i];
        const addr body = guest::ref<BodyPlace>(plane.touched).body();
        if (!body || !old::body_tells_touch(body)) continue;
        SceneEntity* const toucher = static_cast<SceneEntity*>(entity_of_place(plane.own));
        SceneEntity* const touched = static_cast<SceneEntity*>(entity_of_place(plane.touched));
        if (!toucher || !touched) continue;
        const Pair* const end = l->pairs + l->pair_count;
        if (std::any_of(static_cast<const Pair*>(l->pairs), end, [&](const Pair& p) { return p.toucher.get() == toucher && p.touched.get() == touched; })) continue;
        const float speed = approach(plane, body, motion->velocity);
        if (near_zero(speed) || l->pair_count >= kPairs) continue;
        l->pairs[l->pair_count++] = {to_ptr(toucher), to_ptr(touched), old::clock_of_proxies()};
        tell_touched(touched, speed, toucher);
    }
}
void ProxyListener::hear_of_push(addr, void* proxy, const old::ProxyPushesBody* push, void*) {
    auto* const pushed = reinterpret_cast<SceneEntity*>(zge::entity_behind_body(guest::ptr<zge::RigidBody>(push->body)));
    if (!pushed) return;
    const auto* const by = static_cast<const CharacterProxy*>(zge::dynamic_cast_to(proxy, old::kPlainProxyType, old::kCharacterProxyType));
    tell_touched(pushed, push->speed, by ? by->entity.get() : nullptr);
}
void leave_registry(SceneEntity* e) {
    constexpr uint32_t kRegistry = 4;
    old::leave_update_list(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + kRegistry, reinterpret_cast<AIEntity*>(e));
}
} // namespace xmn::world
