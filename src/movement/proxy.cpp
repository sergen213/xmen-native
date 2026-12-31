#include "movement/proxy.h"
#include "movement/original.h"
#include "core/c_library.h"
#include <cfloat>
#include <numbers>
#include <cstring>

namespace xmn::movement {
using namespace original;
namespace {
const float kOne = 1, kZero = 0, kHalf = 0.5f, kTiny = 1.1920929e-07f, kMinusTiny = -1.1920929e-07f, kSame = 0.00100000005f, kNear = 0.100000001f;
constexpr int32_t kSpareSurfaces = 10;
enum ListenerSlot : uint32_t { kPlaneAdded = 2, kPlaneRemoved = 3 };
x87 square_xyz(const Vector& v) { return x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z; }
x87 inverse_length(x87 square) { return square == 0 ? x87(kZero) : kOne / zge::square_root(square); }
void scale(Vector* v, x87 k) { *v = {float(k * v->x), float(k * v->y), float(k * v->z), float(k * v->w)}; }
void add_scaled(Vector* to, const Vector& v, x87 k) { *to = {float(k * v.x + to->x), float(k * v.y + to->y), float(k * v.z + to->z), float(k * v.w + to->w)}; }
void add(Vector* to, const Vector& v) { *to = {float(x87(v.x) + to->x), float(x87(v.y) + to->y), float(x87(v.z) + to->z), float(x87(v.w) + to->w)}; }
}
// ---- life --------------------------------------------------------------------------------------------------------------------------------
void set_defaults(ProxyInfo* p) {
    p->place = p->speed = {};
    p->friction = 1;
    p->friction_at_rest = 0;
    p->near_distance = 0.1f;
    p->up = {0, 1, 0, 0};
    p->extra_up = p->extra_down = 0;
    p->phantom = {};
    p->keep_distance = 0.05f;
    p->angle_weight = 1;
    p->more_surfaces = 4;
    p->most_speed = 10;
    p->strength = FLT_MAX;
    p->mass = 0;
    p->steepest = std::numbers::pi_v<float> / 2;
    p->leaves_at = 1;
}
Proxy* Proxy::construct(const ProxyInfo* info) {
    users = 1;
    table = kProxyTable;
    body_listener = kProxyBodyTable;
    phantom_listener = kProxyPhantomTable;
    phantom = {};
    planes = {{}, 0, Array<Contact>::kForeign};
    listeners = {{}, 0, Array<Contact>::kForeign};
    bodies = {{}, 0, Array<Contact>::kForeign};
    phantoms = {{}, 0, Array<Contact>::kForeign};
    set(info);
    return this;
}
void Proxy::stop_listening() {
    for (int32_t i = 0; i < bodies.count; ++i) world::ignore(bodies[i].get(), &body_listener);
    bodies.count = 0;
    for (int32_t i = 0; i < phantoms.count; ++i) world::ignore(phantoms[i].get(), &phantom_listener);
    phantoms.count = 0;
}
void Proxy::destruct() {
    table = kProxyTable;
    body_listener = kProxyBodyTable;
    phantom_listener = kProxyPhantomTable;
    stop_listening();
    world::forget_walker(phantom.get());
    world::counted(phantom.get())->remove_user();
    phantoms.free();
    bodies.free();
    listeners.free();
    planes.free();
    phantom_listener = kPhantomListenerTable;
    body_listener = kBodyListenerTable;
    table = kCountedTable;
}
void Proxy::set(const ProxyInfo* info) {
    world::counted(info->phantom.get())->add_user();
    if (phantom) world::counted(phantom.get())->remove_user();
    speed = info->speed;
    friction = info->friction;
    friction_at_rest = info->friction_at_rest;
    near_distance = info->near_distance;
    extra_up = info->extra_up;
    extra_down = info->extra_down;
    keep_distance = info->keep_distance;
    phantom = info->phantom;
    angle_weight = info->angle_weight;
    more_surfaces = info->more_surfaces;
    most_speed = info->most_speed;
    strength = info->strength;
    mass = info->mass;
    steepest = float(zge::cosine(info->steepest));
    leaves_at = info->leaves_at;
    up = info->up;
    scale(&up, inverse_length(square_xyz(up)));
    if (world::is_in_world(phantom.get())) world::set_place(phantom.get(), &info->place, keep_distance + near_distance);
    last_way = {};
    stop_listening();
    planes.count = 0;
    world::set_walker(phantom.get(), this);
}
void Proxy::get(ProxyInfo* to) const {
    static const float kHalfTurn = 3.14159274f;
    to->place = *place();
    to->speed = speed;
    to->phantom = phantom;
    to->friction = friction;
    to->friction_at_rest = friction_at_rest;
    to->near_distance = near_distance;
    to->up = up;
    to->extra_up = extra_up;
    to->extra_down = extra_down;
    to->keep_distance = keep_distance;
    to->angle_weight = angle_weight;
    to->more_surfaces = more_surfaces;
    to->most_speed = most_speed;
    to->strength = strength;
    to->mass = mass;
    to->steepest = zge::absolute(steepest) >= kOne ? (steepest > 0 ? 0 : kHalfTurn) : float(c_library::arc_cosine(steepest));
    to->leaves_at = leaves_at;
}
void Proxy::add_listener(Listener* l) { listeners.add({guest::to_guest(l)}); }
void Proxy::remove_listener(Listener* l) {
    int32_t i = 0;
    while (i < listeners.count && listeners[i].get() != l) ++i;
    listeners.remove(i < listeners.count ? i : -1); // one that is unknown: writes in front of the list, as the original
}
namespace {
template <class T> void remove_known(Array<Ptr<T>>* all, const T* one) {
    int32_t i = 0;
    while (i < all->count && (*all)[i].get() != one) ++i;
    all->remove(i < all->count ? i : -1);
}
}
void Proxy::forget_body(uint32_t* listener, Body* b) {
    Proxy* const p = guest::ptr<Proxy>(guest::to_guest(listener) - offsetof(Proxy, body_listener));
    world::ignore(b, listener);
    for (int32_t i = p->planes.count; --i >= 0;)
        if (p->planes[i].touched->body() == b) p->planes.remove(i);
    remove_known(&p->bodies, b);
}
void Proxy::forget_phantom(uint32_t* listener, Phantom* gone) {
    Proxy* const p = guest::ptr<Proxy>(guest::to_guest(listener) - offsetof(Proxy, phantom_listener));
    world::ignore(gone, listener);
    for (int32_t i = p->planes.count; --i >= 0;)
        if (p->planes[i].touched->phantom() == gone) p->planes.remove(i);
    remove_known(&p->phantoms, gone);
}
void Proxy::call_changes(uint32_t slot, const Contact* c) {
    for (int32_t i = listeners.count; --i >= 0;) port::virtual_call<void>(listeners[i].get(), slot, c);
}

// ---- planes ------------------------------------------------------------------------------------------------------------------------------
// Distance, direction and speed of two contacts, as one number.
x87 Proxy::difference(const Contact* a, const Contact* b) const {
    static const float kSpeed = 0.100000001f, kDirection = 10;
    const float turned = float((kOne - (x87(b->normal.z) * a->normal.z + x87(b->normal.y) * a->normal.y + x87(b->normal.x) * a->normal.x)) * angle_weight * angle_weight);
    const x87 farther = x87(a->normal.w) - b->normal.w;
    const float farther_ = float(farther * farther);
    const auto speed_of = [](const Contact* c) {
        Vector v{};
        if (Body* const body = c->touched->body()) world::speed_at(body, &c->place, &v);
        return v;
    };
    const Vector v = speed_of(a), w = speed_of(b);
    const x87 x = x87(v.x) - w.x, y = x87(v.y) - w.y, z = x87(v.z) - w.z;
    return (z * z + y * y + x * x) * kSpeed + x87(turned) * kDirection + farther_;
}
int32_t Proxy::find_plane(const Contact* c) const {
    float least = kNear;
    int32_t found = -1;
    for (int32_t i = 0; i < planes.count; ++i) {
        const x87 d = difference(c, &planes[i]);
        if (!(d < least)) continue;
        least = float(d);
        found = i;
    }
    return found;
}
void Proxy::add_plane(const Contact& c) {
    call_changes(kPlaneAdded, &c);
    planes.add(c);
}
// Takes over what the casts have found. A contact that continues a plane replaces it; of the new ones only the nearest is added, and the
// first thing on the way.
void Proxy::update_planes(Contacts* at_start, Contacts* on_way) {
    static const float kStillTheSame = 1.10000002f;
    stop_listening();
    const int32_t given = at_start->found.count;
    float nearest = kFarthest;
    const Scratch<Contact> now(given, given);
    for (int32_t i = 0; i < given; ++i) {
        now[i] = at_start->found[i];
        if (now[i].normal.w < nearest) nearest = now[i].normal.w;
    }
    for (int32_t i = planes.count; --i >= 0;) {
        Contact& plane = planes[i];
        float least = kStillTheSame;
        int32_t found = -1;
        for (int32_t j = 0; j < now->count; ++j) {
            const x87 d = difference(&now[j], &plane);
            if (!(d < least)) continue;
            least = float(d);
            found = j;
        }
        if (found < 0) {
            call_changes(kPlaneRemoved, &plane);
            planes.remove(i);
            continue;
        }
        const Contact& c = now[found];
        if (c.touched.value != plane.touched.value) {
            call_changes(kPlaneRemoved, &plane);
            call_changes(kPlaneAdded, &c);
        }
        plane = c;
        now->remove(found);
    }
    for (int32_t i = 0; i < now->count; ++i)
        if (const Contact& c = now[i]; c.normal.w == nearest && find_plane(&c) < 0) add_plane(c);
    if (on_way->found.count > 0)
        if (const Contact& c = on_way->found[0]; find_plane(&c) == -1) add_plane(c);
    for (int32_t i = planes.count - 1; i > 0; --i)
        for (int32_t j = i; --j >= 0;) {
            if (!(difference(&planes[i], &planes[j]) < kNear)) continue;
            call_changes(kPlaneRemoved, &planes[i]);
            planes.remove(i);
            break;
        }
    for (int32_t i = 0; i < planes.count; ++i) {
        const Collidable& c = *planes[i].touched;
        const auto hear = [](auto* const owner, auto* all, void* listener) {
            if (!owner) return;
            for (const auto& known : *all) if (known.get() == owner) return;
            world::listen(owner, listener);
            all->add({guest::to_guest(owner)});
        };
        hear(c.body(), &bodies, &body_listener);
        hear(c.phantom(), &phantoms, &phantom_listener);
    }
}
void Proxy::make_surface(const Contact* c, Surface* to, float seconds) {
    to->plane = c->normal;
    to->plane.w = float(x87(to->plane.w) - keep_distance);
    to->friction = friction_at_rest;
    to->loss = friction;
    to->extra_up = extra_up;
    to->extra_down = extra_down;
    Vector& v = to->speed;
    v = {};
    to->priority = 0;
    if (Body* const body = c->touched->body()) {
        const Vector& n = to->plane;
        if (world::is_unmovable(body)) world::speed_at(body, &c->place, &v);
        else {                                     // as far as it moved in the last step
            const Vector &centre = world::centre(body), &before = world::centre_before(body), &turned = world::turned_in_step(body);
            const float often = centre.w;
            const x87 x = x87(centre.x) - before.x, y = (x87(centre.y) - before.y) * often;
            const float far_z = float(x87(centre.z) - before.z), far_w = float(x87(centre.w) - before.w), speed_x = float(x * often);
            const x87 z = x87(far_z) * often;
            const float w = float(x87(far_w) * often);
            const x87 turn_x = x87(often) * turned.x, turn_y = x87(often) * turned.y, turn_z = x87(often) * turned.z;
            const float from_x = float(x87(c->place.x) - centre.x), from_y = float(x87(c->place.y) - centre.y);
            const x87 from_z = x87(c->place.z) - centre.z;
            const float from_z_ = float(from_z);
            v = {float(from_z * turn_y - from_y * turn_z), float(turn_z * from_x - from_z_ * turn_x), float(from_y * turn_x - turn_y * from_x), 0};
            v = {float(x87(speed_x) + v.x), float(y + v.y), float(z + v.z), float(x87(w) + v.w)};
        }
        to->plane.w = float(to->plane.w - (x87(v.y) * n.y + x87(v.z) * n.z + x87(v.x) * n.x) * seconds);
        if (world::is_fixed(body)) to->priority = 2;
        if (world::is_keyframed(body)) to->priority = 1;
    }
    if (!(to->plane.w < kMinusTiny)) return;
    add_scaled(&v, c->normal, -(x87(leaves_at) * to->plane.w)); // he is in it: out again
    to->plane.w = 0;
}
bool Proxy::add_wall(int32_t of, const Vector* up, float steepest, Array<Surface>* all) {
    static const float kUpwards = 0.00999999978f;
    const float upwards = float(dot_zyx((*all)[of].plane, *up));
    if (!(upwards > kUpwards) || !(upwards < steepest)) return false;
    Surface& wall = all->add();
    std::memcpy(static_cast<void*>(&wall), &(*all)[of], offsetof(Surface, unused));
    add_scaled(&wall.plane, *up, -x87(upwards));
    scale(&wall.plane, inverse_length(x87(wall.plane.z) * wall.plane.z + x87(wall.plane.y) * wall.plane.y + x87(wall.plane.x) * wall.plane.x));
    return true;
}
void Proxy::make_surfaces(Array<Surface>* all, float seconds) {
    for (int32_t i = 0; i < planes.count; ++i) {
        port::virtual_call<void>(this, 3, &planes[i], &(*all)[i], seconds);
        add_wall(i, &up, steepest, all);
    }
    if (int32_t(all->size()) - all->count < more_surfaces) all->reserve(more_surfaces + all->count);
}
void Proxy::ask_listeners(SolverInput* in) {
    for (int32_t i = listeners.count; --i >= 0;) listeners[i]->change_surfaces(&planes, in);
}

// ---- moving ------------------------------------------------------------------------------------------------------------------------------
// What was hit on the way has its place there; now it becomes a plane that he sees from the start. The original sums in fours, and the first
// of each four in another order than the others.
void Proxy::move_planes(Contact* first, int32_t count, const Vector* way) const {
    const int32_t in_fours = count & ~3;
    for (int32_t i = 0; i < count; ++i) {
        Contact& c = first[i];
        const Vector &n = c.normal, &w = *way;
        const float part = n.w;
        c.place.w = part;
        const x87 along = i < in_fours && i % 4 ? dot_zyx(n, w) : x87(n.z) * w.z + x87(n.x) * w.x + x87(n.y) * w.y;
        c.normal.w = float(-(along * part));
    }
}
// Something else is in the way that was chosen: only as far as to it. The result is the time that this takes.
x87 Proxy::stop_early(const SolverOutput* o, const Contacts* found, const Vector* to, Vector* from) const {
    static const float kMinus = -1;
    const Vector& way = o->place;
    const Contact& c = found->found[0];
    const x87 k = kOne / zge::square_root(x87(way.x) * way.x + x87(way.y) * way.y + x87(way.z) * way.z);
    const float part = float(c.place.w - kMinus / (dot_zyx(c.normal, way) * k) * keep_distance * k);
    x87 far = part < kOne ? x87(part) : x87(kOne);
    if (0 > part) far = kZero;
    const x87 rest = kOne - far;
    const auto mix = [&](float a, float b) { return float(far * a + rest * b); };
    *from = {mix(to->x, from->x), mix(to->y, from->y), mix(to->z, from->z), mix(to->w, from->w)};
    return far * o->seconds;
}
void Proxy::push_bodies(const Step* step, const Vector* gravity) {
    static const float kStops = -0.899999976f, kApart = 0.400000006f;
    for (int32_t i = 0; i < planes.count; ++i) {
        if (void* const walker = world::walker_of(planes[i].touched.get()))
            for (int32_t j = listeners.count; --j >= 0;)
                if (Listener* const l = listeners[j].get()) l->touches_walker(this, walker, &planes[i]);
        const Contact& c = planes[i];
        Body* const body = c.touched->body();
        if (!body || world::is_unmovable(body)) continue;
        const Shared<PushedBody> about;
        const Shared<Push> push;
        PushedBody& b = *about;
        b.seconds = step->seconds;
        b.place = c.place;
        b.place.w = c.normal.w;
        b.normal = c.normal;
        b.body = {guest::to_guest(body)};
        const Vector& n = b.normal;

        Vector v;
        world::speed_at(body, &b.place, &v);
        v = {float(x87(v.x) - speed.x), float(x87(v.y) - speed.y), float(x87(v.z) - speed.z), float(x87(v.w) - speed.w)};
        const x87 away = dot_zyx(v, n);
        b.speed = float(away);
        x87 wanted = away * kStops;
        float wanted_ = float(wanted);
        if (b.place.w < 0) {
            wanted = wanted + x87(b.place.w) * step->per_second * kApart;
            wanted_ = float(wanted);
        }
        push->place = b.place;
        push->impulse = {};
        if (wanted < 0) {
            const Shared<Matrix> inertia;
            world::read_inverse_inertia(body, inertia.get());
            const Vector& centre = world::centre(body);
            const x87 x = x87(b.place.x) - centre.x, y = x87(b.place.y) - centre.y, z = x87(b.place.z) - centre.z;
            const Vector lever{float(y * n.z - z * n.y), float(z * n.x - x * n.z), float(x * n.y - y * n.x), 0};
            Vector turned;
            rotate(&turned, inertia.get(), &lever);
            b.inverse_mass = float(x87(turned.z) * lever.z + x87(turned.y) * lever.y + x87(lever.x) * turned.x);
            b.inverse_mass = float(x87(b.inverse_mass) + world::inverse_mass(body));
            b.impulse = float(x87(wanted_) / b.inverse_mass);
            const x87 most = -(x87(strength) * step->seconds);
            if (b.impulse < most) b.impulse = float(most);
            push->impulse = {float(x87(n.x) * b.impulse), float(x87(n.y) * b.impulse), float(x87(n.z) * b.impulse), float(x87(n.w) * b.impulse)};
        } else {
            b.impulse = 0;
            b.inverse_mass = world::inverse_mass(body);
        }
        // His weight.
        const float down_x = float(x87(step->seconds) * gravity->x), down_y = float(x87(step->seconds) * gravity->y);
        x87 down = x87(step->seconds) * gravity->z * n.z + x87(down_y) * n.y + x87(down_x) * n.x;
        if (b.speed < 0) down = down - b.speed;
        if (down < kMinusTiny) add_scaled(&push->impulse, n, down * mass);
        for (int32_t j = listeners.count; --j >= 0;)
            if (Listener* const l = listeners[j].get()) l->pushes(this, about.get(), push.get());
        world::wake(body);
        world::push(body, &push->impulse, &push->place);
    }
}
void Proxy::slide(const Step* step, const Vector* gravity, Contacts* on_way, Contacts* at_start) {
    constexpr int32_t kMostTurns = 10;
    const Shared<Vector> place;
    *place = *this->place();
    const Shared<world::Way> way;
    way->most_overlap = 0.00999999978f;
    way->start_distance = near_distance + keep_distance;
    float left = step->seconds;
    const Shared<SolverOutput> solved;
    SolverOutput& out = *solved;
    out.speed = speed;
    for (int32_t turn = 0; left > kTiny && turn < kMostTurns; ++turn) {
        way->to = *place;
        add(&way->to, last_way);
        on_way->clear();
        at_start->clear();
        world::cast(phantom.get(), place.get(), way.get(), on_way, at_start);
        if (on_way->found.count > 0) {
            on_way->sort();
            move_planes(on_way->found.begin(), on_way->found.count, &last_way);
        }
        port::virtual_call<void>(this, 2, at_start, on_way);

        const Scratch<Surface> surfaces(planes.count, more_surfaces + planes.count + kSpareSurfaces);
        make_surfaces(surfaces.get(), float(x87(step->seconds) - left));
        const Scratch<SurfaceTouch> touches(0, more_surfaces + surfaces->count);

        const Shared<SolverInput> in;
        in->place = {};
        in->speed = speed;
        in->most_speed = {most_speed, most_speed, most_speed, most_speed};
        in->up = up;
        in->seconds = left;
        in->surfaces = surfaces->items;
        in->count = surfaces->count;
        const x87 square = square_xyz(speed);
        in->least_seconds = square == 0 ? 0 : float(kOne / zge::square_root(square) * keep_distance * kHalf);
        ask_listeners(in.get());
        out.touches = touches->items;
        solve(in.get(), &out);
        push_bodies(step, gravity);

        // Another way than the last one: look whether it is free.
        bool is_free = nearly(last_way, out.place, kSame);
        if (!is_free) {
            way->to = *place;
            add(&way->to, out.place);
            on_way->clear();
            world::cast(phantom.get(), place.get(), way.get(), on_way, nullptr);
            is_free = on_way->found.count <= 0;
            if (!is_free) {
                on_way->sort();
                move_planes(on_way->found.begin(), on_way->found.count, &out.place);
                if (find_plane(&on_way->found[0]) == -1) {
                    const Contact& c = on_way->found[0];
                    call_changes(kPlaneAdded, &c);
                    planes.add(c);
                } else                             // he knows them already
                    do {
                        Array<Contact>& f = on_way->found;
                        --f.count;
                        for (int32_t i = 0; i < f.count; ++i) f[i] = f[i + 1];
                        is_free = f.count <= 0;
                    } while (!is_free && find_plane(&on_way->found[0]) != -1);
            }
        }
        if (is_free) {
            add(place.get(), out.place);
            left = float(x87(left) - out.seconds);
        } else left = float(left - stop_early(&out, on_way, &way->to, place.get()));
        last_way = out.place;
    }
    speed = out.speed;
    world::set_place(phantom.get(), place.get(), way->start_distance);
}
void Proxy::find_touched(Contacts* to) {
    to->clear();
    world::touch(phantom.get(), near_distance, keep_distance, to);
    const Shared<Contacts> none;
    none->begin();
    port::virtual_call<void>(this, 2, to, none.get());
    none->found.free();
}
void Proxy::find_support(const Vector* way, Support* to) {
    const Shared<Contacts> found;
    found->begin();
    find_support_with(way, to, found.get());
    found->found.free();
}
// Does something stop him on this way? Then he stands on it, or slides down when it does not stop him completely.
void Proxy::find_support_with(const Vector* way, Support* to, Contacts* found) {
    static const float kMoment = 0.0166666675f, kAgainst = -0.0799999982f;
    find_touched(found);
    const Scratch<Surface> surfaces(planes.count, more_surfaces + planes.count + kSpareSurfaces);
    make_surfaces(surfaces.get(), 0);
    const int32_t in_all = more_surfaces + surfaces->count;
    const Scratch<SurfaceTouch> touches(0, in_all);
    const Scratch<Vector> speeds(0, in_all);

    const Shared<SolverInput> in;
    const Shared<SolverOutput> out;
    in->place = {};
    in->speed = *way;
    in->most_speed = {most_speed, most_speed, most_speed, most_speed};
    in->up = up;
    in->seconds = in->least_seconds = kMoment;
    in->surfaces = surfaces->items;
    in->count = surfaces->count;
    out->touches = touches->items;
    ask_listeners(in.get());
    // The planes are asked as if they stood still.
    const int32_t count = in->count;
    speeds->reserve(count);
    touches->reserve(count);
    surfaces->reserve(count);
    for (int32_t i = 0; i < count; ++i) {
        speeds[i] = surfaces[i].speed;
        surfaces[i].speed = {};
    }
    solve(in.get(), out.get());

    to->normal = to->speed = {};
    to->kind = Support::None;
    if (Vector& left = out->speed; !nearly(left, *way, kSame)) {
        const x87 square = x87(left.x) * left.x + x87(left.z) * left.z + x87(left.y) * left.y;
        to->kind = Support::Stands;
        if (!(square < kSame)) {
            scale(&left, inverse_length(square));
            const x87 along = dot_zyx(left, *way);
            if (x87(steepest) * steepest > kOne - along * along) to->kind = Support::Slides;
        }
        int32_t carrying = 0;
        for (int32_t i = 0; i < count; ++i) {
            const Vector& n = surfaces[i].plane;
            if (!touches[i].is_touched || !(x87(n.y) * way->y + x87(n.x) * way->x + x87(n.z) * way->z < kAgainst)) continue;
            ++carrying;
            add(&to->normal, n);
            add(&to->speed, speeds[i]);
        }
        if (carrying) {
            scale(&to->normal, inverse_length(square_xyz(to->normal)));
            scale(&to->speed, kOne / x87(carrying));
        } else to->kind = Support::None;
    }
}
} // namespace xmn::movement
