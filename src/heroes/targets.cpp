#include "heroes/targets.h"
#include "heroes/iceman_commands.h"
#include "heroes/original.h"
#include "zge/light.h"
#include "zge/memory.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
TargetRegister& the_register() { return guest::ref<TargetRegister>(kTargetRegister); }
template <class T> int32_t find(const PhysicsArray<Ptr<T>>& a, const T* what) {
    for (int32_t i = 0; i < a.count; ++i)
        if (a.data.get()[i].get() == what) return i;
    return -1;
}
template <class T> void append(PhysicsArray<Ptr<T>>* a, T* what) {
    if (a->count == int32_t(a->room & 0x3fffffff)) grow_array(a, 4);
    a->data.get()[a->count++] = keep(what);
}
template <class T> void take_out(PhysicsArray<Ptr<T>>* a, int32_t i) { // the last one takes its place
    if (i < 0) return;
    --a->count;
    a->data.get()[i] = a->data.get()[a->count];
}
template <class T> void free_all(PhysicsArray<T>* a) {
    free_array(*a);
    *a = {{}, 0, (a->room & 0xc0000000) | 0x80000000};
}
void* cast(void* e, addr from, addr type) { return zge::dynamic_cast_to(static_cast<Entity*>(e), from, type); }
// `goes_right(e)`: e stands on the right side of the pivot already; the same for the left one. The order of equal elements counts.
template <class Right, class Left> void sort_entries(Entries* a, int32_t first, int32_t last, Right goes_right, Left goes_left) {
    for (;; ) {
        int32_t low = first, high = last;
        const auto at = [&](int32_t i) -> Ptr<TargetEntry>& { return a->data.get()[i]; };
        const Ptr<TargetEntry> pivot = at(first);
        while (low < high) {
            while (goes_right(at(high).get(), pivot.get()) && low < high) --high;
            if (low != high) at(low) = at(high), ++low;
            while (goes_left(pivot.get(), at(low).get()) && low < high) ++low;
            if (low != high) at(high) = at(low), --high;
        }
        at(low) = pivot;
        if (first < low) sort_entries(a, first, low - 1, goes_right, goes_left);
        if (last <= low) return;
        first = low + 1;
    }
}
constexpr uint32_t kAskSide = 0x17b87cd;
}

// ---- the register -----------------------------------------------------------------------------------------------------------------
uint32_t join_targets(Targetable* t) {
    TargetRegister& r = the_register();
    if (find(r.targets, t) >= 0 || find(r.new_targets, t) >= 0) return 0;
    append(&r.new_targets, t);
    return 1;
}
uint32_t join_lists(TargetList* l) {
    TargetRegister& r = the_register();
    if (find(r.lists, l) >= 0 || find(r.new_lists, l) >= 0) return 0;
    append(&r.new_lists, l);
    return 1;
}
void leave_targets(Targetable* t) {
    TargetRegister& r = the_register();
    const int32_t i = find(r.targets, t);
    if (i >= 0) {
        for (int32_t k = 0; k < r.lists.count; ++k) r.lists.data.get()[k]->slot(1, guest::to_guest(t));
        take_out(&r.targets, i);
    }
    take_out(&r.new_targets, find(r.new_targets, t));
}
void leave_lists(TargetList* l) {
    TargetRegister& r = the_register();
    take_out(&r.lists, find(r.lists, l));
    take_out(&r.new_lists, find(r.new_lists, l));
}
void update_register() {
    TargetRegister& r = the_register();
    if (r.new_lists.count) {
        for (int32_t i = 0; i < r.new_lists.count; ++i) {
            TargetList* const l = r.new_lists.data.get()[i].get();
            for (int32_t k = 0; k < r.targets.count; ++k) l->slot(0, r.targets.data.get()[k]);
            append(&r.lists, l);
        }
        r.new_lists.count = 0;
    }
    if (!r.new_targets.count) return;
    for (int32_t i = 0; i < r.new_targets.count; ++i) append(&r.targets, r.new_targets.data.get()[i].get());
    for (int32_t k = 0; k < r.lists.count; ++k) {
        TargetList* const l = r.lists.data.get()[k].get();
        for (int32_t i = 0; i < r.new_targets.count; ++i) l->slot(0, r.new_targets.data.get()[i]);
    }
    r.new_targets.count = 0;
}
void destroy_register() {
    TargetRegister& r = the_register();
    free_all(&r.targets);
    free_all(&r.lists);
    free_all(&r.new_targets);
    free_all(&r.new_lists);
}

