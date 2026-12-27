#include "world/player.h"
#include "zge/text.h"

namespace xmn::world {
namespace { namespace old = original; }
Player* Player::construct(Player* p, uint32_t kind, uint8_t number, addr camera) {
    enum : uint32_t { Wolverine = 0, Nightcrawler = 2, Iceman = 7 };
    p->table = old::kPlayerTable;
    p->number = number;
    p->camera = camera;
    p->is_active = 1;
    const auto make = [p](uint32_t bytes, const auto& construct_hero) {
        const addr memory = old::allocate(bytes);
        p->hero = memory ? construct_hero(memory, p) : 0;
    };
    if (kind == Wolverine) make(0x10e0, old::construct_wolverine);
    else if (kind == Nightcrawler) make(0xfe0, old::construct_nightcrawler);
    else if (kind == Iceman) make(0x15e0, old::construct_iceman);
    port::virtual_call<void>(guest::ptr(p->hero), 18);     // creates what it shows
    const float height = float(old::height_of_camera_target(camera));
    old::camera_watches(p->camera, guest::ptr<AIEntity>(p->hero), height);
    return p;
}
Player* Player::destroy(Player* p, uint32_t with_memory) {
    p->table = old::kPlayerTable;
    old::camera_forgets(p->camera, guest::ptr<AIEntity>(p->hero));
    port::virtual_call<void>(guest::ptr(p->hero), 19);
    if (p->hero) port::virtual_call<void>(guest::ptr(p->hero), 7, 1);
    p->hero = 0;
    if (with_memory & 1) zge::operator_delete(p);
    return p;
}
void Player::update(Player* p, float dt) { if (p->is_active) port::virtual_call<void>(guest::ptr(p->hero), 20, dt); }

PlayerSpawn* PlayerSpawn::create(const char* name, const zge::EntitySource* source) {
    constexpr int kFlags = 1;
    constexpr uint32_t kIsOn = 8;
    auto* const s = guest::ptr<PlayerSpawn>(old::allocate(sizeof(PlayerSpawn)));
    if (!s) return nullptr;
    old::construct_entity(s, name, source);
    s->entity.table = old::kPlayerSpawnTable;
    s->is_on = 0;
    s->is_on = old::flag_property(old::properties_of(s), kFlags, kIsOn) != 0;
    return s;
}
uint32_t PlayerSpawn::message(PlayerSpawn* s, uint32_t name, void*) {
    constexpr uint32_t kSwitchedOn = 0xea31b54, kSwitchedOff = 0xaf31f94;
    switch (name) {
    case zge::name_hash(0, "Enable"):
    case kSwitchedOn: s->is_on = 1; return 1;
    case zge::name_hash(0, "Disable"):
    case kSwitchedOff: s->is_on = 0; return 1;
    default: return 0;
    }
}
uint32_t PlayerSpawn::type(PlayerSpawn*) { return old::player_spawn_type(); }
zge::Entity* destroy_plain_entity(zge::Entity* e, uint32_t with_memory) {
    old::destruct_entity(e);
    if (with_memory & 1) zge::operator_delete(e);
    return e;
}
} // namespace xmn::world
