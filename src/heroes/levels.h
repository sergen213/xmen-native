#pragma once
// One class for each level. `on` answers whether the mission has handled the event in that state; what it has not handled comes
// again with the state kAlways.
#include "heroes/crystals.h"
#include "heroes/mission.h"
#include "heroes/hero_parts.h"
#include "heroes/vortex.h"
#include "heroes/wolverine.h"
#include "zge/math.h"

namespace xmn::heroes {
using zge::x87;

struct AlkNCA : Mission {
    enum State { Teleporting, Fighting, Relocating };
    Ptr<Hero> hero;
    ClockPointer clock;
    uint32_t help_timer, wave_e_timer;
    uint32_t watch_healing, watch_cooldown, cooldown_explained;
    uint32_t explain_interruption, first_relocation_a, first_relocation_b, watch_relocation;

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), in_teleporting(const Notice&), in_fighting(const Notice&), in_relocating(const Notice&);
    void forget_progress(), take_powers(), repeat_help(uint32_t function), check_healing();
};
static_assert(sizeof(AlkNCA) == 0x4c);

struct AlkNCC : Mission {
    enum State { Start, FirstGenerator, SecondGenerator, ThirdGenerator, FourthGenerator };
    Ptr<Hero> hero;
    Ptr<Group> colossus_group;
    Ptr<Fighter> colossus;
    ClockPointer clock;                                                             // 2c
    uint32_t check_timer, damage_timer, door_help_timer, shield_timer, colossus_help_timer, vo_timer;
    uint32_t failed, checkpoint;                                                    // 48
    uint32_t outside, colossus_lost, colossus_seen, fighting, damaging;             // 50
    uint32_t said_75_percent, said_50_percent, sent_to_third;                       // 64
    float next_damage;                                                              // 70
    Voice shield_voice, colossus_voice;

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), called(const Notice&), before_generators(const Notice&), at_generator(int32_t in, const Notice&);
    void forget_progress(), check_colossus(), damage_colossus(), send_colossus(uint32_t place, uint32_t path);
    Fighter* the_colossus();                                                        // he appears during the level
};
static_assert(offsetof(AlkNCC, failed) == 0x48 && offsetof(AlkNCC, next_damage) == 0x70 && offsetof(AlkNCC, colossus_voice) == 0x7c);

struct AlkNCD : Mission {
    Ptr<Hero> hero;
    Ptr<Fighter> first_sentinel, listened_to;
    ClockPointer clock;                                                             // 2c
    uint32_t help_timer, damage_timer;
    float colossus_health, next_damage;                                             // 38, in percent
    uint32_t first_attempt, removed_sentinels, sentinel_spawned;
    uint32_t watch_first_damage, watch_shoulder, teleporting;                       // 4c
    uint32_t said_75_percent, said_50_percent, said_25_percent, colossus_dead, sentinels_dead; // 58

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), called(const Notice&), reported(const Notice&);
    void forget_progress(), update(), damage_colossus();
};
static_assert(sizeof(AlkNCD) == 0x6c);

struct AlkNCE : Mission {
    enum State { Security, Generators };
    Ptr<Hero> hero;
    ClockPointer clock;
    uint32_t reset_alarm_timer, alarm_sound_timer, help_timer;                      // 28
    uint32_t watch_health, in_tunnel, alarm_seen;                                   // 34
    uint32_t dead_a, dead_b, dead_c, dead_generator_1, dead_generator_2, dead_end;  // 40
    uint32_t first_help_room, first_help_system, first_help_generators, first_help_exit; // 58
    uint32_t generators_just_disabled;

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), in_security(const Notice&), at_generators(const Notice&);
    void forget_progress();
    bool repeat_help(uint32_t function, uint32_t& first);                           // whether the text is due
};
static_assert(sizeof(AlkNCE) == 0x6c);

// Hears of the drones of AlkNCD.
struct DroneTracker {
    uint32_t spawn_table, entity_table;                                             // tables of its two base classes
    void spawned(Entity* drone, uint32_t);
    static void gone(uint32_t* listener, Entity* drone);
    DroneTracker* destructor(uint32_t flags);
    static DroneTracker* destructor_by_listener(uint32_t* listener, uint32_t flags);
};
uint32_t add_drone(Entity*, uint32_t), listen_to_mob_spawn(Entity* spawn, DroneTracker*), ignore_mob_spawn(Entity* spawn, DroneTracker*);
void track_drones(), forget_drones(), tell_drones(uint32_t message);

