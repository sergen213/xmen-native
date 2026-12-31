#pragma once
// XMN_PHYSICS=own (docs/physics.md, slice 5): the game makes only our objects, and our step runs. Nothing of Havok is made or stepped.
// own.cpp installs our functions at the entries of Havok, step.cpp steps, contacts.cpp tells the game who touched whom.
#include "bodies/world.h"
#include <memory>
#include <unordered_map>

namespace xmn::bodies {
void install_own();                                        // after havok::install(); does nothing without XMN_PHYSICS=own

namespace own {
// A phantom with a shape, or a trigger: in Jolt so that questions find it, and everything passes through.
struct Ghost {
    physics::BodyId id = physics::kNoBody;
    addr shape = 0;
    uint64_t mark = 0;                                     // of the shape, which the game may change in place
    uint32_t filter = 0;
    float transform[16] = {};
};
struct Event {                                             // a touch of two bodies that begins or ends
    addr first, second;
    uint32_t first_part, second_part;                      // of a mesh or list: the key of what touches
    zge::Vector place, normal;                             // normal: from the second to the first
    float speed;
    bool begins;
};
// What the one world of the game has beside World.
struct State {
    addr record = 0;
    std::unique_ptr<World> world;
    std::unordered_map<physics::BodyId, addr> owners;      // bodies and ghosts
    std::unordered_map<addr, uint32_t> order;              // in which bodies and phantoms came: never by address or Jolt's number
    uint32_t arrivals = 0;
    std::unordered_map<addr, Ghost> ghosts;
    std::vector<addr> triggers;                            // bodies whose shape is one
    std::vector<std::pair<addr, addr>> inside;             // a trigger's box, and a falling body that is in it
    std::vector<addr> actions;                             // what acts on its body before every step, in the order in which they came
    std::vector<std::function<void()>> waiting;            // what phantoms asked for while the world was locked
    std::vector<Event> events;
    addr island = 0;                                       // the one island that world +38 shows: the bodies that are not fixed
    std::vector<addr> awake;                               // what is in it
};
State* state();                                            // null: no world
void show_island(State&);                                  // `awake` into the program's memory

void collect_touches(State&);                              // contacts.cpp: listens to Jolt
void tell_contacts(State&);                                // what was collected, to the listeners of the two bodies
void apply_actions(State&, float seconds);                 // own.cpp
void tell_volumes(State&, const std::vector<addr>& moved); // own.cpp: the triggers of boxes hear of the falling bodies
void step_world(guest::Call&);                             // step.cpp: hkWorld::stepDeltaTime(seconds)
} // namespace own
} // namespace xmn::bodies
