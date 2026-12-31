#pragma once
// What the player lets Wolverine do.
#include "heroes/commands.h"
#include "heroes/objects.h"

namespace xmn::heroes {
struct Wolverine;
struct Mover;

// One blow of his series. The table is in the data of the program.
struct WolverineBlow {
    uint32_t name, animation, reaction, value_0c, value_10; // names
    float damage;                                  // 14
    uint32_t value_18, unknown_1c;
    uint32_t kind;                                 // 20: 1: can be interrupted by the next one and slows down time
    uint32_t is_heavy, throws, throw_behaviour;
    uint8_t unknown_30[8];
    uint32_t counts_one_more;
    uint8_t turns, unknown_3d[3];                  // 3c: towards the enemy, during the blow
    uint32_t sounds;                               // 40
    int32_t next[3];                               // 44: which blow follows on each kind of wish; -1: none, from 1000 on: see NextBlow
    int32_t needs[3];                              // 50: the upgrade for it; -1: none
};
static_assert(sizeof(WolverineBlow) == 0x5c && offsetof(WolverineBlow, kind) == 0x20 && offsetof(WolverineBlow, turns) == 0x3c && offsetof(WolverineBlow, needs) == 0x50);

// Two beats of the pad again and again while he heals.
struct Heartbeat {
    float delays[2];
    float left[2], right[2];                       // 08
    uint32_t milliseconds[2];                      // 18
    float time;                                    // 20
    Ptr<Wolverine> hero;
    Ptr<Commands> commands;
    uint32_t on, beat;                             // 2c
    void step(float seconds);
};
static_assert(sizeof(Heartbeat) == 0x34);

uint32_t is_finisher(uint32_t move);               // whether this move of an enemy's reaction ends him
void forget_watched(uint8_t* listener, uint32_t entity); // slot of the listener at 0x74c: whom he watches is gone
struct WolverineCommands : Commands {
    enum Command : uint8_t { Moving = 0, Falling = 2, Attacking = 3, FuryFinisher = 6, Thrown = 7, Defending = 8, Floating = 10 };
    enum FinisherAction : uint8_t { SeeksVictim = 0, Pounces = 1, Stabs = 2, Misses = 3, FinishesOff = 4, KillsAtOnce = 0x64 };
    enum MovingAction : uint8_t {
        Stands = 0, Walks = 1, Jogs = 2, Runs = 3, RunsFromLanding = 5, StopsRunning = 6, Action7 = 7, Jumps = 0xa, IsHit = 0xe, IsCaught = 0xf, FallsAsleep = 0x10, Action11 = 0x11,
        TakesLying = 0x64, LandsFromBlow = 0x65, BecomesFurious = 0x68, Crouches = 0x69, IsBored = 0x6a, DivesAtEnemy = 0x6b, LandsFromDive = 0x6c, Lands = 0x6d, ChangesClaws = 0x6f
    };
    enum AttackingAction : uint8_t { Begins = 0, Aims = 1, Strikes = 2, Impales = 0x65, Lunges = 0x6f, LungeHits = 0x70 };
    enum DefendingAction : uint8_t { BeginsBlock = 0, Counters = 0x64, IsHitLeft = 0x65, IsHitRight = 0x66, HoldsVictim = 0x67, HitsVictim = 0x68, Dodges = 0x69, EndsDodge = 0x6a, Blocks = 0x6b, EndsBlockedHit = 0x6c };
    enum ThrownAction : uint8_t { IsThrown = 0xe, Floats = 0x32, FallsDown = 0x34 };
    enum WishKind : uint32_t { Quick = 0, Heavy = 1, Area = 2, Lunge = 3, None = 9999 };
    enum NextBlow : int32_t { NoBlow = -1, FirstFuryBlow = 0xa, OtherFuryBlow = 0xb, QuitsFury = 1000, RandomFury = 1001, OtherRandomFury = 1002 };
    enum Buttons : uint32_t { Jump = 1, Block = 11, Claws = 14, Lightning = 15, Fury = 16, QuickBlow = 18, HeavyBlow = 19, AreaBlow = 20 };
    enum What : uint32_t { ToWalk = 1, ToJump = 2, ToAttack = 4, ToBlock = 8, ToRage = 0x10, Everything = ~0u };
    enum Stance : uint32_t { Calm = 0, WithClaws = 1, Furious = 2 };
    static constexpr uint32_t kMostWishes = 4, kBlows = 24, kTriggers = 22, kWolverineButtons = 37;
    static constexpr uint8_t kDodge = 0xd;
    struct Wish {                                  // a blow that the player has asked for
        uint32_t kind, has_direction;
        uint8_t unknown_08[8];
        Vector direction;
    };
    struct ButtonState {
        uint32_t pressed, held, released;          // since the last step
        float seconds;                             // since it was pressed
        uint8_t count, last_count, unknown_12[2];  // of the masks of the pad that stand for it
    };
    uint8_t unknown_748[4];
    uint32_t listener;                             // 74c: table of another base; hears of `watched`
    uint32_t set_only_750, last_stance;
    uint8_t claws, unknown_759[3];                 // 758: 1: out
    float claws_left;                              // 75c: seconds until he draws them in
    Wish wishes[kMostWishes];
    uint32_t wish_count;                           // 7e0
    uint8_t unknown_7e4[0xc];
    Wish wish;                                     // 7f0: the one that is running
    int32_t blow;                                  // 810: which one of the table
    uint8_t in_strike, follows_animation, set_only_816;   // 814
    uint8_t counters;                              // 817: how often he has hit the one that he holds
    uint8_t unknown_818;
    uint8_t was_furious, can_block, unknown_81b;   // 819
    float since_counter;                           // 81c
    uint8_t unknown_820[4];
    uint32_t in_slow_time, continues;              // 824: the second one: the next blow is certain
    uint8_t unknown_82c[8];
    uint32_t strikes;                              // 834
    uint8_t unknown_838[0x6c];
    uint32_t dodges, blocks, since_block;          // 8a4: dodges: may dodge as soon as the stick is moved; since_block: a float
    uint8_t unknown_8b0[4];
    uint32_t impaled;                              // 8b4
    uint32_t looked_at;
    uint8_t unknown_8bc[4];
    uint8_t stabs_other_hand, unknown_8c1[3];    // 8c0: of the fury finisher
    uint32_t stabs;                              // 8c4
    float victim_distance;                       // 8c8: how far in front of him the enemy hangs
    uint32_t victim_stays;                       // 8cc: it is not pulled closer any more
    uint32_t cleared_after_run_8d0;
    uint8_t cleared_after_run_8d4, unknown_8d5[3];
    uint32_t interrupted;                          // 8d8
    uint8_t is_asleep, unknown_8dd[0x13];
    uint32_t set_only_8f0;
    uint8_t pushed_a_camera, unknown_8f5[3];
    uint32_t held_scene;                          // a scene
    uint32_t reaction;                             // 8fc: how he moves when he is hit; name
    Ptr<Fighter> attacker;
    uint8_t unknown_904[4];
    Ptr<uint8_t> attack;                           // 908: definition of his own attack that is running
    uint32_t last_victim;                          // its serial number
    uint8_t unknown_910[0x10];
    float triggers[kTriggers], last_triggers[kTriggers]; // 920
    uint8_t unknown_9d0[0xc];
    uint8_t set_only_9dc, falls_next, falls_other_way, unknown_9df;
    uint32_t is_falling_down;
    float since_moved;                             // 9e4
    uint8_t unknown_9e8[8];
    Vector last_place;                             // 9f0
    float until_claws;                             // a00: seconds until he can change them again
    Ptr<Fighter> lying;                            // a04: whom he takes from the ground
    uint32_t claw_flash;                           // a08: an effect
    float run_phase;                               // a0c: of the running animation; the next one goes on there
    uint32_t running_animation;                    // a10
    uint8_t unknown_a14[0xc];
    Vector thrown_from, thrown_speed;              // a20: where a throw puts him and how he flies then
    uint8_t unknown_a40[0x20];
    uint32_t arm_state;                            // a60: the arms move alone while the claws come out; 0: yes, 1: going back, 2: no
    float arm_time, bored;
    uint8_t shuffled[2][3], unknown_a72[2];        // a6c
    float fury_time;                               // a74
    Ptr<Entity> watched;
    int32_t upgrades[4];                           // a7c
    uint32_t healing;                              // a8c
    uint32_t unknown_a90, set_only_a94, last_wish;  // a98: the last one: kind
    uint16_t same_wishes, same_wishes_that_hit;
    Ptr<Wolverine> hero;                           // aa0
    Ptr<Mover> mover;
    ButtonState states[kWolverineButtons];         // aa8: 0: masks without a button
    uint32_t arm_layer;                            // d8c: a pose step
    uint32_t running_kind;                         // d90: action
    Ptr<Heartbeat> heartbeat;