struct AlkWOB : Mission {
    struct Progress {
        Ptr<Marker> markers[4];                                                     // from the last to the first
        Ptr<Director> head_damage[4];
        uint32_t dead_waves, destroyed, switched_off;                               // 20
        float off_since, clock;                                                     // 2c
        uint32_t destroyed_in_time, cleared_90, warned, room_a_open, room_b_open, first_wave_dead, cleared_a4, started, taunt_waiting;
    };
    static_assert(sizeof(Progress) == 0x58);
    struct Settings {
        uint32_t on_again_after, warn_after;                                        // seconds
        uint32_t transformers_on, ready, next_hint_quick;
    };
    bool on(int32_t in, const Notice&);
private:
    bool playing(const Notice&), called(const Notice&);
    void prepare(), end_head_damage(), update(float seconds), restart_waves(), wave_dead(), switched_off(), destroyed();
};

struct AlkWOC : Mission {
    struct Progress {
        uint32_t dead_groups, cleared_04, members_dead, cleared_0c, in_block_b, in_corridor_b;
        uint32_t room_a_dead, room_b_dead, block_two_waves_dead, block_two_waves_dead_too, rooms_reported; // 18
        uint32_t cell_three_dead, cell_four_dead, reinforced, block_b_reported, first_block_waves, second_block_waves; // 2c
        uint32_t cell_two_dead, block_one_reported, coming_through, control_room_dead, checkpoint, failed; // 44
    };
    static_assert(sizeof(Progress) == 0x5c);
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), playing(const Notice&), called(const Notice&);
    void update(), group_dead(uint32_t group);
};

struct AlkWOD : Mission {
    struct Progress {
        Ptr<Vortex> vortex;
        uint32_t spawned, cleared_08, storm_help_said;
        float help_since, clock, help_after;
        uint32_t deathstrike;                                                       // name
        uint32_t flying, hint_given;
    };
    struct Settings {
        uint32_t hint_wanted, hint_timer_wanted;
    };
    bool on(int32_t in, const Notice&);
private:
    bool fighting(const Notice&), called(const Notice&);
    void forget_progress();
};

struct AlkWOF : Mission {
    struct Progress {
        uint32_t dead_groups, defenders_dead, turret_groups_dead, arena_groups_dead, arena_members_dead, later_members_dead;
        uint32_t in_arena, in_saw, saws_were_on, in_turret_hall, turret_dead, turrets_reported, tired_said; // 18
        uint32_t room_open[4], checkpoint, failed;                                  // 34
    };
    static_assert(sizeof(Progress) == 0x4c);
    struct Settings {
        uint32_t surviving, ready;
    };
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), playing(const Notice&), called(const Notice&);
    void forget_progress(), member_dead(), group_dead();
};

struct StatueA : Mission {
    enum State { Start, Rings, Top, Fires, JetPacks, Exit };
    uint32_t extinguished, jet_wave, rings;
    uint32_t resetting, boost_said, brake_said, shield_shown, heal_shown, ring_hints, fire_hints, jet_hints; // 2c
    Ptr<Hero> hero;                                                                 // 4c
    float waited;                                                                   // seconds since the last hint
    Ptr<Entity> jets;                                                               // group of the running wave

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), through_rings(const Notice&), at_top(const Notice&), at_fires(const Notice&), against_jet_packs(const Notice&), to_exit(const Notice&);
};
static_assert(sizeof(StatueA) == 0x58);

void sabretooth_spawned(void* listener, Entity*, uint32_t);
struct StatueB : Mission {
    enum State { Start, Attack, Block, Thrown, Heal, Shooters, Fury };
    struct Lesson {
        uint32_t spawned;
        Ptr<Fighter> sabretooth;
    };
    Ptr<Wolverine> hero;
    Ptr<Group> group;
    uint32_t hits, set_only_2c;                                                      // 28
    Ptr<uint32_t> spawn_listener;
    uint32_t attack_said, block_said, fury_fill_said;                               // 34
    uint32_t attack_hints, block_hints, heal_hints, fury_hints;                     // 40
    uint32_t count_hits, fury_seen, charging;                                       // 50
    float charge, hint_clock;                                                       // 5c
    uint32_t fury_count;

