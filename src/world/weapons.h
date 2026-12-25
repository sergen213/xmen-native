#pragma once
// Weapons of enemies that throw something: xmenProjectileWeaponAIComponent.
#include "world/entity.h"

namespace xmn::world {
struct WeaponSounds { uint8_t unknown_00[0x4c]; addr shot; };
struct SoundSource {                                       // xmen "SoundInstance"
    uint8_t unknown_00[0x14];
    float since;                                           // -1: never played
    uint8_t flags;                                         // 1: plays
    uint8_t unknown_19[3];
};
struct ProjectileWeapon {                                  // xmenProjectileWeaponAIComponent
    addr table;
    uint8_t unknown_04[0xc];
    Ptr<AIEntity> owner;
    uint8_t unknown_14[0x58];
    uint32_t loaded, fired;                                // shots
    uint32_t unknown_74[2];
    float hit_chance;
    uint32_t sure_misses;                                  // the first shots go wide
    uint32_t unknown_84[7];
    Vec target_velocity;
    int32_t next_hits;
    uint32_t unknown_b4;
    uint32_t does_not_lead, shoots_level;
    float speed;
    uint32_t projectile, damage;
    uint32_t unknown_cc[3];
    uint32_t muzzle;                                       // bone; 0: half a metre below the owner's place
    Ptr<WeaponSounds> sounds;
    SoundSource sound;
    uint8_t sound_is_flat, unknown_fd[3];
};
static_assert(offsetof(ProjectileWeapon, loaded) == 0x6c && offsetof(ProjectileWeapon, target_velocity) == 0xa0 && offsetof(ProjectileWeapon, muzzle) == 0xd8
    && offsetof(ProjectileWeapon, sound) == 0xe0 && offsetof(ProjectileWeapon, sound_is_flat) == 0xfc);

int will_hit(ProjectileWeapon*);
// Where a target that keeps its velocity is met by something thrown now. 0: never.
int meeting_place(Vec* to, const Vec* from, float speed, const Vec* target, const Vec* velocity);
int shoot(ProjectileWeapon*, AIEntity* target);            // 1: it flies, 0: nothing is loaded
} // namespace xmn::world
