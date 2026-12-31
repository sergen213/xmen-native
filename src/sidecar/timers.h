#pragma once
// The timers of a user interface ("CTimerManager", part of CSidecarUI). Each belongs to an element, which hears a Timer event when it has
// run out; then it starts over. An element that ends takes its timers with it: the manager is one of the things that it watches.
#include "sidecar/containers.h"

namespace xmn::sidecar {
struct Timer {
    float period, left;                                     // seconds
    uint8_t is_removed, unused_9[3];                        // freed at the next tick
};

struct TimerSet {
    // The three tables of the object: the program's face (Add, AddNumbered, Remove), the listener of the ticker and what elements watch.
    enum Function : uint32_t { Add = 0, AddNumbered = 1, Remove = 2 };
    static constexpr addr kTable = 0x7f71b8, kTickingTable = 0x7f71b4, kWatchedTable = 0x7f71b0, kMapTable = 0x7f71a8, kTimersTable = 0x7f71ac, kDeadTable = 0x7f719c,
        kInterfaceTable = 0x7f6858;
    using Timers = Map<uint32_t, Timer>;                    // of one element, by their numbers
    addr table, ticking_table, watched_table;
    Map<addr, Timers> elements;                             // Element*

    TimerSet* construct();
    void destruct();
    uint32_t add(float period, addr element);               // returns the number
    int32_t add_numbered(float period, addr element, uint32_t number);
    int32_t remove(addr element, uint32_t number);          // 0 if there is no such timer
    void forget(addr element);                              // with all its timers
    void tick(float seconds);
    Timers& timers_of(addr element);                        // made if there are none
};
static_assert(sizeof(TimerSet) == 0x14 && offsetof(TimerSet, elements) == 0xc);
// The timer with this number, made as one of 0 seconds if there is none.
Timer* timer_of(TimerSet::Timers*, uint32_t number);
void destroy_timers(TimerSet::Timers*);
void destroy_elements(Map<addr, TimerSet::Timers>::Node*);
void erase_element(Map<addr, TimerSet::Timers>*, const Ptr<Map<addr, TimerSet::Timers>::Node>*);
void hang_element(Map<addr, TimerSet::Timers>*, Map<addr, TimerSet::Timers>::Node* made, Map<addr, TimerSet::Timers>::Node* at);
} // namespace xmn::sidecar