    bool on(int32_t in, const Notice&);
    void put_sabretooth(uint32_t trigger), put_wolverine(uint32_t trigger);
private:
    bool always(const Notice&), attacking(const Notice&), blocking(const Notice&), healing(const Notice&), against_shooters(const Notice&), raging(const Notice&);
    void two_hints(const Notice&, uint32_t first, uint32_t second, uint32_t& said), fury_hint(const Notice&);
};
static_assert(sizeof(StatueB) == 0x68);

struct SamuraiA : Mission {
    struct Progress { uint32_t dead_groups, kills, gate_entered; };
    struct Settings { uint32_t ready, wave_1_said, wave_2_said, gatehouse_said; };
    bool on(int32_t in, const Notice&);
private:
    void forget_progress(), update(), group_dead();
};

struct SamuraiB : Mission {
    enum State { Intact, Damaged, Weak, Open };
    struct Progress {
        Ptr<Destructible> door;
        uint32_t open, groups_disabled, next_phase, dead_groups;
    };
    struct Settings { float percent, most; };                                       // health of the door
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&);
    void forget_progress();
};

struct SamuraiC : Mission {
    struct Progress { uint32_t dead_groups, panels, first_off, first_done, second_off, second_done, through_gate, last_groups, surge_timer, first_timer; };
    struct Settings { float first_runs, idle, surge; };                             // seconds
    bool on(int32_t in, const Notice&);
private:
    bool called(const Notice&);
    void forget_progress(), panel_destroyed();
};

struct SamuraiE : Mission {
    struct Progress { uint32_t dead_groups, spawned, retreated, below_80, on_platform, deathstrike; };
    bool on(int32_t in, const Notice&);
private:
    bool fighting(const Notice&), reported(const Notice&);
    void forget_progress();
};

struct SamuraiF : Mission {
    struct Progress { uint32_t samurai, dead_men, phase; };                         // phase: odd while his men fight
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), fighting(const Notice&);
    void forget_progress(), come_back(), withdrawn();
};

struct Bomb {
    enum State : uint32_t { Off, Active, Almost, Exploded, Disarmed, None };
    struct Scene {
        uint32_t started;
        Ptr<Director> scene;
    };
    uint32_t table;
    uint32_t state;
    Ptr<Button> button;
    uint32_t timer, half_timer;
    Ptr<Trigger> trigger, near_trigger;                                             // 14
    Ptr<Entity> object;
    Ptr<Group> groups[2];                                                           // 20: they guard it
    Ptr<SpawnManager> spawns[4];                                                    // 28
    Ptr<Director> main_scene;
    Scene scenes[5];                                                                // 3c: by state

    Bomb* construct(uint32_t button, uint32_t trigger, uint32_t near_trigger, uint32_t group, uint32_t group_2, uint32_t spawn, uint32_t gun_spawn, uint32_t more,
        uint32_t more_guns, uint32_t object);
    void destroy();
    Bomb* destructor(uint32_t flags);
    void explode();
    void become(uint32_t state, bool spoken);                                       // spoken: Storm says that the bomb is harmless
};
static_assert(offsetof(Bomb, spawns) == 0x28 && sizeof(Bomb) == 0x64);

struct BridgeA : Mission {
    static constexpr uint32_t kBombs = 10;
    struct Progress {
        uint32_t cleared_00[6];                                                     // these four: by wave
        uint32_t almost_said[6], activated[6], times_up[6];
        uint32_t hero_dead, cleared_64;
        Ptr<Hero> hero;
        uint32_t taunt_timer, timer_shown, shown_timer;
        uint32_t last_group;                                                        // name; it speaks
        uint32_t wave_two_said;
        Ptr<Director> explosions_scene;
    };
    Ptr<Bomb> bombs[kBombs];
    uint32_t exploded, disarmed, cleared_50;                                        // disarmed: in this wave, exploded ones too

