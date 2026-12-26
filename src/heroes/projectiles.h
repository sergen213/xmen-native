#pragma once
// What is thrown and shot: bullets, rockets and Iceman's hail. Each kind has values from the tuning file, a way of flying and an effect with
// three scenes: at the muzzle, on the way and where it hits.
#include "heroes/physics_original.h"
#include "heroes/scenes.h"
#include "zge/containers.h"

namespace xmn::heroes {
struct Projectile;
struct ProjectileKind {                            // its values are virtual functions
    uint32_t table;
    x87 range() { return port::virtual_call<x87>(this, 0); }
    x87 speed() { return port::virtual_call<x87>(this, 1); }
    x87 damage() { return port::virtual_call<x87>(this, 2); }
    x87 push() { return port::virtual_call<x87>(this, 3); }
    x87 blast_radius() { return port::virtual_call<x87>(this, 4); }
    x87 blast_impulse() { return port::virtual_call<x87>(this, 5); }
    x87 blast_damage() { return port::virtual_call<x87>(this, 6); }
    x87 proximity() { return port::virtual_call<x87>(this, 7); } // radius of what it hits; 0: a ray
    x87 turn_rate() { return port::virtual_call<x87>(this, 8); } // degrees in a second
    x87 sight() { return port::virtual_call<x87>(this, 9); }     // degrees
    x87 gravity() { return port::virtual_call<x87>(this, 10); }
};
struct ProjectileEffect {                          // a part of the definition of the same name
    uint8_t unknown_00[0x50];
    uint32_t index;                                // 50: of its pool
    uint8_t unknown_54[0x10];
    uint32_t most;                                 // 64: at the same time
    uint8_t unknown_68[0xc];
    uint32_t muzzle;                               // 74: names of scenes
    uint32_t trail;                                // 78: of a picture
    uint32_t flight;                               // 7c
    uint8_t unknown_80[4];
    uint32_t impact;                               // 84
    uint8_t unknown_88[8];
    Ptr<uint8_t> sounds;                           // 90
};
static_assert(offsetof(ProjectileEffect, sounds) == 0x90);

// The scenes of the projectiles of one effect are made once and used again in turn.
struct ProjectileScenes {
    enum Which : uint32_t { Muzzle, Flight, Impact, kCount };
    static constexpr uint32_t kUsed = 0x80000000;
    uint32_t state;                                // a bit for each scene that has been started before
    uint32_t figure;                               // the first moved object of the first scene
    Ptr<SceneInstance> scenes[kCount];             // 08
};
struct ProjectilePool {
    uint8_t ready, unknown_01[3];
    uint32_t count, next;
    port::addr definitions[ProjectileScenes::kCount];
    Ptr<ProjectileScenes> all;                     // 18
    static constexpr uint32_t kCount = 14;
};
static_assert(sizeof(ProjectileScenes) == 0x14 && sizeof(ProjectilePool) == 0x1c);

struct ProjectileFlight {                          // how it flies: straight on, or behind a target
    uint32_t table;
    uint32_t launch(Projectile*, const Vector* from, const Quaternion* turn, const Vector* velocity); // the last one: of who throws it; may be missing
    uint32_t fly(Projectile*, float seconds);      // 0: it has come to its end
    uint32_t hit(Projectile*, uint32_t figure, const Vector* place, uint32_t material);
    void steer(Projectile*, float seconds), steer_to_target(Projectile*, float seconds);
    void fall(Projectile*, float seconds);
    void point_ahead(Projectile*);
};
struct Projectile {
    enum Flag : uint32_t { Falls = 1, Turns = 2, IsWide = 4, Explodes = 8, OnlyTarget = 0x10, OtherLayer = 0x20, Orphan = 0x40, Done = 0x80000000 };
    Ptr<ProjectileEffect> effect;
    Ptr<ProjectileKind> kind;
    uint32_t flags, damage_kind, number;
    Ptr<ProjectileFlight> flight;                  // 14
    Ptr<PhysicsObject> phantom;                    // the sphere of a wide one
    Ptr<ProjectileScenes> scenes;
    Ptr<Entity> owner, target;                     // 20
    uint32_t figure;                               // model
    float spin;                                    // 2c: turns in a second
    float least_cosine;                            // of the angle at which it still sees the target
    float factor;                                  // 34: of its damage
    uint32_t reaction;                             // of the victim: depends on who shoots
    uint8_t unknown_3c[4];
    Vector place, direction;                       // 40
    float speed;                                   // 60
    Quaternion turn;                               // 64
    float left, whole;                             // 74: seconds
    Ptr<uint8_t> sounds;                           // 7c
    uint8_t playing[0x80];
    Ptr<uint8_t> trail;                            // 100: a picture
    uint8_t unknown_104[0xc];

