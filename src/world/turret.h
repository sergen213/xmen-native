#pragma once
// Turrets (xmenTurret): a foot, a part that turns to the side, one that turns up and down, and a muzzle.
#include "world/destructible.h"
#include "world/sound_play.h"
#include "zge/physics_memory.h"

namespace xmn::world {
struct Turret;
struct TurretAttack {
    enum Slot : uint32_t { Begin, End, Update };
    addr table;
    Ptr<Turret> owner;
    float time;
    uint32_t runs;                                         // only the laser sets it: its beam is on
    struct Voice {
        SoundSlot first, second;
        uint8_t flags, unknown_11[3];
        float since;                                       // its last change; -1: none yet
        uint8_t plays, unknown_19[3];
    } voice;

    static void begin(TurretAttack*);                      // both only make noise
    static void end(TurretAttack*);
    static void update(TurretAttack*, float dt);           // the noise stays at the turret
};
static_assert(sizeof(TurretAttack) == 0x2c);
struct ProjectileTurretAttack : TurretAttack {
    uint32_t projectile;                                   // its kind

    static ProjectileTurretAttack* construct(ProjectileTurretAttack*, Turret*);
    static void shoot(ProjectileTurretAttack*);            // in the place of begin()
    static void update_shooting(ProjectileTurretAttack*, float dt);
};
static_assert(sizeof(ProjectileTurretAttack) == 0x30);
// A beam from the muzzle to the first wall. It burns every character and moving thing that it touches, and not again for a while.
struct LaserTurretAttack : TurretAttack {
    struct Burnt { addr who; float since; };
    addr beam, target;                                     // effects, "LazerBeam" and "LazerTarget"; 0: none
    uint32_t unknown_34[3];
    PassingPlayer sound;                                   // 40
    zge::PhysicsArray<Burnt> burnt;                        // c0
    uint32_t unknown_cc;

    static LaserTurretAttack* construct(LaserTurretAttack*, Turret*);
    static void destruct(LaserTurretAttack*);
    static LaserTurretAttack* destroy(LaserTurretAttack*, uint32_t with_memory);
    static void begin(LaserTurretAttack*);
    static void end(LaserTurretAttack*);
    static void update(LaserTurretAttack*, float dt);
    static void measure(LaserTurretAttack*, float* distance); // to the first wall in the muzzle's direction, at most the range
};
static_assert(sizeof(LaserTurretAttack) == 0xd0 && offsetof(LaserTurretAttack, sound) == 0x40 && offsetof(LaserTurretAttack, burnt) == 0xc0);
// What one step of a beam looks for. There is one, in the original's memory; its visitor gets it.
struct BeamSweep {
    uint32_t of_class;                                     // that is being visited
    float length, nearest, radius;                         // nearest: distance to what is hit, at first the length
    addr hit;
    Ptr<const Vec> from, to;
};
static_assert(sizeof(BeamSweep) == 0x1c);
int burn_in_beam(void* entity, BeamSweep*);                // visitor; takes what the beam touches if it is nearer. Always 1
struct Turret : TargetableDestructible {
    enum class Aims : uint32_t { AtHero, AtPoints, Right, Left }; // Right, Left: to and fro between its limits
    enum : uint8_t { Laser = 2, UnknownKind = 3 };
    enum State : uint32_t { Waits, Rests, Shoots };
    addr sounds;                                           // 7c: it turns, 34: shortest time between two changes, 38: of the projectile
    Aims aims;
    TurretAttack::Voice unused_voice;
    struct { SoundSlot first, second; uint8_t flags, unknown_11[3]; } turn_voice;
    Ptr<zge::GraphicObject> foot, head, muzzle;
    float yaw, pitch, time;
    uint32_t unknown_590;
    float range;
    uint32_t unknown_598[2];
    Vec right_end, left_end;                               // where it looks at its limits
    uint32_t unknown_5c0[4];
    uint32_t point_name;                                   // the points of its model are numbered
    addr point;
    uint32_t uses_tuning;                                  // the numbers of the file that tunes the game, not those of the level
    uint32_t forward;
    uint32_t enabled, state;
    uint8_t attack_kind, unknown_5e9[3];
    Ptr<float> distances;                                  // of the walls around it, for a laser; columns by yaw, rows by pitch
    uint32_t unknown_5f0[4];
    Matrix first_matrix;                                   // of the head
    Ptr<TurretAttack> attack;
    uint32_t columns, rows;                                // of distances
    uint32_t unknown_64c[5];

    static Turret* construct(Turret*, const char* name, const void* source);
    static Turret* create(const char* name, const void* source);
    static void destruct(Turret*);
    static Turret* destroy(Turret*, uint32_t with_memory);
    static uint32_t type(Turret*);
    static void step(Turret*, float dt);
    static int message(Turret*, uint32_t name, void* data);
    static uint32_t kind(Turret*);
    static void prepare(Turret*);
    static void next_point(Turret*);
    static void enable(Turret*, uint32_t on);
    static x87 rate(const Turret*, addr properties);       // shots a second
    static x87 shooting_time(const Turret*, addr properties);
    static x87 resting_time(const Turret*, addr properties); // 0: it never rests
    static x87 waiting_time(const Turret*, addr properties); // before the first shot
    static void aim_point(Turret*, Vec* to);
    static x87 beam_radius(const Turret*);
    // The cell of `distances` at these angles. With `part`: the cell below them, in `next` the one above them in both directions, and how
    // far the angles are from the first towards the second. Without: the nearest cell, `next` and `part` are not used.
    static uint32_t distance_cell(Turret*, float yaw, float pitch, uint32_t* next, float* part);
    static x87 wall_distance(Turret*);                     // where it looks now; 0 without distances
};
static_assert(sizeof(Turret) == 0x660 && offsetof(Turret, foot) == 0x578 && offsetof(Turret, right_end) == 0x5a0 && offsetof(Turret, first_matrix) == 0x600);
static_assert(offsetof(Turret, turn_voice) == 0x564 && offsetof(Turret, point_name) == 0x5d0 && offsetof(Turret, attack) == 0x640 && offsetof(Turret, attack_kind) == 0x5e8);
int is_turret_part(zge::GraphicObject*, struct PartSearch*); // visitor; 0: found
struct PartSearch { addr found; uint32_t name; };

struct TurnOrder {
    float dt;
    Ptr<zge::GraphicObject> object;
    uint32_t unknown_08[2];
    Vec from, to;
    float angle, most, least, tolerance, speed;            // degrees; `angle` is changed
    Ptr<Turret> turret;
};
static_assert(offsetof(TurnOrder, angle) == 0x30 && offsetof(TurnOrder, turret) == 0x44);
struct RotationMotionHandler {                             // turns a part around one axis
    enum Slot : uint32_t { Turn, AngleTo, TurnBy };
    addr table;
    static int turn(RotationMotionHandler*, TurnOrder*);   // 1: it arrived
    static x87 yaw_to(RotationMotionHandler*, const Vec* place);
    static x87 pitch_to(RotationMotionHandler*, const Vec* place);
    static void yaw_by(RotationMotionHandler*, void* object, float degrees);
    static void pitch_by(RotationMotionHandler*, void* object, float degrees);
};
} // namespace xmn::world