    bool on(int32_t in, const Notice&);
    void start_wave(const Ptr<Bomb>* first, uint32_t count, uint32_t unused);
    void time_up(Bomb*, const Ptr<Bomb>* first, uint32_t count, uint32_t wave);
    void begin_disarming(const uint32_t* button, const Ptr<Bomb>* first, uint32_t count), cancel_disarming(const uint32_t* button, const Ptr<Bomb>* first, uint32_t count);
    void disarm(const uint32_t* button, const Ptr<Bomb>* first, uint32_t count);
    void reset_level();
private:
    bool always(const Notice&), first_fight(const Notice&);
    void update();
    static void taunt_later();
};
static_assert(sizeof(BridgeA) == 0x54 && offsetof(BridgeA::Progress, explosions_scene) == 0x80);

struct PlacedBomb {
    enum State : uint32_t { Gone, Active, Almost, Exploded };
    uint32_t state;
    Ptr<Button> button;
    Ptr<Entity> object;
    uint32_t timer;
    Ptr<Trigger> trigger;
    Ptr<Director> scenes[4];                                                        // by state
    void show_state(), explode(), close();
};
static_assert(sizeof(PlacedBomb) == 0x24);

struct BridgeB : Mission {
    struct Progress {
        uint32_t place;                                                             // of the next bomb; the Multiple Man sets it
        Ptr<Fighter> multiple_man;                                                  // not a clone
        uint32_t cleared_08, cleared_0c, cleared_10, bomb_explained, clones_explained, bomb_hint, exhausted_hint;
        uint32_t taunts, taunts_wanted, shown_timer;                                // 24
        PlacedBomb bombs[4];                                                        // 30
    };
    uint32_t exploded, resetting;

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), reported(const Notice&);
    void bomb_placed(int32_t in), time_up(int32_t in, uint32_t place);
    static void forget_progress();
};
static_assert(offsetof(BridgeB::Progress, bombs) == 0x30);
void prepare_bombs(uint32_t again);
uint32_t look_for_multiple_man(Fighter*);
bool free_bomb_place(Vector* to);                           // asked by the Multiple Man's behaviour trees

struct ChaseA : Mission {
    uint32_t timer;
    Ptr<Hero> hero;
    Ptr<Entity> rabbit;                                                             // the Sentinel that leads the way
    bool on(int32_t in, const Notice&);
private:
    bool searching(const Notice&), following(const Notice&);
    void start_countdown(), measure_distance();
};

struct ChaseAB : Mission {
    struct Voices { Voice comment, kill; };
    uint32_t killed, just_killed, over, set_only_2c, won;                            // 20
    float quiet, time_limit;                                                        // seconds; quiet: since the last kill
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&);
    void update(float seconds);
};
static_assert(sizeof(ChaseAB) == 0x3c);

struct ChaseBB : Mission {
    struct Voices { Voice giant_seen, giant_down; };
    uint32_t giants;
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&);
};

struct MMoldNCA : Mission {                        // Nightcrawler in the Master Mould
    enum State { Entrance, SentinelRoom, HallB, FirstNode, SecondNode, ThirdNode };
    struct Progress {
        Ptr<Marker> exit, nodes[3];                                                 // from the last to the first
        uint32_t drone_seen, dead_sentinels;                                        // 10
        uint32_t node_hint_timer, exit_hint_timer;
        uint32_t checkpoint, failed;                                                // 20
    };
    static_assert(sizeof(Progress) == 0x28);
    Ptr<Hero> hero;
    uint32_t room, bay;                                                             // bay: the next one that lets drones out
    uint32_t resetting;
    Voice sentinel_spawn, sentinel_half, sentinel_hurt_again, first_drone, first_sentinel_dead; // 30
    PlayingSlot slot;                                                               // 58
    MMoldNCA* construct();
    bool on(int32_t in, const Notice&);
    void enter_second_node();
private:
    bool always(const Notice&), in_entrance(const Notice&), in_sentinel_room(const Notice&), in_hall(const Notice&), at_node(int32_t in, const Notice&);
    void sentinel_hurt(Fighter*, float damage), say_in_turn(const Voice&), next_drones(), show_node(uint32_t node);
    void enter_sentinel_room(), enter_first_node(), enter_third_node();
};
static_assert(offsetof(MMoldNCA, slot) == 0x58 && sizeof(MMoldNCA) == 0x60);
void start_first_wave();

