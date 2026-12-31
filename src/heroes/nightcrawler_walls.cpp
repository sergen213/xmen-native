// Nightcrawler on walls and edges: what is behind and above them, and how he turns there.
#include "heroes/hero_parts.h"
#include "heroes/iceman_commands.h"
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
using port::addr;
namespace {
const float kZero = 0, kHalf = 0.5f, kNothing = 9.99999975e-06f, kLessThanNothing = -9.99999975e-06f;
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
bool is_none(float v) { return zge::absolute(v) < kNothing; }
const Vector& normal_of_wall(const Hero* h) { return at<Vector>(h->mover.get(), 0x490); }
const Vector& place_at_wall(const Hero* h) { return at<Vector>(h->mover.get(), 0x4b0); }
void turn(Hero* h, const Matrix* to, bool at_once) {
    if (at_once) turn_hero(h, to);
    else port::virtual_call<void>(h, 25, to);
}
// Along the wall, to the side to which he looks already.
void turn_along_wall(Hero* h, bool at_once) {
    const Vector &up = guest::ref<Vector>(kUp), &n = normal_of_wall(h), &ahead = h->mover->axes.row[2];
    const StackObject<Vector> along;
    put(along.get(), {float(x87(up.z) * n.y - x87(up.y) * n.z), float(x87(up.x) * n.z - x87(up.z) * n.x), float(x87(up.y) * n.x - x87(up.x) * n.y), 0});
    const x87 same = x87(along->z) * ahead.z + x87(along->y) * ahead.y + x87(along->x) * ahead.x;
    if (!(same > kNothing) && same < kLessThanNothing) put(along.get(), {-along->x, -along->y, -along->z, 0});
    const StackMatrix m;
    look_along(m.get(), along.get());
    turn(h, m.get(), at_once);
}
// Whether the way there is free, but for things that `counts` lets through.
template <class F> uint32_t is_way_free(Caster* caster, const Vector& from, const Vector& to, F passes) {
    const StackObject<Ray> ray;
    put(&ray->from, from);
    put(&ray->to, to);
    caster->prepare(&ray->from, &ray->to);
    caster->cast(ray.get());
    for (int32_t i = 0; i < caster->found.count; ++i)
        if (!passes(caster->found.data.get()[i].what.get())) return 0;
    return 1;
}
Caster* caster_of(Nightcrawler* n) { return reinterpret_cast<Caster*>(n->caster.get()); }
bool is_no_obstacle(Collidable* c) { return zge::dynamic_cast_to(guest::ptr<void>(entity_of(c)), kEntityType, kPassableType) != nullptr; }
}

// ---- casts ---------------------------------------------------------------------------------------------------------------------------
FirstContact* FirstContact::begin(uint32_t limit_) {
    found = 0;
    part = set_only_04 = 3.40282347e+38f;
    table = kTable;
    guest::ref<uint32_t>(guest::to_guest(&limit)) = limit_;
    return this;
}
NearestHit* begin_wall_hit(NearestHit* h) {
    h->begin(NearestHit::kWall);
    return h;
}
void Caster::prepare(const Vector* a, const Vector* b) {
    const StackObject<zge::Box> box;
    const auto set = [&](float Vector::* k) {
        const bool first = a->*k < b->*k;
        box->low.*k = float(x87(first ? a->*k : b->*k) - margin);
        box->high.*k = float(x87(first ? b->*k : a->*k) + margin);
    };
    set(&Vector::x);
    set(&Vector::y);
    set(&Vector::z);
    set_box_of_phantom(phantom.get(), box.get());
    found.count = 0;
    guest::ref<float>(guest::to_guest(this) + 4) = 1;
    done = 0;
}
void Caster::cast(const Ray* r) {
    cast_ray_in_phantom(phantom.get(), r, this);
    from = r->from;
    to = r->to;
    done = 1;
}

