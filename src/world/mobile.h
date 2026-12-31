#pragma once
// What flies by itself (class "xmenMobile"): missiles, seekers, drones, burning things. Files under Assets/Mobiles describe the kinds.
#include "world/anim_object.h"
#include "world/definitions.h"
#include "world/health_pools.h"
#include "world/physics_original.h"

namespace xmn::world {
struct MobileDefinition {
    struct Named { uint32_t key, name; };
    struct Datum { uint32_t name, type, value; };          // value: a number, float or hash
    uint32_t is_loaded;
    char text[0x20];
    uint32_t name;
    Ptr<MobileDefinition> parent;                          // what the file does not say comes from it
    int32_t on_radar, targetable, respawns;
    int32_t freezes;                                       // HealthPools::Kind
    float points;
    Named directors[16];                                   // effects for what happens to it
    int32_t director_count;
    HealthPool pools[8];
    DamageFilter filters[32];
    int32_t filter_count;
    uint32_t behavior;                                     // 7a8
    float radius, mass;
    uint32_t geometry;
    float full_size_distance;                              // farther away from the camera it grows; 0: never
    struct Navigator {                                     // 7bc
        enum Model : uint32_t { Chases = 1, FollowsPath = 2, Drifts = 3 };
        uint32_t model;
        float cruise_speed, chase_speed, charge_speed, acceleration, avoid_yaw, avoid_pitch, look_ahead_time, look_ahead_least, look_ahead_most, most_speed_to_point,
            most_yaw, most_pitch, unknown_34, most_rotation, vision_angle;
    } navigator;
    struct Explosion { uint32_t hurts; int32_t on_collision, on_death; float damage, radius, impulse, least_range, most_range, body_acceleration; int32_t type; } explosion; // 7fc
    struct Proximity { uint32_t hurts; float radius, damage, impulse, acceleration; int32_t type; } proximity; // 824
    struct Cloud { uint32_t unknown_00; float least_spacing, least_range, most_range, followed_time, attack_time; int32_t type; } cloud; // 83c
    addr effects;                                          // 858: the original never fills it in
    uint32_t path_name;                                    // hash of the name again
    addr sounds;                                           // 860: an object; its parts lie behind it
    uint8_t sound_parts[0x914 - 0x864];
    Datum data[16];
    uint32_t datum_count;

