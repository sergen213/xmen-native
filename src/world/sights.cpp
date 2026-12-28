#include "zge/library_math.h"
#include "world/sights.h"
#include <limits>

namespace xmn::world {
using Member = SightManager::Member;
namespace {
void start(TargetInfo& info, const zge::AnyPtr& target) {
    info.target = {target.value};
    info.flags &= ~(TargetInfo::KnowsPlace | TargetInfo::Unknown2 | TargetInfo::Fighting | TargetInfo::Aware | TargetInfo::LineOfSight);
    info.time_seen = 0;
}
template <class F> void for_each_info(SightManager* m, uint32_t side, const void* entity, F f) {
    const addr wanted = guest::to_guest(entity);
    for (uint32_t i = 0; i < m->count; ++i) {
        Member& viewer = m->members[i];
        if (viewer.side != side) continue;
        TargetInfo* const row = m->row(viewer);
        if (!row) continue;
        for (uint32_t k = 0; k < viewer.seen; ++k)
            if (row[k].target.value == wanted) f(row[k]);
    }
}
// Direction and distance are stored as floats, the sums run in the unit.
struct Pair { Vec direction, back; float distance; };
}
Member* SightManager::member(const void* entity) {
    for (uint32_t i = 0; i < count; ++i)
        if (members[i].entity.value == guest::to_guest(entity)) return &members[i];
    return nullptr;
}
TargetInfo* SightManager::find(Member& viewer, const void* other) {
    TargetInfo* const infos = row(viewer);
    for (uint32_t i = 0; infos && i < viewer.seen; ++i)
        if (infos[i].target.value == guest::to_guest(other)) return &infos[i];
    return nullptr;
}

SightManager* target_manager() {
    Ptr<SightManager>& manager = original::sight_manager();
    if (!manager) manager = to_ptr(construct_sights(guest::ptr<SightManager>(original::allocate(sizeof(SightManager)))));
    return manager.get();
}
void destroy_target_manager() {
    Ptr<SightManager>& manager = original::sight_manager();
    SightManager* const m = manager.get();
    manager = {};
    if (m) zge::operator_delete(m);
}
SightManager* construct_sights(SightManager* m) {
    m->count = 0;
    for (auto& r : m->enemy_rows) r = SightManager::kNoRow;
    for (auto& r : m->hero_rows) r = SightManager::kNoRow;
    for (Member& e : m->members) e.entity = {}, e.row = SightManager::kNoRow, e.seen = 0;
    m->notice_count = 0;
    for (auto& n : m->notices) n.entity = {}, n.time = 0;
    return m;
}

// ---- members
uint32_t take_row(SightManager* m, uint32_t member, uint32_t side) {
    uint32_t* const rows = side == Heroes ? m->hero_rows : m->enemy_rows;
    const uint32_t count = side == Heroes ? SightManager::kHeroes : side == Enemies ? SightManager::kEnemies : 0;
    for (uint32_t i = 0; i < count; ++i)
        if (rows[i] == SightManager::kNoRow) return rows[i] = member, i;
    return 99;
}
void free_rows(SightManager* m, void* entity) {
    for (uint32_t i = 0; i < m->count; ++i) {
        const Member& e = m->members[i];
        if (e.entity.value != guest::to_guest(entity)) continue;
        // Members without a row write behind the table, as in the original.
        if (e.side == Heroes) (&guest::ref<uint32_t>(guest::to_guest(m) + 0xc000))[e.row] = SightManager::kNoRow;
        else if (e.side == Enemies) (&guest::ref<uint32_t>(guest::to_guest(m) + 0x7a8))[e.row] = SightManager::kNoRow;
    }
}
int move_member(SightManager* m, uint32_t to, uint32_t from) {
    if (to != from) m->members[to] = m->members[from];
    for (auto& r : m->hero_rows) if (r == from) r = to;
    for (auto& r : m->enemy_rows) if (r == from) r = to;
    return 1;
}
int introduce(SightManager* m, uint32_t index, uint32_t side) {
    for (uint32_t i = 0; i < m->count; ++i) {
        Member& other = m->members[i];
        Member& added = m->members[index];
        if (i == index || other.side == added.side) continue;
        if (side <= Heroes) {
            if (added.row != SightManager::kNoRow) start((side == Heroes ? m->heroes[added.row] : m->enemies[added.row])[added.seen++], other.entity);
            if (other.row != SightManager::kNoRow) start((side == Heroes ? m->enemies[other.row] : m->heroes[other.row])[other.seen], added.entity);
        } else if (other.side <= Heroes) start((other.side == Heroes ? m->heroes[other.row] : m->enemies[other.row])[other.seen], added.entity);
        else continue;
        ++other.seen;
        update_pair(m, i, index, 0);
    }
    return 1;
}
int add_member(SightManager* m, void* entity, uint32_t side, uint32_t interval, addr test, int no_row) {
    if (m->count == SightManager::kMembers) return 0;
    if (m->member(entity)) return 1;
    Member& e = m->members[m->count];
    e.entity = {guest::to_guest(entity)};
    e.side = side;
    e.since = original::milliseconds();
    e.seen = 0;
    e.row = no_row ? SightManager::kNoRow : take_row(m, m->count, side);
    e.interval = interval;
    e.updates = interval ? next_random() % interval : 0;
    e.alertness = 0x19;
    e.test = {test};
    e.timer = 1;
    ++m->count;
    introduce(m, m->count - 1, side);
    return 1;
}
int remove_member(SightManager* m, void* entity) {
    const addr gone = guest::to_guest(entity);
    uint32_t side = 99;
    for (uint32_t i = 0; i < m->count; ++i) {
        if (m->members[i].entity.value != gone) continue;
        free_rows(m, entity);
        side = m->members[i].side;
        --m->count;
        move_member(m, i, m->count);
    }
    // The last entry of a row takes the place of the removed one, and is not looked at again.
    const auto leave = [&](const uint32_t* rows, TargetInfo* infos, uint32_t count, uint32_t width) {
        for (uint32_t r = 0; r < count; ++r) {
            if (rows[r] == SightManager::kNoRow) continue;
            TargetInfo* const row = infos + r * width;
            Member& viewer = m->members[rows[r]];
            for (uint32_t k = 0; k < viewer.seen; ++k)
                if (row[k].target.value == gone) row[k] = row[--viewer.seen];
        }
    };
    if (side == Enemies || side == BothSides) leave(m->hero_rows, m->heroes[0], SightManager::kHeroes, SightManager::kEnemies);
    if (side == Heroes || side == BothSides) leave(m->enemy_rows, m->enemies[0], SightManager::kEnemies, SightManager::kHeroes);
    for (uint32_t i = 0; i < m->notice_count;)
        if (m->notices[i].entity.value == gone) m->notices[i] = m->notices[--m->notice_count];
        else ++i;
    return 0;
}

// ---- update
void to_local(Vec* to, const Vec* rotation, const Vec* v) {
    Vec& result = original::local_result();                // variables of the original: the vector functions want them on the heap
    Vec& given = original::local_vector();
    Vec& turned = original::local_turned();
    Vec& inverse = original::local_inverse();
    xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&inverse), reinterpret_cast<const zge::Quaternion*>(rotation));
    given = {v->x, v->y, v->z, 0};
    original::multiply_rotations(&turned, &given, rotation);
    original::multiply_rotations(&result, &inverse, &turned);
    to->x = result.x, to->y = result.y, to->z = result.z;
}
static void update_info(Member& viewer, Member& other, TargetInfo* info, SightReport& report, const Vec& direction, const Vec& local, float distance, float dt) {
    report.distance = distance;
    report.aware = info->flags >> 3 & 1;
    report.line_of_sight = info->flags >> 4 & 1;
    report.alertness = viewer.alertness;
    report.timer = viewer.timer;
    // Rarely, and then half of the times: the entities do not test all at once.
    if (viewer.test && dt != 0 && viewer.updates >= viewer.interval && (viewer.updates >= 11 || int32_t(next_random()) >= 0)) {
        viewer.test(viewer.entity.get(), other.entity.get(), &report, float(x87(viewer.updates) * dt));
        viewer.updates = 0;
    }
    info->distance = distance;
    info->direction = direction;
    info->local_direction = local;
    port::garbage(&info->direction.w, 4);
    port::garbage(&info->local_direction.w, 4);
    info->flags = (info->flags & ~(TargetInfo::Aware | TargetInfo::LineOfSight)) | (report.aware & 1) << 3 | (report.line_of_sight & 1) << 4;
    viewer.alertness = report.alertness;
    viewer.timer = report.timer;
    if (viewer.test && report.aware) {
        info->flags |= TargetInfo::KnowsPlace | TargetInfo::Unknown2 | TargetInfo::Fighting;
        info->last_place = report.there;
        port::garbage(&info->last_place.w, 4);
        info->time_seen = original::milliseconds();
    }
    ++viewer.updates;
}
float update_pair(SightManager* m, uint32_t first, uint32_t second, float dt) {
    Member& a = m->members[first];
    Member& b = m->members[second];
    TargetInfo* const of_a = m->find(a, b.entity.get());
    TargetInfo* const of_b = m->find(b, a.entity.get());
    const Vec here = position_of(a.entity.get());
    const Vec there = position_of(b.entity.get());
    Local<SightReport> report_a, report_b;
    report_a->here = report_b->there = {here.x, here.y, here.z, 0};
    report_a->there = report_b->here = {there.x, there.y, there.z, 0};
    Local<Vec> back, direction, rotation, turned, seen_by_a, seen_by_b;
    *back = difference(here, there);
    *direction = difference(original::nowhere(), *back);
    float distance = root(x87(back->x) * back->x + x87(back->z) * back->z + x87(back->y) * back->y);
    if (near_zero(distance)) {                             // two at one place: a step ahead of the first
        distance = 0.1f;
        *turned = {0, 0, 0.1f, 0};
        port::virtual_call<int>(a.entity.get(), 15, &*rotation);
        original::rotate_by(&*turned, &*rotation, &*turned);
        *direction = sum(*back, *turned);
        report_a->there = report_b->here = *direction;     // a mistake: the difference instead of a place
    }
    port::virtual_call<int>(a.entity.get(), 15, &*rotation);
    to_local(&*seen_by_a, &*rotation, &*direction);
    port::virtual_call<int>(b.entity.get(), 15, &*rotation);
    to_local(&*seen_by_b, &*rotation, &*back);
    if (a.row != SightManager::kNoRow) update_info(a, b, of_a, *report_a, *direction, *seen_by_a, distance, dt);
    if (b.row != SightManager::kNoRow) update_info(b, a, of_b, *report_b, *back, *seen_by_b, distance, dt);
    return 0;
}
int update_sights(SightManager* m, float dt) {
    for (uint32_t i = 0; i < m->count; ++i)
        for (uint32_t k = i + 1; k < m->count; ++k)
            if (m->members[i].side != m->members[k].side) update_pair(m, i, k, dt);
    for (uint32_t i = 0; i < m->notice_count;) {
        SightManager::Notice& n = m->notices[i];
        n.time = n.time - x87(dt);
        if (!(n.time <= 0)) {
            ++i;
            continue;
        }
        const Member* const e = m->member(n.entity.get());
        const uint32_t side = !e || e->side == Enemies ? Heroes : Enemies;
        if (n.noticed) learn(m, side, n.entity.get(), 1);
        else forget(m, side, n.entity.get());
        n = m->notices[--m->notice_count];
    }
    return 1;
}

