#pragma once
// Our bodies, motions and world beside Havok's (XMN_BODY_COMPARE=FILE; the shapes have XMN_BODIES_COMPARE). Each call of the game that makes or changes a body or
// the world is made on ours too and every field of the record is compared after it. The step stays Havok's; after it ours takes over Havok's
// places, speeds and sleep, so that the next call starts equal. Havok's records are only read.
#include "port/port.h"
#include "runtime/guest.h"
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace xmn::bodies {
class World;
using guest::addr;
void install_bodies();                                     // after havok::install(); not together with XMN_PHYSICS=jolt, compare or boxes
void report_bodies();                                      // at the end of a run
bool comparing();                                          // XMN_BODY_COMPARE is set
// The changes of properties, which src/havok makes in Havok's records itself: it tells these before and after each.
void watch_property(uint32_t world_object, uint32_t key, bool removal, const uint32_t* value, bool after);

namespace beside {
std::span<const port::Binding> bindings();                 // of Havok's functions, each watched and then run
void start();
void write(const char* path);

// For the comparison of joints and ragdolls (ragdoll_compare.cpp), which makes its calls on the same twins.
std::recursive_mutex& lock();
addr twin_body(addr theirs);                               // 0: none
World* twin_world(addr theirs);                            // null: none
bool replaying();                                          // Havok does what waited in a world; ours does it by itself
// While one lives, what Havok calls by itself is not done on ours here: its caller does it. Calls of the game's own code are as ever.
struct Covered {
    Covered();
    ~Covered();
    Covered(const Covered&) = delete;
    Covered& operator=(const Covered&) = delete;
};
std::vector<addr> take_deaths();                           // the bodies that Havok deleted while covered: ours are still there
void forget_body(addr theirs);                             // ours goes with it
bool before_body(addr theirs);                             // what the game wrote itself is taken over. False: no twin
std::string after_body(addr theirs);                       // the first difference, empty: none; ours then takes theirs over
std::string check_world(addr theirs);
} // namespace beside
} // namespace xmn::bodies
