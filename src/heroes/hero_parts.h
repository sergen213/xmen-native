#pragma once
// How heroes are made and end, and the sounds that belong to each of them.
#include "heroes/hero_fade.h"
#include "heroes/hero_body.h"
#include "heroes/iceman.h"
#include "heroes/nightcrawler.h"
#include "heroes/wolverine.h"

namespace xmn::heroes {
// A sound that a definition names (see `Voice`). A group has five of them; a set is a group that reads itself from XML.
struct SoundGroup {
    uint32_t table;
    Voice sounds[5];                               // 4
    float longer_2c, unknown_30;                  // only with a longer set
};
struct SoundSet { uint32_t table; SoundGroup group; };
static_assert(offsetof(SoundGroup, longer_2c) == 0x2c);

// A sound that is running.
struct PlayingSlot { uint32_t unknown_00, playing_state; };
struct PlayingGroup {
    PlayingSlot unknown_00[2];
    uint8_t flags, unknown_11[3];
    PlayingSlot loops[3];                          // 14
    uint32_t unknown_2c;                           // only of the longer ones
    uint8_t more_flags, unknown_31[3];
};
static_assert(offsetof(PlayingGroup, loops) == 0x14 && sizeof(PlayingGroup) == 0x34);

SoundSet* make_sound_set(SoundSet*, uint32_t, uint32_t);
void destroy_shadow_sounds(SoundSet*);             // one sound more behind the five

port::addr make_wolverine_sounds(port::addr sounds, uint32_t, uint32_t);
void destroy_wolverine_sounds(port::addr sounds);
bool load_wolverine_sounds(port::addr sounds, uint32_t node, uint32_t reader);
port::addr make_nightcrawler_sounds(port::addr sounds, uint32_t, uint32_t);
void destroy_nightcrawler_sounds(port::addr sounds);
uint32_t load_bamf_sounds(port::addr set, uint32_t node, uint32_t reader);
void destroy_iceman_sounds(port::addr sounds);

port::addr make_wolverine_playing(port::addr), make_nightcrawler_playing(port::addr);
void destroy_wolverine_playing(port::addr), destroy_nightcrawler_playing(port::addr), destroy_iceman_playing(port::addr);
void update_wolverine_sounds(port::addr playing, port::addr sounds, float seconds, const Vector* place, uint32_t velocity);
void update_flight_sound(port::addr playing, port::addr sounds, uint8_t flies, const Vector* place, uint32_t velocity);

uint8_t* load_attack_sounds(Who, uint32_t name);
uint32_t read_character(uint32_t scope, uint32_t node, uint32_t target, uint32_t reader);

// ---- life
Hero* construct(Hero*, Who, Player* player, uint32_t name);
Wolverine* construct_wolverine(Wolverine*, Player* player);
Nightcrawler* construct_nightcrawler(Nightcrawler*, Player* player);
Iceman* construct_iceman(Iceman*, Player* player);
void destroy(Hero*), destroy_wolverine(Wolverine*), destroy_nightcrawler(Nightcrawler*), destroy_iceman(Iceman*);
void create_wolverine(Wolverine*), create_nightcrawler(Nightcrawler*), create_iceman(Iceman*);
void create_dressed(Nightcrawler*);                // in the middle of create_nightcrawler
void end_iceman(Iceman*);
void reset_wolverine(Wolverine*);
void make_wounds(Wolverine*);
void make_hit_spheres(Wolverine*);
void make_layers(Iceman*);
uint32_t index_of_hero(Hero*);

// ---- Nightcrawler's commands
struct GrabTarget;
const Matrix* frame_of_grab(GrabTarget*);
uint32_t lock_button_mask();
uint32_t wanted_direction(Vector* to, Hero*, uint32_t upright);
void look_for_targets(Nightcrawler*, const Vector* direction, uint32_t message, float reach);
void look_for_vault(Nightcrawler*, const Vector* direction);
uint32_t is_landing(const uint8_t* support);
void forget_turn(const Mover&);
uint32_t tell_teleported(Hero*, void* entity);
NearestHit* begin_wall_hit(NearestHit*);
void face_direction(Hero*, const Vector* direction, uint32_t at_once);
void put_at_wall(Hero*, uint32_t at_once), put_along_wall(Hero*, uint32_t at_once), face_wall(Hero*), face_along_wall(Hero*);
uint32_t is_wall_smooth(Hero*);
uint32_t finds_next_wall(Nightcrawler*), finds_next_wall_near(Nightcrawler*), finds_wall(Nightcrawler*);
uint32_t looks_along_next_wall(Hero*);
void put_at_next_wall(Hero*, const uint8_t* wall);
void face_level(Hero*, const Vector* direction, uint32_t at_once);
uint32_t read_teleport_place(const void* target, Vector* to);
const Vector* place_of_wound(Entity*);
void make_ray_phantom(Iceman*);
void forget_pose(Iceman*);
void switch_trail(Iceman*, uint32_t on);
void request_teleport_picture(Nightcrawler*);
port::addr make_caster(port::addr caster, const Vector* low, const Vector* high, uint32_t value_1d0, uint32_t filter);
void make_shape(Hero*, port::addr* phantom, port::addr* shape, Vector* offset, float* radius);
void make_shape_of_nightcrawler(Hero*, port::addr* phantom, port::addr* shape, Vector* offset, float* radius);
void end_wolverine_camera(port::addr behaviour);

// ---- small things of the virtual tables
void meet_ice_wall(uint8_t* phantom, Collidable*);
void add_ray_hit(NearestHit* collector, Collidable*, const RayHit*);
void find_ledge(void*, LedgeQuery*);
uint32_t is_visible(Iceman*, Entity*);
void share_bodies(Hero*, Entity*, uint8_t with);
void let_through(Entity*, Hero*);                  // his capsule does not meet the bodies of the other any more
void release_body_of(Hero*, Entity*);              // and does again
void clear_ignored_bodies(Hero*);
uint32_t aim_throw(const Vector* from, const Vector* way, const Vector* speed, Vector* to);
void update_nightcrawler_look(Nightcrawler*, float seconds);

struct Targetable {                                // part of everything that can be a target
    uint32_t table;
    bool active() { return port::virtual_call<uint32_t>(this, 2) != 0; }
    void read_place(Vector* to) { port::virtual_call<void>(this, 3, to); }
};
struct TargetPictures {                            // of Nightcrawler: where he would go
    uint32_t table;
    Ptr<Nightcrawler> hero;
    Ptr<uint32_t> target;
    Ptr<ScreenPicture> reticule, tired;            // c
    TargetPictures* construct(Nightcrawler*);
    TargetPictures* destroy(uint32_t release);
    void show(uint32_t* at);
};
} // namespace xmn::heroes
