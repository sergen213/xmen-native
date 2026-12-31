#pragma once
// Weapons that hit by touch: a capsule that moves with a weapon in a hand (xmenMeleeWeaponAIComponent) or with a bare bone
// (xmenPhantomMeleeWeaponAIComponent). While an attack is on, the way of every step is walked in small parts, so that nothing slips through.
#include "world/definitions.h"
#include "world/entity.h"
#include "world/geometry.h"
#include "world/weapons.h"

namespace xmn::world {
struct Transform { Matrix matrix; };                       // hkTransform
struct TouchListener { addr table; };                      // hkPhantomOverlapListener, inside the weapon
struct TouchEvent { uint32_t unknown_0; addr body; uint32_t refused; };
enum StrikeMark : uint32_t { Begins = 1, Ends = 2 };       // what happened since the last update

struct MeleeWeapon {
    addr table;
    uint32_t touches_all, shown, marks;
    Ptr<AIEntity> owner;
    float begin_time, end_time;                            // on the clock of the owner's animation
    TouchListener listener;
    addr figure;
    uint32_t figure_name, second_name, bone_name;
    addr instance;
    uint8_t on, unknown_35[3];
    addr phantom, world;
    float radius, height;
    uint32_t unknown_48[6];
    Matrix offset;
    uint32_t in_world;
    addr last_hit;
    SoundSource sound;
    Ptr<WeaponSounds> sounds;
};
struct PhantomMeleeWeapon {
    addr table;
    uint32_t touches_all, shown, marks;
    Ptr<AIEntity> owner;
    float begin_time, end_time;
    TouchListener listener;
    uint32_t bone_name;
    uint8_t on, unknown_25[3];
    addr skeleton, bone, phantom, world;
    float radius, height;
    Matrix offset;
    uint32_t attached, in_world;
    uint32_t looks_from;                                   // bone from which the capsule points away; 0: turns with its own
    addr last_hit;
    Ptr<WeaponSounds> sounds;
    SoundSource sound;
};
static_assert(offsetof(MeleeWeapon, offset) == 0x60 && offsetof(MeleeWeapon, sound) == 0xa8 && offsetof(MeleeWeapon, sounds) == 0xc4);
static_assert(offsetof(PhantomMeleeWeapon, offset) == 0x40 && offsetof(PhantomMeleeWeapon, sounds) == 0x90 && offsetof(PhantomMeleeWeapon, sound) == 0x94);

MeleeWeapon* construct_melee(MeleeWeapon*, uint32_t figure, uint32_t, uint32_t bone, WeaponSounds*);
PhantomMeleeWeapon* construct_phantom_melee(PhantomMeleeWeapon*, uint32_t bone, WeaponSounds*);
void attach_melee(MeleeWeapon*, AIEntity* owner);
void attach_phantom_melee(PhantomMeleeWeapon*, AIEntity* owner);
void detach_melee(MeleeWeapon*);
void detach_phantom_melee(PhantomMeleeWeapon*);
void leave_world(MeleeWeapon*);
void leave_world(PhantomMeleeWeapon*);
void set_touches_all(MeleeWeapon*, uint32_t);              // of all components
void animate_melee(MeleeWeapon*, uint32_t name, uint32_t, uint32_t, uint32_t, uint32_t);
void show_melee_figure(MeleeWeapon*, uint32_t on);
void enter_world(MeleeWeapon*);                            // its capsule, once
void enter_world(PhantomMeleeWeapon*);                     // also begins its sound again
void set_shown(MeleeWeapon*, uint32_t on);
void strike(MeleeWeapon*, uint32_t on, float time);
void strike(PhantomMeleeWeapon*, uint32_t on, float time);
void update_melee(MeleeWeapon*, float dt);
void update_phantom_melee(PhantomMeleeWeapon*, float dt);
void collect_melee_bodies(MeleeWeapon*, Array<addr>*);
void collect_phantom_melee_body(PhantomMeleeWeapon*, Array<addr>*);
void refuse_touch(TouchListener*, TouchEvent*);            // of one that is no character
void refuse_phantom_touch(TouchListener*, TouchEvent*);
MeleeWeapon* destroy_melee(MeleeWeapon*, uint32_t free);
MeleeWeapon* destroy_melee_listener(TouchListener*, uint32_t free);
PhantomMeleeWeapon* destroy_phantom_melee(PhantomMeleeWeapon*, uint32_t free);
PhantomMeleeWeapon* destroy_phantom_melee_listener(TouchListener*, uint32_t free);
uint32_t parts_of_way(addr shape, const Vec* from, const Vec* to, const Vec* turn, const Vec* turn_to);
} // namespace xmn::world
