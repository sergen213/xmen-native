// MultiMan makes copies of himself ("phantoms") and takes them back.
#include "world/behaviors.h"
#include "world/bosses.h"
#include "world/entity.h"
#include "world/geometry.h"
#include "world/teams.h"
#include "world/weapons_ray.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr float kFrame = 0.0166666675f;
constexpr int kTrailFrames = 60;                           // the trail between two of them is made as if one of them had run for a second
constexpr uint32_t kDecoy = name_hash(0, "DecoyPhantom");

void set_axes(Matrix* to, const Vec& q) {
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
    const float z2 = x87(q.z) + q.z;
    const float xx = q.x * x2, xy = q.x * y2, xz = q.x * x87(z2), yy = q.y * y2, yz = q.y * x87(z2), zz = q.z * x87(z2), wx = q.w * x2;
    const x87 wy = q.w * y2, wz = q.w * x87(z2);
    to->right.x = 1 - (x87(zz) + yy); to->right.y = xy + wz; to->right.z = xz - wy;
    to->up.x = xy - wz; to->up.y = 1 - (x87(zz) + xx); to->up.z = x87(wx) + yz;
    to->forward.x = wy + xz; to->forward.y = x87(yz) - wx; to->forward.z = 1 - (x87(yy) + xx);
}
Vec flat_direction(const Vec& v) {
    Vec d{v.x, 0, v.z, 0};
    normalize(d, root(v.z * x87(v.z) + v.x * x87(v.x)));
    return d;
}
int32_t whole_steps(x87 degrees) { return int32_t(float(degrees * kStepsPerDegree)); }

// The trail of an effect along the way from one place to another.
struct Trail {
    Local<Vec> from, start, end, turn;                     // place, and rotations
    Local<Matrix> matrix;
    Vec way;
    addr effect;
    void set() {
        set_axes(&*matrix, *turn);
        original::set_effect_matrix(effect, &*matrix);
        // The original never sets the fourth words of its matrix, which the effect copies.
        for (const uint32_t row : {0x4c, 0x5c, 0x6c, 0x7c}) port::garbage(guest::ptr(effect + row), 4);
        original::advance_effect(effect, kFrame);
    }
};
// Leads the effect from where one of them stands to where another one is.
void lead(Trail& t, AIEntity* from, const Vec& to_place, const Vec* to_turn) {
    const Vec& start = from->position();
    *t.from = {start.x, start.y, start.z, 0};
    from->rotation(&*t.start);
    if (to_turn) *t.end = *to_turn;
    Local<Vec> way;
    *way = difference(to_place, *t.from);
    float time = 0;
    for (int i = 0; i < kTrailFrames; ++i) {
        original::rotation_between(&*t.turn, &*t.start, &*t.end, time);
        original::add_scaled(&t.matrix->position, &*t.from, &*way, time);
        time = x87(time) + kFrame;
        t.set();
    }
}
// Where the copy with this number appears.
void place_of_copy(AIEntity* self, int around, int split, uint32_t index, Vec* to) {
    static constexpr float kSplitDegrees[] = {36, -36, 108, -108, 180, 72, -72, 144, -144, 0};
    const Vec& to_target = self->sight()->direction;
    Local<Vec> aside;
    AIEntity* middle = self;
    float distance;
    x87 degrees;
    if (split) {                                           // in circles around him, five or more to each
        distance = x87(index / 5) + 2;
        *aside = flat_direction(to_target);
        degrees = kSplitDegrees[index % 10];
    } else if (around) {                                   // around the target
        const x87 length = root(squared_xyz(to_target.x, to_target.y, to_target.z));
        if (length > 0) {
            const x87 part = 1 / length;
            *aside = {float(part * to_target.x), float(part * to_target.y), float(part * to_target.z), 0};
        } else {
            *aside = {to_target.x, 0, to_target.z, 0};
            normalize(*aside, length);
        }
        degrees = x87(index / 2 + 1) * 72;
        if (index & 1) degrees = -degrees;
        middle = reinterpret_cast<AIEntity*>(self->target.get());
        distance = -1.5f;
    } else {                                               // left and right behind him
        *aside = flat_direction(to_target);
        degrees = index & 1 ? -80 : 80;
        distance = x87(index / 2 + 1) * -1.5f;
    }
    original::rotate_about_y(&*aside, &*aside, whole_steps(degrees));
    original::add_scaled(to, &middle->position(), &*aside, distance);
    to->y = to->y - x87(0.0500000007f);
}
bool on_mesh(const Vec* place) { return original::find_nav_node(0, place, nullptr, 1) != 0; }

