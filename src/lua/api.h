#pragma once
// The interface that the program (Sidecar and the bindings of its menus) calls: lapi.c, lauxlib.c and the library functions in use.
#include "lua/loader.h"

namespace xmn::lua::api {
inline constexpr int32_t kRegistry = -10000, kGlobals = -10001; // places that are no stack index

Value* pseudo(State*, int32_t index);                                             // the place of an index that is not above 0
int32_t get_top(State*);
void set_top(State*, int32_t index);
void insert(State*, int32_t index);
void push_value(State*, int32_t index);
int32_t type_of(State*, int32_t index);
int32_t is_number(State*, int32_t index);
int32_t is_string(State*, int32_t index);
Number to_number(State*, int32_t index);
int32_t to_boolean(State*, int32_t index);
const char* to_string(State*, int32_t index);
uint32_t string_length(State*, int32_t index);
void* to_userdata(State*, int32_t index);
void push_nil(State*);
void push_number(State*, Number);
void push_lstring(State*, const char* text, uint32_t length);
void push_string(State*, const char* text);
const char* push_formatted_list(State*, const char* format, const uint32_t* arguments); // lua_pushvfstring
void push_closure(State*, addr function, int32_t upvalues);
void push_boolean(State*, int32_t value);
void push_light_userdata(State*, addr pointer);
void get_table(State*, int32_t index);
void raw_get(State*, int32_t index);
void raw_get_at(State*, int32_t index, int32_t key);
void new_table(State*);
void get_environment(State*, int32_t index);
void set_table(State*, int32_t index);
void raw_set(State*, int32_t index);
void raw_set_at(State*, int32_t index, int32_t key);
int32_t set_metatable(State*, int32_t index);
void call_protected(State*, void* call);                                          // f_Ccall
int32_t protected_call(State*, int32_t arguments, int32_t results, int32_t handler); // lua_pcall
int32_t load(State*, addr reader, addr data, addr name);                          // lua_load
void set_collect_threshold(State*, uint32_t kilobytes);
void error(State*);                                                               // lua_error: does not return
void concat_top(State*, int32_t count);
void* new_userdata_block(State*, uint32_t size);

// ---- auxiliary library
struct Buffer {                                            // luaL_Buffer
    Ptr<char> next;
    int32_t level;                                         // parts on the stack
    Ptr<State> l;
    char text[512];
};
static_assert(sizeof(Buffer) == 524);
struct Chunk {                                             // LoadS: a chunk in memory
    addr text;
    uint32_t size;
};
const char* read_chunk(State*, Chunk*, uint32_t* size);                           // getS
int32_t load_buffer(State*, const char* text, uint32_t size, const char* name);   // luaL_loadbuffer
void where(State*, int32_t level);                                                // luaL_where
void open_library(State*, const char* name, const addr* functions, int32_t upvalues); // luaL_openlib
void get_size_table(State*);                                                      // getsizes
void set_length(State*, int32_t table, int32_t length);                           // luaL_setn
int32_t get_length(State*, int32_t table);                                        // luaL_getn
void buffer_add(Buffer*, const char* text, uint32_t length);                      // luaL_addlstring
void buffer_result(Buffer*);                                                      // luaL_pushresult
void buffer_start(State*, Buffer*);                                               // luaL_buffinit
int32_t make_reference(State*, int32_t table);                                    // luaL_ref
void drop_reference(State*, int32_t table, int32_t reference);                    // luaL_unref
void check_type(State*, int32_t argument, int32_t type);
const char* check_lstring(State*, int32_t argument, uint32_t* length);
Number check_number(State*, int32_t argument);
Number optional_number(State*, int32_t argument, Number otherwise);

// ---- library functions that the game's scripts call
int32_t table_count(State*);                                                      // table.getn
int32_t table_insert(State*);                                                     // table.insert
int32_t open_table(State*);
int32_t math_floor(State*);
int32_t math_min(State*);
int32_t open_math(State*);
int32_t string_length_function(State*);                                           // string.len
int32_t string_byte(State*);
const char* scan_format(const char* format, State*, char* form, int32_t* has_precision);
int32_t string_format(State*);
int32_t open_string(State*);
}
