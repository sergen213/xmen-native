#pragma once
// What the orders of every character share: reading them, waiting, the pad, ways through the level, walking, and the loop of each
// order. Scripts of three characters depend on every detail here, so it changes only after an agreement; what is special to a
// character belongs into autopilot_wolverine.cpp, autopilot_nightcrawler.cpp or autopilot_iceman.cpp, as an override.
#include "app/input.h"
#include "app/path_grid.h"
#include "game/world.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace xmn::app::autopilot {
using game::World, game::Thing, game::Vec;
using enum win32::input::PadButton;

struct Condition { std::string kind, name; float value = 0; };
struct Order {
    std::string verb, file, target, buttons = "XXY";
    std::optional<Vec> place;
    float within = 1.5f, radius = 1e9f;
    int run_up = 0;                               // steps of running before a jump
    int steps = 1800;                             // a minute; the most that this order may take
    std::vector<Condition> until;                 // any of them ends the order
    bool fight = false, unbroken = false;                           // on the way, deal with enemies nearby
    std::map<std::string, float, std::less<>> numbers; // options that belong to a character
    const Vec& given_place() const { return *place; } // NOLINT(bugprone-unchecked-optional-access): parse() refuses an order that takes a place and has none
    float number(std::string_view name, float otherwise) const { const auto it = numbers.find(name); return it == numbers.end() ? otherwise : it->second; }
};
struct Stop { std::string why; };                 // thrown when an order cannot be done

struct Session { Input& input; const std::function<bool()>& next; const Order& order; const World& world; const PathGrid& grid; };

std::string name_of(uint32_t hash);               // from the player's own files, else the number
std::string text_of(Vec);

class Pilot {
public:
    explicit Pilot(const Session&);
    virtual ~Pilot() = default;
    void run();
    void log(const std::string&) const;

protected:
    // ---- for a character to provide ----
    virtual void attack(const Thing&) = 0;        // one step of a fight with this one, from any distance
    virtual void own_order() { throw Stop{"this character has no order " + order.verb}; } // an order from its Character::verbs
    virtual bool go(Vec goal, float within) { return approach(goal, within); } // one step towards a place; true when it is reached
    virtual void play();                          // one step when nothing special is asked for: fight who is near, else follow the mark
    virtual void jump(Vec goal, float within);
    virtual void use(const std::string& name);
    float near_mark = 0.5f;                       // how close play() goes to the objective's mark

    // ---- the game and the pad ----
    // Sends the pad and lets the game do a step. Hints that stop the game are answered on the way. The pad is empty afterwards.
    void step();
    void press(win32::input::PadButton b) { pad.buttons |= uint16_t(1u << b); }
    void press(char b) { if (b != '.') press(b == 'A' ? A : b == 'B' ? B : b == 'X' ? X : Y); }
    void heal_button() { pad.z = -32767; }        // right trigger: Wolverine's claws and healing, Nightcrawler's shadow
    void walk(Vec direction, float speed = 1);    // the stick, for a direction in the world; the characters walk relative to the camera
    bool look(Vec goal);                          // turns the camera until its middle points at a place; true when it does
    bool playing() const { return w.valid && w.state == "play"; }
    bool finished() const;                        // one of the order's conditions holds

    // ---- on the ground ----
    bool approach(Vec goal, float within);        // over the walk grids where there are any, and around obstacles
    void heal();                                  // standing still, until the condition or full health

    // ---- the others ----
    bool enemy(const Thing&) const;
    const Thing* nearest_enemy(float radius) const;
    bool blows_near() const;                      // somebody close is striking

    Input& input;
    const std::function<bool()>& next;
    const Order& order;
    const World& w;
    const PathGrid& grid;
    win32::input::PadState pad{};
    uint64_t beat = 0;                            // steps of this order; rhythm of the buttons
    std::string plan = "nothing";                 // for messages
    std::vector<Vec> path;                        // of approach(); clear it after moving in another way

private:
    void single_step();
    win32::input::PadState sent{};
    int left;
    Vec path_goal{1e9f, 0, 0};
    int since_progress = 0, detours = 0;
    float best_distance = 1e9f;
};

enum class Takes { Nothing, Place, Name };
struct Verb { std::string_view name; Takes takes; };
// A script is checked before the game starts, so the orders and numeric options of all characters are known from here.
struct Character {
    uint32_t number;                              // World::character
    std::string_view name;
    std::span<const Verb> verbs;
    std::span<const std::string_view> numbers;    // e.g. "guard", used as "guard 70"
    std::unique_ptr<Pilot> (*pilot)(const Session&);
};
extern const Character wolverine, nightcrawler, iceman;
} // namespace xmn::app::autopilot