    void take_scenes();
    void give_back_scenes();
    SceneInstance* start_scene(uint32_t which);
    void hide_scene(uint32_t which);
    void make_phantom();
};
struct FlyingProjectile : zge::Link {              // element of two lists: those that fly, and those that are free
    uint8_t unknown_08[8];
    Projectile projectile;
};
static_assert(offsetof(Projectile, direction) == 0x50 && offsetof(Projectile, turn) == 0x64 && offsetof(Projectile, playing) == 0x80 && offsetof(Projectile, trail) == 0x100);
static_assert(sizeof(FlyingProjectile) == 0x120 && offsetof(FlyingProjectile, projectile) == 0x10);

struct ProjectileDefinition {                      // fifteen in the program
    static constexpr uint32_t kWanted = 0x80000000;
    uint32_t number, flags, damage_kind;
    float spin;
    uint32_t name;                                 // address of a text: of the effect
    Ptr<ProjectileEffect> effect;                  // the rest is made when a level begins
    Ptr<ProjectileFlight> flight;
    Ptr<ProjectileKind> kind;
};
static_assert(sizeof(ProjectileDefinition) == 0x20);
struct ProjectileHit {                             // for objects that decide for themselves whether it hits them
    Ptr<Projectile> projectile;
    Ptr<Collidable> what;
    uint8_t unknown_08[8];
    Vector place, normal;                          // 10
    uint32_t material;                             // 30
    uint8_t unknown_34[0xc];
    ProjectileHit* begin();
    void read_ray(const Ray*, const RayHits::Hit*);
    void read_contact(const ContactPoint*);
};
static_assert(sizeof(ProjectileHit) == 0x40);
void read_ray_hit(HitPlace*, const Ray*, const RayHits::Hit*);
void read_contact_hit(HitPlace*, const ContactPoint*);

// ---- definitions
ProjectileDefinition* find_projectile(uint32_t number); // before a level begins it also says that the level needs it
ProjectileKind* projectile_kind(uint32_t number);
void prepare_projectile_of(const uint8_t* weapon);
uint32_t load_projectiles();                       // returns the largest number of the same effect at the same time
void unload_projectiles();
// ---- scenes
void make_projectile_pools(), destroy_projectile_pools();
void fill_projectile_pool(Projectile*);
void make_projectile_scenes(ProjectilePool*, uint32_t which, uint32_t name);
void hide_projectile_scene(SceneInstance*);
// ---- those that fly
void create_projectiles(), destroy_projectiles();
FlyingProjectile* new_projectile(uint32_t number, port::addr sounds); // when there is no free one, the oldest one ends
void end_projectile(FlyingProjectile*);
void end_all_projectiles();                        // while they move: afterwards
void move_projectiles(float seconds);
void forget_owner_of_projectiles(Entity*);         // they end in their next step
void throw_projectile(uint32_t number, const Vector* from, const Quaternion* turn, const Vector* velocity, Entity* owner, Entity* target, float factor, port::addr sounds);
} // namespace xmn::heroes
