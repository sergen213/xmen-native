#pragma once
// lzio.c and lundump.c: a chunk of 32-bit Lua 5.0 code, as the packages of the game hold it, read through a reader function.
#include "lua/object.h"

namespace xmn::lua {
struct Input {                                             // ZIO
    uint32_t left;                                         // bytes of the piece that are not read yet
    addr next;
    addr reader;                                           // const char* reader(State*, void* data, size_t* size), code of the program
    addr data;
    addr name;
};
static_assert(sizeof(Input) == 20);
inline constexpr int32_t kEndOfInput = -1;

void init_input(Input*, addr reader, addr data, addr name);                       // luaZ_init
int32_t fill_input(Input*);                                                       // luaZ_fill: the first byte of the next piece
int32_t look_ahead(Input*);                                                       // luaZ_lookahead
int32_t read_input(Input*, void* to, uint32_t size);                              // luaZ_read: how many bytes are missing
char* open_space(State*, Buffer*, uint32_t size);                                 // luaZ_openspace

struct LoadState {
    Ptr<State> l;
    Ptr<Input> input;
    Ptr<Buffer> buffer;
    uint32_t swap;                                         // the other byte order
    addr name;
};
static_assert(sizeof(LoadState) == 20);

void load_block(uint32_t size, void* to, LoadState*);
void load_vector(uint32_t count, void* to, LoadState*, uint32_t size);
String* load_string(LoadState*);
void load_code(LoadState*, Proto*);
void load_locals(LoadState*, Proto*);
void load_lines(LoadState*, Proto*);
void load_upvalue_names(LoadState*, Proto*);
void load_constants(LoadState*, Proto*);
Proto* load_function(LoadState*, String* source);
void load_signature(LoadState*);
void test_size(uint32_t size, LoadState*, addr what);
void load_header(LoadState*);
Proto* undump(State*, Input*, Buffer*);                                           // luaU_undump
}
