// The rules by which the bosses choose their target. A smaller score is better, a negative one means never.
#include "world/sights.h"
#include "world/task_runner.h"
#include "zge/text.h"

namespace xmn::world {
namespace {
bool accepts(const TargetCandidate* c) { return port::virtual_call<int>(guest::ptr(c->source), 2) != 0; }
void prefer(float& score, const AIEntity* self, const TargetCandidate* c, const TargetInfo* info) {
    score = info->distance;
    if (self->target.value == c->entity.value) score = score * x87(0.5f);
    for (const uint32_t flag : {TargetInfo::LineOfSight, TargetInfo::Fighting, TargetInfo::Aware})
        if (info->flags & flag) score = score * x87(0.75f);
}
// Takes what is on its right. "Ahead" was probably wanted.
x87 by_side(x87 x) { return 1 - (x - 1) * x87(1.5f); }
float turn_to_see(const TargetInfo* info) { return degrees_between(info->local_direction.x, info->local_direction.z); }
}
int rank(AIEntity* entity) {                               // -1: none of these four
    switch (entity->name) {
    case zge::name_hash(0, "TDestructible_Con01"): return 1;
    case zge::name_hash(0, "TDestructible_Con02"): return 2;
    case zge::name_hash(0, "TDestructible_Con03"): return 3;
    case zge::name_hash(0, "TDestructible_Con04"): return 4;
    default: return -1;
    }
}
void choose_colossus_target(AIEntity* self, TargetCandidate* c) {
    AIEntity* const entity = c->entity.get();
    if (c->kind == 1) {
        if (!accepts(c) || c->is_hero || entity->weapon(0)) {
            c->score = -1;
            return;
        }
        const TargetInfo* const info = target_info(target_manager(), self, entity);
        prefer(c->score, self, c, info);
        if (near_zero(info->distance)) c->score = c->score * x87(2.5f);
        else {
            Vec direction = info->local_direction;
            direction.y = 0;
            normalize(direction);
            c->score = by_side(direction.x) * c->score;
        }
        const uint32_t task = guest::ref<uint32_t>(entity->tasks.value + 4);
        if (task == 0x1b || task == 0x1c || task == 0x1d) c->score = c->score * x87(3);
        return;
    }
    if (c->kind == 0 || rank(entity) <= 0 || !accepts(c)) {
        c->score = -1;
        return;
    }
    Local<Vec> direction;
    target_local_direction(target_manager(), &*direction, self, entity);
    direction->y = 0;
    if (!near_zero(direction->x) || !near_zero(direction->z)) normalize(*direction);
    const float side = by_side(direction->x);
    const x87 score = target_distance(target_manager(), self, entity) * x87(side);
    c->score = score + score;
}
void choose_nightcrawler_target(AIEntity* self, TargetCandidate* c) {
    if (c->kind > 1) {
        if (!accepts(c)) {
            c->score = -1;
            return;
        }
        const Vec& player = position_of(original::player_character(0));
        const Vec& place = c->entity->position();
        c->score = root(squared_zyx(place.x - x87(player.x), place.y - x87(player.y), place.z - x87(player.z)));
        return;
    }
    if (c->is_hero != 1) {
        c->score = -1;
        return;
    }
    const TargetInfo* const info = target_info(target_manager(), self, c->entity.get());
    prefer(c->score, self, c, info);
    const Vec& to = info->local_direction;
    const float length = root(x87(to.z) * to.z + x87(to.x) * to.x);
    static const float one = 1;
    c->score = by_side(near_zero(length) ? x87(one) : x87(one) / length * to.x) * c->score;
}
void choose_sentinel_target(AIEntity* self, TargetCandidate* c) {
    if (c->kind == 0 || (c->kind == 2 && accepts(c) && c->is_hero)) {
        const TargetInfo* const info = target_info(target_manager(), self, c->entity.get());
        const bool seen = info->flags & TargetInfo::Aware && info->flags & TargetInfo::LineOfSight;
        if (c->kind == 0) {
            const float angle = seen ? turn_to_see(info) : 180;
            c->score = absolute(angle) < 45 ? 0 : absolute(angle) < 120 ? float(info->distance * x87(0.1f)) : info->distance;
            return;
        }
        if (seen && absolute(turn_to_see(info)) < 120) {
            c->score = info->distance * x87(0.1f);
            return;
        }
    }
    c->score = -1;
}
void choose_given_target(AIEntity* self, TargetCandidate* c) { c->score = self->wanted_target.value == c->entity.value ? 1 : -1; }

int by_score(const TargetCandidate* a, const TargetCandidate* b) { return b->score < a->score; }
int by_kind(const TargetCandidate* a, const TargetCandidate* b) {
    if ((a->kind == 2) != (b->kind == 2)) return b->kind == 2;
    return by_score(a, b);
}
int by_rank(const TargetCandidate* a, const TargetCandidate* b) {
    const int of_a = rank(a->entity.get()), of_b = rank(b->entity.get());
    return of_a == of_b ? by_score(a, b) : of_b < of_a;
}
} // namespace xmn::world