// ---- turning ---------------------------------------------------------------------------------------------------------------------------
void face_direction(Hero* h, const Vector* direction, uint32_t at_once) {
    const Vector& none = *origin;
    if (is_none(float(x87(direction->x) - none.x)) && is_none(float(x87(direction->y) - none.y)) && is_none(float(x87(direction->z) - none.z))) return;
    const StackMatrix m;
    look_along(m.get(), direction);
    turn(h, m.get(), at_once != 0);
}
void face_level(Hero* h, const Vector* direction, uint32_t at_once) {
    const StackObject<Vector> level;
    *level.get() = {direction->x, 0, direction->z, direction->w};
    face_direction(h, level.get(), at_once);
}
// Before the wall, as far away as he is thick.
void put_at_next_wall(Hero* h, const uint8_t* wall) {
    static const float kGap = 0.100000001f;
    const x87 distance = x87(at<float>(h->player->hero->mover.get(), 0x594)) + kGap;
    const Vector &normal = at<Vector>(wall, 0x40), &place = at<Vector>(wall, 0x50);
    const StackObject<Vector> to;
    to->x = float(distance * normal.x + place.x);
    to->y = float(x87(float(distance * normal.y)) + place.y);
    to->z = float(x87(float(distance * normal.z)) + place.z);
    put_hero(h, to.get());
}
void put_at_wall(Hero* h, uint32_t at_once) {
    if (at_once) put_hero(h, &place_at_wall(h));
    else port::virtual_call<void>(h, 23, &place_at_wall(h));
}
void put_along_wall(Hero* h, uint32_t at_once) {
    put_at_wall(h, at_once);
    turn_along_wall(h, at_once != 0);
}
void face_wall(Hero* h) {
    const StackMatrix m;
    look_along(m.get(), &normal_of_wall(h));
    turn(h, m.get(), false);
}
void face_along_wall(Hero* h) { turn_along_wall(h, false); }

