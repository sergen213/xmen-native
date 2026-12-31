#include "heroes/tracers.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "zge/shapes.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using geometry::put;
const float kOne = 1, kNone = 0, kHalf = 0.5f, kTiny = 9.99999975e-06f;
struct Exact { float x, y; x87 z; };               // the third number is not rounded in between
const Vector& nowhere() { return guest::ref<Vector>(kArmDown); }
bool is_tiny(float v) { return zge::absolute(v) < kTiny; }
x87 length_xzy(const Vector& v) { return zge::square_root(x87(v.x) * v.x + x87(v.z) * v.z + x87(v.y) * v.y); }
void divide(Vector* v, float by) {                 // the game takes the direction down for a vector that is too short
    if (is_tiny(by)) put(v, nowhere());
    else geometry::scale(v, kOne / x87(by));
}
// Two bytes of a blend are equal to those of the colour effects of the screen: cut off, not rounded.
void blend(uint8_t (&to)[4], const uint8_t (&a)[4], const uint8_t (&b)[4], x87 part) {
    for (uint32_t i = 0; i < 4; ++i) to[i] = uint8_t(int64_t(x87(int32_t(b[i]) - int32_t(a[i])) * part + x87(int32_t(a[i]))));
}
x87 at_most_one(x87 v) { return kOne < v ? x87(kOne) : v; }
uint32_t properties_of(Entity* o) { return port::virtual_call<uint32_t>(o, 11); }
float number_of(Entity* o, uint32_t at) { return float(zge::number_property(properties_of(o), 5, at)); }
uint32_t whole_of(Entity* o, uint32_t at) { return uint32_t(zge::whole_property(properties_of(o), 4, at)); }
Entity* tracer_object(uint32_t name) {
    Entity* const o = scene_object(name);
    return o ? static_cast<Entity*>(zge::dynamic_cast_to(o, kEntityType, kTracerObjectType)) : nullptr;
}
bool bleeds(uint32_t model) {                      // these three have claws with a colour of their own, whatever the definition says
    void* const character = zge::dynamic_cast_to(guest::ptr<void>(entity_of_model(model)), kEntityType, type_of(Kind::Fighter));
    if (!character) return false;
    const uint32_t kind = port::virtual_call<uint32_t>(character, 5);
    return kind == 0x627a38 || kind == "BruiserH"_id || kind == "SlicerH"_id;
}
float distance_of(const TracerPlace& p) {
    const Vector& a = frame_of_node(p.nodes[0])->row[3];
    const float x = a.x, y = a.y, z = a.z;
    const Vector& b = frame_of_node(p.nodes[1])->row[3];
    const float dx = float(x87(x) - b.x);
    const x87 dy = x87(y) - b.y, dz = x87(z) - b.z;
    return float(zge::square_root(dz * dz + dy * dy + x87(dx) * dx));
}
template <class T> void append(PhysicsArray<Ptr<T>>* to, T* what) {
    if (uint32_t(to->count) == to->most()) grow_array(to, sizeof(Ptr<T>));
    to->data.get()[to->count++] = keep(what);
}
}