struct Copies { uint32_t spawner, count; int around, split; uint32_t mask; };
bool copies_for(AIEntity* self, uint32_t kind, Copies* c) {
    constexpr uint32_t kMelee = name_hash(0, "MeleeSpawner"), kRanged = name_hash(0, "RangedSpawner");
    switch (kind) {
    case name_hash(0, "3ManMelee"): *c = {kMelee, 2, 1, 0, ~1u}; return true;
    case name_hash(0, "5ManMelee"): *c = {kMelee, 4, 1, 0, ~0x20u}; return true;
    case name_hash(0, "3ManRanged"): *c = {kRanged, 2, 0, 0, 0x10}; return true;
    case name_hash(0, "5ManRanged"): *c = {kRanged, 4, 0, 0, 0x10}; return true;
    case name_hash(0, "Taunt"): *c = {kMelee, 2, 0, 0, ~0x400u}; return true;
    case kDecoy: *c = {kMelee, 1, 1, 0, ~0x10u}; return true;
    case name_hash(0, "SplitMelee"): {
        *c = {name_hash(0, "SplitSpawner"), 5, 1, 1, 8};
        const uint32_t phase = original::phase_of_pool(port::virtual_call<addr>(&self->damage_interface, 9), 0);
        constexpr uint32_t kNumbers[] = {name_hash(0, "SplitNumPhase1"), name_hash(0, "SplitNumPhase2"), name_hash(0, "SplitNumPhase3")};
        if (phase < 3) if (const Setting* const s = self->setting(kNumbers[phase])) c->count = s->integer;
        return true;
    }
    default: return false;
    }
}
// He has to have health for all of them: he shares what is above his reserve.
uint32_t affordable(AIEntity* self, addr spawner) {
    const float health = port::virtual_call<float>(&self->damage_interface, 1, 0);
    const float each = guest::ref<float>(guest::ref<addr>(spawner + 0x220) + 0x414);
    x87 left = health;
    if (const Setting* const reserve = self->setting(name_hash(0, "ReserveHealth"))) {
        left = left - reserve->number;
        if (0 > left) left = 0;
    }
    return uint32_t(int32_t(float(left / each)));
}
void show_trail(AIEntity* self, const Vec& place, const Vec& turn) {
    static constexpr const char* kName = "MultiManAttack";
    Local<EffectOrder> order;
    original::construct_effect_order(&*order, name_hash(0, kName), 0);
    const Vec& own = self->position();
    order->matrix.position.x = own.x;
    order->matrix.position.y = own.y;
    order->matrix.position.z = own.z;
    Trail t;
    self->rotation(&*t.start);
    set_axes(&order->matrix, *t.start);
    t.effect = original::create_effect(&*order);
    if (t.effect) {
        const Vec& from = self->position();
        *t.from = {from.x, from.y, from.z, 0};
        self->rotation(&*t.start);
        *t.end = turn;
        t.way = difference(place, *t.from);
        float time = 0;
        for (int i = 0; i < kTrailFrames; ++i) {
            original::rotation_between(&*t.turn, &*t.start, &*t.end, time);
            const float z = t.way.z * x87(time);
            t.matrix->position = {float(t.way.x * x87(time) + t.from->x), float(t.way.y * x87(time) + t.from->y), float(x87(z) + t.from->z), 0};
            time = x87(time) + kFrame;
            t.set();
        }
    }
    order->table = original::kEffectOrderTable;
    if (order->owner) port::virtual_call<void>(guest::ptr(order->owner), 0, 1);
}
bool make_copy(AIEntity* self, addr spawner, const Copies& c, bool decoy, uint32_t* index) {
    Local<Vec> place, turn, ahead, up;
    if (decoy) {
        *ahead = flat_direction(self->sight()->direction);
        float distance = -0.25f;
        if (const Setting* const s = self->setting(0x6102fb5)) distance = -s->number;
        original::add_scaled(&*place, &self->position(), &*ahead, distance);
    } else {
        place_of_copy(self, c.around, c.split, *index, &*place);
        while (!on_mesh(&*place)) {
            if (!c.split) return false;
            place_of_copy(self, c.around, c.split, ++*index, &*place);
        }
    }
    const Vec& target = reinterpret_cast<AIEntity*>(self->target.get())->position();
    *ahead = difference(target, *place);
    ahead->y = 0;
    normalize(*ahead, root(ahead->x * x87(ahead->x) + ahead->z * x87(ahead->z)));
    *up = {0, 1, 0, 0};
    original::rotation_towards(&*turn, &*up, &*ahead);
    port::virtual_call<void>(guest::ptr(spawner), 38, &*place, &*turn);
    show_trail(self, *place, *turn);
    return true;
}
void finish_impulse(BehaviorTree* tree, uint32_t node) { count_use(tree->nodes.get(), tree->owner.get(), node); }
}

