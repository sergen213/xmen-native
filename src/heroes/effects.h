#pragma once
// Pictures that attacks leave: particles, holes and scratches in walls, and the boulders of ice behind Iceman in the chases.
#include "heroes/physics_original.h"

namespace xmn::world {
struct Damage;
}
namespace xmn::heroes {
struct ParticleEffect {
    uint32_t table;
    uint32_t count;                                // 04: as it was told to the engine
    uint32_t body, definition;                     // 08
    ParticleEffect* create();
    void destroy();
    uint32_t set_count(uint32_t);                  // these return 0 when there is no body
    uint32_t show(uint32_t on);
    uint32_t load_definition(uint32_t name, const char*, uint32_t copies);
    uint32_t load(uint32_t name, const char*);
    void move(const Matrix*);
    uint32_t start_again(uint32_t restart);         // one particle more; restart: its kind's time runs anew
    uint32_t start_at(const Matrix*, uint32_t restart);
    void* release_particles_of(uint8_t how);       // 1: frees, 2: an array
};
static_assert(sizeof(ParticleEffect) == 0x10);

struct WallPicture {                               // a flat picture on a wall
    uint8_t turned, unknown_01[3];                 // at random
    float seconds, fades_in, fades_out, size, scatter; // seconds: 0 is for ever; scatter: 0 to 1
    uint32_t material, taken_over;
    Vector place, direction;                       // 20
    uint8_t color[4], unknown_44[0xc];             // 40
};
static_assert(offsetof(WallPicture, place) == 0x20 && offsetof(WallPicture, color) == 0x40);

struct BulletMark {                                // for one material
    uint32_t material, pictures[3], scene;         // names
    port::addr definition;                          // of the scene
};
struct Scratch {
    uint32_t material, scene;
    port::addr definition;      
};
static_assert(sizeof(BulletMark) == 0x18 && sizeof(Scratch) == 0xc);
uint32_t make_hit_marks(), destroy_hit_marks();
// Axes whose second one is `direction`, which is made one long; the other two are across it.
void matrix_away(Matrix* to, Vector* direction);
void make_one_long(Vector*); // one long, where it stands; a direction of no length becomes (1, 1, 1) first
// kind 0: a bullet, 1: claws. Without a body it can only be a living victim. `normal` is turned around for claws.
uint32_t show_hit_mark(uint32_t kind, const uint8_t* body, Entity* victim, uint32_t part, const Vector* place, Vector* normal, const Vector* direction);

struct IceBoulder : Destructible {                 // xmenDestructible... of the chases: Iceman's trail becomes one
    uint8_t unknown_4c0[0x524 - 0x4c0];
    uint32_t listener_argument;                    // 524
    uint32_t state;                                // low bits: Fixed, Appears, Arms; above them what it shall become
    uint32_t set_only_52c;
    Vector scale;                                  // 530
    enum State : uint32_t { Still = 3, Appears = 4, Arms = 8, Request = 0x10 };
    IceBoulder* construct_boulder(uint32_t name, uint32_t);
    void destroy_boulder();
    IceBoulder* release_boulder(uint8_t frees);
    uint32_t receive_message(uint32_t message, uint32_t argument);
    void hide();
    void set_listener(uint32_t function, uint32_t argument);
    void place_at(Matrix* at, const Vector* scale_);
    uint32_t take_hit(const xmn::world::Damage*);  // whether that was the end of it
    void arm();                                    // from now on Iceman does not hit it
    void update(float seconds);
};
static_assert(offsetof(IceBoulder, state) == 0x528 && offsetof(IceBoulder, scale) == 0x530 && sizeof(IceBoulder) == 0x540);
void forget_ice_boulders();
void disarm_ice_boulders();
IceBoulder* new_ice_boulder(uint32_t name, uint32_t);
} // namespace xmn::heroes
