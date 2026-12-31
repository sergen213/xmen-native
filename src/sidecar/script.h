#pragma once
// The scripts of pictures ("CLuaBehavior", source file LuaBehavior.cpp of the library): the one Lua state for all of them, the behavior
// that runs a script when its element hears of something, and the functions that scripts call on elements, messages (events), registries
// (property trees) and the runtime.
#include "lua/object.h"
#include "sidecar/element.h"
#include "sidecar/properties.h"
#include "sidecar/ui.h"
#include <initializer_list>

namespace xmn::sidecar {
// ---- the memory of the scripts: the allocator that start_scripts was given
void* script_take(uint32_t bytes, uint32_t line);
void script_release(void* block, uint32_t line);
void* script_resize(void* block, uint32_t bytes);           // what Lua allocates and resizes with (the program's lua_Alloc pair)
void script_free(void* block);

// ---- texts that scripts keep: a message holds only pointers to them
struct ScriptText {
    uint32_t unused;                                        // never read or written
    Ptr<char> text;                                         // none: the object itself is read as the text, which is empty while `unused` is 0

    const char* c_str() const { return text ? text.get() : reinterpret_cast<const char*>(this); }
    void assign(const char* from);                          // a copy of its own; the old one is released first
    ScriptText* construct(const char* from);
    ScriptText* construct_copy(const ScriptText* from);
    void reserve(uint32_t length);                          // room for that many and the 0, if it is shorter
    void release();                                         // the copy; the pointer stays
};
struct ScriptWideText {
    uint32_t unused;
    Ptr<char16_t> text;

    const char16_t* c_str() const { return text ? text.get() : reinterpret_cast<const char16_t*>(this); }
    uint32_t length() const;
    void assign(const char16_t* from);
    ScriptWideText* construct(const char16_t* from);
    ScriptWideText* construct_wide(const ScriptText* from);  // every byte becomes one unit
    ScriptText* narrow(ScriptText* made) const;              // the low byte of every unit, into an empty object
    void reserve(uint32_t length);
    void release();
};
static_assert(sizeof(ScriptText) == 8 && sizeof(ScriptWideText) == 8);

// The texts that the library keeps for scripts: at most 21 of each kind.
template <class Text> struct TextList {
    struct Node {
        Text text;
        Ptr<Node> next, previous;
        Node* construct(const Text* from);
    };
    Ptr<Node> first, last;

    void push_back(Ptr<Node>* made, const Text* from);       // a new node with a copy
    void remove(const Ptr<Node>* which);
    void clear();
};
static_assert(sizeof(TextList<ScriptText>::Node) == 0x10);

struct ScriptManager {                                       // made at the first use, at 0x9b17b4
    addr state;                                             // lua::State
    TextList<ScriptWideText> wide_texts;
    TextList<ScriptText> texts;

    ScriptManager* construct();                              // the state with its libraries and the global "Sidecar"
    void destruct();
    ScriptText* new_text();                                  // empty; one of 22 goes when there are more
    ScriptWideText* new_wide_text();
    lua::State* lua_state() const { return guest::ptr<lua::State>(state); }
};
static_assert(sizeof(ScriptManager) == 0x14);
ScriptManager* create_script_manager();
void destroy_script_manager(ScriptManager*);                 // what the runtime calls at its end
ScriptManager* script_manager();                             // the one, made if there is none

// ---- the behavior
struct ScriptBehavior {
    addr table;
    Ptr<const uint32_t> script;                             // 0: the resource of the script; scripts read properties by offsets from here
    int32_t environment;                                    // a table of its own, in the registry of Lua

    ScriptBehavior* construct(const uint32_t* package_data, uint32_t);
    void destruct();
    void release();                                          // destructs and frees
    bool hear(Element*, ElementEvent*);                      // runs the script's part for this event; true ends the event
};
static_assert(sizeof(ScriptBehavior) == 0xc);
struct ScriptFactory {                                       // of the behaviors, registered at the runtime
    addr table;
    int32_t users;

    void add_user() { ++users; }
    void remove_user();                                      // frees itself after the last one
    ScriptBehavior* create(const uint32_t* package_data, uint32_t unused);
};
static_assert(sizeof(ScriptFactory) == 8);
int32_t start_scripts(void* allocator);                      // 0: the library's own memory

// ---- what scripts see: a table with the object as "__private__" and its functions
void push_element(lua::State*, Element*);
void push_registry(lua::State*, PropertyTree*);
void push_runtime(lua::State*, void* runtime);
void push_properties(lua::State*, const uint32_t* script);
void* private_of(lua::State*, int32_t argument);             // that object of the argument, 0 if it has none
void push_wide_text(lua::State*, const char16_t*);           // as a narrow one

// ---- errors, as the program words them; none of these comes back
int32_t script_error(lua::State*, const char* format, std::initializer_list<uint32_t> values = {}); // luaL_error
int32_t argument_error(lua::State*, int32_t argument, addr text);                                    // luaL_argerror
int32_t type_error(lua::State*, int32_t argument, addr type_name);                                   // luaL_typerror

// ---- the functions of scripts (lua_CFunction): the number of results
int32_t equals(lua::State*);
int32_t get_id(lua::State*);
int32_t get_index(lua::State*);
int32_t send(lua::State*);
int32_t post(lua::State*);
int32_t get_root_element(lua::State*);
int32_t get_parent(lua::State*);
int32_t get_num_children(lua::State*);
int32_t get_child_by_id(lua::State*);
int32_t get_child_by_position(lua::State*);
int32_t set_timer(lua::State*);
int32_t remove_timer(lua::State*);
int32_t add_child(lua::State*);
int32_t release_element(lua::State*);
int32_t set_visible(lua::State*);
int32_t set_property(lua::State*);
int32_t get_property(lua::State*);
int32_t get_string(lua::State*);
int32_t get_registry(lua::State*);

int32_t debug_print(lua::State*);
int32_t create_message(lua::State*);
int32_t as_integer(lua::State*);
int32_t as_float(lua::State*);
int32_t as_string(lua::State*);
int32_t set_integer(lua::State*);
int32_t set_float(lua::State*);
int32_t set_string(lua::State*);
int32_t set_wide_string(lua::State*);
int32_t set_string_buffer(lua::State*);
int32_t set_wide_string_buffer(lua::State*);

int32_t set_element(lua::State*);
int32_t as_wide_string(lua::State*);
int32_t as_element(lua::State*);

int32_t add_key(lua::State*);
int32_t delete_key(lua::State*);
int32_t get_num_sub_keys(lua::State*);
int32_t get_sub_key_name(lua::State*);
int32_t get_value(lua::State*);
int32_t set_value(lua::State*);
int32_t set_watch(lua::State*);
int32_t clear_watch(lua::State*);

int32_t as_property_integer(lua::State*);
int32_t as_property_float(lua::State*);
int32_t set_property_integer(lua::State*);
int32_t set_property_float(lua::State*);
int32_t set_property_string(lua::State*);
int32_t as_property_string(lua::State*);

std::span<const port::Binding> script_bindings();
} // namespace xmn::sidecar
