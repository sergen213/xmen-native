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
// The original leaves the two bytes behind the flags of an EffectOrder unset and copies them into the effect. For the comparison only: they
// do not matter in the effects that are made while this exists. One order may make several.
class UnsetEffectFlags {
    addr effects_[8];
public:
    UnsetEffectFlags() {
        addr next = original::next_effect();
        for (addr& e : effects_) e = next, next = next ? guest::ref<addr>(next) : 0;
    }
    UnsetEffectFlags(const UnsetEffectFlags&) = delete;
    ~UnsetEffectFlags() {
        for (const addr e : effects_) {
            if (!e || e == original::next_effect()) return;
            port::garbage(guest::ptr(e + 0x92), 2);
        }
    }
};
struct ProjectileWeapon {                                  // xmenProjectileWeaponAIComponent
    enum State : uint32_t { Hidden, Ready, FiresOnce, FiresBurst, FiresOn, Reloads, Pauses };
    addr table;
    uint32_t unknown_04, shown, unknown_0c;
    Ptr<AIEntity> owner;
    float begin_time, end_time;                            // of an attack
    uint32_t figure_name, unknown_20, bone_name;
    Ptr<AIEntity> target;
    addr figure, instance, bone, skeleton, muzzle_figure;  // the last one: when the weapon belongs to the figure of the owner
    uint32_t unknown_40[2];
    uint8_t unknown_48[4];
    uint32_t clip, most_ammunition;
    float reload_time, fire_time;
    uint32_t burst;
    float burst_delay;
    uint32_t state;
    float wait;
    uint32_t loaded, fired;                                // shots
    uint32_t left_in_burst, stops;
    float hit_chance;
    uint32_t sure_misses;                                  // the first shots go wide
    Vec aim_turn;
    uint32_t unknown_94[3];
    Vec target_velocity;
    int32_t next_hits;
    uint32_t aims_ahead;
    uint32_t does_not_lead, shoots_level;
    float speed;
    uint32_t projectile, damage;
    uint32_t random_clip, attached, unknown_d4;
    uint32_t muzzle;                                       // bone; 0: half a metre below the owner's place
    Ptr<WeaponSounds> sounds;
    SoundSource sound;
    uint8_t sound_is_flat, unknown_fd[3];

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
};
static_assert(offsetof(ProjectileWeapon, state) == 0x64 && offsetof(ProjectileWeapon, loaded) == 0x6c && offsetof(ProjectileWeapon, target_velocity) == 0xa0);
static_assert(offsetof(ProjectileWeapon, muzzle) == 0xd8 && offsetof(ProjectileWeapon, sound) == 0xe0 && offsetof(ProjectileWeapon, sound_is_flat) == 0xfc);

ProjectileWeapon* construct_gun(ProjectileWeapon*, uint32_t figure, uint32_t, uint32_t bone, WeaponSounds*);
ProjectileWeapon* destroy_gun(ProjectileWeapon*, uint32_t free);
void attach_gun(ProjectileWeapon*, AIEntity* owner);
void detach_gun(ProjectileWeapon*);
void show_gun_figure(ProjectileWeapon*, uint32_t on);
void animate_gun(ProjectileWeapon*, uint32_t name, uint32_t, uint32_t, uint32_t, uint32_t);
int shoot_once(ProjectileWeapon*, AIEntity* target);
int shoot_burst(ProjectileWeapon*, AIEntity* target);
void update_gun(ProjectileWeapon*, float dt);
int stop_burst(ProjectileWeapon*);
int reload_gun(ProjectileWeapon*);
void forget_gun(ProjectileWeapon*);
void set_muzzle(ProjectileWeapon*, uint32_t bone);
void collect_gun_body(ProjectileWeapon*, void* array);
void construct_sound(SoundSource*);
void destruct_sound(SoundSource*);
// Starts or ends the sound of a weapon, unless it changed just now.
void switch_sound_at(SoundSource*, addr sound, const Vec* where, uint32_t on);
void switch_sound(SoundSource*, const WeaponSounds*, AIEntity* owner, uint32_t on);
int will_hit(ProjectileWeapon*);
// Where a target that keeps its velocity is met by something thrown now. 0: never.
int meeting_place(Vec* to, const Vec* from, float speed, const Vec* target, const Vec* velocity);
int shoot(ProjectileWeapon*, AIEntity* target);            // 1: it flies, 0: nothing is loaded
} // namespace xmn::world