    static MobileDefinition* construct(MobileDefinition*);
    static void set_director(MobileDefinition*, uint32_t key, uint32_t name);
    addr sound(uint32_t offset) { return guest::to_guest(this) + offset; }
};
static_assert(sizeof(MobileDefinition) == 0x9d8 && offsetof(MobileDefinition, behavior) == 0x7a8 && offsetof(MobileDefinition, navigator) == 0x7bc);
static_assert(offsetof(MobileDefinition, explosion) == 0x7fc && offsetof(MobileDefinition, cloud) == 0x83c && offsetof(MobileDefinition, datum_count) == 0x9d4);
struct MobileDefinitions { addr map; };                    // text -> MobileDefinition
MobileDefinitions* mobile_definitions();
MobileDefinition* mobile_definition(MobileDefinitions*, const char* name); // reads the file at the first time
MobileDefinition* add_mobile_definition(MobileDefinitions*, const char* name);
void load_mobile_definition(MobileDefinitions*, MobileDefinition*, const char* path);
void forget_mobile_definitions(MobileDefinitions*);
void delete_mobile_definitions();
int enter_mobile_section(void* unused, zge::XmlDocument*, const char* root, const char* section);

struct MobileOrder {                                       // what a spawner wants
    Ptr<const char> definition;
    uint32_t for_behavior, unknown_08, layer, group;
    Ptr<const Vec> place, rotation, velocity;
    uint32_t model, path;
};
struct MobileSource { uint32_t scene_object[5]; Ptr<const MobileOrder> order; };
struct Mobile : AnimObject {
    enum Slot : uint32_t {
        SetPlace = 2, SetTurn = 4, Properties = 12, Place = 13, GetAxes = 14, Definition = 22, Update, ExchangeFaced = 25, SetBehavior = 27, MoveTo = 30, PlaceOf = 31,
        SetAxes = 32, Rotate = 33, SetSize = 34, CreateBody = 35, RemoveBody = 36, SetDestination = 39, Distance = 41, VelocityOf = 43, VelocityOfBody = 89, SetVelocity = 44, Enable = 56,
        SetFilter = 57, FindDirector = 59, PlayDirector = 61, StartDeath = 65, DeathIsOver = 66, DirectorsAreOver = 67, DeleteDirectors = 68, Unknown69 = 69, StepOutside = 70,
        Explode = 71, Move = 72, Drag = 79, Fall = 80, FlyByDefault = 81, Chase = 82, FollowPath = 83, Drift = 84, Steer = 76, Avoid = 77, Lean = 78, Unknown86 = 86, PlaceOfBody = 87, SetPlaceOfBody = 88, SetVelocityOfBody = 90
    };
    addr damage_interface, watcher, contact_listener, task, radar_mark; // objects inside it
    uint8_t is_marked, unknown_085[0x90 - 0x85];
    uint8_t flying_sound[0x80];
    SoundSlot engine_sound[2];
    uint32_t engine_flags;
    HealthPools pools;                                     // 124
    Ptr<MobileDefinition> definition;                      // 524
    uint32_t is_enabled;
    addr behavior;                                         // decides what it does
    addr phantom, proxy;
    float age;
    uint32_t faced;                                        // whom it turns to while it hovers
    addr directors[16];                                    // 540: effects
    addr death_director;
    addr death_effect, effect;                             // 584
    uint32_t cleared_58c;
    original::PhysicsArray parts;                            // 590
    uint32_t cleared_59c[2], targetable, cleared_5a8[2];
    Vec first_place, first_velocity;                       // 5b0
    uint32_t unknown_5d0[4];
    Matrix first_axes;                                     // 5e0
    Vec velocity, destination;                             // 620
    uint32_t moves;                                        // Navigator::Model
    float cruise_speed, acceleration;
    uint32_t falls;
    float drag, speed, distance;                           // drag: 0 to 1
    uint32_t knows_distance, stays_level, unknown_664[23];
    float roll, pitch;                                     // 6c0: how it leans, -1 to 1 of a quarter turn
    uint32_t always_moves, avoids;                         // the second one: it looks out for walls
    float sight_cosine, turn_speed;                        // 6d0; degrees a second
    uint32_t path_name;
    addr path;
    uint32_t on_path;
    float path_part;                                       // 0 to 1
    uint32_t path_segment, unknown_6ec;
    Vec path_last_place;
    uint32_t path_is_over, unknown_704[3];
    Vec place;                                             // 710
    Matrix axes;
    Vec push;                                              // 760: adds to the velocity in this step
    uint32_t unknown_770[4];