struct MMoldIMA : Mission {                        // Iceman in the core of the Master Mould, and his way out
    enum State { Setup, Core, Escape };
    Ptr<Hero> hero;
    uint32_t restart;                                                               // 24: the player starts again
    uint32_t choose_place;                                                          // the hero goes to one of three places of the core
    uint32_t death_started;                                                         // the core begins to kill him
    uint32_t in_core, from_core;                                                    // 30: the checkpoint; a new attempt begins there
    uint32_t failed, transistors;                                                   // 38: destroyed ones
    float escape_time, time_limit;                                                  // 40, seconds
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), in_setup(const Notice&), in_core_room(const Notice&), in_escape(const Notice&);
};
static_assert(offsetof(MMoldIMA, restart) == 0x24 && sizeof(MMoldIMA) == 0x48);

struct MMoldNCB : Mission {                        // Nightcrawler against the three memory banks
    struct Wave { Ptr<Ptr<GuardianCrystal>> items; uint32_t count, destroyed; };
    uint32_t wave;                                                                  // 20: banks destroyed
    uint32_t hint_timer, taunt_timer;                                               // 24
    Ptr<GuardianCrystal> guardians[13];                                             // 2c
    Wave waves[3];                                                                  // 60: parts of `guardians`
    Ptr<MemoryBank> banks[3];                                                       // 84
    Ptr<SpawnManager> demon;                                                        // 90
    Ptr<MemoryBank> bank;                                                           // whose shield was destroyed last
    uint32_t cleared, using_button;                                                 // 98: all banks are destroyed
    bool on(int32_t in, const Notice&);
    void create_banks(), create_guardians(), remove_banks(), remove_guardians(), hide_guardians(), wake_guardians(), reset_banks();
    void guardian_destroyed(GuardianCrystal*), bank_destroyed(MemoryBank*);
private:
    bool always(const Notice&), playing(const Notice&);
    void start_taunts();
};
static_assert(offsetof(MMoldNCB, guardians) == 0x2c && offsetof(MMoldNCB, banks) == 0x84 && sizeof(MMoldNCB) == 0xa0);

struct MMoldWOB : Mission {                        // Wolverine against Sabretooth, down the Sentinel
    struct Fight {
        uint32_t wolverine_in, sabretooth_in, wolverine_out, sabretooth_out;        // told by the triggers of the level
        uint32_t wall_collapsed, debris_falls, hurt_listened;
        uint32_t sabretooth;                                                        // name
        uint32_t weakened, said_jump, said_look, said_trash;                        // as his health goes down
    };
    static_assert(sizeof(Fight) == 0x30);
    bool on(int32_t in, const Notice&);
private:
    bool fighting(const Notice&), called(const Notice&);
    void sabretooth_hurt(Fighter*);
};
static_assert(sizeof(MMoldWOB) == 0x20);

struct MMoldWOA : Mission {
    struct Progress { uint32_t dead_waves, cleared_04, cleared_08; };
    struct Settings { uint32_t stage, cleared_04; float cleared_08; };
    bool on(int32_t in, const Notice&);
private:
    void forget_progress();
};

struct NuclearA : Mission {
    struct Nest {                                                                   // two birds can come out of it
        Ptr<Entity> spawns[2];
        uint32_t free;
    };
    struct Target {                                                                 // the reactor and the towers
        Nest nests[2][2];
        uint32_t hits;
    };
    Ptr<Group> pyro_group;
    Ptr<Fighter> pyro;
    uint32_t pyro_prepared, shield_hint_timer, lost, won, fires_out, first_raptor_shown; // 28
    uint32_t extinguished, fires;                                                   // 40
    float health;                                                                   // Pyro's, percent
    Target targets[3];                                                              // 4c
    uint32_t target, side, nest;                                                    // e8: the chosen nest
    uint32_t used_nests, wanted, both_spawns, raptors_dead;                         // f4
    uint32_t raptor_timer;
    ClockPointer clock;
    uint32_t reactor_place, tower_place;                                            // 10c: positions, where Pyro looks
    uint32_t summon, pyro_ready;                                                    // 114

