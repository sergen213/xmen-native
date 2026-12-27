#pragma once
// Everything in a menu is a slot of a tree: screens, pictures, texts, and their properties such as "Position.x". Names and tree come from the
// scripts of the menus (*.zsc). A slot is found by its path, upper and lower case are the same.
#include "world/base.h"
#include "zge/chunk_file.h"
#include <cstddef>

namespace xmn::menus {
using guest::addr;
using port::Ptr;
using zge::x87;

template <class T, uint32_t N> struct ArrayMap {            // "TCimArrayMap": in fact a list without repeats
    Ptr<T> items[N];
    uint32_t count;
    uint8_t is_sorted, unknown[3];
    uint8_t add(const Ptr<T>* item) {                       // 0 when it is full
        for (uint32_t i = 0; i < count; ++i) if (items[i].value == item->value) return 1;
        if (count >= N) return 0;
        items[count++] = *item;
        is_sorted = 0;
        return 1;
    }
    void remove(const T* item) {                            // the last one takes its place
        uint32_t i = 0;
        while (i < count && items[i].get() != item) ++i;
        if (i < count) items[i] = items[count - 1], --count;
    }
};

struct Colour { uint8_t red, green, blue, alpha; };
static_assert(sizeof(Colour) == 4);
constexpr Colour kWhite{255, 255, 255, 255};

struct ScriptReader;

struct Slot {                                               // "CZguiSlot"
    enum Flag : uint8_t { ForeignName = 1, NotDeleted = 2, Listed = 4, Seen = 0x10, ReadOnly = 0x20, IgnoresAccept = 0x40, ForeignText = 0x80 };
    // What a slot is made as. A name in front of which stands "_" also makes it read-only.
    enum Kind : uint32_t { AsChild = 0, AsRoot = 1, AsAction = 4, AsProperty = 5 };
    enum Anchor : uint8_t { TopLeft, TopRight, TopCentre, BottomLeft, BottomRight, BottomCentre, MiddleLeft, MiddleRight, MiddleCentre }; // of the parent
    struct Indexed { uint32_t name; Ptr<Slot> slot; };
    addr table;
    Ptr<Slot> next, first, parent;                          // first: child
    uint32_t name;                                          // name_hash
    Ptr<const char> text_of_name;
    Ptr<Slot> found[4];                                     // the children that were asked for last
    uint32_t names_found[4];
    uint32_t next_found;
    uint8_t flags;                                          // Listed: is drawn, and stands behind its brothers even in a parent with an index
    uint8_t anchor;
    uint8_t unknown_3e[2];
    Ptr<Indexed> index;                                     // children by name, sorted; may be 0
    int8_t indexed, unknown_45[3];

    void construct(const char* name, uint32_t kind);
    void destruct();                                        // with all children
    Slot* destroy(uint32_t with_memory);                    // the function in the table; the classes have their own
    void set_name(uint32_t name);
    void set_name(const char*);
    void set_text_of_name(const char*);                     // only a copy of the text, and the hash
    Slot* child(uint32_t name);                             // also "this", "parent" and "root". 0 if there is none
    Slot* find(const char* path);                           // names with dots between them. 0 if there is none
    Slot* walk(const uint32_t* names, int32_t count);       // the same with the names ready
    void attach_to(Slot* parent);
    void detach();
    void forget_found(const Slot*);                         // a child that goes away
    bool raise(Slot* child);                                // one place towards the front; false when it is there
    void build_index();                                     // here and in everything below
    void set_anchor(uint32_t name);                         // "TOPLEFT", ...

    // Scripts, see menus/script.h
    Slot* load(ScriptReader*, zge::Pack*, const char* name); // the last object that the script made; 0: not in the pack
    uint8_t run_statement(ScriptReader*);                   // 0: the block ends here
    uint8_t run_event(uint32_t event);                      // what a script has for "COMMAND PLAY_SHOW" and the like; 0: nothing

    void remove() { port::virtual_call<void>(this, 0, 1u); }
    void read(ScriptReader* r) { port::virtual_call<void>(this, 7, r); }
    void interpolate(Slot* in, ScriptReader* r) { port::virtual_call<void>(this, 8, in, r); }
    bool run(ScriptReader* r) { return port::virtual_call<bool>(this, 9, r); }
    // A property has a value of one kind and takes the others as far as they make sense.
    void set(int32_t v) { port::virtual_call<void>(this, 2, v); }
    void set_number(float v) { port::virtual_call<void>(this, 3, v); }
    void set_colour(Colour v) { const port::Temporary<Colour> given; *given = v; port::virtual_call<void>(this, 4, &*given); }
    void set_vector(const zge::Vector* v) { port::virtual_call<void>(this, 5, v); } // in the memory of the game, like the next one
    void set_text(const char* v) { port::virtual_call<void>(this, 6, v); }
    int32_t whole() { return port::virtual_call<int32_t>(this, 10); }
    float number() { return port::virtual_call<float>(this, 11); }
    Colour colour() { const port::Temporary<Colour> taken; port::virtual_call<void>(this, 12, &*taken); return *taken; }
    const char* text() { return port::virtual_call<const char*>(this, 13); }
    const zge::Vector* vector() { return port::virtual_call<const zge::Vector*>(this, 14); }
};
Slot* find(Slot* in, const char* path);                     // the same; 0 in 0
void path_of(const Slot*, char* to);
inline Slot* Slot::find(const char* path) { return menus::find(this, path); }
static_assert(sizeof(Slot) == 0x48 && offsetof(Slot, found) == 0x18 && offsetof(Slot, names_found) == 0x28 && offsetof(Slot, index) == 0x40);

struct Component;                                           // what can be seen: menus/components.h
struct Property;
struct Action;
struct Application;                                         // "CZguiApplication", the root
Application* application();
Slot* root();
// These give 0 for something else. "ACTIONSCRIPT" and "INTERPOLATE" both are actions.
Component* component(Slot*);
Property* property(Slot*);
Action* action(Slot*);
} // namespace xmn::menus