    static Mobile* construct(Mobile*, const char* name, const MobileSource*);
    static Mobile* create(const char* name, const MobileSource*);
    static void destruct(Mobile*);
    static Mobile* destroy(Mobile*, uint32_t with_memory);
    static void stop_sounds(Mobile*);
    // virtual
    static int message(Mobile*, uint32_t name, void* data);
    static int axes_of(Mobile*, Matrix* to);
    static int turn_of(Mobile*, Vec* to);
    static void init(Mobile*, const MobileOrder*);
    static MobileDefinition* get_definition(Mobile*);
    static void update(Mobile*, float dt);
    static uint32_t exchange_faced(Mobile*, uint32_t);     // what it was
    static void delete_behavior(Mobile*);
    static Vec* destination_of(Mobile*, Vec* to);
    static void set_turn_speed(Mobile*, float degrees);    // from 0 to 360
    static void set_vision_angle(Mobile*, float degrees);
    static void set_directors_model(Mobile*, uint32_t model);
    static int answers_to(Mobile*, uint32_t what);
    static x87 speed_to_stop_in(Mobile*, float distance);
    static x87 wall_ahead(Mobile*, const Vec* way);       // how far along `way`; -1: none
    static int place_of_body(Mobile*, Vec* to);
    static int velocity_of_body(Mobile*, Vec* to);
    static void revive(Mobile*);
    static void fly(Mobile*, float dt);
    static void steer(Mobile*, float dt, Vec* acceleration);
    static void avoid(Mobile*, float dt, Vec* acceleration);
    static void lean(Mobile*, const Vec* way, float dt);
    static int place_of_watched(addr watcher, Vec* to);
    static void set_behavior(Mobile*, addr);
    static void move_to(Mobile*, const Vec*);
    static int place_of(Mobile*, Vec* to);
    static void set_axes(Mobile*, const Matrix*);
    static void rotate(Mobile*, const Vec* rotation);
    static void set_size(Mobile*, float);
    static void create_body(Mobile*);
    static void remove_body(Mobile*);
    static void set_destination(Mobile*, const Vec*);
    static x87 distance_left(Mobile*);
    static void set_moves(Mobile*, uint32_t);
    static int velocity_of(Mobile*, Vec* to);
    static int set_velocity(Mobile*, const Vec*);
    static void set_cruise_speed(Mobile*, float);
    static void set_acceleration(Mobile*, float);
    static void set_drag(Mobile*, float);
    static uint32_t set_falls(Mobile*, uint32_t);
    static uint32_t set_stays_level(Mobile*, uint32_t);
    static void enable(Mobile*, uint32_t on);
    static void set_filter(Mobile*, uint32_t layer, uint32_t group);
    static addr find_director(Mobile*, uint32_t key, int32_t* index);
    static void play_director(Mobile*, uint32_t key, uint32_t);
    static void start_death(Mobile*);
    static int death_is_over(Mobile*);
    static void delete_directors(Mobile*);
    static void step_outside(Mobile*, float dt);
    static void explode(Mobile*, float dt);
    static void move(Mobile*, float dt);
    static x87 apply_drag(Mobile*, float dt);              // how much slower it gets
    static void fall(Mobile*, float dt);
    static void chase(Mobile*, float dt);
    static void go_along_path(Mobile*, float dt);
    static void drift(Mobile*, float dt);
    static int set_place_of_body(Mobile*, const Vec*);
    static int set_velocity_of_body(Mobile*, const Vec*);
    // of the objects inside it; they get their own address
    static int hurt(addr damage_interface, Damage*, HealthPools::Result* to);
    static uint32_t directors_are_over(Mobile*);
    static uint32_t can_be_targeted(addr watcher);         // while it lives, if the order made it a target
    static x87 points_now(addr damage_interface, uint32_t pool);
    static x87 most_points(addr damage_interface, uint32_t pool);
    static uint32_t is_dead(addr damage_interface);
    static void touches(addr contact_listener, void* news);
    static void leaves(addr contact_listener, void* news);
    static int step_task(addr task, float dt);
    static int is_on_radar(addr radar_mark);
    static int radar_angle(addr radar_mark);

    bool is_beaten() const { return pools.pools[0].flags & HealthPools::Pool::Empty; }
};
static_assert(sizeof(Mobile) == 0x780 && offsetof(Mobile, pools) == 0x124 && offsetof(Mobile, definition) == 0x524 && offsetof(Mobile, first_axes) == 0x5e0);
static_assert(offsetof(Mobile, moves) == 0x640 && offsetof(Mobile, sight_cosine) == 0x6d0 && offsetof(Mobile, axes) == 0x720 && offsetof(Mobile, parts) == 0x590);
// Behaviours of mobiles are the original's still: what they are asked, and how they go on.
struct MobileBehavior {
    enum State : int32_t { Dies = 4, Vanishes = 5, Unknown6 = 6, Over = 7 };
    enum Part : uint32_t { OfState, OfStep };
    addr table;
    uint32_t unknown_04;
    int32_t state, step;
    uint32_t unknown_10[4];
    float time;                                            // in this state
    void change(uint32_t part, int32_t to) { port::virtual_call<void>(this, 6, part, to, 0, 0, 0, 0, 0); }
    static void next(MobileBehavior*, uint32_t part);
};
static_assert(offsetof(MobileBehavior, time) == 0x20);
} // namespace xmn::world