    bool on(int32_t in, const Notice&);
    void free_nests(), choose_nest(), want_raptor(), start_raptor_timer(), prepare_raptors(), forget_raptors(), summon_raptor(), release_raptor();
private:
    bool always(const Notice&), called(const Notice&);
    void hit(uint32_t target), update_pyro(), fires_lit(uint32_t count, float pyros_health), fire_extinguished(float health_of_wave), forget_progress();
};
static_assert(offsetof(NuclearA, targets) == 0x4c && offsetof(NuclearA, target) == 0xe8 && sizeof(NuclearA) == 0x11c);

struct NuclearB : Mission {
    enum State { Start, Leaks, Corridor, Pipes, LastTunnel };
    static constexpr uint32_t kPipes = 13;
    struct Pipe {
        Ptr<Destructible> pipe;
        uint32_t frozen;
    };
    Ptr<Hero> hero;
    Ptr<Relay> broken_pipes;
    Ptr<Entity> raptor_doors[2];
    Ptr<Destructible> heat_door;
    uint32_t liquids[3];                                                            // 34: models
    ClockPointer clock;
    uint32_t warnings[5], leak_hint, raptor_timer, freeze_hint, frozen_hint;        // 44: timers
    uint32_t tunnel_timer, tunnel_warning, flooded, door_warned;                    // 68
    uint32_t first_frozen, first_said, half_said, door_lost, door_was_whole;            // 78
    uint32_t leaks, wave, sealed;                                                   // 8c
    Pipe pipes[kPipes];                                                             // 98

    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), leaks_room(const Notice&), pipes_room(const Notice&), last_tunnel(const Notice&);
    void prepare(), cancel_warnings(), update_pipes();
    static void show_frozen(Destructible* pipe);
};
static_assert(offsetof(NuclearB, leaks) == 0x8c && sizeof(NuclearB) == 0x100);

struct NuclearD : Mission {
    struct Cluster {
        uint32_t destroyed;
        Ptr<Destructible> tanks[4];
    };
    Ptr<Fighter> pyro;
    Cluster clusters[5];
    uint32_t lost, won, first, serpent_dead;                                        // 88
    float radiation;                                                                // percent
    uint32_t radiation_level, tanks_lost, cleared_a4;                               // 9c
    uint32_t chosen, stage, dead_flocks, flocks, diving;                            // a8: chosen is a number of a flock
    float dive_clock;
    uint32_t ambient_music, combat_music;

    bool on(int32_t in, const Notice&);
    void prepare_flocks(), choose_flock(), send_flock(), flock_dead(), update_dive(float seconds);
    static void free_flocks();
private:
    bool always(const Notice&), reported(const Notice&);
    void call_flock(), tank_destroyed(), put_bird(Entity*), forget_progress(), update_music();
};
static_assert(offsetof(NuclearD, lost) == 0x88 && offsetof(NuclearD, chosen) == 0xa8 && sizeof(NuclearD) == 0xc8);

// ---- levels outside the campaign -------------------------------------------------------------------------------
// The Danger Rooms with a program are races against the clock; DangerD and DangerF have none.
struct DangerA : Mission { bool on(int32_t in, const Notice&); };
struct DangerC : Mission { bool on(int32_t in, const Notice&); };
struct DangerE : Mission {                         // the generators of three halls, then the last wave
    enum State { Racing, SecondHall, ThirdHall, LastWave };
    bool on(int32_t in, const Notice&);
private:
    bool always(const Notice&), called(const Notice&);
};
struct Elijah : Mission {
    enum State { Start, Counting, Waiting, End };
    uint32_t counted;                              // calls of IncrementCount; with the third the next state
    bool on(int32_t in, const Notice&);
};
static_assert(offsetof(Elijah, counted) == 0x20);
// Fights against waves; the mission says which one is beaten.
struct Melee1 : Mission { bool on(int32_t in, const Notice&); };
struct Melee2 : Mission { bool on(int32_t in, const Notice&); };
struct Melee3 : Mission { bool on(int32_t in, const Notice&); };
} // namespace xmn::heroes
