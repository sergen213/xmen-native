#pragma once
// Nightcrawler: teleporting, hiding in shadows, and his series of blows.
#include "heroes/hero.h"

namespace xmn::heroes {
struct Nightcrawler;
struct ContactPoint;
struct TargetChoice;
struct TargetPictures;
struct AttackList;
struct NightcrawlerCommands : Commands {
    uint8_t unknown_748[4];
    Ptr<Nightcrawler> hero;                        // 74c
    uint8_t unknown_750[0x20];
    Vector climbing;                               // 770: his speed on a wall; x also keeps the speed of time while he teleports
    uint8_t unknown_780[0x20];
    Ptr<uint8_t> teleport_camera;                  // 7a0
    float since_attacked, unknown_7a8, since_teleport, since_relocation; // 7a4: seconds
    float relocations;                             // 7b4: one after the other; from a table of levels, thus a float
    uint32_t near_target;                          // 7b8: as an object of the first unknown type
    uint32_t climbing_flags;                       // 7bc
    enum Group : uint8_t { Moving = 0, Climbing = 1, Teleporting = 5, Attacking = 7 };
    enum MovingAction : uint8_t { Vaults = 0xc, IsHit = 0xe, Unknown12 = 0x12 };
    enum AttackingAction : uint8_t { Unknown8 = 8, Unknown0b = 0xb, IsHitInFight = 0xc, IsKnockedDown = 0xd };
    enum TeleportKind : uint32_t { ToEdge = 0, ToEdgeBehind = 1, Shoulder = 2, Middle = 3, Above = 4, FarAbove = 5, Unknown6 = 6, Behind = 7, Beside = 8 };
    enum Buttons : uint32_t { Vault = 1, UsesTarget = 3, Unknown7 = 7, Unknown0f = 0xf, Punch = 0x12, Kick = 0x13, Relocate = 0x15 };

    NightcrawlerCommands* construct_for(Nightcrawler*);
    void reset_times();
    void each_step_of(float seconds);
    uint32_t search_targets(float);
    uint32_t reset_view();
    void leave_attack(uint32_t level, const Doing* next), leave_climbing(uint32_t level, const Doing* next), leave_moving(uint32_t level, const Doing* next), leave_teleport(uint32_t level, const Doing* next);

    // ---- what the player wants
    uint32_t is_just_pressed(uint32_t button);
    uint32_t was_pressed(uint32_t button, float* before, float* since, uint32_t released); // a short time ago
    uint32_t is_direction_pressed(uint32_t button, Vector* direction);
    uint32_t teleport_direction(Vector* to, float before, float since); // 0: none, 1: the stick, 2: straight ahead
    uint32_t wants_punch(Vector* direction), wants_kick(Vector* direction), locks_and_punches(Vector* direction), locks_and_kicks(Vector* direction);
    uint32_t wants_to_hit(Vector* direction), wants_relocation(Vector* direction);
    uint32_t wants_teleport(), aims_teleport(Vector* direction);
    Vector* read_teleport_direction(Vector* to), *read_camera_direction(Vector* to);
    uint32_t begins_shadow(), begins_teleport(), begins_vault();
    void call_scream(uint32_t);

    // ---- what happens
    uint32_t keeps_usual_constraints(), can_look_for_targets();
    void ends_vault(), falls_or_stands();
    uint32_t was_hit(), reacts_to_hit();
    uint32_t looks_away(const Vector* direction);
    uint32_t teleport(Vector* direction, uint32_t kind, uint32_t unknown_2);
    uint32_t teleport_within(uint32_t unknown_1, uint32_t kind, float distance);
    void begin_teleport(), end_teleport();
    uint32_t climbing_animation();
    void climb(float seconds);
    uint32_t finds_vault();
    AttackList& attacks();

