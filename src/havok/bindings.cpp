#include "havok/bindings.h"
#include "core/log.h"
#include "havok/areas.h"
#include "havok/boxes.h"
#include "havok/compare.h"
#include "havok/objects.h"
#include "havok/own_bindings.h"
#include "havok/phantoms.h"
#include "havok/twin.h"
#include "zge/physics_memory.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>

namespace xmn::havok {
namespace {
using physics::Hit, physics::Near, physics::Vec3;
struct Vec4 { float x, y, z, w; };
Vec3 vec(const Vec4& v) { return {v.x, v.y, v.z}; }
struct Ray { Vec4 from, to; uint8_t asks_parts; uint32_t filter; };
struct Surface { Vec4 normal; uint32_t part; float fraction; };
struct Cast { Vec4 to; float more_depth, start_within; };  // hkLinearCastInput
// A body, or a part of one: shape, number, transform, and the whole that it belongs to.
struct Part { addr shape; uint32_t number; addr transform, whole; };
struct Point { Vec4 place, normal; addr asker, other; };   // normal.w: distance, or how far along the way
static_assert(sizeof(Ray) == 0x28 && offsetof(Ray, filter) == 0x24 && sizeof(Surface) == 0x18 && sizeof(Cast) == 0x18 && sizeof(Point) == 0x28);
// The game gets every hit through a virtual function of its collector. At +4 is how far hits still interest it.
struct Collector { addr table; float until; };

bool g_bodies = false;                                     // Jolt also moves the loose bodies
bool g_compare = false, g_doubt = false, g_asking = false; // doubt: Jolt answers, and Havok is asked for the report. asking: a question of
                                                           // the comparison itself, which Havok alone answers
bool g_boxes = false;                                      // Havok's broad phase is compared with ours

// A trigger (hkBvShape: a box around a hkPhantomCallbackShape): nothing hits it.
constexpr addr kTrigger = 0x7b9c30;
bool is_trigger(addr collidable) { const addr shape = shape_of(collidable); return shape && ref<addr>(shape) == kTrigger; }

physics::World& twin_world(addr world) { return twin().world(world); }
physics::ShapeRef twin_shape(addr shape) { return twin().shape(shape); }
addr twin_collidable(physics::BodyId id) { return twin().collidable(id); }
uint32_t twin_order(physics::BodyId id) { return twin().order(id); }
bool twin_ball_capsule(addr asker, addr other) { return ref<addr>(asker) == 0x7f1230 && ref<addr>(other) == 0x7f0fc4; }
Source g_source{&twin_world, &twin_shape, &twin_collidable, &twin_order, &twin_ball_capsule};

// ---- rays
bool sooner(const Hit& a, const Hit& b);
std::vector<Hit> ray_hits(addr world, const Ray& ray) {
    auto hits = g_source.world(world).cast_ray_surfaces(vec(ray.from), vec(ray.to), filter(ray.filter),
                                                        [](physics::BodyId id) { return !is_trigger(g_source.collidable(id)); });
    std::ranges::stable_sort(hits, [](const Hit& x, const Hit& y) { return sooner(x, y); });
    return hits;
}
void cast_ray(guest::Call& c) {
    const addr world = c.r.ecx, question = c.args[0];
    const Ray& ray = ref<Ray>(question);
    if (g_compare) {
        port::run_original(c);
        if (g_asking) return;
        g_asking = true;
        compare_ray(world, question, vec(ray.from), vec(ray.to), ray_hits(world, ray));
        g_asking = false;
        return;
    }
    if (g_asking) { port::run_original(c); return; }
    if (g_doubt) {
        g_asking = true;
        compare_ray(world, question, vec(ray.from), vec(ray.to), ray_hits(world, ray));
        g_asking = false;
    }
    Collector& to = ref<Collector>(c.args[1]);
    for (const Hit& hit : ray_hits(world, ray)) {
        if (hit.fraction > to.until) break;
        const zge::AlignedTemporary<Surface> surface;
        *surface = {{hit.normal.x, hit.normal.y, hit.normal.z, 0}, hit.part, hit.fraction};
        port::virtual_call<void>(&to, 0, g_source.collidable(hit.body), &*surface);
    }
}

// hkWorld::castRay(input, output), 0x6f65e0: the nearest thing, if it is nearer than what the output holds. No mission of 1 to 24 asks it.
void cast_ray_nearest(guest::Call& c) {
    struct Output { Surface surface; uint32_t unknown_18[2]; addr collidable; };
    static_assert(offsetof(Output, collidable) == 0x20);
    Output& to = ref<Output>(c.args[1]);
    const std::vector<Hit> hits = ray_hits(c.r.ecx, ref<Ray>(c.args[0]));
    if (hits.empty() || !(hits.front().fraction < to.surface.fraction)) return;
    const Hit& hit = hits.front();
    to.surface = {{hit.normal.x, hit.normal.y, hit.normal.z, 0}, hit.part, hit.fraction};
    to.collidable = g_source.collidable(hit.body);
}

// ---- shapes on their way
void give(Collector& to, addr asker, addr other, uint32_t part, Vec3 place, Vec3 normal, float distance) {
    const zge::AlignedTemporary<Part> piece;
    *piece = {shape_of(other), part, transform_of(other), other};
    const zge::AlignedTemporary<Point> point;
    *point = {{place.x, place.y, place.z, 0}, {normal.x, normal.y, normal.z, distance}, asker, part == physics::kNoPart ? other : guest::to_guest(&*piece)};
    port::virtual_call<void>(&to, 1, &*point);
}
struct Answers { std::vector<Hit> hits; std::vector<Near> start; };
// Who asks what: `phantom` is 0 for a question to the whole world, else only the things on its list count.
struct Question { addr world, asker; const Cast& cast; addr phantom = 0; uint32_t stride = 0; };
bool may_answer(const Question& q, physics::BodyId id) {
    const addr other = g_source.collidable(id);
    return other != q.asker && !is_trigger(other) && (!q.phantom || place_in_list(q.phantom, other, q.stride) >= 0);
}
// Two things at the same distance, such as two enemies in one blow: the one first that came first.
bool sooner(float a, physics::BodyId x, float b, physics::BodyId y) { return a != b ? a < b : x != y && g_source.order(x) < g_source.order(y); }
bool sooner(const Hit& a, const Hit& b) { return sooner(a.fraction, a.body, b.fraction, b.body); }
bool sooner(const Near& a, const Near& b) { return sooner(a.distance, a.body, b.distance, b.body); }
void sort_as_havok(const Question& q, auto& found) {
    if (!q.phantom) std::ranges::stable_sort(found, [](const auto& x, const auto& y) { return sooner(x, y); });
    else std::ranges::stable_sort(found, [&](const auto& x, const auto& y) {
        return x.body != y.body && place_in_list(q.phantom, g_source.collidable(x.body), q.stride) > place_in_list(q.phantom, g_source.collidable(y.body), q.stride);
    });
}
Answers cast_answers(const Question& q, bool wants_start) {
    const auto& [world, asker, cast, phantom, stride] = q;
    physics::World& w = g_source.world(world);
    const auto shape = g_source.shape(shape_of(asker));
    const auto from = place(transform_of(asker));
    auto f = filter(filter_of(asker));
    f.all = phantom != 0;
    const auto others = [&](physics::BodyId id) { return may_answer(q, id); };
    Answers a{w.cast_shape_surfaces(shape, from, vec(cast.to), f, others, cast.more_depth), {}};
    // Havok's agent for these two has the capsule second, and names the place on the second one.
    for (Hit& h : a.hits)
        if (h.fraction <= 0 && g_source.ball_meets_capsule(shape_of(asker), shape_of(g_source.collidable(h.body)))) h.place = h.own;
    if (wants_start) a.start = w.near(shape, from, cast.start_within, f, others);
    sort_as_havok(q, a.hits), sort_as_havok(q, a.start);
    return a;
}
void answer_cast(const Question& q, Collector* hits, Collector* start) {
    const addr asker = q.asker;
    const Answers a = cast_answers(q, start);
    if (start) for (const Near& n : a.start) {
        if (n.distance > start->until) continue;           // not break: they need not come nearest first
        give(*start, asker, g_source.collidable(n.body), n.part, n.place, n.normal, n.distance);
    }
    if (hits) for (const Hit& h : a.hits) {
        if (h.fraction > hits->until) continue;
        give(*hits, asker, g_source.collidable(h.body), h.part, h.place, h.normal, h.fraction);
    }
}
void compare(const Question& q, bool wants_start) {
    if (g_asking) return;
    g_asking = true;
    const Answers a = cast_answers(q, wants_start);
    const addr cast = guest::to_guest(&q.cast);
    compare_cast([&](addr hits, addr start) {
        if (q.phantom) guest::thiscall(q.stride == 4 ? 0x6f9d80 : 0x6fd8f0, q.phantom, {q.phantom + 0xa0, cast, hits, start});
        else guest::thiscall(0x6f6620, q.world, {q.asker, cast, hits, start});
    }, q.asker, cast, havok::vec(transform_of(q.asker) + 0x30), vec(q.cast.to), a.hits, wants_start ? &a.start : nullptr);
    g_asking = false;
}
void cast_in_world(guest::Call& c) {                       // hkWorld::linearCast(collidable, input, hits, start)
    const addr world = c.r.ecx, asker = c.args[0], hits = c.args[2], start = c.args[3];
    const Question q{world, asker, ref<Cast>(c.args[1])};
    if (g_compare) {
        port::run_original(c);                             // registers and arguments are the original's from here on
        compare(q, start != 0);
    } else if (g_asking) port::run_original(c);
    else {
        if (g_doubt) compare(q, start != 0);
        answer_cast(q, guest::ptr<Collector>(hits), guest::ptr<Collector>(start));
    }
}
// A trigger (kTrigger) is told who comes and goes by its agent, while a caching phantom asks what it meets:
// comes, when the way hits the box or begins near it, and goes, when a later question finds neither. Nothing else in the game would tell it about
// characters. The agents belong to Havok's list, which also signs off what disappears, so they stay with it until areas and lists are ours.
template <class F> void each_trigger(addr phantom, F&& tell) {
    const List& near = ref<List>(phantom + 0x120);         // the game may change it when it hears of somebody
    for (int32_t i = near.count; i-- > 0;) {
        if (i >= near.count) continue;
        const addr entry = near.items + 8 * uint32_t(i), other = ref<addr>(entry + 4);
        if (is_trigger(other)) tell(guest::ptr(ref<addr>(entry)), other);
    }
}
void cast_at_triggers(const Question& q, Vec3 from, addr hits, addr start) {
    struct Input { uint32_t dispatcher, unknown_04; float within; uint32_t unknown_0c; Vec4 way; float more_depth, length; uint32_t unknown_28; }; // hkLinearCastCollisionInput
    each_trigger(q.phantom, [&](void* agent, addr other) {
        const addr usual = ref<addr>(q.world + 0x74);
        const port::Temporary<Input> input;
        std::memcpy(&*input, guest::ptr(usual), 16);
        const Vec3 way{q.cast.to.x - from.x, q.cast.to.y - from.y, q.cast.to.z - from.z};
        input->within = q.cast.start_within, input->way = {way.x, way.y, way.z, 0}, input->more_depth = q.cast.more_depth;
        input->length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z), input->unknown_28 = ref<uint32_t>(usual + 0x20);
        port::virtual_call<void>(agent, 4, q.asker, other, &*input, hits, start);
    });
}

template <uint32_t Stride> void place_and_cast(guest::Call& c) { // hkShapePhantom::setPositionAndLinearCast(place, input, hits, start)
    if (g_asking) { port::run_original(c); return; }
    const addr phantom = c.r.ecx, world = ref<addr>(phantom + 8), asker = collidable_of(phantom), hits = c.args[2], start = c.args[3];
    const Cast& cast = ref<Cast>(c.args[1]);
    const Question q{world, asker, cast, phantom, Stride};
    if (g_compare) {
        port::run_original(c);
        compare(q, start != 0);
        return;
    }
    ref<Vec4>(phantom + 0xa0) = ref<Vec4>(c.args[0]);
    // The box around the way, for the things that watch who passes through them.
    struct Box { float least[4], most[4]; };
    const port::Temporary<Box> box;
    const float room = contact_distance_of(world) * 0.5f + cast.start_within;
    port::virtual_call<void>(guest::ptr(shape_of(asker)), 3, phantom + 0x70, room, &*box);
    for (uint32_t i = 0; i < 4; ++i) {
        const float way = (&cast.to.x)[i] - ref<float>(c.args[0] + 4 * i);
        (way < 0 ? box->least : box->most)[i] += way;
    }
    port::Original<void(addr, const Box*)>{"xmen", 0x6f5b90}(phantom, &*box); // brings its list up to date
    if (g_doubt) compare(q, start != 0);
    if (Stride == 8) cast_at_triggers(q, havok::vec(phantom + 0xa0), hits, start);
    answer_cast(q, guest::ptr<Collector>(hits), guest::ptr<Collector>(start));
}

// hkCachingShapePhantom::getClosestPoints(collector): what a character touches where it stands. The original asks the agents of its list, which only
// the original of place_and_cast keeps up to date, so both have to be answered by the same engine.
void closest_points(guest::Call& c) {
    if (g_asking) { port::run_original(c); return; }
    const addr phantom = c.r.ecx, world = ref<addr>(phantom + 8), asker = collidable_of(phantom), to = c.args[0];
    const float within = contact_distance_of(world);       // the caller widens it for this question
    const auto answers = [&] {
        const Cast none{};
        const Question q{world, asker, none, phantom, 8};
        physics::World& w = g_source.world(world);
        auto f = filter(filter_of(asker));
        f.all = true;
        auto found = w.near(g_source.shape(shape_of(asker)), place(transform_of(asker)), within, f, [&](physics::BodyId id) { return may_answer(q, id); });
        sort_as_havok(q, found);
        return found;
    };
    const auto compare = [&] {
        g_asking = true;
        compare_support([&](addr, addr near) { guest::thiscall(0x6fdba0, phantom, {near}); }, asker, within, answers());
        g_asking = false;
    };
    if (g_compare) {
        port::run_original(c);
        compare();
        return;
    }
    if (g_doubt) compare();
    each_trigger(phantom, [&](void* agent, addr other) { port::virtual_call<void>(agent, 3, asker, other, ref<addr>(world + 0x74), to); });
    Collector& points = ref<Collector>(to);
    for (const Near& n : answers())
        if (n.distance <= points.until) give(points, asker, g_source.collidable(n.body), n.part, n.place, n.normal, n.distance);
}

// ---- what a shape of the game touches where it is, asked of the whole world
struct Input { uint32_t dispatcher, unknown_04; float within; }; // hkCollisionInput, as far as it matters here
std::vector<Near> near_in_world(addr world, addr asker, float within) {
    const Cast none{};
    const Question q{world, asker, none};
    physics::World& w = g_source.world(world);
    auto found = w.near(g_source.shape(shape_of(asker)), place(transform_of(asker)), within, filter(filter_of(asker)), [&](physics::BodyId id) { return may_answer(q, id); });
    sort_as_havok(q, found);
    return found;
}
void find_contacts(guest::Call& c) {                       // hkWorld::getClosestPoints(collidable, input, points)
    const addr world = c.r.ecx, asker = c.args[0], input = c.args[1];
    const float within = ref<Input>(input).within;
    if (g_asking) { port::run_original(c); return; }
    const auto compare = [&] {
        g_asking = true;
        compare_contacts([&](addr, addr near) { guest::thiscall(0x6f9060, world, {asker, input, near}); }, asker, within, near_in_world(world, asker, within));
        g_asking = false;
    };
    if (g_compare) port::run_original(c);
    if (g_compare || g_doubt) compare();
    if (g_compare) return;
    Collector& points = ref<Collector>(c.args[2]);
    for (const Near& n : near_in_world(world, asker, within))
        if (n.distance <= points.until) give(points, asker, g_source.collidable(n.body), n.part, n.place, n.normal, n.distance);
}
void collect_touched(guest::Call& c) {                     // hkWorld::getPenetrations(collidable, input, pairs)
    const addr world = c.r.ecx, asker = c.args[0], input = c.args[1], pairs = c.args[2];
    if (g_asking) { port::run_original(c); return; }
    const auto touched = [&] {
        std::vector<Near> found = near_in_world(world, asker, 0);
        std::erase_if(found, [](const Near& n) { return n.distance >= 0; });
        return found;
    };
    const auto compare = [&] {
        g_asking = true;
        compare_touched([&](addr p) { guest::thiscall(0x6f9210, world, {asker, input, p}); }, asker, touched());
        g_asking = false;
    };
    if (g_compare) port::run_original(c);
    if (g_compare || g_doubt) compare();
    if (g_compare) return;
    struct Pairs { addr table; uint8_t has_enough; };      // hkCdBodyPairCollector
    for (const Near& n : touched()) {
        if (ref<Pairs>(pairs).has_enough) return;
        port::virtual_call<void>(guest::ptr(pairs), 1, asker, g_source.collidable(n.body));
    }
}

// ---- a phantom asks what it touches where it is, without agents. Havok's own go through its dispatcher, so with XMN_PHYSICS=own these stand in:
// hkSimpleShapePhantom::getClosestPoints(points), and getPenetrations(pairs) of both kinds of shape phantoms. Only what is on the list counts.
std::vector<Near> near_in_list(addr phantom, uint32_t stride, float within) {
    const addr world = ref<addr>(phantom + 8), asker = collidable_of(phantom);
    const Cast none{};
    const Question q{world, asker, none, phantom, stride};
    physics::World& w = g_source.world(world);
    auto f = filter(filter_of(asker));
    f.all = true;
    auto found = w.near(g_source.shape(shape_of(asker)), place(transform_of(asker)), within, f, [&](physics::BodyId id) { return may_answer(q, id); });
    sort_as_havok(q, found);
    return found;
}
void phantom_points(guest::Call& c) {
    const addr phantom = c.r.ecx, asker = collidable_of(phantom);
    Collector& points = ref<Collector>(c.args[0]);
    for (const Near& n : near_in_list(phantom, 4, contact_distance_of(ref<addr>(phantom + 8))))
        if (n.distance <= points.until) give(points, asker, g_source.collidable(n.body), n.part, n.place, n.normal, n.distance);
}
template <uint32_t Stride> void phantom_penetrations(guest::Call& c) {
    const addr phantom = c.r.ecx, asker = collidable_of(phantom), pairs = c.args[0];
    struct Pairs { addr table; uint8_t has_enough; };      // hkCdBodyPairCollector
    for (const Near& n : near_in_list(phantom, Stride, 0)) {
        if (ref<Pairs>(pairs).has_enough) return;
        if (n.distance < 0) port::virtual_call<void>(guest::ptr(pairs), 1, asker, g_source.collidable(n.body));
    }
}

// ---- time goes on
void step(guest::Call& c) {                                // hkWorld::stepDeltaTime(seconds)
    const addr world = c.r.ecx;
    const float seconds = std::bit_cast<float>(c.args[0]);
    if (g_boxes) count_step();
    if (g_compare || g_bodies) take_step(world);
    port::run_original(c);                                 // with g_bodies still for areas, contact events and sleep
    if (g_compare || g_bodies) finish_step(world, seconds, g_bodies);
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::None, arguments, port::At::None, false};
}
constexpr port::Binding kStep{"xmen", 0x6f5e80, "havok::step", &step, port::Convention::Thiscall, port::Result::Dword, 1, port::At::Eax, false};
constexpr port::Binding kTable[] = {
    method(0x6f5f20, "havok::cast_ray", &cast_ray, 2),
    kStep,
    method(0x6f6620, "havok::cast_in_world", &cast_in_world, 4),
    method(0x6f9d80, "havok::place_and_cast", &place_and_cast<4>, 4),
    method(0x6fd8f0, "havok::place_and_cast_caching", &place_and_cast<8>, 4),
    method(0x6fdba0, "havok::closest_points", &closest_points, 1),
    method(0x6f9060, "havok::find_contacts", &find_contacts, 3),
    method(0x6f9210, "havok::collect_touched", &collect_touched, 3),
};
constexpr port::Binding kOwnQuestions[] = {
    method(0x6f65e0, "havok::cast_ray_nearest", &cast_ray_nearest, 2),
    method(0x6fa060, "havok::phantom_points", &phantom_points, 1),
    method(0x6fa0f0, "havok::phantom_penetrations", &phantom_penetrations<4>, 1),
    method(0x6fdbf0, "havok::caching_penetrations", &phantom_penetrations<8>, 1),
};
} // namespace

