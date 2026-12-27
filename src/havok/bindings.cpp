#include "havok/bindings.h"
#include "core/log.h"
#include "havok/compare.h"
#include "havok/objects.h"
#include "havok/twin.h"
#include <bit>
#include <cstdlib>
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

// ---- rays
std::vector<Hit> ray_hits(addr world, const Ray& ray) { return twin().world(world).cast_ray_surfaces(vec(ray.from), vec(ray.to), filter(ray.filter)); }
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
        const port::Temporary<Surface> surface;
        *surface = {{hit.normal.x, hit.normal.y, hit.normal.z, 0}, hit.part, hit.fraction};
        port::virtual_call<void>(&to, 0, twin().collidable(hit.body), &*surface);
    }
}

// ---- shapes on their way
void give(Collector& to, addr asker, addr other, uint32_t part, Vec3 place, Vec3 normal, float distance) {
    const port::Temporary<Part> piece;
    *piece = {shape_of(other), part, transform_of(other), other};
    const port::Temporary<Point> point;
    *point = {{place.x, place.y, place.z, 0}, {normal.x, normal.y, normal.z, distance}, asker, part == physics::kNoPart ? other : guest::to_guest(&*piece)};
    port::virtual_call<void>(&to, 1, &*point);
}
struct Answers { std::vector<Hit> hits; std::vector<Near> start; };
Answers cast_answers(addr world, addr asker, const Cast& cast, bool wants_start) {
    physics::World& w = twin().world(world);
    const auto shape = twin().shape(shape_of(asker));
    const auto from = place(transform_of(asker));
    const auto f = filter(filter_of(asker));
    const auto others = [&](physics::BodyId id) { return twin().collidable(id) != asker; };
    Answers a{w.cast_shape_surfaces(shape, from, vec(cast.to), f, others, cast.more_depth), {}};
    if (wants_start) a.start = w.near(shape, from, cast.start_within, f, others);
    return a;
}
void answer_cast(addr world, addr asker, const Cast& cast, Collector* hits, Collector* start) {
    const Answers a = cast_answers(world, asker, cast, start);
    if (start) for (const Near& n : a.start) {
        if (n.distance > start->until) break;
        give(*start, asker, twin().collidable(n.body), n.part, n.place, n.normal, n.distance);
    }
    if (hits) for (const Hit& h : a.hits) {
        if (h.fraction > hits->until) break;
        give(*hits, asker, twin().collidable(h.body), h.part, h.place, h.normal, h.fraction);
    }
}
void compare(addr world, addr asker, const Cast& cast, bool wants_start) {
    if (g_asking) return;
    g_asking = true;
    const Answers a = cast_answers(world, asker, cast, wants_start);
    compare_cast(world, asker, guest::to_guest(&cast), havok::vec(transform_of(asker) + 0x30), vec(cast.to), a.hits, wants_start ? &a.start : nullptr);
    g_asking = false;
}
void cast_in_world(guest::Call& c) {                       // hkWorld::linearCast(collidable, input, hits, start)
    const addr world = c.r.ecx, asker = c.args[0], hits = c.args[2], start = c.args[3];
    const Cast& cast = ref<Cast>(c.args[1]);
    if (g_compare) {
        port::run_original(c);                             // registers and arguments are the original's from here on
        compare(world, asker, cast, start != 0);
    } else if (g_asking) port::run_original(c);
    else {
        if (g_doubt) compare(world, asker, cast, start != 0);
        answer_cast(world, asker, cast, guest::ptr<Collector>(hits), guest::ptr<Collector>(start));
    }
}
void place_and_cast(guest::Call& c) {                      // hkShapePhantom::setPositionAndLinearCast(place, input, hits, start)
    const addr phantom = c.r.ecx, world = ref<addr>(phantom + 8), asker = collidable_of(phantom), hits = c.args[2], start = c.args[3];
    const Cast& cast = ref<Cast>(c.args[1]);
    if (g_compare) {
        port::run_original(c);
        compare(world, asker, cast, start != 0);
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
    port::Original<void(addr, const Box*)>{"xmen", 0x6f5b90}(phantom, &*box);
    if (g_doubt) compare(world, asker, cast, start != 0);
    answer_cast(world, asker, cast, guest::ptr<Collector>(hits), guest::ptr<Collector>(start));
}

// ---- time goes on
void step(guest::Call& c) {                                // hkWorld::stepDeltaTime(seconds)
    const addr world = c.r.ecx;
    const float seconds = std::bit_cast<float>(c.args[0]);
    if (g_compare || g_bodies) take_step(world);
    port::run_original(c);                                 // with g_bodies still for areas, contact events and sleep
    if (g_compare || g_bodies) finish_step(world, seconds, g_bodies);
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::None, arguments, port::At::None, false};
}
constexpr port::Binding kTable[] = {
    method(0x6f5f20, "havok::cast_ray", &cast_ray, 2),
    {"xmen", 0x6f5e80, "havok::step", &step, port::Convention::Thiscall, port::Result::Dword, 1, port::At::Eax, false},
    method(0x6f6620, "havok::cast_in_world", &cast_in_world, 4),
    method(0x6f9d80, "havok::place_and_cast", &place_and_cast, 4),
    method(0x6fd8f0, "havok::place_and_cast_caching", &place_and_cast, 4),
};
} // namespace

void install() {
    const char* const v = std::getenv("XMN_PHYSICS");
    const std::string_view wish = v ? v : "";
    if (wish != "jolt" && wish != "bodies" && wish != "compare") return;
    g_compare = wish == "compare", g_bodies = wish == "bodies";
    g_doubt = !g_compare && std::getenv("XMN_PHYSICS_REPORT");
    log::info(log::Cat::App, "{}", g_compare ? "Jolt gets the questions of the game to Havok, too" : "Jolt answers for Havok where it can already; recordings of other runs do not fit");
    port::install(kTable, port::Mode::Native);
}
void report() { if (g_compare || g_doubt) report_comparison(); }
} // namespace xmn::havok
