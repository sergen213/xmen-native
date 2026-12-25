// Whom Nightcrawler hits, whom he vaults over, and to whom he teleports.
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/memory.h"

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
constexpr float kMost = 3.40282347e+38f;
const float kNothing = 9.99999975e-06f, kNegativeNothing = -9.99999975e-06f, kScale = 4000, kOne = 1, kQuarter = 0.25f;
constexpr Tuning<float> kReach{0x8c8e50};          // of a teleport to somebody
void* cast(Targetable* t, addr type) { return dynamic_cast_(reinterpret_cast<Entity*>(t), 0, kTargetableType, type, 0); }
Fighter* fighter(Targetable* t) { return static_cast<Fighter*>(cast(t, type_of(Kind::Fighter))); }
uint32_t is_held(Fighter* f) { return guest::ref<uint32_t>(guest::to_guest(f) + 0x514); }
bool is_solid_thing(Targetable* t) {
    auto* const thing = static_cast<Destructible*>(cast(t, type_of(Kind::Target)));
    return thing && can_be_hit(thing);
}
void clear(ChoiceQuery* q) {
    q->least_ahead = q->least_level = -kMost;
    q->least_distance = 0;
    q->reach = q->most_distance = q->most_height = kMost;
    q->angle_weight = 0.5f;
    q->hero = {};
    q->message = 0;
}
void tell(const ChoiceQuery& q, EntityEntry* e) {
    constexpr uint32_t kSeen = 0x17b87b3;
    if (q.message) e->entity->receive(kSeen, q.message);
}
bool is_none(float v) { return zge::absolute(v) < kNothing; }
}

uint32_t can_be_hit(Destructible* d) {
    constexpr uint32_t kAny = ~0u;
    const uint8_t* const rule = find_damage_rule(d->health.state(), kAny, 0, 0, 1, kAny, 0);
    if (!rule || !(rule[0] & 0x10) || rule[2]) return 1;
    return guest::ref<float>(guest::to_guest(rule) + 8) != 0;
}

// ---- near him ------------------------------------------------------------------------------------------------------------------------
TargetChoice* TargetChoice::construct() {
    construct_base();
    table = kNightcrawlerChoiceTable;
    clear(&query);
    return this;
}
TargetChoice* TargetChoice::construct_for(Hero* h) {
    construct();
    chosen = {};
    table = kMeleeChoiceTable;
    hero = keep(h);
    return this;
}
void TargetChoice::look(const ChoiceQuery* q) {
    std::memcpy(static_cast<void*>(&query), q, sizeof query);
    update();
}
uint32_t TargetChoice::can_hit(Targetable* t) {
    if (cast(t, kUnknownTargetType1) || is_solid_thing(t)) return 1;
    Fighter* const f = fighter(t);
    return f && !is_held(f);
}
uint32_t TargetChoice::can_vault(Targetable* t) {
    Fighter* const f = fighter(t);
    return f && !is_held(f);
}
void TargetChoice::score_to_hit(EntityEntry* e) {
    static const float kKeeps = 16;                // squared distance
    constexpr uint8_t kClimbs = 1;
    e->score = -1;
    if (!e->target->active()) return;
    const Vector* const at = e->entity->position();
    const Vector place = at ? *at : Vector{};
    const float x = float(x87(place.x) - query.place.x), y = float(x87(place.y) - query.place.y), z = float(x87(place.z) - query.place.z);
    const float square = float(x87(z) * z + x87(y) * y + x87(x) * x);
    if (e == chosen.get() && square <= kKeeps) e->score = 0;
    else if (square <= query.most_distance) {
        const x87 ahead = x87(z) * query.direction.z + x87(y) * query.direction.y + x87(x) * query.direction.x;
        if (hero->commands->current == kClimbs || !(ahead < kNegativeNothing)) e->score = float(zge::square_root(zge::absolute(square)) / query.reach * kScale);
    }
    if (!(e->score < 0)) tell(query, e);
}
void TargetChoice::score_to_vault(EntityEntry* e) {
    e->score = -1;
    if (!e->target->active()) return;
    const Vector* const at = e->entity->position();
    const Vector place = at ? *at : Vector{};
    const x87 x = x87(place.x) - query.place.x, y = x87(place.y) - query.place.y, z = x87(place.z) - query.place.z;
    const x87 square = z * z + y * y + x * x;
    if (!(square <= query.most_distance)) return;
    e->score = float(zge::square_root(zge::absolute(float(square))) * kQuarter * kScale);
    tell(query, e);
}

