#pragma once
// The kinds of enemies and of their weapons as the files describe them: assets/AITypes/*.xml and assets/AIWpns/*.xml.
#include "world/ai_entity.h"
#include "zge/containers.h"
#include "zge/xml.h"

namespace xmn::world {
template <class T> struct Array {                          // hkArray
    Ptr<T> items;
    int32_t count;
    uint32_t room;                                         // highest bit: its memory is not its own

    void push_back(const T& v) {
        if (count == int32_t(room & 0x3fffffff)) original::grow_array(this, sizeof(T));
        items.get()[count++] = v;
    }
};
constexpr uint32_t kForeignMemory = 0x80000000;

struct WeaponOfDefinition { addr weapon; uint32_t attached_to, name; uint32_t kind; float damage_factor; };
struct Director { uint32_t key, name, slave_to; int32_t member_of; }; // an effect that belongs to something the enemy does
struct HealthPool {                                        // see health_pools.h
    uint32_t used;
    float most, now, change, health_change;
    int32_t inverted, clears, active_from, limit_count;
    float limits[8];
    addr changed;
    uint32_t changed_phases;
};
struct DamageFilter { uint32_t flags; int32_t match_change, change, match_pool, match_phase, pool, source, type; float factor; };
static_assert(sizeof(WeaponOfDefinition) == 0x14 && sizeof(HealthPool) == 0x4c && sizeof(DamageFilter) == 0x24);

// What does not depend on the kind of weapon; the three kinds go on behind it.
struct WeaponProperties {
    float height, radius;
    uint32_t unknown_08[2];
    Vec offset;
    int32_t allows_filter;
    uint32_t light_effect, light_on, light_off;
    uint32_t laser, laser_bone, laser_dot;
    uint32_t director, ambient_effect, charge_effect, shot_effect;
    addr sounds;
};
struct GunProperties : WeaponProperties {
    uint32_t projectile;
    int32_t clip_size, most_ammunition;
    uint8_t random_clip, unknown_5d[3];
    float reload_time;
    int32_t cache_size;
    float fire_time;
    int32_t burst_count;
    float burst_delay;
    uint32_t create_director, fire_director, muzzle_flash, muzzle, hit_director;
    uint32_t aims_sideways_only, does_not_lead;
    addr projectile_sounds;
    uint32_t unknown_94[3];
};
struct RayProperties : WeaponProperties {
    int32_t sweeps;
    char effect[0x20], aim_effect[0x20], target_effect[0x20], warning_effect[0x20], scorch_effect[0x20];
    float beam_length, error, duration, sweep_spread, sweep_delay, sweep_acceleration, projection_speed, aim_cone;
    int32_t fires_outside_cone, tracks;
    addr projectile_sounds, scanning_sounds;
    uint32_t unknown_124[3];
};
static_assert(sizeof(WeaponProperties) == 0x50 && sizeof(GunProperties) == 0xa0 && sizeof(RayProperties) == 0x130);
static_assert(offsetof(GunProperties, hit_director) == 0x84 && offsetof(RayProperties, beam_length) == 0xf4 && offsetof(RayProperties, projectile_sounds) == 0x11c);

struct SceneAsset { char text[0x20]; uint8_t loaded; uint32_t name, cleared_28; };
struct WeaponType {
    char text[0x20];
    uint8_t loaded;
    uint32_t figure, figure_definition, kind;              // kind: kMelee and so on
    Array<Ptr<SceneAsset>> assets;
    Ptr<WeaponProperties> properties;
};
static_assert(sizeof(SceneAsset) == 0x2c && sizeof(WeaponType) == 0x40);

struct Definitions {                                       // the only one: everything that was read so far
    addr types, weapons, assets;                           // hkStringMap: AIDefinition, WeaponType, SceneAsset
    uint32_t animations;                                   // number of the library
    Ptr<zge::PointerArray> animation_files;                // hashes of the names of those that are in it
};
static_assert(sizeof(Definitions) == 0x14);

void fill_name(char* to, const char* from);                // up to 32 characters, zeros behind them; there may be no zero at the end
Definitions* create_definitions();                         // at the first call
void destroy_definitions();
Definitions* construct_definitions(Definitions*);
void destruct_definitions(Definitions*);
AIDefinition* definition_named(Definitions*, const char* name, uint8_t as_parent); // reads it at the first call; as parent: without its animations
AIDefinition* find_definition(Definitions*, const char* name);
WeaponType* weapon_named(Definitions*, const char* name);
AIDefinition* add_definition(Definitions*, const char* name);
WeaponType* add_weapon(Definitions*, const char* name);
SceneAsset* add_asset(Definitions*, const char* name);
void load_animations(Definitions*, uint32_t library, const char* path);
void load_weapon(Definitions*, WeaponType*, const char* path);
void load_definition(Definitions*, AIDefinition*, const char* path);
AIDefinition* construct_definition(AIDefinition*);
void destruct_definition(AIDefinition*);
void destruct_weapon(WeaponType*);
uint32_t projectile_number(const char* name);              // 14: unknown
addr target_order(uint32_t name);
addr target_choice(uint32_t name);
bool enter_section(zge::XmlDocument*, const char* root, const char* section); // the walk stands at a child of the root afterwards

uint32_t director_named(const AIDefinition*, uint32_t key);
const Director* first_director(AIDefinition*);
const Director* next_director(AIDefinition*);
Setting* setting_named(const AIDefinition*, uint32_t name);
} // namespace xmn::world
