#pragma once
// Actions: things that go on for a while in a menu, like fading in. Each run of an action is an instance; the action system moves them on.
#include "menus/property.h"
#include "zge/containers.h"

namespace xmn::menus {
struct ActionInstance;
struct Action : Slot {                                      // "CZguiAction"
    NumberProperty start_delay;                             // seconds
    ScriptProperty on_start, on_update, on_end;

    Action* construct(const char* name);
    void destruct();                                        // ends what still runs
    Action* destroy(uint32_t with_memory);
    ActionInstance* create_instance(Slot* caller);
};
struct ActionScript : Action {                              // "CZguiActionScript": only one script, which on_update holds under the name "Script"
    static ActionScript* create(const char* name);          // 0 without memory
};
struct ActionInterpolate : Action {                         // "CZguiActionInterpolate"
    enum Loop : int32_t { Once, Repeated, BackAndForth };
    enum Interval : int32_t { Milliseconds, Steps, StepsToo };
    WholeProperty loop_mode, interval_mode, interval_value;
    NumberProperty ratio;                                   // how much of the way is done, for the script

    ActionInterpolate* construct(const char* name);
    ActionInterpolate* destroy(uint32_t with_memory);
    ActionInstance* create_instance(Slot* caller);
    static ActionInterpolate* create(const char* name);
};
static_assert(sizeof(ActionScript) == 0x1a8 && sizeof(ActionInterpolate) == 0x2d8);

struct ActionInstance {
    enum Flag : uint32_t { Dead = 1, Started = 2, FromPool = 4 };
    addr table;
    zge::Link link;
    Ptr<Action> action;
    float waited;                                           // seconds
    uint32_t flags;
    Ptr<Slot> caller;                                       // whose names the scripts use

    ActionInstance* construct(Action*, Slot* caller);
    ActionInstance* destroy(uint32_t with_memory);
    void give_back();                                       // its memory
    int start();                                            // 0: it is over already
    void begin();
    int advance(float seconds);                             // 0: it ends
    void end();
};
struct InterpolateInstance : ActionInstance {               // "CZguiActionInterpolateInstance"
    float done;                                             // milliseconds or steps
    uint32_t is_backwards;
    float ratio;

    InterpolateInstance* construct(ActionInterpolate*, Slot* caller);
    void begin();
    int advance(float seconds);
};
static_assert(offsetof(ActionInstance, caller) == 0x18 && sizeof(InterpolateInstance) == 0x28);

struct ActionSystem : Slot {                                // "CZguiActionSystem"
    zge::List running;                                      // of ActionInstance::link
    Ptr<zge::Pool> instances;
    float waiting;                                          // seconds since the actions moved

    ActionSystem* construct();
    void destruct();
    ActionSystem* destroy(uint32_t with_memory);
    void update(float seconds);
};
static_assert(sizeof(ActionSystem) == 0x5c);

int play(Action*, Slot* caller);                            // caller 0: the parent of the action. Starts an ended instance again. Always 1
int stop(Action*, Slot* caller);                            // caller 0: for everybody. Always 1
} // namespace xmn::menus
