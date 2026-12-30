#pragma once
// One loaded screen of the front end ("SidecarSDK::CSidecarUI", "Picture" in src/menus): the element tree of a package's picture, its
// property tree and its timers. Its functions are still the program's; only the layout is here.
#include "sidecar/element.h"
#include "sidecar/properties.h"

namespace xmn::sidecar {
struct Package;
struct PostedEvent { Ptr<Element> element; Ptr<ElementEvent> event; }; // the event is a copy of its own

// The timers of a user interface (the object at +0x1c, tables 0x7f71b8, 0x7f71b4 and 0x7f71b0; the map's 0x7f71a8).
struct TimerSet {
    addr table, ticking_table, removing_table;
    Map<uint32_t, addr> timers;                             // what a node holds is not yet read
};
static_assert(sizeof(TimerSet) == 0x14);

struct UserInterface {
    // Table 0x7f6a60. An element's "resources" are its interface: Context, TextOf and ResourceOf are what behaviors use.
    enum Function : uint32_t { Root = 0, Context = 1, Values = 2, SetHandler = 3, TextOf = 4, ResourceOf = 5, PackageOf = 6, Timers = 7, Slot8 = 8, Slot9 = 9, Slot10 = 10, Release = 11,
        Slot12 = 12, Slot13 = 13 };
    static constexpr addr kTable = 0x7f6a60, kTimerListenerTable = 0x7f6a58;
    addr table, timer_listener_table;
    Ptr<Package> package;
    Ptr<Element> root;
    addr handler;                                           // slot 3 releases the old one and takes this one
    addr context;                                           // of drawing (menus::sidecar::RenderContext)
    Ptr<uint8_t> data;                                      // the picture's block in the package
    TimerSet timers;
    ValueList<addr> discarded;                              // Element*: destroyed, freed at the next tick
    PropertyTree values;
    ValueList<PostedEvent> posted;                          // sent at the next tick
    uint32_t unknown_5c;
    addr unknown_60;                                        // a list that text lookup asks first
    uint8_t unknown_64;                                     // 1 when made
    uint8_t unused_65[3];
};
static_assert(sizeof(UserInterface) == 0x68 && offsetof(UserInterface, root) == 0xc && offsetof(UserInterface, data) == 0x18 && offsetof(UserInterface, timers) == 0x1c
    && offsetof(UserInterface, discarded) == 0x30 && offsetof(UserInterface, values) == 0x38 && offsetof(UserInterface, posted) == 0x54);
} // namespace xmn::sidecar