// ---- walls -------------------------------------------------------------------------------------------------------------------------------
uint32_t is_wall_smooth(Hero* h) {
    constexpr uint32_t kSmooth = 0x64;
    return zge::has_property(properties_of_place(at(h->mover.get(), 0x460), at(h->mover.get(), 0x450)), 1, kSmooth);
}
uint32_t looks_along_next_wall(Hero* h) {
    static const float kDegrees = 0.00549316406f, kRight = 90;
    constexpr Tuning<float> most{0x8c790c};
    const Mover* const m = h->mover.get();
    const Vector &n = at<Vector>(m, 0x500), &ahead = m->axes.row[2];
    const float cosine = float(x87(n.z) * ahead.z + x87(n.y) * ahead.y + x87(n.x) * ahead.x);
    return x87(int32_t(int16_t(angle_of_cosine(cosine)))) * kDegrees - kRight <= x87(float(most));
}
// Whether the stick points along the wall that he is on: to one of its sides, within the angle of the game's setting.
static uint32_t stick_runs_along_wall(NightcrawlerCommands* c) {
    static const float kDegrees = 0.00549316406f;
    constexpr Tuning<float> most{0x8c790c};
    const port::Temporary<Vector> stick;
    if (!wanted_direction(&*stick, c->hero.get(), 0)) return 0;
    const Vector& n = at<Vector>(c->hero->mover.get(), 0x500);
    const Vector& up = guest::ref<Vector>(kUp);
    const float x = float(x87(up.z) * n.y - x87(up.y) * n.z), y = float(x87(up.x) * n.z - x87(up.z) * n.x), z = float(x87(up.y) * n.x - x87(up.x) * n.y);
    const x87 scale = x87(1.0f) / zge::square_root(x87(z) * z + x87(y) * y + x87(x) * x);
    const float cosine = float(x87(stick->z) * (z * scale) + x87(stick->y) * (y * scale) + x87(stick->x) * (x * scale));
    return x87(int32_t(int16_t(angle_of_cosine(zge::absolute(cosine))))) * kDegrees <= x87(float(most));
}
uint32_t stick_points_off_wall(NightcrawlerCommands* c) {
    constexpr uint8_t kTeleporting = NightcrawlerCommands::Teleporting;
    const Mover* const m = c->hero->mover.get();
    const port::Temporary<Vector> stick;
    const uint32_t moved = wanted_direction(&*stick, c->hero.get(), 0);
    const Vector& n = at<Vector>(m, 0x500);
    if (moved) return float(x87(stick->z) * n.z + x87(stick->y) * n.y + x87(stick->x) * n.x) < kLessThanNothing;
    // Without the stick: where he looks, or where his body does while he teleports not.
    const Vector& way = c->current == kTeleporting ? m->axes.row[2] : at<Vector>(m, 0x360);
    return x87(n.z) * way.z + x87(n.y) * way.y + x87(n.x) * way.x < x87(kLessThanNothing);
}
uint32_t grabs_next_wall(NightcrawlerCommands* c) {
    constexpr uint32_t kRuns = NightcrawlerCommands::RunsOnWall, kJumpsOff = NightcrawlerCommands::JumpsOffWall;
    if (stick_runs_along_wall(c)) {
        c->change(0, NightcrawlerCommands::Climbing, kRuns, c->current == NightcrawlerCommands::Teleporting ? 0u : 1u);
        return 1;
    }
    if (!stick_points_off_wall(c)) return 0;
    c->change(0, NightcrawlerCommands::Climbing, kJumpsOff);
    return 1;
}
uint32_t read_teleport_place(const void* target, Vector* to) {
    const auto* const t = static_cast<const Nightcrawler::Target*>(target);
    put(to, t->place);
    return t->found != 0;
}
// Another place on a wall in the direction of the stick, without anything in between.
static uint32_t finds_next_wall(Nightcrawler* n, float reach) {
    Mover* const m = n->mover.get();
    const uint32_t found = find_next_wall(n, &at<Vector>(m, 0x4c0), n->wall_sphere, std::bit_cast<uint32_t>(reach), 0.4f, 0);
    if (!found) return 0;
    return is_way_free(caster_of(n), m->place, at<Vector>(m, 0x510), [&](Collidable* c) { return material_of(c) == at(m, 0x4c8); }) ? found : 0;
}
uint32_t finds_next_wall(Nightcrawler* n) { return finds_next_wall(n, 0); }
uint32_t finds_next_wall_near(Nightcrawler* n) { return finds_next_wall(n, 2); }
uint32_t finds_wall(Nightcrawler* n) {
    Mover* const m = n->mover.get();
    n->move_phantom();
    const uint32_t found = find_wall(n, &at<Vector>(m, 0x450), &at<Vector>(m, 0x4c0), n->phantom.get(), 0, 0, 0xc0000000, 0xfc0, 0);
    if (!found) return 0;
    const auto* const caster = caster_of(n);
    const StackObject<Ray> ray;
    put(&ray->from, m->place);
    put(&ray->to, place_at_wall(n));
    caster_of(n)->prepare(&ray->from, &ray->to);
    caster_of(n)->cast(ray.get());
    // The first real obstacle decides: it has to be the wall itself.
    for (int32_t i = 0; i < caster->found.count; ++i) {
        Collidable* const c = caster->found.data.get()[i].what.get();
        if (!is_no_obstacle(c)) return material_of(c) == at(m, 0x460) ? found : 0;
    }
    return found;
}
uint32_t NightcrawlerCommands::finds_vault() {
    static const float kLower = 0.100000001f;
    if (!is_just_pressed(Vault)) return 0;
    Nightcrawler* const n = hero.get();
    look_for_vault(n, &n->mover->axes.row[2]);
    Entity* const e = n->vault_choice->slot<Entity*>(17, 0u);
    if (!e) return 0;
    const Vector* const p = e->position();
    if (!p) return 0;
    const Vector& here = n->mover->place;
    return is_way_free(caster_of(n), here, {p->x, float(x87(p->y) - kLower), p->z, 0}, [&](Collidable* c) { return guest::ptr<Entity>(entity_of(c)) == e || is_no_obstacle(c); });
}

