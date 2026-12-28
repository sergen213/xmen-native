#pragma once
// ldebug.c, what asks about running functions and checks loaded code.
#include "lua/object.h"

namespace xmn::lua {
struct Info {                                              // lua_Debug
    int32_t event;
    addr name, name_what, what, source;
    int32_t current_line, upvalue_count, line_defined;
    char short_source[60];
    int32_t ci;                                            // of the function, counted from the first; 0 for a lost tail call
};
static_assert(sizeof(Info) == 96 && offsetof(Info, short_source) == 32 && offsetof(Info, ci) == 92);

int32_t current_line(CallInfo*);                                                  // currentline
int32_t get_stack(State*, int32_t level, Info*);                                  // lua_getstack
void function_info(const Value* function, Info*);                                 // funcinfo
const char* global_name(const Value* value, State*);                              // travglobals
void tail_call_info(Info*, State*);                                               // info_tailcall
addr object_name(int32_t stack_place, CallInfo*, addr* name);                     // getobjname: the kind, or 0
addr function_name(CallInfo*, addr* name);                                        // getfuncname
int32_t function_details(State*, const char* what, Info*, const Value* function, CallInfo*); // auxgetinfo
int32_t get_info(State*, const char* what, Info*);                                // lua_getinfo

int32_t check_open_result(const Proto*, int32_t pc);                              // checkopenop
int32_t check_operand(int32_t operand, const Proto*);                             // checkRK
uint32_t run_symbolically(const Proto*, int32_t last_pc, int32_t reg);            // luaG_symbexec
int32_t check_code(const Proto*);                                                 // luaG_checkcode

void create_reserved_words(State*);                                               // luaX_init
}
