#include "world/teams.h"
#include "world/behavior_tree.h"
#include "world/sights.h"
#include <limits>

namespace xmn::world {
namespace {
constexpr uint32_t kForeignMemory = 0x80000000, kCapacity = 0x3fffffff; // of an hkArray
struct Offset { x87 x, y, z; x87 squared() const { return squared_zyx(x, y, z); } };
Offset offset(AIEntity* to, const Vec& from) {
    const Vec& p = to->position();
    return {p.x - x87(from.x), p.y - x87(from.y), p.z - x87(from.z)};
}
x87 along(const Offset& o, const Vec& v) { return v.z * o.z + v.y * o.y + v.x * o.x; }
Vec rotated(AIEntity* entity, Vec v) {
    Local<Vec> rotation, from, to;
    *from = v;
    entity->rotation(&*rotation);
    original::rotate_by(&*to, &*rotation, &*from);
    return *to;
}
void drop(TeamManager* m, int32_t index) {
    Team* const t = m->teams[index].get();
    destruct_team(t);
    zge::operator_delete(t);
    if (m->count > 1 && index != m->count - 1) m->teams[index] = m->teams[m->count - 1];
    --m->count;
}
}
// ---- one team
Team* construct_team(Team* t, AIEntity* first) {
    t->members = {};
    t->capacity = kForeignMemory;
    t->count = 0;
    original::grow_array(t, sizeof(addr));
    t->members.get()[t->count++] = to_ptr(first);
    return t;
}
void destruct_team(Team* t) {
    if (!(t->capacity & kForeignMemory)) original::release_physics(t->members.value, (t->capacity & kCapacity) * sizeof(addr));
    t->capacity = (t->capacity & ~kCapacity) | kForeignMemory;
    t->members = {};
    t->count = 0;
}
bool add_to_team(Team* t, AIEntity* entity) {
    for (const auto& m : *t)
        if (m.get() == entity) return false;
    if (t->count == int32_t(t->capacity & kCapacity)) original::grow_array(t, sizeof(addr));
    t->members.get()[t->count++] = to_ptr(entity);
    return true;
}
void remove_from_team(Team* t, AIEntity* entity) {
    for (auto& m : *t)
        if (m.get() == entity) {
            m = t->members.get()[--t->count];
            return;
        }
}
AIEntity* first_member(Team* t) { return t->count > 0 ? t->members->get() : nullptr; }
AIEntity* team_member(Team* t, int32_t index) { return index < t->count ? t->members.get()[index].get() : nullptr; }
AIEntity* nearest_member(Team* t, AIEntity* to) {
    if (t->count < 2) return nullptr;
    AIEntity* nearest = nullptr;
    float closest = std::numeric_limits<float>::max();
    const Vec here = to->position();
    for (const auto& m : *t) {
        if (m.get() == to) continue;
        const x87 distance = offset(m.get(), here).squared();
        if (distance < closest) closest = distance, nearest = m.get();
    }
    return nearest;
}
int side_of_nearest(Team* t, AIEntity* entity, float within) {
    int side = 4;
    if (t->count < 2) return side;
    float closest = x87(within) * within;
    const Vec here = entity->position();
    const Vec left = rotated(entity, {-1, 0, 0, 0});
    for (const auto& m : *t) {
        if (m.get() == entity) continue;
        const Offset o = offset(m.get(), here);
        const x87 distance = o.squared();
        if (!(distance < closest)) continue;
        closest = distance;
        side = !(along(o, left) > 0);
    }
    return side;
}
AIEntity* ally_in_front(Team* t, AIEntity* entity, float within) {
    if (t->count < 2) return nullptr;
    const float most = x87(within) * within;
    const Vec here = entity->position();
    const Vec ahead = rotated(entity, {0, 0, 1, 0});
    for (const auto& m : *t) {
        if (m.get() == entity) continue;
        const Offset o = offset(m.get(), here);
        if (o.squared() < most && along(o, ahead) > 0 && !m->turn_direction) return m.get();
    }
    return nullptr;
}
int count_in_range(Team* t, AIEntity* entity, float least, float most) {
    if (t->count < 2) return 0;
    int count = 0;
    void* const target = entity->target.get();
    for (const auto& m : *t) {
        if (m.get() == entity) continue;
        const float distance = target_distance(target_manager(), m.get(), target);
        count += distance > least && distance < most;
    }
    return count;
}

// ---- all teams
TeamManager* team_manager() {
    Ptr<TeamManager>& manager = original::team_manager();
    if (!manager) {
        manager = {original::allocate(sizeof(TeamManager))};
        manager->count = 0;
    }
    return manager.get();
}
void destroy_team_manager() {
    if (TeamManager* const m = original::team_manager().get()) {
        clear_teams(m);
        zge::operator_delete(m);
    }
    original::team_manager() = {};
}
void clear_teams(TeamManager* m) {
    for (; m->count > 0; --m->count)
        if (Team* const t = m->teams[m->count - 1].get()) {
            destruct_team(t);
            zge::operator_delete(t);
        }
    m->count = 0;
}
Team* team_with_key(TeamManager* m, uint32_t key) {
    for (int32_t i = 0; i < m->count; ++i)
        if (m->teams[i]->key == key) return m->teams[i].get();
    return nullptr;
}
Team* team_of(TeamManager* m, AIEntity* entity) {
    Team* found = nullptr;                                 // the last one
    for (int32_t i = 0; i < m->count; ++i)
        for (const auto& e : *m->teams[i])
            if (e.get() == entity) found = m->teams[i].get();
    return found;
}
int32_t index_of_team(TeamManager* m, AIEntity* entity) {
    for (int32_t i = 0; i < m->count; ++i)
        for (const auto& e : *m->teams[i])
            if (e.get() == entity) return i;
    return -1;
}
Team* create_team(TeamManager* m, AIEntity* entity) {
    if (m->count == TeamManager::kTeams) return nullptr;
    Team* const t = construct_team(guest::ptr<Team>(original::allocate(sizeof(Team))), entity);
    m->teams[m->count++] = to_ptr(t);
    return t;
}
void leave_teams(TeamManager* m, AIEntity* entity) {
    const int32_t index = index_of_team(m, entity);
    if (index == -1) return;
    Team* const t = m->teams[index].get();
    if (!t) return;
    remove_from_team(t, entity);
    if (!t->count) drop(m, index);
}
void leave_team(TeamManager* m, AIEntity* entity, Team* t) {
    for (int32_t i = 0; i < m->count; ++i) {
        if (m->teams[i].get() != t) continue;
        if (!t) return;
        remove_from_team(t, entity);
        if (!t->count) drop(m, i);
        return;
    }
}
bool join_team(TeamManager* m, AIEntity* entity, uint32_t how, const uint32_t* what) {
    Team* const before = team_of(m, entity);
    if (!m->count) {
        Team* const t = create_team(m, entity);
        if (Join(how) == Join::Numbered) t->key = guest::to_guest(what); // the number itself, not a place of it
        return true;
    }
    Team* found = nullptr;
    uint32_t key = 0;
    switch (Join(how)) {
    case Join::Nearest: found = nearest_team(m, entity, std::numeric_limits<float>::max()); break;
    case Join::Within: found = nearest_team(m, entity, *reinterpret_cast<const float*>(what)); break;
    case Join::Numbered: found = team_with_key(m, key = guest::to_guest(what)); break;
    case Join::First1: case Join::First2: case Join::First5: found = m->teams[0].get(); break;
    default: break;
    }
    if (found) {
        if (found == before) return true;
        if (add_to_team(found, entity)) {
            if (before) leave_team(m, entity, before);
            return true;
        }
    }
    if (before) leave_team(m, entity, before);
    if (m->count == TeamManager::kTeams) return false;
    create_team(m, entity)->key = key;
    return true;
}
bool may_use_behavior(TeamManager* m, AIEntity* entity, uint32_t behavior, uint32_t most) {
    uint32_t users = 0;
    if (const Team* const t = team_of(m, entity)) {
        if (t->count < 2) return true;
        for (const auto& e : *t) {
            if (!e) break;
            if (users >= most) return false;
            const Behavior* const current = e->behaviors->current.get();
            if (current && e.get() != entity && current->name == behavior) ++users;
        }
    }
    return users < most;
}
bool has_free_shot(TeamManager* m, AIEntity* shooter) {
    if (!shooter->definition->minds_allies) return true;
    const Team* const t = team_of(m, shooter);
    if (!t || t->count < 2) return true;
    const TargetInfo* const target = shooter->sight();
    if (!target || near_zero(target->distance)) return true;

    static const float one = 1, zero = 0;
    const float distance = target->distance;
    const float squared = x87(distance) * distance;
    const Vec to = target->direction;
    const float inverse = one / x87(distance);
    const float least = shooter->call<x87>(94) * inverse;  // parts of the way: behind the shooter's own body
    Local<Vec> from, there;
    const float most = inverse + x87(one);                 // to one meter behind the target
    shooter->call<void>(24, &*from);
    Vec side{float(to.z - to.y * x87(zero)), float(to.x * x87(zero) - to.z * x87(zero)), float(to.y * x87(zero) - to.x), 0};
    side.x = side.x * x87(inverse), side.y = side.y * x87(inverse), side.z = side.z * x87(inverse);
    for (int32_t i = 0; i < t->count; ++i) {
        AIEntity* const ally = t->members.get()[i].get();
        if (!ally) break;
        if (ally == shooter || port::virtual_call<int>(&ally->damage_interface, 5)) continue;
        if (ally->sight()->distance < 1.5f) return false;
        ally->call<void>(24, &*there);
        const float part = ((there->z - x87(from->z)) * to.z + (there->y - x87(from->y)) * to.y + (there->x - x87(from->x)) * to.x) / squared;
        if (part < least || part > most) continue;
        const Vec miss{float(to.x * x87(part) + from->x - there->x), float(to.y * x87(part) + from->y - there->y), float(to.z * x87(part) + from->z - there->z), 0};
        const float sideways = side.z * x87(miss.z) + side.y * x87(miss.y) + side.x * x87(miss.x);
        const float outside = absolute(float(sideways - ally->call<x87>(94)));
        if (outside >= 1) continue;
        const float height = miss.z * x87(zero) + miss.x * x87(zero) + miss.y;
        const x87 above = absolute(float(height - ally->call<x87>(95) * x87(0.5f)));
        if (above >= 1.5f) continue;
        const x87 cone = part * x87(distance);
        if (outside > cone || above > cone) continue;
        return false;
    }
    return true;
}
x87 squared_distance_to_team(Team* t, AIEntity* who) {
    if (t->count < 2) return std::numeric_limits<float>::max();
    Local<Vec> at, other;
    *at = *other = {};                                     // the original leaves them unset for one without a place
    if (const Vec* const p = who->call<const Vec*>(13)) *at = {p->x, p->y, p->z, 0};
    float best = std::numeric_limits<float>::max();
    for (const Ptr<AIEntity>& member : *t) {
        if (member.get() == who) continue;
        if (const Vec* const p = member->call<const Vec*>(13)) *other = {p->x, p->y, p->z, 0};
        const x87 x = x87(other->x) - at->x, y = x87(other->y) - at->y, z = x87(other->z) - at->z;
        const x87 squared = z * z + y * y + x * x;
        if (squared < best) best = squared;
    }
    return best;
}
Team* nearest_team(TeamManager* m, AIEntity* who, float within) {
    Team* found = nullptr;
    for (int32_t i = 0; i < m->count; ++i) {
        const x87 squared = squared_distance_to_team(m->teams[i].get(), who);
        if (squared < std::numeric_limits<float>::max() && squared < within) found = m->teams[i].get();
    }
    return found;
}
} // namespace xmn::world
