#pragma once
// Everything in a menu is a slot of a tree: screens, pictures, texts, and their properties such as "Position.x". Names and tree come from the
// scripts of the menus (*.zsc). A slot is found by its path, upper and lower case are the same.
#include "world/base.h"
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

struct Slot {                                               // "CZguiSlot"
    enum Flag : uint32_t { ForeignName = 1, NotDeleted = 2, AtFront = 4 };
    struct Indexed { uint32_t name; Ptr<Slot> slot; };
    addr table;
    Ptr<Slot> next, first, parent;                          // first: child
    uint32_t name;                                          // name_hash
    Ptr<const char> text_of_name;
    Ptr<Slot> found[4];                                     // the children that were asked for last
    uint32_t names_found[4];
    uint32_t next_found;
    uint32_t flags;
    Ptr<Indexed> index;                                     // children by name, sorted; may be 0
    int8_t indexed, unknown_45[3];

    Slot* child(uint32_t name);                             // also "this", "parent" and "root". 0 if there is none
    Slot* find(const char* path);                           // names with dots between them. 0 if there is none

    // A property has a value of one kind and takes the others as far as they make sense.
    void set(int32_t v) { port::virtual_call<void>(this, 2, v); }
    void set_number(float v) { port::virtual_call<void>(this, 3, v); }
    void set_colour(Colour v) { const port::Temporary<Colour> given; *given = v; port::virtual_call<void>(this, 4, &*given); }
    void set_text(const char* v) { port::virtual_call<void>(this, 6, v); } // in the memory of the game
    int32_t whole() { return port::virtual_call<int32_t>(this, 10); }
    float number() { return port::virtual_call<float>(this, 11); }
    Colour colour() { const port::Temporary<Colour> taken; port::virtual_call<void>(this, 12, &*taken); return *taken; }
    const char* text() { return port::virtual_call<const char*>(this, 13); }
};
Slot* find(Slot* in, const char* path);                     // the same; 0 in 0
inline Slot* Slot::find(const char* path) { return menus::find(this, path); }
static_assert(sizeof(Slot) == 0x48 && offsetof(Slot, found) == 0x18 && offsetof(Slot, names_found) == 0x28 && offsetof(Slot, index) == 0x40);

struct Component : Slot {                                   // "CZguiComponent": what can be seen
    uint8_t unknown_048[0x148 - 0x48];
    int32_t is_visible;                                     // value of its property "Visible"
};
static_assert(offsetof(Component, is_visible) == 0x148);

struct Application;                                         // "CZguiApplication", the root
Application* application();
Slot* root();
Component* component(Slot*);                                // 0 if it is none
} // namespace xmn::menus
