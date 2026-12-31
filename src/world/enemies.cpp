#include "zge/frame.h"
#include "world/enemies.h"
#include "world/ai_entity.h"
#include "world/entity_life.h"
#include "zge/containers.h"
#include "zge/memory.h"

namespace xmn::world {
namespace old = original;
// ---- whom they may attack
original::SharedTargetList* shared_target_list() {
    auto& list = old::shared_targets();
    if (list) return list.get();
    auto* const l = guest::ptr<old::SharedTargetList>(old::allocate(sizeof(old::SharedTargetList)));
    l->chooser = {};
    l->before = {};
    old::construct_enemy_list(l->targets);
    list = to_ptr(l);
    return l;
}
void fill_target_list(original::SharedTargetList* list) {
    constexpr uint32_t kFill = 16;
    port::virtual_call<void>(list->targets, kFill);
    list->choice = list->order = 0;
}
void destroy_shared_targets() {
    auto* const list = old::shared_targets().get();
    old::shared_targets() = {};
    if (!list) return;
    old::destruct_enemy_list(list->targets);
    zge::operator_delete(list);
}

// ---- their bones
void start_enemy_updates() {
    constexpr uint32_t kOrder = 9, kKinds = 0x16, kLine = 0x1097, kMostEnemies = 0x18;
    old::enemy_update_call() = old::add_frame_call(kOrder, old::kUpdateEnemyPoses, 0, kKinds, old::kAIEntityFile, kLine);
    old::enemies() = {guest::to_guest(zge::create_array(kMostEnemies))};
}
void end_enemy_updates() {
    if (auto& list = old::enemies()) {
        zge::destroy(reinterpret_cast<zge::PointerArray*>(list.get()));
        list = {};
    }
    if (addr& call = old::enemy_update_call()) {
        xmn::zge::remove_frame_call(guest::ptr<zge::FrameCall>(call));
        call = 0;
    }
}
int update_enemy_poses() {
    auto* const list = reinterpret_cast<zge::PointerArray*>(old::enemies().get());
    int32_t& i = list->current;                            // pose_bones may look at it
    for (i = list->count ? 0 : -1; i >= 0; i = i + 1 < list->count ? i + 1 : -1) {
        void* const enemy = guest::ptr(guest::ref<addr>(list->items.value + uint32_t(i) * 4));
        if (!enemy) break;
        pose_bones(static_cast<AIEntity*>(enemy));
        if (i < 0) break;
    }
    return 1;
}

// ---- areas
EnemyArea* EnemyArea::construct(EnemyArea* a, addr properties, const Vec* middle) {
    a->table = old::kEnemyAreaTable;
    zge::place_property(properties, 8, 0x20, reinterpret_cast<zge::Vector*>(&a->low));
    zge::place_property(properties, 8, 0x2c, reinterpret_cast<zge::Vector*>(&a->high));
    for (Vec* v : {&a->low, &a->high}) v->x = v->x + x87(middle->x), v->y = v->y + x87(middle->y), v->z = v->z + x87(middle->z);
    return a;
}
void create_enemy_areas() {
    constexpr uint32_t kArea = 0x56de47e, kNameOfSpawner = 0x38;
    struct Found : zge::Link { Ptr<zge::Pool> unknown; addr object; };
    Local<zge::List> areas;
    zge::clear(&*areas);
    zge::collect_objects(&*areas, kArea, 0);
    for (const zge::Link* at = areas->first.get(); at; at = at->next.get()) {
        const addr object = guest::ref<addr>(guest::to_guest(at) + 8), properties = guest::ref<addr>(object + 0x38);
        const uint32_t name = zge::whole_property(properties, 4, kNameOfSpawner);
        if (!name) continue;
        void* const spawner = old::cast<void>(guest::ptr(old::find_named(old::named_objects(), name)), old::kSpawnerType);
        if (!spawner) continue;
        auto* const area = guest::ptr<EnemyArea>(old::allocate(sizeof(EnemyArea)));
        EnemyArea::construct(area, properties, &guest::ref<Vec>(object));
        add_enemy_area(spawner, area);
    }
    zge::forget_objects(&*areas);
}
uint8_t add_enemy_area(void* spawner, EnemyArea* area) {
    constexpr int kAreas = 8;
    const auto at = [spawner](int i) -> addr& { return guest::ref<addr>(guest::to_guest(spawner) + 0x454 + i * 4); };
    const addr it = guest::to_guest(area);
    for (int i = 0; i < kAreas; ++i) if (at(i) == it) return 1;
    for (int i = 0; i < kAreas; ++i)
        if (!at(i)) { at(i) = it; return 1; }
    return 0;
}
} // namespace xmn::world