    bool hangs_hidden();
    uint32_t teleports();                          // to an enemy
    uint32_t unknown_64();
    uint32_t recoils(uint32_t, uint32_t);              // when he is hit
    uint32_t begins_jump_attack();
    x87 cooldown();                                // milliseconds until he can disappear again
private:
    bool locks(), aims_at_enemy(uint32_t slot);
    uint32_t wants_blow(uint32_t button, Vector* direction);
    void look_ahead(Vector* to);
};
static_assert(offsetof(NightcrawlerCommands, hero) == 0x74c && offsetof(NightcrawlerCommands, since_teleport) == 0x7ac && offsetof(NightcrawlerCommands, near_target) == 0x7b8 && offsetof(NightcrawlerCommands, climbing) == 0x770);

// A series of blows; the next one starts when the player asks for it in time.
struct MeleeCombo {
    enum Series : uint32_t { Punch, Kick, AirPunch, AirKick, RelocatePunch, RelocateKick, None };
    struct Step {
        uint32_t animation, unknown_04, unknown_08, reaction; // reaction: of the enemy; name
        Ptr<const char> sound_name;
        uint32_t sound, sounds;
        // sounds: found when the hero is made
    };
    struct Table { Ptr<Step> steps; uint32_t count; };
    uint32_t table;
    uint8_t unknown_04[0xc];
    uint32_t wanted_10[3];                         // goes with `next`
    uint8_t unknown_1c[4];
    Series now, next;                              // 20
    uint32_t unknown_28;
    int32_t step;                                  // -1: none yet
    Ptr<Nightcrawler> hero;
    uint32_t flags;                                // 34
    enum Flag : uint32_t { Interrupted = 2, Unknown8 = 8, Unknown10 = 0x10 };

    MeleeCombo* construct(Nightcrawler*);
    const Step& current();
    uint32_t sounds_of(uint32_t series);
    uint32_t unknown_08_of_step();
    void reset();
    uint32_t can_go_on(Series* to, uint32_t* wanted, uint32_t* unknown_28);
    void want(Series, const uint32_t* wanted, uint32_t unknown_28);
    uint32_t go_on(Series* to, uint32_t* wanted, uint32_t* unknown_28);
    void begin(Series);
    void start_step();
    x87 damage();
    float dealt();                                 // with everything that raises it
    void hurt_thing(Entity*, const Vector* place, const Vector* direction);
    void hurt_fighter(Fighter*, const Vector* place, const Vector* direction);
};
static_assert(sizeof(MeleeCombo::Step) == 0x1c && offsetof(MeleeCombo, now) == 0x20 && sizeof(MeleeCombo) == 0x38);

// Hair, tail and clothes: points that hang on bones.
struct Cloth {
    struct Point {
        uint8_t unknown_00[0x10];
        uint32_t fixed;                            // 1: stays at its bone
        uint8_t unknown_14[4];
        float stiffness;                           // 18
        uint8_t unknown_1c[4];
        Vector place;                              // 20
        uint8_t unknown_30[0x10];
        Vector velocity, force;                    // 40
        uint8_t unknown_60[0x40];
        Vector on_bone;                            // a0
        uint8_t unknown_b0[4];
        uint32_t bone, skeleton;                   // b4
        uint8_t unknown_bc[4];
        Ptr<Point> next;                           // c0
    };
    uint8_t unknown_00[8];
    Ptr<Point> points;
    enum State : uint32_t { Off, Starts, On };
};
static_assert(offsetof(Cloth::Point, velocity) == 0x40 && offsetof(Cloth::Point, on_bone) == 0xa0 && offsetof(Cloth::Point, next) == 0xc0);

struct Nightcrawler : Hero {
    enum Flag : uint32_t { Vanished = 1, Heals = 4, HealingShown = 8, Unknown10 = 0x10, Unknown20 = 0x20, HitSomething = 0x40, CanTeleport = 0x80 };
    enum Mood : int32_t { Seen = 0, Hidden = 1, Unseen = 3 };
    struct Target {                                // where he would teleport to
        uint8_t unknown_00[0x20];
        uint32_t found;
        uint8_t unknown_24[0x9c];
        Vector place, direction;                   // c0
    };
    struct List { uint32_t table; };
    struct PunchShape { uint8_t unknown_00[0xc]; float radius; };
    uint8_t unknown_d94[0xda4 - 0xd94];
    uint8_t sounds[0xe98 - 0xda4], playing[0xf28 - 0xe98]; // da4
    uint8_t unknown_f28, unknown_f29[0x13], unknown_f3c, unknown_f3d[0x1f];
    uint32_t tail_state, unknown_f60;              // f5c: Cloth::State
    Ptr<uint8_t> unknown_f64;
    Ptr<MeleeCombo> combo;                         // f68
    Ptr<uint8_t> unknown_f6c;
    Ptr<PunchShape> punch_shape;
    Ptr<Target> target;                            // f74
    Ptr<List> vault_targets;                       // f78
    Ptr<TargetChoice> unknown_f7c, unknown_f80;
    Ptr<TargetPictures> target_pictures;
    Ptr<uint8_t> teleport_picture;                 // f88
    Ptr<uint8_t> caster;                           // f8c: rays that find everything on their way
    uint32_t unknown_f90;
    Ptr<Cloth> tail, clothes[2], unknown_fa0[2], unknown_fa8; // f94
    float tail_freedom;                            // fac: 0: stiff
    uint32_t unknown_fb0, unknown_fb4;             // Cloth::State of fa4 and fa0
    uint32_t clothes_state[2];                     // fb8: the second one belongs to the first
    uint32_t shadow_flags;                         // fc0
    uint8_t shadows, healing_shadows, unknown_fc6, unknown_fc7;    // how many he stands in
    float until_healing;                           // fc8: seconds
    int32_t mood;