// ---- climbing ------------------------------------------------------------------------------------------------------------------------------
// Which of the climbing animations fits to his speed. The commands have the same numbers.
uint32_t NightcrawlerCommands::climbing_animation() {
    constexpr uint8_t kSets[] = {0, 1, 2, 3, 3, 4, 0};
    constexpr uint32_t kStands = 0, kSlow = 1, kFaster = 2, kFastest = 3, kWaits = 6;
    static const float kFast = 0.457877815f, kMiddle = 0.117877781f, kStill = 9.99999975e-05f, kLessMiddle = 0.104544453f, kLessFast = 0.431211144f, kSoon = 0.100000001f;
    const Mover* const m = hero->mover.get();
    const Vector& v = at<Vector>(m, 0x20);
    const float square = float(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z);
    const bool stick = !(is_none(move_stick[0]) && is_none(move_stick[1]));
    const auto waits = [&](float time) { return time > kHalf ? kWaits : kStands; };
    const uint32_t set = action < std::size(kSets) ? kSets[action] : action == 0x14 ? 0u : 4u;
    switch (set) {
    case 0:
        if (square > kFast) return kFastest;
        if (square > kMiddle) return kFaster;
        return square < kStill ? uint32_t(action) : kSlow;
    case 1:
        if (!stick) return since[1] < kSoon ? waits(at<float>(m, 0x520)) : kStands;
        if (square > kFast) return kFastest;
        return square > kMiddle ? kFaster : uint32_t(action);
    case 2:
        if (!stick) return since[1] < kSoon ? waits(at<float>(m, 0x520)) : kStands;
        if (square > kFast) return kFastest;
        return square < kLessMiddle ? kSlow : uint32_t(action);
    case 3:
        if (!stick) return waits(since[1]);
        if (square < kLessFast) return kFaster;
        return square < kLessMiddle ? kSlow : uint32_t(action);
    default: return action;
    }
}
// Speeds up towards the direction of the stick, and plays the animation as fast as that.
void NightcrawlerCommands::climb(float seconds) {
    constexpr float kPerSpeed[] = {0, 0.721605301f, 0.245490566f, 0.110126778f, 0.245490566f};
    const StackObject<Vector> wanted;
    across(wanted.get(), kUp, &at<Vector>(hero->mover.get(), 0x30));
    Vector& w = *wanted;
    const float length = float(zge::square_root(x87(w.z) * w.z + x87(w.y) * w.y + x87(w.x) * w.x));
    if (!is_none(length)) {
        const x87 part = 1 / x87(length);
        put(&w, {float(part * w.x), float(part * w.y), float(part * w.z), 0});
    }
    const float along = float(x87(w.z) * climbing.z + x87(w.y) * climbing.y + x87(w.x) * climbing.x);
    const uint32_t who = index_of_hero(hero.get());
    const x87 now = along > kNothing ? along : kZero;
    const x87 faster = x87(seconds) * tuning_array<float>(kRunningAcceleration, who) + now, most = x87(tuning_array<float>(kRunningSpeeds, who)) * length;
    const x87 speed = faster > most ? x87(length) * tuning_array<float>(kRunningSpeeds, who) : faster;
    put(&climbing, {float(w.x * speed), float(w.y * speed), float(w.z * speed), 0});
    if (action < 1 || action > 4) return;
    const x87 rate = speed * kPerSpeed[action];
    float play = rate > kZero ? float(rate) : 0;
    if (action == 3 && !(rate < 1)) play = 1;
    set_animation_speed(hero->model(), play);
}
} // namespace xmn::heroes
