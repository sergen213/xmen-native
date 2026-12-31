#pragma once
// Components: the objects of the game logic, made by the name of their class. The hub knows them by class and number and carries messages
// to them; the registry knows how to make and end each class and makes those that the files of a level ask for.
#include "zge/containers.h"

namespace xmn::zge {
struct GraphicObject;
struct Pool;
struct Component {                                      // the part that the hub uses
    enum Slot : uint32_t { Tell = 6, Receive = 8, ClassName = 10, Start = 17 };
    addr table;
    Link listeners;                                     // in the ring of the hub, or 0
    uint32_t number;                                    // chosen by the maker, or 0
    uint32_t revision;
};
static_assert(sizeof(Component) == 0x14);
using VisitComponent = Callback<int(Component*, void*)>; // 0: go no further within the class

struct ComponentEntry { uint32_t number; Ptr<Component> component; uint32_t revision; };
struct ComponentClass { uint32_t name; Ptr<PointerArray> entries; }; // sorted by number
struct ComponentSearch;                                 // for the class of one component
struct ComponentHub {
    Ptr<PointerArray> classes;                          // sorted by name
    Ptr<Pool> class_pool, entry_pool;
    uint32_t walks;                                     // while one goes on, additions and removals wait
    Ptr<Pool> removal_pool;
    List removals;
    Ptr<Pool> addition_pool;
    List additions;
    Ptr<Pool> message_pool;
    List messages;                                      // that came while another one was sent
    uint32_t for_listeners;                             // this message goes only to the ring
    int32_t listener_count;
    Link listeners;                                     // a ring
    uint32_t may_drop;                                  // somebody new listens: whoever does not take the next message leaves the ring
    Ptr<struct ComponentRegistry> registry;
    uint32_t sending;
    uint32_t last_number;                               // given to components without one of their own

    ComponentHub* create();
    void destroy();
    void add(Component*);
    void remove(Component*);
    void listen(Component*);
    void leave(Component*);
    bool listens(const Component*) const;
    Component* find(uint32_t class_name, uint32_t number) const;
    Component* find(uint32_t number) const;             // of any class
    void visit(uint32_t class_name, addr visit, void* context);
    void visit_all(addr visit, void* context);
    void send_to(uint32_t class_name, uint32_t message, void* data);
    void send(uint32_t message, void* data);
    // Steps that the original keeps as functions of their own.
    void search_classes(ComponentSearch*);              // all classes, for the one that holds the component
    void apply_removals();                              // what waited while a walk went on
    void apply_additions();
    void wait_to_add(Component*);                       // until the walk is over
    void visit_entries(PointerArray* of_class, addr visit, void* context); // one class, as a walk
private:
    ComponentClass* find_class(uint32_t name) const;
    Component* find_waiting(uint32_t number) const;
    void walk_ended();
    std::pair<ComponentClass*, ComponentEntry*> find_entry(Component*);
    void drop_if_empty(ComponentClass*);
};
static_assert(sizeof(ComponentHub) == 0x60);

struct ComponentSource {                                // what a component is made for: one of them. Makers of some classes get more behind it
    uint32_t unknown_00;
    AnyPtr object, emitter, model, light;
    uint32_t unknown_14;
};
class SourceOf {                                        // for the time of a call
    port::Temporary<ComponentSource> room_;
public:
    template <class T> SourceOf(AnyPtr ComponentSource::*kind, T* what) { (*room_).*kind = {guest::to_guest(what)}; }
    operator const ComponentSource*() const { return &*room_; }
};
struct ComponentMaker : TreeNode {                      // key: hash of the name
    char name[32];
    Callback<Component*(const char* name, const ComponentSource*)> create;
    Callback<void(Component*)> destroy;
};
static_assert(sizeof(ComponentMaker) == 0x3c);
struct ComponentLink : Link { Ptr<Component> component; };
struct ComponentRegistry {
    Tree makers;
    List ended;                                         // go at the next collect()
    uint8_t remembers;
    uint8_t made_bytes[12];                             // List of what the files of the level asked for; not on a boundary of 4 bytes
    uint8_t unknown_25[3];
    Ptr<Pool> made_pool, maker_pool, ended_pool;
    ComponentHub hub;
    uint32_t starts;                                    // 1: tells each new component to start

    ComponentRegistry* create(bool remember);
    void destroy();
    void add_class(const char* name, addr create, addr destroy);
    void remove_class(const char* name);
    Component* make(uint32_t class_name, const char* name, const ComponentSource*, uint32_t number = 0); // number -1: a new one. 0 if the class is unknown
    void make_for_level();
    void end(Component*);                               // at the next collect()
    void cancel_end(Component*, ComponentLink* = nullptr); // does not end after all. The link: where it waits, if that is known
    void end_made();
    void end_all();
    void collect();
    void forget(Component*);                            // is not one of those that were made for the level
    void remember(Component*);
    List& made() { return *reinterpret_cast<List*>(made_bytes); }
};
static_assert(sizeof(ComponentRegistry) == 0x98 && offsetof(ComponentRegistry, hub) == 0x34);
} // namespace xmn::zge
