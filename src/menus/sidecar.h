#pragma once
// What the front end shares with the library "Sidecar" that runs it (src/sidecar): its services are objects with a table of functions, each
// made when it is asked for the first time.
#include "sidecar/properties.h"
#include "world/original.h"
#include "zge/callback.h"

namespace xmn::menus::sidecar {
using guest::addr;
using port::Ptr;
using zge::x87;
using world::OriginalText;
using xmn::sidecar::List;
using xmn::sidecar::Map;
using xmn::sidecar::Place;
using xmn::sidecar::release;
using xmn::sidecar::take;

// The named values that the pictures of the front end show and change ("Options/Audio/Music_Volume"). Names are paths.
using Tree = xmn::sidecar::PropertyTree;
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