// ---- all lists ----------------------------------------------------------------------------------------------------------------------
TargetList* TargetList::construct_base() { return construct(kTargetListTable); }
TargetList* TargetList::construct(uint32_t table_) {
    table = table_;
    all = found = {{}, 0, 0x80000000};
    join_lists(this);
    return this;
}
void TargetList::destroy() {
    table = kTargetListTable;
    leave_lists(this);
    for (int32_t i = 0; i < all.count; ++i) zge::operator_delete(all.data.get()[i].get());
    free_all(&all);
    free_all(&found);
}
void TargetList::add(Targetable* t) {
    for (int32_t i = 0; i < all.count; ++i)
        if (all.data.get()[i]->target.get() == t) return;
    if (slot<uint32_t>(3, t)) append(&all, slot<TargetEntry*>(5, t));
}
void TargetList::score_all() {
    for (int32_t i = 0; i < all.count; ++i) {
        TargetEntry* const e = all.data.get()[i].get();
        slot(4, e);
        if (!(e->score < 0)) append(&found, e);
    }
}
void TargetList::remove(Targetable* t) {
    take_out(&found, slot<int32_t>(14, t));
    for (int32_t i = 0; i < all.count; ++i)
        if (all.data.get()[i]->target.get() == t) {
            slot(6, all.data.get()[i]);
            take_out(&all, i);
            return;
        }
}
void TargetList::clear_found() { found.count = 0; }
void TargetList::update() {
    for (const uint32_t step : {2u, 7u, 8u, 9u, 10u}) slot(step); // empty, prepare, score, sort, choose
}
void sort_by_score(Entries* a, int32_t first, int32_t last) {
    sort_entries(a, first, last, [](const TargetEntry* e, const TargetEntry* pivot) { return e->score >= pivot->score; },
                 [](const TargetEntry* pivot, const TargetEntry* e) { return e->score <= pivot->score; });
}
void sort_by(Entries* a, int32_t first, int32_t last, addr in_order) {
    const port::Original<uint32_t(const TargetEntry*, const TargetEntry*)> goes_behind{"xmen", in_order, port::Convention::Cdecl};
    sort_entries(a, first, last, goes_behind, goes_behind);
}
void TargetList::sort() {
    if (found.count > 1) sort_by_score(&found, 0, found.count - 1);
}
Targetable* TargetList::at(int32_t i) { return i < found.count ? found.data.get()[i]->target.get() : nullptr; }
int32_t TargetList::index_of(Targetable* t) {
    for (int32_t i = 0; i < found.count; ++i)
        if (found.data.get()[i]->target.get() == t) return i;
    return -1;
}
Entity* TargetList::entity_at(int32_t i) { return i < found.count ? static_cast<EntityEntry*>(found.data.get()[i].get())->entity.get() : nullptr; }
int32_t TargetList::index_of_entity(Entity* e) {
    for (int32_t i = 0; i < found.count; ++i)
        if (static_cast<EntityEntry*>(found.data.get()[i].get())->entity.get() == e) return i;
    return -1;
}
EntityEntry* EntityEntry::construct(Targetable* t) {
    target = keep(t);
    score = -1;
    entity = {port::virtual_call<uint32_t>(t, 1)};
    return this;
}

// ---- lists that keep to one target ---------------------------------------------------------------------------------------------------
LockingList* LockingList::construct_locking(uint32_t table_) {
    construct(table_);
    chosen = {};
    return this;
}
void LockingList::remove_and_check(Targetable* t) {
    remove(t);
    slot(19);
}
void LockingList::remove_and_check_17(Targetable* t) {
    remove(t);
    slot(17);
}
bool LockingList::lists_chosen() { return find(found, chosen.get()) >= 0; }
void LockingList::check_chosen() {
    if (chosen && !lists_chosen()) slot(20);
}
void LockingList::check_chosen_17() {
    if (chosen && !lists_chosen()) slot(18);
}
Entity* LockingList::chosen_entity() { return chosen ? static_cast<EntityEntry*>(chosen.get())->entity.get() : nullptr; }
Targetable* LockingList::chosen_target() { return chosen ? chosen->target.get() : nullptr; }
uint32_t LockingList::choose(Targetable* t) {
    const int32_t i = index_of(t);
    chosen = i < 0 ? Ptr<TargetEntry>{} : found.data.get()[i];
    return i >= 0;
}
uint32_t LockingList::choose_entity(Entity* e) {
    const int32_t i = index_of_entity(e);
    chosen = i < 0 ? Ptr<TargetEntry>{} : found.data.get()[i];
    return i >= 0;
}