    ButtonState& button(uint32_t number) { return states[number]; }
    WolverineBlow& running_blow();
    static WolverineBlow* blows();

    WolverineCommands* construct_for(Player*);
    void destroy_parts();
    // ---- messages of scripts
    void be_thrown(const Matrix* to);
    void begin_floating(), stand_again();
    uint32_t update_fall(float seconds);           // command Falling: until he has landed
    uint32_t update_boredom(float seconds);
    void* destroy_with(uint32_t frees);
    void prepare(), reset_listener();

    // ---- what he can do
    uint32_t stands();                             // on the ground
    bool has_upgrade(int32_t which);
    uint32_t stands_still(), is_dodging(), is_in_action_66(), is_free(), is_out_of_reach(const Fighter*), hits_ten_times(), is_dead();
    uint32_t stance(), stance_changed();
    int32_t next_blow(uint32_t wish, uint32_t fury_has_ended);
    uint32_t next_of_shuffled(uint32_t which);
    uint32_t can_impale(Entity*);
    // ---- thrown, lying, dying
    uint32_t update_thrown(float seconds), take_lying(float seconds), die(float seconds);
    void end_finisher(uint32_t level, const Doing*);  // whatever ends it: the one that he holds is let go
    uint32_t walking_action();
    uint32_t begins(uint32_t what);
    uint32_t wakes(uint32_t changes);
    Fighter* align(float distance, uint32_t not_lying, uint32_t turns, uint32_t by_angle);
    Fighter* find_lying();
    uint32_t runs_into_wall(const Vector* direction); // nullptr: his speed