void use_source(const Source& source) { g_source = source; }
void install() {
    port::install(own_bindings(), port::mode_from_environment());
    const char* const v = std::getenv("XMN_PHYSICS");
    const port::Mode mode = port::mode_from_environment();
    // Unless asked otherwise, areas are ours where the rewritten game plays. With the original program, and where both are compared, they stay
    // Havok's: what our broad phase holds is not part of the program's memory, so whatever reaches it cannot be compared.
    const std::string_view wish = v && *v ? v : mode == port::Mode::Native ? "areas" : "havok";
    if (wish == "havok") return;
    if (wish != "areas" && wish != "jolt" && wish != "bodies" && wish != "compare" && wish != "boxes" && wish != "own") {
        log::error(log::Cat::Compat, "XMN_PHYSICS={} is not one of areas, jolt, bodies, compare, boxes, own, havok", wish);
        return;
    }
    g_boxes = wish == "compare" || wish == "boxes";
    // Comparing, Havok's broad phase stays and ours stands beside it; else ours takes its place, and the lists with it.
    if (g_boxes) port::install(box_bindings(), port::Mode::Native);
    else {
        port::install(area_bindings(), port::Mode::Native);
        port::install(entry_bindings(), port::Mode::Native);
        port::install(list_bindings(), mode == port::Mode::Check ? port::Mode::Check : port::Mode::Native);
    }
    if (wish == "boxes") {
        port::install(std::span(&kStep, 1), port::Mode::Native);
        log::info(log::Cat::App, "Havok answers, and our broad phase gets the same calls");
        return;
    }
    if (wish == "areas") {
        log::info(log::Cat::App, "areas are ours: broad phase and lists; everything else is Havok's");
        return;
    }
    if (wish == "own") {                                   // the questions here, all else is bodies::install_own()
        port::install(std::span(kTable).subspan(0, 1), port::Mode::Native);
        port::install(std::span(kTable).subspan(2), port::Mode::Native);
        port::install(kOwnQuestions, port::Mode::Native);
        return;
    }
    g_compare = wish == "compare", g_bodies = wish == "bodies";
    g_doubt = !g_compare && std::getenv("XMN_PHYSICS_REPORT");
    log::info(log::Cat::App, "{}", g_compare ? "Jolt gets the questions of the game to Havok, too" : "Jolt answers for Havok where it can already; recordings of other runs do not fit");
    port::install(kTable, port::Mode::Native);
}
void report() {
    if (g_compare || g_doubt) report_comparison();
    if (!g_boxes) return;
    std::ostringstream text;
    report_boxes(text);
    if (const char* const path = std::getenv("XMN_PHYSICS_REPORT")) std::ofstream(path, g_compare ? std::ios::app : std::ios::trunc) << text.str();
    else log::info(log::Cat::App, "Our broad phase against Havok's\n{}", text.str());
}
} // namespace xmn::havok
