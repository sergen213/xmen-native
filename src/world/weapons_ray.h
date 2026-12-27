#pragma once
// Weapons that burn along a beam (xmenRaycastMeleeWeaponAIComponent). The beam sweeps through a cone, or grows towards its goal.
#include "world/definitions.h"
#include "world/entity.h"
#include "world/anim_object.h"
#include "world/weapons.h"

namespace xmn::world {
struct FlyingSound {                                       // Sound::Source with a place
    SoundSlot slots[2];
    uint8_t slot_flags, unknown_11[3];
    SoundSlot more[3];
    uint32_t unknown_2c;
    uint8_t unknown_30, unknown_31[3];
    uint32_t unknown_34, unknown_38[6];
    float unknown_50;
    uint32_t unknown_54[7];
    zge::Link link;                                        // a ring
    uint32_t unknown_78;
    uint8_t flags, unknown_7d[3];                          // flags 2: plays

    static FlyingSound* construct(FlyingSound*);
    static void destruct(FlyingSound*);
};
static_assert(offsetof(FlyingSound, unknown_50) == 0x50 && offsetof(FlyingSound, link) == 0x70 && offsetof(FlyingSound, flags) == 0x7c);
struct RayWeapon {
    addr table;
    uint32_t touches_all, shown, marks;
    Ptr<AIEntity> owner;
    float begin_time, end_time;
    uint32_t unknown_1c, bone_name;
    uint8_t on, unknown_25[3];
    addr figure, bone;                                     // where it begins: one of them, or half a metre below the owner's place
    Ptr<AIEntity> entity;                                  // the owner, too
    addr world;
    float time, duration, length, error, spread, delay, acceleration, first_speed, last_factor, growth;
    uint32_t fires_outside_cone, tracks, to_the_left;
    float tilt;                                            // of the sweep, in degrees
    uint32_t unknown_70[4];
    Vec from;
    uint32_t unknown_90[4];
    Matrix frame;                                          // it aims along its third row
    Vec first_way, axis;                                   // at the start of the sweep; what it turns about
    addr beam, end, aim_beam, aim_end, warning, scorch;    // effects
    uint32_t warning_name;
    char beam_name[0x20], aim_name[0x20], end_name[0x20], scorch_name[0x20];
    uint32_t unknown_19c;
    Vec goal;
    uint32_t sweeps;
    Ptr<RayProperties> properties;
    SoundSource sound;
    uint32_t unknown_1d4[3];
    FlyingSound beam_sound, aim_sound;

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    void find_start() { call<void>(12); }
    void find_frame() { call<void>(13); }
    void find_goal(Vec* to) { call<void>(14, to); }
    void run(int on_or_off) { call<void>(15, on_or_off); }
};
static_assert(sizeof(FlyingSound) == 0x80 && offsetof(RayWeapon, from) == 0x80 && offsetof(RayWeapon, first_way) == 0xe0 && offsetof(RayWeapon, beam) == 0x100);
static_assert(offsetof(RayWeapon, goal) == 0x1a0 && offsetof(RayWeapon, sound) == 0x1b8 && offsetof(RayWeapon, beam_sound) == 0x1e0 && sizeof(RayWeapon) == 0x2e0);

RayWeapon* construct_ray_weapon(RayWeapon*, uint32_t unknown_1c, uint32_t bone, RayProperties*);
void destruct_ray_weapon(RayWeapon*);
RayWeapon* destroy_ray_weapon(RayWeapon*, uint32_t free);
void attach_ray_weapon(RayWeapon*, AIEntity* owner);
void detach_ray_weapon(RayWeapon*);
void find_ray_start(RayWeapon*);
void find_ray_frame(RayWeapon*);
void find_ray_goal(RayWeapon*, Vec* to);
void switch_ray_sounds(RayWeapon*, uint8_t on);
void run_ray_weapon(RayWeapon*, int on);
void burn(RayWeapon*, uint8_t on, float time);
void update_ray_weapon(RayWeapon*, float dt);
void set_effect_place(addr effect, const Vec*);
int effect_runs(addr effect);
addr effect_named(const char*);
addr effect_without_place(uint32_t name, addr owner);
addr effect_at(uint32_t name, addr model);                 // goes with the figure
EffectOrder* construct_named_effect_order(EffectOrder*, const char* name, addr owner);
void set_sound_strength(FlyingSound*, addr sound, float part);
} // namespace xmn::world