// ---- characters of the computer --------------------------------------------------------------------------------------------------------
EnemyEntry* EnemyEntry::construct(Targetable* t) {
    EntityEntry::construct(t);
    what = cast(entity.get(), kEntityType, type_of(Kind::Fighter)) ? Enemy : cast(entity.get(), kEntityType, type_of(Kind::Character)) ? Player : Thing;
    return this;
}
EnemyList* EnemyList::construct_enemies() {
    construct(kEnemyListTable);
    others = 0;
    score_function = order_function = 0;
    return this;
}
uint32_t EnemyList::accepts(Targetable* t) {
    constexpr uint32_t kForEnemies = 0x135;
    if (!port::virtual_call<uint32_t>(t, 1) || cast(t, kTargetableType, type_of(Kind::Button))) return 0;
    void* const thing = cast(t, kTargetableType, type_of(Kind::Target));
    return !thing || zge::has_property(port::virtual_call<uint32_t>(thing, 12), 1, kForEnemies);
}
EnemyEntry* EnemyList::make(Targetable* t) {
    EnemyEntry* const e = static_cast<EnemyEntry*>(zge::operator_new(sizeof(EnemyEntry)))->construct(t);
    e->entity->receive(kAskSide, guest::to_guest(&e->side));
    if (e->what == EnemyEntry::Enemy && e->side) ++others;
    return e;
}
void EnemyList::release(EnemyEntry* e) {
    if (e->what == EnemyEntry::Enemy && e->side) --others;
    zge::operator_delete(e);
}
void EnemyList::score(EnemyEntry* e) {
    static const float kPreferred = 0.5f, kSeen = 0.75f, kNothing = 9.99999975e-06f, kOne = 1, kBehind = 1.5f;
    if (score_function) {
        port::Original<void(addr, EnemyEntry*)>{"xmen", score_function, port::Convention::Cdecl}(*chooser_of_targets(), e);
        return;
    }
    const auto side_differs = [&](Entity* me) {
        const port::Temporary<uint32_t> mine;
        *mine = 0;
        me->receive(kAskSide, guest::to_guest(&*mine));
        return (*mine != 0) != (e->side != 0);
    };
    Entity* me = nullptr;
    if (e->target->active()) me = guest::ptr<Entity>(*chooser_of_targets());
    if (!me || (e->what != EnemyEntry::Enemy && e->what != EnemyEntry::Player) || !side_differs(me)) {
        e->score = -1;
        return;
    }
    Entity* const other = e->entity.get();
    const addr about = relation_between(senses(), me, other);
    const x87 distance = distance_between(senses(), me, other);
    e->score = float(distance);
    if (e->entity.get() == guest::ptr<Entity>(guest::ref<uint32_t>(guest::to_guest(me) + 0x4d4))) e->score = float(distance * kPreferred);
    for (const uint8_t known : {0x10, 8, 4})
        if (guest::ref<uint8_t>(about + 0x34) & known) e->score = float(x87(e->score) * kSeen);
    const StackObject<Vector> way;
    read_direction_between(senses(), way.get(), me, other);
    way->y = 0;
    const x87 length = x87(way->z) * way->z + x87(way->x) * way->x;
    if (length > kNothing) e->score = float((kOne - (kOne / zge::square_root(length) * way->x - kOne) * kBehind) * e->score);
}
void EnemyList::sort_enemies() {
    if (!order_function) sort();
    else if (found.count > 1) sort_by(&found, 0, found.count - 1, order_function);
}
Entity* EnemyList::first(addr accepts_) {
    if (!accepts_) return found.count ? entity_at(0) : nullptr;
    const port::Original<uint32_t(TargetEntry*)> accepted{"xmen", accepts_, port::Convention::Cdecl};
    for (int32_t i = 0; i < found.count; ++i)
        if (accepted(found.data.get()[i].get())) return entity_at(i);
    return nullptr;
}