    // ---- the pad
    uint32_t button_of(uint32_t mask);
    void update_buttons(float seconds);
    void vibrate(float left, float right, uint32_t milliseconds);
    bool stick_direction(Vector* to);
    uint32_t read_stick(Vector* to);
    void read_stick_into_mover();
    void take_wish(Wish* to), add_wish(uint32_t kind, uint32_t most), read_wishes();

    // ---- pictures and times
    void set_claws(uint32_t out, uint32_t sounds);
    uint32_t change_claws(uint32_t in_any_case);
    void update_arms(float seconds), update_fury(float seconds);
    void set_time_speed(float);
    void change_controls(uint32_t on, uint32_t was_on);
    uint32_t running_animation_name();
    uint32_t animation_of_action();
    void play_running(uint32_t name, float blend, uint32_t mode, uint32_t goes_on);
    void clamp_direction(float most);
    Fighter* dive(uint32_t tracks);

    // ---- the steps
    void each_step_of(float seconds);
    uint32_t move(float seconds), fly(float seconds), strike(float seconds), defend(float seconds), finisher(float seconds), impale(float seconds);
    void leave_moving(uint32_t level, const Doing* next), leave_attack(uint32_t level, const Doing* next), leave_thrown(uint32_t level, const Doing* next), leave_defence(uint32_t level, const Doing* next);
    uint32_t stand(float seconds), walk(float), run(float), run_from_landing(float), stop_running(float), be_hit(float), fall_asleep(float), land_from_blow(float), become_furious(float), crouch(float);
    uint32_t dive_at_enemy(float), land_from_dive(float), land(float), change_claws_now(float), jump(float), fall_down(float seconds), lunge(float);
private:
    uint32_t start(uint32_t name, float blend, uint32_t mode); // with the way of the animation
    uint32_t start_with_way(uint32_t animation, float blend, uint32_t mode);
    void play(uint32_t animation, float blend, uint32_t mode);
    void show(uint32_t scene), show_at(uint32_t scene, uint32_t model), stretch_arms(), fill_heartbeat(), end_healing(), take_objects(float seconds);
    void stop_stick(), stop(), place_quarry(float seconds);
    void place_impaled(Entity*);                   // nullptr: the one in `impaled`
    void hurt_victim(uint32_t reaction, uint32_t animation, float amount), hurt(Fighter*, uint32_t reaction, uint32_t animation, float amount);
    void begin_strike(), strike_now(), jump_off();
    uint32_t restart(uint32_t phase = 0) { change(2, phase); return 0; }
    uint32_t stands_again() { change(0, Moving); return 0; }
    uint32_t begin_block(), wait_for_dodge(), dodge(), hold_victim(float seconds), end_blocked_hit(), stop_blocking(), choose_next_blow();
};
static_assert(offsetof(WolverineCommands, wish) == 0x7f0 && offsetof(WolverineCommands, since_counter) == 0x81c && offsetof(WolverineCommands, dodges) == 0x8a4 && offsetof(WolverineCommands, reaction) == 0x8fc);
static_assert(offsetof(WolverineCommands, last_triggers) == 0x978 && offsetof(WolverineCommands, is_falling_down) == 0x9e0 && offsetof(WolverineCommands, until_claws) == 0xa00 && offsetof(WolverineCommands, healing) == 0xa8c);
static_assert(offsetof(WolverineCommands, states) == 0xaa8 && offsetof(WolverineCommands, arm_layer) == 0xd8c && sizeof(WolverineCommands) == 0xd98);

uint32_t warn_of_attack(Entity*, WolverineCommands*), ask_for_dive(Entity*, WolverineCommands*);
void remember_run(uint32_t, uint32_t, uint32_t animation, float phase, WolverineCommands*);
void set_walking_speed(uint32_t action, Wolverine*);
// Which trigger of the pad a mask stands for, as the pad's triggers are numbered.
uint32_t trigger_of(WolverineCommands*, uint32_t mask);
// How fast time runs, `seconds` after a blow that slows it: slower for a while, then as before.
zge::x87 slowed_time(float seconds);
} // namespace xmn::heroes