// ---- questions
float target_distance(SightManager* m, void* viewer, void* other) {
    for (uint32_t i = 0; i < m->count; ++i) {
        Member& e = m->members[i];
        const TargetInfo* info = e.entity.value == guest::to_guest(viewer) ? m->find(e, other) : nullptr;
        if (!info && e.entity.value == guest::to_guest(other)) info = m->find(e, viewer);
        if (info) return info->distance;
    }
    return 0;
}
TargetInfo* target_info(SightManager* m, void* viewer, void* other) {
    for (uint32_t i = 0; i < m->count; ++i)
        if (m->members[i].entity.value == guest::to_guest(viewer))
            if (TargetInfo* const info = m->find(m->members[i], other)) return info;
    return nullptr;
}
int has_line_of_sight(SightManager* m, void* viewer, void* other) {
    const TargetInfo* const info = target_info(m, viewer, other);
    return info ? info->flags >> 4 & 1 : 0;
}
int is_fighting(SightManager* m, void* viewer, void* other) { return target_info(m, viewer, other)->flags >> 1 & 1; }
Vec* target_direction(SightManager* m, Vec* to, void* viewer, void* other) {
    const TargetInfo* const info = target_info(m, viewer, other);
    *to = info ? info->direction : original::nowhere();
    return to;
}
Vec* target_local_direction(SightManager* m, Vec* to, void* viewer, void* other) {
    const TargetInfo* const info = target_info(m, viewer, other);
    *to = info ? info->local_direction : original::nowhere();
    return to;
}
void* closest_observer(SightManager* m, void* entity) {
    float closest = 999999;
    zge::AnyPtr found;
    for (uint32_t i = 0; i < m->count; ++i) {
        const Member& e = m->members[i];
        const TargetInfo* const row = e.entity.value == guest::to_guest(entity) ? m->row(e) : nullptr;
        for (uint32_t k = 0; row && k < e.seen; ++k)
            if (row[k].distance < closest) closest = row[k].distance, found = {row[k].target.value};
    }
    return found.get();
}
int is_seen(SightManager* m, void* entity) {
    const Member* const e = m->member(entity);
    const auto seen = [&](const uint32_t* rows, const TargetInfo* infos, uint32_t count, uint32_t width) {
        for (uint32_t r = 0; r < count; ++r)
            for (uint32_t k = 0; rows[r] != SightManager::kNoRow && k < m->members[rows[r]].seen; ++k)
                if (const TargetInfo& i = infos[r * width + k]; i.target.value == guest::to_guest(entity) && i.flags & TargetInfo::Aware) return 1;
        return 0;
    };
    if (!e || e->side == Enemies) return seen(m->hero_rows, m->heroes[0], SightManager::kHeroes, SightManager::kEnemies);
    return e->side == Heroes ? seen(m->enemy_rows, m->enemies[0], SightManager::kEnemies, SightManager::kHeroes) : 0;
}