// ---- Iceman -----------------------------------------------------------------------------------------------------------------------------
IcemanList* IcemanList::construct_for(Iceman* i) {
    construct_locking(kIcemanListTable);
    hero = keep(i);
    neck = {};
    aim = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    return this;
}
uint32_t IcemanList::accepts(Targetable* t) {
    constexpr uint32_t kForIceman = 0x137;
    void* const e = port::virtual_call<void*>(t, 1);
    if (!e || cast(e, kEntityType, type_of(Kind::Character))) return 0;
    void* const thing = cast(e, kEntityType, type_of(Kind::Target));
    return !thing || zge::has_property(port::virtual_call<uint32_t>(thing, 12), 1, kForIceman);
}
void IcemanList::prepare() {
    read_bone_place(hero.get(), "Neck"_id, &neck);
    static_cast<IcemanCommands*>(hero->own_commands.get())->aim_in_world(&aim);
}
void IcemanList::score(TargetEntry* e) {
    static const float kOne = 1, kZero = 0, kDegrees = 0.00549316406f;
    e->score = -1;
    if (!e->target->active()) return;
    const StackObject<Vector> place;
    e->target->read_place(place.get());
    const float dx = float(x87(place->x) - neck.x), dy = float(x87(place->y) - neck.y), dz = float(x87(place->z) - neck.z);
    const x87 square = x87(dz) * dz + x87(dy) * dy + x87(dx) * dx;
    const float rounded = float(square);
    const x87 most = float(iceman_reach);
    if (square > most * most) return;
    const x87 length = zge::square_root(square);
    Vector way;
    if (length <= kZero) {
        const Vector ones{1, 1, 1, 1};
        zge::normalize(&way, &ones);
    } else {
        const x87 part = kOne / length;
        way = {float(part * dx), float(part * dy), float(part * dz), 0};
    }
    const Vector& ahead = aim.row[2];
    const float cosine = float(x87(way.z) * ahead.z + x87(way.y) * ahead.y + x87(way.x) * ahead.x);
    const x87 angle = x87(int32_t(int16_t(angle_of_cosine(cosine)))) * kDegrees;
    e->score = float(angle * angle * float(iceman_angle_weight) + x87(float(iceman_distance_weight)) * rounded);
}

// ---- places to hold on ------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kGrabPlace = 0x4c65754;
bool is_grab_place(const uint32_t* node) { return (*node & 0x1f) == 7 && zge::extra_name_of(reinterpret_cast<const zge::SceneObject*>(node)) == kGrabPlace; }
bool hovers(Fighter* f) {
    const uint32_t name = f->definition->name;
    return name == "HovSent"_id || name == "HovSentD"_id;
}
}
GrabTarget* GrabTarget::construct(uint32_t node_, Fighter* f) {
    join_targets(reinterpret_cast<Targetable*>(this));
    node = node_;
    table = kGrabTargetTable;
    listener_table = kGrabListenerTable;
    owner = keep(f);
    return this;
}
GrabTarget* GrabTarget::destroy(uint32_t release) {
    listener_table = kEntityListenerTable;
    table = kTargetableTable;
    leave_targets(reinterpret_cast<Targetable*>(this));
    if (release & 1) return_to_pool(guest::ref<uint32_t>(kGrabPool), this);
    return this;
}
void GrabTarget::read_place(Vector* to) {
    const Vector& v = frame_of_node(node)->row[3];
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
uint32_t find_grab_place(const uint32_t* node, uint32_t* found) {
    if (!is_grab_place(node)) return 1;
    *found = 1;
    return 0;
}
uint32_t has_grab_place(Fighter* f) {
    const port::Temporary<uint32_t> found;
    *found = 0;
    if (hovers(f)) for_all_nodes_of(f->model(), kFindGrabPlace, &*found);
    return *found;
}
uint32_t add_grab_place(const uint32_t* node, Fighter* f) {
    if (!is_grab_place(node)) return 1;
    void* const room = take_from_pool(guest::ref<uint32_t>(kGrabPool));
    GrabTarget* const g = room ? static_cast<GrabTarget*>(room)->construct(guest::to_guest(node), f) : nullptr;
    add_entity_listener(f, g ? guest::to_guest(&g->listener_table) : 0);
    return 1;
}
uint32_t add_grab_places(Fighter* f) {
    if (hovers(f)) for_all_nodes_of(f->model(), kAddGrabPlace, f);
    return 1;
}
void make_grab_targets() {
    guest::ref<uint32_t>(kGrabPool) = make_pool(sizeof(GrabTarget), 0x10, 0, 0, 0);
    auto* const listener = static_cast<uint32_t*>(zge::operator_new(4));
    if (listener) *listener = kGrabSpawnListenerTable;
    guest::ref<uint32_t>(kGrabSpawnListener) = guest::to_guest(listener);
    for_all_of_kind("AIEntity"_id, kAddGrabPlaces);
    for_all_of_kind("AISpawn"_id, kListenToMobSpawn, guest::to_guest(listener));
}
void end_grab_targets() {
    if (!guest::ref<uint32_t>(kGrabPool)) return;
    for_all_of_kind("AISpawn"_id, kIgnoreMobSpawn, guest::ref<uint32_t>(kGrabSpawnListener));
    zge::operator_delete(guest::ptr<void>(guest::ref<uint32_t>(kGrabSpawnListener)));
    guest::ref<uint32_t>(kGrabSpawnListener) = 0;
    destroy_pool(guest::ref<uint32_t>(kGrabPool));
    guest::ref<uint32_t>(kGrabPool) = 0;
}
} // namespace xmn::heroes