int create_phantoms_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const self = tree->owner.get();
    if (!common_condition(tree, s, node)) return 0;
    BehaviorRecord* const record = find_record(self->behavior_records.get(), node);
    if (record->delay != 0 || !within_active_time(s, record)) return 0;
    if (Copies c; copies_for(self, s->ex_data, &c)) {
        const Setting* const name = self->setting(c.spawner);
        const addr spawner = name ? original::find_named(original::named_objects(), name->integer) : 0;
        if (c.split && spawner) c.count = std::min(c.count, affordable(self, spawner));
        if (spawner) {
            const bool decoy = s->ex_data == kDecoy;
            for (uint32_t i = 0, index = 0; i < c.count; ++i, ++index) make_copy(self, spawner, c, decoy, &index); // the place of one that has none stays empty
            // New copies wait in team 0 until they have joined one.
            if (Team* const waiting = team_with_key(team_manager(), 0))
                for (int32_t left = waiting->count; left > 0; --left) {
                    AIEntity* const copy = first_member(waiting);
                    copy->call<void>(40);
                    copy->sight()->flags |= TargetInfo::KnowsPlace | TargetInfo::Fighting | TargetInfo::Aware | TargetInfo::LineOfSight;
                    copy->behaviors->mask |= c.mask;
                    if (decoy) guest::ref<uint32_t>(copy->physics_body + 0x30) = guest::ref<uint32_t>(self->physics_body + 0x30);
                }
            if (c.split) self->flags_504 |= AIEntity::HasSplit;
        }
    }
    original::send_script_message(s->ex_data, self);
    record->delay = s->delay_time;
    finish_impulse(tree, node);
    return 0;
}
int play_effect_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const self = tree->owner.get();
    if (s->ex_data != name_hash(0, "MultiManReabsorb")) original::effect_at(s->ex_data, self->model());
    else if (const addr effect = effect_without_place(s->ex_data, 0)) {
        Team* const team = team_of(team_manager(), self);
        AIEntity* first = nullptr;                         // another one of him that lives
        for (int32_t i = 0; i < team->count && !first; ++i)
            if (AIEntity* const member = team_member(team, i); member->call<int>(35) == 2) first = member;
        if (first) {
            Trail t;
            t.effect = effect;
            const Vec place = first->position();
            first->rotation(&*t.end);
            lead(t, self, place, nullptr);
        }
    }
    finish_impulse(tree, node);
    return 0;
}

// ---- the end of being many
void reabsorb_copies(AIEntity* self) {
    if (self->call<int>(35) != 2) return;
    const Vec own = self->position();
    Local<Vec> turn;
    self->rotation(&*turn);
    Team* const team = team_of(team_manager(), self);
    for (int32_t i = 0; i < team->count; ++i) {
        AIEntity* const copy = team_member(team, i);
        if (copy == self || port::virtual_call<int>(&copy->damage_interface, 5) || original::pool_is_open(&copy->pools, 0)) continue;
        original::prepare_figure(copy->model());
        call_copy_back(copy);
        Trail t;
        t.effect = effect_named("MultiManReabsorb");
        if (t.effect) lead(t, copy, own, &*turn);
    }
    self->flags_504 &= ~AIEntity::HasSplit;
    choose_multiman_phase(self);
}
addr effect_like(AIEntity* entity, uint32_t name, const Vec& place) {
    const UnsetEffectFlags unset;
    Local<EffectOrder> order;
    original::construct_effect_order(&*order, name, 0);
    Local<Vec> turn;
    entity->rotation(&*turn);
    Local<Matrix> matrix;
    set_axes(&*matrix, *turn);
    matrix->position = {place.x, place.y, place.z, 0};
    original::set_effect_matrix(guest::to_guest(&*order), &*matrix);
    const addr effect = original::create_effect(&*order);
    // The fourth words are never set.
    if (effect) for (const uint32_t row : {0x4c, 0x5c, 0x6c, 0x7c}) port::garbage(guest::ptr(effect + row), 4);
    order->table = original::kEffectOrderTable;
    if (order->owner) port::virtual_call<void>(guest::ptr(order->owner), 0, 1);
    return effect;
}
} // namespace xmn::world