// ---- what they know
void forget(SightManager* m, uint32_t side, void* entity) {
    for_each_info(m, side, entity, [](TargetInfo& i) { i.flags &= ~(TargetInfo::Fighting | TargetInfo::Aware | TargetInfo::LineOfSight); });
}
void learn(SightManager* m, uint32_t side, void* entity, int place) {
    for_each_info(m, side, entity, [&](TargetInfo& i) {
        i.flags |= TargetInfo::KnowsPlace;
        if (!place) return;
        i.flags |= TargetInfo::Fighting;
        if (const Vec* const p = port::virtual_call<Vec*>(entity, 13)) i.last_place.x = p->x, i.last_place.y = p->y, i.last_place.z = p->z;
    });
}
static void add_notice(SightManager* m, void* entity, float time, uint32_t noticed) {
    for (uint32_t i = 0; i < m->notice_count; ++i) {
        SightManager::Notice& n = m->notices[i];
        if (n.entity.value != guest::to_guest(entity)) continue;
        if (!n.noticed != !noticed) n.time = time, n.noticed = noticed;
        return;
    }
    m->notices[m->notice_count++] = {{guest::to_guest(entity)}, time, noticed};
}
void announce(SightManager* m, void* entity) { add_notice(m, entity, 1.5f, 1); }
void announce_loss(SightManager* m, void* entity) { add_notice(m, entity, 0.1f, 0); }
void set_sight_test(SightManager* m, void* entity, addr test) { if (Member* const e = m->member(entity)) e->test = {test}; }
void set_alertness(SightManager* m, void* entity, uint32_t to) { if (Member* const e = m->member(entity)) e->alertness = to; }
int look_out(Member* e) {
    set_alertness(target_manager(), e->entity.get(), 0x4b);
    return 1;
}
void for_each_sight(SightManager* m, void* entity, zge::Callback<void(void*, void*, TargetInfo*)> visit) {
    for (uint32_t i = 0; i < m->count; ++i) {
        const Member& e = m->members[i];
        TargetInfo* const row = e.entity.value == guest::to_guest(entity) ? m->row(e) : nullptr;
        for (uint32_t k = 0; row && k < e.seen; ++k) visit(entity, row[k].target.get(), &row[k]);
    }
}
void for_each_member(SightManager* m, uint32_t side, zge::Callback<int(Member*)> visit) {
    for (uint32_t i = 0; i < m->count; ++i)
        if (m->members[i].side == side) visit(&m->members[i]);
}
} // namespace xmn::world
