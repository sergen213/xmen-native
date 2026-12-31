#pragma once
// One loaded screen of the front end ("SidecarSDK::CSidecarUI"): the element tree of a package's picture, its property tree and its timers.
#include "sidecar/element.h"
#include "sidecar/properties.h"
#include "sidecar/timers.h"

namespace xmn::sidecar {
struct Resource;
struct PostedEvent { Ptr<Element> element; Ptr<ElementEvent> event; }; // the event is a copy of its own

struct UserInterface {
    // Table 0x7f6a60. An element's "resources" are its interface: Context, TextOf and ResourceOf are what behaviors use.
    enum Function : uint32_t { Root = 0, Context = 1, Values = 2, SetStrings = 3, TextOf = 4, ResourceOf = 5, PackageOf = 6, Timers = 7, Mount = 8, Unmount = 9, Reload = 10, Release = 11,
        ForgetPackages = 12, PrintPackages = 13, SetPackage = 14, CollectGarbage = 15 };
    static constexpr addr kTable = 0x7f6a60, kInterfaceTable = 0x7f6a1c, kTimerListenerTable = 0x7f6a58, kDeadListenerTable = 0x7f6858;
    addr table, timer_listener_table;
    Ptr<Resource> picture;                                  // of the package: what the screen is made of
    Ptr<Element> root;
    Ptr<Resource> strings;                                  // the texts, by their numbers
    addr context;                                           // of drawing (menus::sidecar::RenderContext)
    Ptr<uint8_t> data;                                      // the picture's block
    TimerSet timers;
    ValueList<addr> discarded;                              // Element*: destroyed, freed at the next tick
    PropertyTree values;
    ValueList<PostedEvent> posted;                          // sent at the next tick
    ValueList<addr> mounted;                                // UserInterface*: the pictures whose values and texts this one sees too
    uint8_t is_ticked;                                      // the runtime tells it of input; not so for a picture inside an element
    uint8_t unused_65[3];

    UserInterface* construct();
    void destruct();
    void release_self();                                    // and frees it
    // Loads what the resource describes; `parent`: the element that the new picture hangs below, or none. 0 if it cannot.
    int32_t initialize(addr of_context, Resource* from, Element* parent);
    Element* root_element() const { return root.get(); }
    PropertyTree* value_tree() { return &values; }
    TimerSet* timer_set() { return &timers; }
    int32_t set_strings(Resource*);
    // The text with the number: of the pictures that are mounted, the last one first, then of this one. 0 if there is none.
    const uint8_t* text_of(int32_t number) const;       // its block of the string resource
    Resource* resource_of(uint32_t part) const;               // a part of the picture's resource
    int32_t mount(UserInterface* other);                    // 0 if it is already
    int32_t unmount(UserInterface* other);                  // 0 if it is not
    int32_t forget_packages();                              // those that nobody uses
    Resource* picture_of();                                 // counts a user
    void reload();                                          // destroys the elements and makes them again from the picture
    void print_packages();
    bool set_package(const char* name);                     // tells the root, then forgets the packages that nobody uses
    Element* create_element(Element* in, uint32_t id, uint32_t is_detached); // of the picture's descriptions; 0 if it cannot
    ElementBehavior* create_behavior(uint32_t kind, const uint8_t* entry, uint8_t* block);
    void post(Element*, const ElementEvent*);               // sent at the next tick
    void tick(addr ticker, float seconds, float share);     // of the listener's table
    void discard(Element*);
    int32_t collect_garbage();
};
static_assert(sizeof(UserInterface) == 0x68 && offsetof(UserInterface, root) == 0xc && offsetof(UserInterface, data) == 0x18 && offsetof(UserInterface, timers) == 0x1c
    && offsetof(UserInterface, discarded) == 0x30 && offsetof(UserInterface, values) == 0x38 && offsetof(UserInterface, posted) == 0x54 && offsetof(UserInterface, mounted) == 0x5c);
} // namespace xmn::sidecar
