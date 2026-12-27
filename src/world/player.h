#pragma once
// The player's side of a level: his hero, the camera, and the marks in the level where heroes appear.
#include "world/original.h"
#include "zge/entity.h"

namespace xmn::world {
struct Player {                                            // xmenPlayer
    addr table;
    uint8_t number, unknown_05[0xcf];
    addr hero;
    addr camera;
    uint8_t is_active, unknown_dd[3];

    static Player* construct(Player*, uint32_t hero_kind, uint8_t number, addr camera);
    static Player* destroy(Player*, uint32_t with_memory);
    static void update(Player*, float dt);
};
static_assert(sizeof(Player) == 0xe0 && offsetof(Player, hero) == 0xd4 && offsetof(Player, is_active) == 0xdc);
struct PlayerSpawn {                                       // xmenPlayerSpawn
    zge::Entity entity;
    uint32_t is_on;

    static PlayerSpawn* create(const char* name, const zge::EntitySource*);
    static uint32_t message(PlayerSpawn*, uint32_t name, void* data);
    static uint32_t type(PlayerSpawn*);
};
static_assert(sizeof(PlayerSpawn) == 0x2c);
zge::Entity* destroy_plain_entity(zge::Entity*, uint32_t with_memory);
} // namespace xmn::world