// ---- by teleporting --------------------------------------------------------------------------------------------------------------------
AttackList* AttackList::construct_for(Nightcrawler* n) {
    construct_locking(kAttackListTable);
    hero = keep(n);
    clear(&query);
    before = wanted = {};
    since_wanted = 0;
    camera = {};
    stick = in_reach = searches = 0;
    since_hidden = 0;
    return this;
}
uint32_t AttackList::accepts(Targetable* t) {
    if (cast(t, kUnknownTargetType2) || is_solid_thing(t)) return 1;
    Fighter* const f = fighter(t);
    return f && !is_held(f) && !has_grab_place(f);
}
void AttackList::score(TargetEntry* e) {
    static const float kHalf = 0.5f, kZero = 0;
    e->score = -1;
    if (!e->target->active()) return;
    const StackObject<Vector> place;
    if (Fighter* const f = fighter(e->target.get())) read_position(f, place.get());
    else e->target->read_place(place.get());
    const float x = float(x87(place->x) - query.place.x), z = float(x87(place->z) - query.place.z);
    float y = float(x87(place->y) - query.place.y);
    const float xx = float(x87(x) * x), zz = float(x87(z) * z), square = float(x87(y) * y + zz + xx);
    if (!(square <= query.most_distance) || square < query.least_distance) return;
    // Heights are compared without their sign.
    const float height = float(zge::absolute(query.place.y) - float(zge::absolute(place->y)));
    const bool is_chosen = e == chosen.get();
    if (!(zge::absolute(height) < query.most_height) && !is_chosen) return;
    if (is_chosen) {
        e->score = 0;
        return;
    }
    const float distance = float(zge::square_root(square));
    if (!is_none(distance)) y = float(kOne / x87(distance) * y);
    Vector way{x, 0, z, 0}, look{query.direction.x, 0, query.direction.z, 0};
    const auto level = [](Vector* v, float length) {
        if (is_none(length)) return;
        const x87 part = kOne / x87(length);
        *v = {float(part * v->x), float(part * kZero), float(part * v->z), 0};
    };
    level(&way, float(zge::square_root(x87(zz) + xx)));
    level(&look, float(zge::square_root(x87(look.z) * look.z + x87(look.x) * look.x)));
    const x87 rise = zge::absolute(float(x87(y) - query.direction.y)) * kHalf;
    const float cosine = float(kOne - rise * rise * kQuarter);
    if (!(zge::square_root(zge::absolute(cosine)) > query.least_level)) return;
    const x87 ahead = x87(look.z) * way.z + x87(look.y) * way.y + x87(look.x) * way.x;
    const x87 by_angle = (kOne - ahead) / (x87(kOne) - query.least_ahead) * query.angle_weight * kScale;
    e->score = float(zge::square_root(zge::absolute(square)) / query.reach * (x87(kOne) - query.angle_weight) * kScale + by_angle);
}
void AttackList::search(const Vector* direction) {
    static const float kBetween = 0.730000019f;    // from him to the camera
    constexpr uint32_t kAlkNCE = 3, kChase = 0x12; // levels in which heights do not matter
    const Frame frame = Frame::aligned(0x60);
    Nightcrawler* const n = hero.get();
    // Some of its padding stays as it is on the stack.
    ChoiceQuery* const q = frame.local<ChoiceQuery>(0x10);
    clear(q);
    q->hero = keep(n);
    const auto set = [](Vector* to, const Vector& v) {
        to->x = v.x;
        to->y = v.y;
        to->z = v.z;
    };
    const Vector& mine = n->mover->place;
    set(&q->place, mine);
    q->least_ahead = -0.5f;
    q->least_level = 0.173648193f;
    q->reach = 35;
    q->most_distance = 1225;
    frame.next_call(0);
    const uint32_t level = guest::ref<uint32_t>(guest::ref<uint32_t>(guest::to_guest(the_level()) + 0xc));
    if (level != kChase && level != kAlkNCE && !n->commands->current) q->most_height = 3.5f;
    if (direction) set(&q->direction, *direction);
    else {
        q->direction = {};
        frame.next_call(1);
        read_wanted_direction(n->commands.get(), &q->direction);
        frame.next_call(0);
        if (const Vector* const eye = port::virtual_call<const Vector*>(guest::ptr<void>(guest::ref<uint32_t>(guest::to_guest(n->camera.get()) + 0xd8)), 13)) set(&q->place, *eye);
        q->place.y = mine.y;
        for (float Vector::* const a : {&Vector::x, &Vector::y, &Vector::z}) q->place.*a = float((x87(q->place.*a) - mine.*a) * kBetween + mine.*a);
    }
    std::memcpy(static_cast<void*>(&query), q, sizeof query);
    frame.next_call(0);
    slot(16);
}
// The player pushes the stick in the direction of the next one, or presses the button to go through the list.
void AttackList::turn(float) {
    before = keep(slot<Targetable*>(19));
    NightcrawlerCommands* const c = hero->controls();
    const uint32_t button = lock_button(), pad = c->unknown_00[8];
    if (!can_look_for_targets(c)) return;
    uint32_t to = side_of_stick(c->stick[0], c->stick[1]);
    if (to == stick) to = 0;
    else stick = to;
    if (!is_held_down(button, pad)) {
        slot(18);
        return;
    }
    if (to) {
        const StackObject<Vector> way;
        const float x = c->stick[0], z = -c->stick[1], y = 0;
        const Vector& none = *origin;
        if (!(is_none(float(x87(x) - none.x)) && is_none(float(x87(y) - none.y)) && is_none(float(x87(z) - none.z)))) {
            const Matrix& m = hero->remembered_axes;
            way->x = float(x87(m.row[2].x) * z + x87(m.row[1].x) * y + x87(m.row[0].x) * x);
            way->y = float(x87(m.row[0].y) * x + x87(m.row[2].y) * z + x87(m.row[1].y) * y);
            way->z = float(x87(m.row[1].z) * y + x87(m.row[0].z) * x + x87(m.row[2].z) * z);
            const x87 length = zge::square_root(x87(way->z) * way->z + x87(way->y) * way->y + x87(way->x) * way->x);
            if (length <= 0) {
                const Vector ones{1, 1, 1, 1};
                zge::normalize(way.get(), &ones);
            } else {
                const x87 part = kOne / length;
                way->x = float(part * way->x);
                way->y = float(part * way->y);
                way->z = float(part * way->z);
            }
            slot(18);
            searches = 1;
            search(way.get());
            searches = 0;
        }
    }
    if (!is_pressed_now(button, pad) && !to) return;
    if (wanted && is_pressed_now(button, pad) && !slot<uint32_t>(20, wanted)) {
        wanted = {};
        since_wanted = 0;
    }
    int32_t i = index_of(slot<Targetable*>(19));
    if (i < 0) i = found.count - 1;
    slot(18);
    if (found.count > 0) slot(20, found.data.get()[(i + 1) % found.count]->target);
    wanted = keep(slot<Targetable*>(19));
    since_wanted = 0;
}
namespace {
struct Ray {
    Vector from, to;
    uint8_t unknown_20[4];
    uint32_t filter;
    uint8_t unknown_28[8];
};
struct FirstHit {                                  // the nearest thing on a ray
    uint32_t table;
    float unknown_04;
    uint8_t unknown_08[0x1c];
    float distance;                                // 24
    uint8_t unknown_28[8];
    uint32_t what;                                 // 30
    uint8_t unknown_34[0xc];
};
static_assert(offsetof(FirstHit, what) == 0x30);
x87 square_between(const Vector& a, const Vector& b) {
    const x87 x = x87(a.x) - b.x, y = x87(a.y) - b.y, z = x87(a.z) - b.z;
    return z * z + y * y + x * x;
}
}
void AttackList::choose_nearest() {
    static const float kForgets = 4, kForgetsWanted = 0.300000012f;
    if (searches) return;
    const Vector& mine = hero->mover->place;
    slot(17);
    in_reach = 1;
    const StackObject<Vector> place;
    Targetable* const first = slot<Targetable*>(13, 0u);
    bool hidden = false;
    if (first) {
        if (auto* const e = port::virtual_call<Entity*>(first, 1)) read_position(e, place.get());
        else first->read_place(place.get());
        const float reach = kReach;
        if (x87(reach) * reach < square_between(mine, *place)) in_reach = 0;
        else {
            const StackObject<FirstHit> hit;
            hit->table = kWallHitTable;
            hit->unknown_04 = hit->distance = 1;
            const StackObject<Ray> ray;
            ray->filter = 0xf;
            ray->from = {mine.x, float(x87(mine.y) - float(eye_height)), mine.z, 0};
            const StackObject<Vector> to;
            found.data.get()[0]->target->read_place(to.get());
            ray->to = {to->x, to->y, to->z, 0};
            cast_ray(physics(), ray.get(), hit.get());
            hidden = hit->what != 0;
            if (hidden) {
                if (before && slot<Targetable*>(19) == before.get()) in_reach = 0;
                else {
                    slot(18);
                    slot(2);
                }
                since_hidden = float(seconds_of_step() + since_hidden);
            }
        }
    }
    if (!hidden) since_hidden = 0;
    if (since_hidden > kForgets && slot<uint32_t>(19)) slot(18);

    Targetable* const now = slot<Targetable*>(19);
    NightcrawlerCommands* const c = hero->controls();
    const uint32_t button = lock_button(), pad = c->unknown_00[8];
    const auto view = [&] { return guest::ref<Ptr<uint8_t>>(guest::to_guest(hero->camera.get()) + 0xd8).get(); };
    if (now && (is_held_down(button, pad) || !c->teleports())) {
        if (!camera) {
            void* const room = zge::operator_new(0x200);
            camera = keep(room ? make_target_camera(static_cast<uint8_t*>(room), view()) : nullptr);
            add_camera(view(), camera.get());
        }
    } else if (camera) {
        remove_camera(view(), camera.get());
        if (camera) port::virtual_call<void>(camera.get(), 0, 1u);
        camera = {};
    }

    TargetPictures* const pictures = hero->target_pictures.get();
    const auto show = [&](Targetable* t) { port::virtual_call<void>(pictures, 2, t); };
    if (is_held_down(button, pad)) {
        if (now) {
            if (Fighter* const f = fighter(now)) read_position(f, place.get());
            else now->read_place(place.get());
            const float reach = kReach;
            if (in_reach && !(x87(reach) * reach < square_between(*place, mine))) {
                show(now);
                return;
            }
        }
        show(nullptr);
        return;
    }
    since_wanted = float(seconds_of_step() + since_wanted);
    if (since_wanted > kForgetsWanted) {
        wanted = {};
        since_wanted = 0;
    }
    show(nullptr);
}
uint8_t* make_target_camera(uint8_t* room, void* view) {
    make_camera_behaviour(room, view, 0x80);
    const addr at = guest::to_guest(room);
    guest::ref<uint32_t>(at) = kTargetCameraTable;
    guest::ref<uint32_t>(at + 0x1e0) = 0;
    guest::ref<float>(at + 0x1e4) = 30;
    return room;
}
} // namespace xmn::heroes
