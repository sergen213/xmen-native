#pragma once
// What a level contains at one moment: the player, everyone and everything else, objectives, the radar. Read-only; for tests, the
// autopilot and diagnostics. The game's own type information (RTTI) says what an object is, so nothing here depends on a level.
// Addresses and evidence: docs/campaign-testing.md.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace xmn::game {
struct Vec { float x = 0, y = 0, z = 0; };        // y points down
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float f) { return {a.x * f, a.y * f, a.z * f}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec);
float flat_distance(Vec a, Vec b);                // without the height

uint32_t name_hash(std::string_view);             // 0x407690: names are compared as 28-bit hashes, without regard to case

// Rows as the engine stores them: right, down, forward, each a unit vector.
struct Frame { Vec right, down, forward; };

struct Thing {                                    // a "zentity"
    uint32_t address = 0;                         // of the object in guest memory; stays the same while it lives
    uint32_t name = 0, serial = 0;                // hash of the name; number of creation
    std::string_view kind;                        // class name without its prefix, e.g. "xmenTrigger"
    Vec position;
    Frame axes;
    bool has_health = false, dead = false, targetable = false;
    float health = 0, max_health = 0;
    int radar = -1;                               // kind of the mark on the radar, -1 none: 1 enemy, 2 the enemy the player aims at, 5 friend
    int team = 0;                                 // of characters led by the computer: 1 friend, else enemy
    int task = -1;                                // of these, the number of what they do now; docs/campaign-testing.md
    std::string_view brain;                       // of these, the name of the behaviour tree; tells grunts from lieutenants
    bool is(std::string_view name) const { return kind == name; }
};
struct Mark { int kind = 0; Vec position; bool objective = false; uint32_t owner = 0; }; // on the radar

struct Goal {
    uint32_t name = 0, type = 0, state = 0;       // hashes
    bool required = false;
    bool active() const { return state == 0x4588ea5; }
    bool complete() const { return state == 0x4250e05; }
    bool mission() const { return type == 0x1e87e6e; } // the others are messages and hidden steps
};

struct World {
    uint64_t step = 0;
    bool valid = false;                           // a level is loaded and the player exists
    std::string_view state;                       // as game::in_state
    int level = -1, mission_step = -1;            // number of the level; state of the mission's own program
    uint32_t character = 9;                       // 0 Wolverine, 2 Nightcrawler, 7 Iceman
    Thing player;
    float power = 0;                              // Wolverine's fury, 0 to 100
    bool power_on = false;                        // he is in fury
    bool can_heal = false;                        // the sign for healing is on
    Vec camera;
    Frame view;                                   // of the camera
    bool can_teleport = false;                    // Nightcrawler: the blue flame shows a place he would teleport to
    Vec teleport_to;
    std::vector<Thing> things;                    // without the player; in the order of the game's list
    std::vector<Mark> marks;
    std::vector<Goal> goals;
    uint32_t mission_state = 0;                   // hash; 0x4588ea5 running, 0x4250e05 complete, 0x2588a45 failed
    bool won = false;                             // every required goal is complete; the state "failed" follows a victory too

    const Thing* find(uint32_t name) const;       // the first one that is not dead, else any
    const Goal* goal(uint32_t name) const;
};
// Only on the game's thread, in the step hook. Asks the game's own read functions; changes nothing.
World read_world();
// What the player sees and how he stands, without the list of things; cheap enough for every step.
World read_player();
// State of the game's random numbers. Characters, particles and camera all draw from them, so two runs that differ anywhere
// differ here a few steps later. Game's thread.
uint32_t random_state();
} // namespace xmn::game
