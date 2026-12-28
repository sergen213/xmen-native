#pragma once
// Our version of Lua 5.0, file by file. The names of the original sources stand in parentheses.
#include "lua/object.h"

namespace xmn::lua {
// ---- memory (lmem.c)
void* reallocate(State*, void* block, uint32_t old_size, uint32_t size);           // luaM_realloc; without a State nothing is counted
void* grow_array(State*, void* block, int32_t* size, int32_t element, int32_t limit, const char* too_big); // luaM_growaux
template <class T> T* new_array(State* l, uint32_t count) { return static_cast<T*>(reallocate(l, nullptr, 0, count * uint32_t(sizeof(T)))); }
inline void free_block(State* l, void* block, uint32_t size) { reallocate(l, block, size, 0); }

// ---- strings and userdata (lstring.c)
void resize_string_table(State*, int32_t size);                                   // luaS_resize
void free_string_table(State*);                                                   // luaS_freeall
String* make_string(uint32_t hash, State*, const char* text, uint32_t length);    // newlstr
String* new_string(State*, const char* text, uint32_t length);                    // luaS_newlstr
String* new_string(State*, const char* text);                                     // luaS_new
Userdata* new_userdata(State*, uint32_t size);                                    // luaS_newudata

// ---- tables (ltable.c)
Node* number_position(Table*, Number);                                            // hashnum
Node* main_position(Table*, const Value* key);
void best_array_size(const int32_t* counts, int32_t total, int32_t* array, int32_t* hashed); // computesizes
void count_entries(const Table*, int32_t* array, int32_t* hashed);                // numuse
void set_array_size(Table*, int32_t size, State*);                                // setarrayvector
void set_node_count(Table*, State*, int32_t log_size);                            // setnodevector
Table* new_table(State*, int32_t array, int32_t log_size);                        // luaH_new
void free_table(State*, Table*);                                                  // luaH_free
Value* find_any(const Value* key, Table*);                                        // luaH_getany
Value* find_number(Table*, int32_t key);                                          // luaH_getnum
Value* find_string(Table*, const String* key);                                    // luaH_getstr
Value* find_in_table(Table*, const Value* key);                                   // luaH_get
Value* table_slot(State*, Table*, const Value* key);                              // luaH_set
Value* number_slot(State*, Table*, int32_t key);                                  // luaH_setnum
int32_t entry_index(const Value* key, Table*, State*);                            // luaH_index
int32_t next_entry(State*, Table*, Value* key);                                   // luaH_next
void resize_table(Table*, int32_t array_size, State*, int32_t log_size);          // luaH_resize
Value* new_key(State*, Table*, const Value* key);                                 // newkey

// ---- values and conversions (lobject.c, lvm.c)
int32_t log2_floor(uint32_t);                                                     // luaO_log2; -1 for 0
int32_t raw_equal(const Value*, const Value*);                                    // luaO_rawequalObj
int32_t text_to_number(const char* text, Number* result);                         // luaO_str2d
void push_text(const char* text, State*);                                         // pushstr
const char* push_formatted_list(State*, const char* format, const uint32_t* arguments); // luaO_pushvfstring, va_list of the program
void chunk_name(char* out, const char* source, int32_t size);                     // luaO_chunkid
const Value* to_number(const Value*, Value* converted);                           // luaV_tonumber
int32_t to_text(State*, Value*);                                                  // luaV_tostring, in place

// ---- functions and upvalues (lfunc.c)
CClosure* new_c_closure(State*, int32_t upvalues);                                // luaF_newCclosure
LClosure* new_lua_closure(State*, int32_t upvalues, const Value* globals);        // luaF_newLclosure
UpValue* find_upvalue(State*, Value* level);                                      // luaF_findupval
void close_upvalues(State*, Value* level);                                        // luaF_close
Proto* new_proto(State*);                                                         // luaF_newproto
void free_proto(State*, Proto*);                                                  // luaF_freeproto
void free_closure(State*, Closure*);                                              // luaF_freeclosure
const char* local_name(const Proto*, int32_t number, int32_t pc);                 // luaF_getlocalname

// ---- metamethods (ltm.c)
void create_tag_method_names(State*);                                             // luaT_init
const Value* tag_method(Table* events, TagMethod, const String* name);            // luaT_gettm
const Value* tag_method_of(State*, const Value*, TagMethod);                      // luaT_gettmbyobj
// gfasttm: asks the table only when it has not already said no.
inline const Value* fast_tag_method(const Global* g, Table* events, TagMethod event) {
    return events->flags & (1u << event) ? nullptr : tag_method(events, event, g->tag_method_names[event].get());
}

// ---- stacks and states (ldo.c, lstate.c)
void move_stack_pointers(State*, addr old_stack);                                 // correctstack
void resize_stack(State*, int32_t size);                                          // luaD_reallocstack
void resize_call_list(State*, int32_t size);                                      // luaD_reallocCI
void grow_stack(State*, int32_t needed);                                          // luaD_growstack
void check_stack(State*, int32_t needed);                                         // luaD_checkstack
void create_stack(State* thread, State* allocator);                               // stack_init
void open_parts(State*, void* unused);                                            // f_luaopen
State* new_state();                                                               // lua_open
void free_parts(State*);                                                          // close_state
void free_thread(State*, State* thread);                                          // luaE_freethread
void call_finalizers_protected(State*, void* unused);                             // callalluserdataGC
void close_state(State*);                                                         // lua_close

// ---- calls (ldo.c); errors.h has the protected call and the errors
struct Parse {                                             // SParser, on the program's stack while a chunk is loaded
    addr input;                                            // ZIO
    Buffer buffer;
    int32_t binary;
};
static_assert(sizeof(Parse) == 16);
void adjust_varargs(State*, addr base, int32_t fixed);
Value* precall(State*, Value* function);                                          // luaD_precall: nullptr for a function of the language
void postcall(State*, int32_t wanted, Value* first_result);                       // luaD_poscall
void call(State*, Value* function, int32_t wanted);                               // luaD_call
int32_t protected_call(State*, addr function, void* data, int32_t old_top, int32_t handler); // luaD_pcall; places as offsets
void restore_stack_limit(State*);
void set_error_object(int32_t status, Value* old_top, State*);                    // seterrorobj
void parse_chunk(State*, void* parse);                                            // f_parser
int32_t protected_parser(State*, addr input, int32_t binary);                     // luaD_protectedparser

// ---- virtual machine (lvm.c)
const Value* get_index(State*, const Value* object, Value* key, int32_t loop);    // luaV_gettable
const Value* index_table(State*, const Value* table, Value* key, int32_t loop);   // luaV_index: __index
void set_index(State*, const Value* object, Value* key, const Value* value);      // luaV_settable
int32_t less_than(State*, const Value*, const Value*);                            // luaV_lessthan
int32_t less_equal(const Value*, const Value*, State*);                           // luaV_lessequal: the operands come in registers
int32_t equal_values(State*, const Value*, const Value*);                         // luaV_equalval: of equal types
void concat(State*, int32_t total, int32_t last);                                 // luaV_concat
Value* execute(State*);                                                           // luaV_execute

// ---- collector (lgc.c)
struct Collection {                                        // GCState
    Ptr<Object> to_traverse;
    Ptr<Object> weak_keys, weak_values, weak_both;         // tables, linked through their gray field
    Ptr<Global> global;
};
static_assert(sizeof(Collection) == 20);
void link_object(State*, Object*, Type);                                          // luaC_link
void mark_object(Object*, Collection*);                                           // reallymarkobject
void separate_userdata(State*);                                                   // luaC_separateudata
void traverse_table(Table*, Collection*);
void traverse_proto(Proto*, Collection*);
void traverse_closure(Closure*, Collection*);
void traverse_stack(State* thread, Collection*);
void propagate_marks(Collection*);
void clear_keys(Object* weak_tables);                                             // cleartablekeys
void clear_values(Object* weak_tables);                                           // cleartablevalues
void free_object(Object*, State*);                                                // freeobj
int32_t sweep_list(Ptr<Object>* list, State*, int32_t limit);                     // returns how many were freed
void sweep_strings(State*, int32_t limit);
void shrink_buffers(State*);                                                      // checkSizes
void call_finalizers(State*);                                                     // luaC_callGCTM
void sweep(State*, int32_t all);                                                  // luaC_sweep
void mark_roots(State*, Collection*);                                             // markroot
void mark_all(State*);                                                            // mark
void collect_garbage(State*);                                                     // luaC_collectgarbage
}