    NightcrawlerCommands* controls() { return static_cast<NightcrawlerCommands*>(commands.get()); }

    // ---- tail and clothes
    void stop_tail(), start_tail(), restart_tail(), stop_unknown_fa8(), restart_unknown_fa8();
    void update_tail(float seconds);
    void update_clothes(float seconds, Cloth*, uint32_t* state);

    // ---- teleporting
    void vanish(uint32_t how, uint32_t unknown_1), appear();
    void* teleport_target();                       // nullptr: he does not teleport to an enemy
    void end_teleport_picture();
    void show_teleport_target(float seconds);

    // ---- shadows, health
    void enter_shadow(), leave_shadow();
    uint32_t hidden();
    void delay_healing();
    void heal(float seconds);
    x87 value_of_upgrade(uint32_t which);
    float teleport_reserve();                      // percent
    void show_mood();
    void show_hint(bool can_teleport);

    // ---- fighting
    void fight(float seconds);
    void meet(const Frame&, uint32_t limb, const ContactPoint*, float seconds);
    void take_health(float);
    void reset_attacks();
    void award(Fighter* victim, float damage);
    void set_punch_radius(float);
    void play_sound(uint32_t series, const Vector* place, const Vector* velocity, uint32_t surface, uint32_t, Entity* other, uint32_t which);
    uint32_t take_damage(const Damage*);
    void swing(const port::addr* event);

    void make_commands();
    void pair_bones();
    uint32_t unknown_66();
    uint32_t unknown_58();
    uint32_t play_animation(const uint32_t* animation, float blend, uint32_t mode, uint32_t unknown_4, uint32_t unknown_5, uint32_t layer, float skip);
    void play_scene(uint32_t name);
    uint32_t receive_message(uint32_t message, const port::addr* arguments);
    void create_parts(), reset_parts();
    void update(float seconds);
};
static_assert(offsetof(Nightcrawler, tail_state) == 0xf5c && offsetof(Nightcrawler, combo) == 0xf68 && offsetof(Nightcrawler, target) == 0xf74 && offsetof(Nightcrawler, teleport_picture) == 0xf88);
static_assert(offsetof(Nightcrawler, tail) == 0xf94 && offsetof(Nightcrawler, tail_freedom) == 0xfac && offsetof(Nightcrawler, shadow_flags) == 0xfc0 && offsetof(Nightcrawler, mood) == 0xfcc);
static_assert(offsetof(Nightcrawler::Target, place) == 0xc0);
} // namespace xmn::heroes
