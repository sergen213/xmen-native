#include "world/places.h"
#include "world/navigation.h"
#include "world/sights.h"
#include <limits>

namespace xmn::world {
constexpr uint32_t kTeleportPlaceType = 0x30e81ae, kCoverPlaceType = 0xcb4174; // objects of the level file
AIPlaces* ai_places() {
    Ptr<AIPlaces>& places = original::ai_places();
    if (!places) places = to_ptr(construct_places(guest::ptr<AIPlaces>(original::allocate(sizeof(AIPlaces)))));
    return places.get();
}
void destroy_ai_places() {
    if (AIPlaces* const p = original::ai_places().get()) {
        destruct_places(p);
        zge::operator_delete(p);
    }
    original::ai_places() = {};
}
AIPlaces* construct_places(AIPlaces* p) {
    Places& all = original::places();
    *p = {};
    all.patrol_count = all.patrol_collected = all.alarm = all.alarm_time = 0;
    all.teleport = {};
    zge::collect_objects(reinterpret_cast<zge::List*>(&all.teleport), kTeleportPlaceType, 0);
    return p;
}
void destruct_places(AIPlaces* p) {
    Places& all = original::places();
    zge::forget_objects(reinterpret_cast<zge::List*>(&all.cover));
    *p = {};
    zge::forget_objects(reinterpret_cast<zge::List*>(&all.flying));
    all.patrol_count = all.patrol_collected = 0;
    zge::forget_objects(reinterpret_cast<zge::List*>(&all.teleport));
    all.alarm = all.alarm_time = 0;
    original::ai_places() = {};
}
Ptr<CoverNode>* cover_places(AIPlaces* p) {
    if (p->cover) return &p->cover->first;
    NodeList& cover = original::places().cover;
    cover = {};
    zge::collect_objects(reinterpret_cast<zge::List*>(&cover), kCoverPlaceType, 0);
    p->cover = to_ptr(&cover);
    for (const CoverNode* n = cover.first.get(); n; n = n->next.get()) n->place->properties.get()[5] = 0;
    return &cover.first;
}
Ptr<CoverNode>* flying_places(AIPlaces* p) {
    if (p->flying) return &p->flying->first;
    constexpr uint32_t kFlyingPlaceType = 0x9710a64;
    NodeList& list = original::places().flying;
    original::clear_list(&list);
    zge::collect_objects(reinterpret_cast<zge::List*>(&list), kFlyingPlaceType, 0);
    p->flying = to_ptr(&list);
    for (const CoverNode* n = list.first.get(); n; n = n->next.get()) n->place->properties.get()[0] = 0;
    return &p->flying->first;
}
int collect_patrol_place(Vec* node, void*) {
    Places& all = original::places();
    if (const addr data = nav_node_values(guest::ptr<zge::NavPoint>(guest::to_guest(node)))) {
        const uint8_t* const values = guest::ptr<uint8_t>(guest::ref<addr>(data + 0x14));
        if (values[0] & 1 && !values[1]) {
            all.patrol[all.patrol_count] = to_ptr(node);
            all.occupied[all.patrol_count++] = 0;
        }
    }
    return 1;
}
Vec* find_patrol_place(AIPlaces*, const Vec* from, float least, float most) {
    Places& all = original::places();
    if (!all.patrol_collected) {
        for_each_nav_node({original::kCollectPatrolPlace}, nullptr);
        all.patrol_collected = 1;
    }
    Vec* found = nullptr;
    float closest = std::numeric_limits<float>::max();     // also counts places that are too near or too far, probably a mistake
    for (uint32_t i = 0; i < all.patrol_count; ++i) {
        if (all.occupied[i]) continue;
        const Vec& place = *all.patrol[i];
        const float x = place.x - x87(from->x);
        const x87 y = place.y - x87(from->y), z = place.z - x87(from->z);
        const float distance = z * z + y * y + x87(x) * x;
        if (!(distance < closest)) continue;
        closest = distance;
        if (x87(most) * most > distance && x87(least) * least < distance) found = all.patrol[i].get();
    }
    return found;
}
static int set_occupied(addr place, uint32_t to) {
    Places& all = original::places();
    for (uint32_t i = 0; i < all.patrol_count; ++i)
        if (all.patrol[i].value == place) {
            all.occupied[i] = to;
            return 1;
        }
    return 0;
}
int occupy_patrol_place(AIPlaces*, Vec* place) { return set_occupied(guest::to_guest(place), 1); }
int leave_patrol_place(AIPlaces*, uint32_t place) { return set_occupied(place, 0); }
void set_alarm(AIPlaces*, uint32_t to) {
    Places& all = original::places();
    all.alarm = to;
    all.alarm_time = original::milliseconds();
    if (all.alarm == 1) for_each_member(target_manager(), Enemies, {original::kLookOut});
}
} // namespace xmn::world