// ---- one tracer -------------------------------------------------------------------------------------------------------------------------
void Tracer::create() {
    runs = faded = 1;
    ends = steps_per_distance = 0;
    seconds = 0;
    name = model = material = 0;
    for (TracerEdge& e : edges) {
        e.oldest = e.next = 0;
        e.known = e.steps = 0;
        e.time = e.seconds = 0;
        e.points = {};
    }
    picture_length = kHalf;
}
void Tracer::destroy() {
    for (TracerEdge& e : edges) {
        if (e.points) free_block_of(e.points.get(), points * sizeof(TracerPoint));
        e.points = {};
    }
}
bool Tracer::set_up(const TracerRequest* r, float distance) {
    static const float kSoon = 0.1f, kShortest = 0.00999999978f;
    constexpr uint32_t kMostPoints = 0x400, kMostSteps = 10;
    if (!r) return false;
    name = r->name;
    model = r->model;
    Entity* const o = tracer_object(r->object);
    if (!o) return false;
    const uint32_t picture = whole_of(o, 0x28);
    if (r->model && bleeds(r->model)) {
        constexpr uint8_t kBlood[3][4] = {{0xff, 0xd2, 0xd2, 0}, {0xff, 0x55, 0x55, 0x40}, {0xd2, 0x1e, 0x1e, 0x80}};
        std::memcpy(color, kBlood, sizeof(color));
    } else {
        for (uint32_t i = 0; i < 3; ++i) zge::color_property(properties_of(o), 7, 0x38 + i * 4, reinterpret_cast<uint32_t*>(color[i]));
    }
    first_seconds = number_of(o, 0x50);
    second_seconds = number_of(o, 0x54);
    if (first_seconds == kNone) first_seconds = kSoon;
    if (second_seconds == kNone) second_seconds = kSoon;
    longer = number_of(o, 0x58);
    for (uint32_t i = 0; i < 3; ++i) width[i] = number_of(o, 0x44 + i * 4);
    points = whole_of(o, 0x34);
    if (points > kMostPoints) return false;
    seconds = number_of(o, 0x2c);
    steps_per_distance = whole_of(o, 0x30);
    if (steps_per_distance > kMostSteps) return false;
    picture_length = number_of(o, 0x60);
    if (!(picture_length > kShortest)) picture_length = kShortest;
    for (TracerEdge& e : edges) {
        e.oldest = e.next = 0;
        e.known = 0;
        e.time = 0;
        if (!e.points) e.points = keep(static_cast<TracerPoint*>(allocate_block(points * sizeof(TracerPoint))));
    }
    half_width = float(x87(distance) * kHalf);
    for (TracerEdge& e : edges) e.now = {};
    if (picture && !(material = find_material(picture, 0))) return false;
    restart();
    return true;
}
void Tracer::restart() {
    ends = faded = 0;
    for (TracerEdge& e : edges) {
        e.oldest = e.next = 0;
        e.known = e.steps = 0;
        e.seconds = seconds;
    }
}
void Tracer::age(float seconds_) {
    bool over = true;
    for (TracerEdge& e : edges) {
        for (uint32_t i = e.oldest; i != e.next;) {
            float& left = e.points.get()[i].seconds;
            if (left > seconds_) {
                left = float(x87(left) - seconds_);
                over = false;
            } else left = 0;
            if (++i >= points) i = 0;
        }
        if (e.time > kNone) {
            const x87 left = x87(e.seconds) - seconds_;
            e.seconds = kNone > left ? kNone : float(left);
        }
    }
    faded = over;
}
void Tracer::curve_point(TracerPoint* to, const Vector* from, const Vector* end, const Vector* first, const Vector* second, float part) {
    static const float kThree = 3;
    const x87 rest = kOne - x87(part), square = rest * rest;
    const float a = float(square * rest), d = float(x87(part) * part * part);
    const x87 b = square * part * kThree, c = rest * part * part * kThree;
    to->place.x = float(x87(a) * from->x + x87(d) * end->x + b * first->x + c * second->x);
    to->place.y = float(c * second->y + b * first->y + x87(d) * end->y + x87(a) * from->y);
    to->place.z = float(c * second->z + b * first->z + x87(d) * end->z + x87(a) * from->z);
}
void Tracer::add_time(TracerEdge* e, TracerPoint* p, float seconds_) {
    static const float kAtOnce = 9.99999975e-05f;
    e->time = float(x87(seconds_) + e->time);
    p->seconds = e->seconds = float(x87(seconds_) + longer + e->seconds);
    if (e->time < first_seconds) {
        if (first_seconds < kAtOnce) std::memcpy(p->color, color[0], 4);
        else blend(p->color, color[0], color[1], at_most_one(x87(e->time) / first_seconds));
    } else if (second_seconds < kAtOnce) std::memcpy(p->color, color[2], 4);
    else blend(p->color, color[1], color[2], at_most_one((x87(e->time) - first_seconds) / second_seconds));
}
// Points on the curve of the last piece. The second edge gets as many as the first, whatever its own length is.
void Tracer::add_curve(TracerEdge* e, uint32_t index, float length, const Vector* first, const Vector* second, float seconds_) {
    static const float kStepsPerUnit = 20;
    const uint32_t start = e->next;
    uint32_t pieces;
    if (index) {
        pieces = edges[0].steps - 1u;
        e->steps = edges[0].steps;
    } else {
        pieces = std::max(uint32_t(int64_t(x87(length) * kStepsPerUnit * x87(steps_per_distance))), 1u);
        e->steps = uint16_t(std::min(pieces + 1, points));
    }
    const float each = float(x87(seconds_) / x87(uint32_t(e->steps)));
    for (uint32_t i = 0; i < e->steps; ++i) {
        if (++e->next >= points) e->next = 0;
        if (e->next == e->oldest) ++e->oldest;
        if (e->oldest >= points) e->oldest = 0;
    }
    TracerPoint* const ring = e->points.get();
    add_time(e, ring + start, each);
    put(&ring[start].place, e->from);
    const x87 step = kOne / x87(pieces);
    uint32_t at = start;
    float part = float(step);
    if (step < kOne)
        for (uint32_t i = 1; i < e->steps && part < kOne; ++i) {
            if (++at >= points) at = 0;
            add_time(e, ring + at, each);
            curve_point(ring + at, &e->from, &e->to, first, second, part);
            part = float(x87(part) + float(step));
        }
    TracerPoint& last = ring[(e->next ? e->next : points) - 1];
    add_time(e, &last, each);
    put(&last.place, e->to);
    put(&e->from, e->to);
    put(&e->leaves, e->arrives);
}
void Tracer::move(float seconds_) {
    static const double kAtOnce = 0.0001;
    static const float kTwo = 2, kShort = 9.99999975e-06f, kThird = 0.333332986f;
    if (points < 2) return;
    const Vector &a = edges[0].now, &b = edges[1].now;
    const Vector across = geometry::between(b, a);
    const Vector middle{float((x87(a.x) + b.x) * kHalf), float((x87(a.y) + b.y) * kHalf), float(x87(float(x87(a.z) + b.z)) * kHalf), 0};
    const float time = edges[0].time;
    float wide;
    const auto blend_width = [&](float from, float to, x87 part) { wide = float((x87(to) - from) * part + from); };
    if (time < first_seconds) {
        if (x87(first_seconds) < kAtOnce) wide = width[1];
        else blend_width(width[0], width[1], at_most_one(x87(time) / first_seconds));
    } else if (x87(second_seconds) < kAtOnce) wide = width[2];
    else blend_width(width[1], width[2], at_most_one((x87(time) - first_seconds) / second_seconds));
    Exact out{0, 0, 0};
    if (const x87 square = x87(across.y) * across.y + x87(across.z) * across.z + x87(across.x) * across.x; square > kShort) {
        const x87 by = kOne / zge::square_root(square);
        out = {float(by * across.x), float(by * across.y), by * across.z};
    }
    const x87 half = x87(wide) * half_width;
    const Vector side{float(half * out.x), float(half * out.y), float(half * out.z), 0};
    const Vector ends_now[2] = {{float(x87(side.x) + middle.x), float(x87(side.y) + middle.y), float(x87(side.z) + middle.z), 0},
                                {float(x87(middle.x) - side.x), float(x87(middle.y) - side.y), float(x87(middle.z) - side.z), 0}};
    const port::Temporary<Vector> first, second;
    for (uint32_t i = 0; i < 2; ++i) {
        TracerEdge& e = edges[i];
        if (e.oldest >= points || e.next >= points) return restart();
        if (!e.known) {
            put(&e.from, ends_now[i]);
            e.known = 1;
            continue;
        }
        put(&e.to, ends_now[i]);
        Vector way = geometry::between(e.from, e.to);
        float length;
        if (e.known == 1) {                        // no direction yet: at a right angle to the way, in one plane with the model
            if (model) put(&e.leaves, geometry::between(guest::ref<Vector>(model + 0x10), e.from));
            else put(&e.leaves, {e.from.x, float(x87(e.from.y) + kTwo), e.from.z, 0});
            length = float(length_xzy(way));
            if (is_tiny(length)) return;
            Vector normal = geometry::cross(way, e.leaves);
            divide(&normal, float(length_xzy(normal)));
            e.leaves = geometry::cross(normal, e.leaves);
            const Vector& l = e.leaves;
            const float own = float(zge::square_root(x87(l.z) * l.z + x87(l.x) * l.x + x87(l.y) * l.y));
            divide(&e.leaves, own);
            if (is_tiny(own)) return;
            put(&e.leaves, {-e.leaves.x, -e.leaves.y, -e.leaves.z, 0});
        } else {
            const x87 way_z = x87(e.to.z) - e.from.z;
            length = float(zge::square_root(way_z * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
            if (is_tiny(length)) return;
        }
        const x87 exact_third = x87(length) * kThird;
        const float third = float(exact_third);
        divide(&way, length);
        // The game keeps other numbers unrounded in each of the two cases.
        if (e.known == 1) {
            const Vector step{float(exact_third * way.x), float(exact_third * way.y), float(exact_third * way.z), 0};
            put(&*first, {float(x87(float(exact_third * e.leaves.x)) + e.from.x), float(x87(float(exact_third * e.leaves.y)) + e.from.y), float(exact_third * e.leaves.z + e.from.z), 0});
            put(&*second, {float(x87(step.x) + first->x), float(x87(step.y) + first->y), float(x87(step.z) + first->z), 0});
        } else {
            put(&*first, {float(exact_third * e.leaves.x + e.from.x), float(x87(float(exact_third * e.leaves.y)) + e.from.y), float(x87(float(exact_third * e.leaves.z)) + e.from.z), 0});
            const x87 t = third;
            put(&*second, {float(t * way.x + first->x), float(x87(float(t * way.y)) + first->y), float(x87(float(t * way.z)) + first->z), 0});
        }
        const x87 z = x87(e.to.z) - second->z;
        put(&e.arrives, {float(x87(e.to.x) - second->x), float(x87(e.to.y) - second->y), float(z), 0});
        const x87 xx = x87(e.arrives.x) * e.arrives.x, yy = x87(e.arrives.y) * e.arrives.y, zz = z * z;
        const float own = float(zge::square_root(e.known == 1 ? xx + yy + zz : xx + zz + yy));
        divide(&e.arrives, own);
        if (is_tiny(own)) return;
        add_curve(&e, i, length, &*first, &*second, seconds_);
        e.known = 2;
    }
}
// A strip from the newest pair of points to the oldest. Its picture repeats: where it is full, another strip starts, but from the points
// that end this one, so that a gap would show if the picture was not empty at its ends.
void Tracer::draw() {
    constexpr uint32_t kLeast = 3;
    const TracerEdge& e = edges[0];
    const int32_t pairs = int32_t(e.oldest > e.next ? points - 1 : e.next - e.oldest);
    if (pairs * 2 <= 0) return;
    const auto before = [&](int32_t i) { return i - 1 >= 0 ? i - 1 : int32_t(points - 1); };
    int32_t at = before(int32_t(e.next));
    const float full = picture_length, part = float(kOne / x87(full));
    Vector last = e.points.get()[at].place;
    auto& corners = *tracer_corners;
    auto& list = *tracer_corner_list;
    const auto draw_from = [&](uint32_t first, uint32_t count) {
        const StackObject<CornerStrip> strip;
        *strip = {material, keep(&list[first]), count};
        zge::draw_strips(nullptr, 1, zge::Blended, reinterpret_cast<zge::StripShape*>(strip.get()));
    };
    uint32_t first = 0;
    x87 along = 0;
    for (int32_t i = 0; i < pairs; ++i) {
        const TracerPoint* const pair[2] = {edges[0].points.get() + at, edges[1].points.get() + at};
        const Vector& p = pair[0]->place;
        const x87 x = x87(p.x) - last.x, y = x87(p.y) - last.y, z = x87(p.z) - last.z;
        last = p;
        along = zge::square_root(z * z + y * y + x * x) + along;
        const x87 u = x87(part) * along;
        for (uint32_t k = 0; k < 2; ++k) {
            TracerCorner& c = corners[i * 2 + k];
            const TracerPoint& q = *pair[k];
            put(&c.place, q.place);
            std::memcpy(c.color, q.color, 3);
            const x87 fresh = x87(q.seconds) / seconds;
            c.color[3] = uint8_t(int64_t(x87(int32_t(q.color[3])) * (fresh < kOne ? fresh : x87(kOne))));
            c.u = !(u < kOne) ? kOne : u > kNone ? float(u) : kNone;
            c.v = float(k);
            list[i * 2 + k] = keep(&c);
        }
        at = before(at);
        if (const uint32_t count = i * 2 + 2 - first; along > full && count > kLeast) {
            draw_from(first, count);
            along = 0;
            first = i * 2;
            corners[i * 2].u = corners[i * 2 + 1].u = 0;
        }
    }
    if (const uint32_t count = pairs * 2 - first; count > kLeast) draw_from(first, count);
}

// ---- all tracers ------------------------------------------------------------------------------------------------------------------------
TracerPlace* TracerPlace::create() {
    *this = {};
    return this;
}
bool TracerPlace::find_nodes(const TracerRequest* r) {
    Entity* const o = r ? tracer_object(r->object) : nullptr;
    if (!o) return false;
    const uint32_t names[2] = {whole_of(o, 0x20), whole_of(o, 0x24)};
    for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t node = find_child(r->model, names[i]);
        if (!node) return false;
        nodes[i] = node;
    }
    model = r->model;
    run = last_run(r->model);
    return true;
}
void TracerPlace::follow(float) {
    if (last_run(model) != run || !nodes[0] || !nodes[1]) {
        tracer->ends = 1;
        return;
    }
    const Vector a = frame_of_node(nodes[0])->row[3], b = frame_of_node(nodes[1])->row[3];
    put(&tracer->edges[0].now, a);
    put(&tracer->edges[1].now, b);
}
TracerPlace* Tracers::find(uint32_t name, uint32_t object) { // finds only those whose definition has the name of the tracer
    for (int32_t i = 0; i < places.count; ++i)
        if (const uint32_t n = places.data.get()[i]->tracer->name; n == name && n == object) return places.data.get()[i].get();
    return nullptr;
}
Tracer* add_tracer(const TracerRequest* r, float distance) {
    if (!*tracers || !r || !r->name || !r->object) return nullptr;
    auto* const t = static_cast<Tracer*>(zge::operator_new(sizeof(Tracer)));
    t->create();
    if (!t->set_up(r, distance)) {
        t->destroy();
        zge::operator_delete(t);
        return nullptr;
    }
    append(&(*tracers)->all, t);
    t->runs = 1;
    t->restart();
    return t;
}
TracerPlace* add_tracer_place(const TracerRequest* r) {
    if (!*tracers || !r || !r->model || !r->name || !r->object) return nullptr;
    auto* const p = static_cast<TracerPlace*>(zge::operator_new(sizeof(TracerPlace)));
    p->create();
    if (p->find_nodes(r)) {
        Tracer* const t = add_tracer(r, distance_of(*p));
        p->tracer = keep(t);
        if (t) {
            append(&(*tracers)->places, p);
            return p;
        }
    }
    zge::operator_delete(p);
    return nullptr;
}
void start_tracer(TracerRequest* r) {
    if (!*tracers || !r || !r->model || !r->name) return;
    for (uint32_t object = r->object; object;) {
        r->object = object;
        TracerPlace* const p = (*tracers)->find(r->name, object);
        if (!p) add_tracer_place(r);
        else if (p->find_nodes(r) && p->tracer->set_up(r, distance_of(*p))) {
            p->tracer->runs = 1;
            p->tracer->restart();
            p->run = last_run(r->model);
        }
        Entity* const o = scene_object(object);
        if (!o) return;
        object = whole_of(o, 0x5c);
    }
}
void end_tracer(const TracerRequest* r) {
    if (!*tracers || !r) return;
    for (int32_t i = 0; i < (*tracers)->places.count; ++i)
        if (Tracer& t = *(*tracers)->places.data.get()[i]->tracer; t.name == r->name) t.ends = 1;
}
void stop_tracers_of(uint32_t model) {
    if (!*tracers || !model) return;
    for (int32_t i = 0; i < (*tracers)->places.count; ++i)
        if (const TracerPlace& p = *(*tracers)->places.data.get()[i]; p.model == model && p.tracer->runs) p.tracer->runs = 0;
}
uint32_t draw_tracers(Tracers* all) {
    for (int32_t i = 0; i < all->all.count; ++i)
        if (Tracer& t = *all->all.data.get()[i]; t.runs == 1 || !t.faded) t.draw();
    return 1;
}
void set_tracer_ends(Tracer* t, const Vector* first, const Vector* second) {
    const Vector* const at[2] = {first, second};
    for (uint32_t i = 0; i < 2; ++i) {
        t->edges[i].now.x = at[i]->x;
        t->edges[i].now.y = at[i]->y;
        t->edges[i].now.z = at[i]->z;
    }
}
void forget_tracer(Ptr<Tracer>* tracer) {
    if (!*tracer) return;
    auto& all = (*tracers)->all;
    for (int32_t i = 0; i < all.count; ++i) {
        if (all.data.get()[i].value != tracer->value) continue;
        all.data.get()[i] = all.data.get()[all.count - 1];
        all.data.get()[all.count - 1] = {};
        --all.count;
        if (Tracer* const t = tracer->get()) {
            t->destroy();
            zge::operator_delete(t);
        }
        *tracer = {};
        return;
    }
}
bool start_tracers() {
    constexpr uint32_t kLine = 0x3c6, kWhen = 0xbf;
    if (*tracers) return true;
    auto* const all = static_cast<Tracers*>(zge::operator_new(sizeof(Tracers)));
    *all = {0, {{}, 0, PhysicsArray<Ptr<Tracer>>::kBorrowed}, {{}, 0, PhysicsArray<Ptr<TracerPlace>>::kBorrowed}};
    *tracers = keep(all);
    all->listener = add_level_listener(1, kDrawTracers, all, kWhen, kTracerSource, kLine);
    return true;
}
void clear_tracers() {
    Tracers* const all = tracers->get();
    if (!all) return;
    for (int32_t i = 0; i < all->all.count; ++i)
        if (Tracer* const t = all->all.data.get()[i].get()) {
            t->destroy();
            zge::operator_delete(t);
        }
    clear_array(&all->all);
    for (int32_t i = 0; i < all->places.count; ++i)
        if (TracerPlace* const p = all->places.data.get()[i].get()) zge::operator_delete(p);
    clear_array(&all->places);
}
bool end_tracers() {
    if (!*tracers) return true;
    clear_tracers();
    Tracers* const all = tracers->get();
    if (all->listener) {
        remove_level_listener(all->listener);
        all->listener = 0;
    }
    free_array(all->places);
    free_array(all->all);
    zge::operator_delete(all);
    *tracers = {};
    return true;
}
void update_tracers(float seconds) {
    if (!*tracers) start_tracers();
    Tracers& all = **tracers;
    for (int32_t i = 0; i < all.places.count; ++i)
        if (TracerPlace& p = *all.places.data.get()[i]; p.tracer->runs) p.follow(seconds);
    for (int32_t i = 0; i < all.all.count; ++i) {
        Tracer& t = *all.all.data.get()[i];
        if (t.runs == 1 || !t.faded) t.age(seconds);
        if (t.runs != 1) continue;
        t.move(seconds);
        if (t.ends) t.runs = 0;
    }
}
uint32_t tracer_object_type() { return *tracer_type; }
Entity* make_tracer_object(uint32_t, const void* source) {
    struct Name { char text[0x100]; };
    const StackObject<Name> name;
    zge::text_property(guest::ref<uint32_t>(guest::ref<uint32_t>(guest::to_guest(source) + 8) + 0x38), 6, 0, name->text);
    auto* const o = static_cast<Entity*>(zge::operator_new(0x28));
    if (!o) return nullptr;
    create_entity_from(o, name->text, source);
    guest::ref<uint32_t>(guest::to_guest(o)) = kTracerObjectTable;
    return o;
}
} // namespace xmn::heroes
