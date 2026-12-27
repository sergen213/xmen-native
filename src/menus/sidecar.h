#pragma once
// What the front end shares with the library "Sidecar" that runs it. The library itself is still original code: its services are objects with a
// table of functions, each made when it is asked for the first time.
#include "world/original.h"
#include "zge/callback.h"

namespace xmn::menus::sidecar {
using guest::addr;
using port::Ptr;
using zge::x87;
using world::OriginalText;

struct Place { OriginalText file; uint32_t line; };         // in the source of the original: the memory of the library is told where it is taken
void* take(uint32_t bytes, const Place&);
void release(void*, const Place&);

// Lists ("sl::list") that own their elements. T has the members next and previous.
template <class T> struct List {
    Ptr<T> first, last;
    void add(T* e) {
        e->previous = last;
        if (last) last->next = {guest::to_guest(e)};
        else first = {guest::to_guest(e)};
        last = {guest::to_guest(e)};
    }
    void unlink(T* e) {
        (e->next ? e->next->previous : last) = e->previous;
        (e->previous ? e->previous->next : first) = e->next;
    }
};
// Trees ("sl::map"), sorted by key and never balanced. V has a function clear() if it owns something.
template <class K, class V> struct Map {
    struct Node { K key; V value; Ptr<Node> parent, less, more; };
    addr table;
    Ptr<Node> root;

    Node* find(K key) const {
        Node* n = root.get();
        while (n && n->key != key) n = (key < n->key ? n->less : n->more).get();
        return n;
    }
};

// The named values that the pictures of the front end show and change ("Options/Audio/Music_Volume"). Names are paths.
struct Tree {
    enum Function : uint32_t { KindOf = 0, Add = 3, Clear = 4, SetNumber = 6, SetText = 7, Number = 9, Text = 10, Listen = 11 };
    addr table;
    template <class... A> bool call(Function f, A... args) { return port::virtual_call<int>(this, f, args...) == 1; }
};
// Hears of changed values: slot 3 of its table is called with a number, slot 4 with a text.
struct Listener {
    addr table;
    Ptr<Tree> tree;
    bool listen(const char* name) { return tree->call(Tree::Listen, this, name); }
    bool set(const char* name, int32_t value) const { return tree->call(Tree::SetNumber, name, value); }
    bool set_text(const char* name, const char* text) const;
    int32_t number(const char* name, int32_t otherwise = 0) const;
    char* text(const char* name, char* to, const char* otherwise) const; // 0 if there is none and no other one
    bool add(const char* path, int32_t kind) const;         // kind: 0 for a value
};
static_assert(sizeof(Listener) == 8);
uint32_t widen(char16_t* to, const char* from);             // both return the length
uint32_t narrow(char* to, const char16_t* from);
bool is(const char* name, OriginalText other);
} // namespace xmn::menus::sidecar
