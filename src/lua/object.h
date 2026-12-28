#pragma once
// The script machine of the menus is Lua 5.0 (MIT licence, see THIRD_PARTY_NOTICES.md), built for 32 bits with numbers as 4-byte floats.
// These are its objects as the program lays them out. Original code still reads and writes them, so sizes and places are fixed.
#include "runtime/guest.h"
#include <cstddef>
#include <cstdint>

namespace xmn::lua {
using guest::addr;
using guest::Ptr;
using Number = float;                                      // lua_Number

template <class T> Ptr<T> ptr_to(const T* p) { return {guest::to_guest(p)}; } // p is memory of the game or null

enum Type : int32_t {
    kNone = -1,                                            // also the key of an entry that the collector removed
    kNil = 0, kBoolean, kLightUserdata, kNumber, kString, kTable, kFunction, kUserdata, kThread, kProto, kUpValue
};

// What every object that the collector frees begins with (GCObject).
struct Object {
    Ptr<Object> next;                                      // in the list that holds it
    uint8_t type;
    uint8_t marked;                                        // bits of the collector: kMarked, weak keys and values, kFixed
};
inline constexpr uint8_t kMarked = 1 << 0;                 // reached in this collection; open upvalues keep it
inline constexpr uint8_t kUnfinalized = 1 << 1;            // userdata: its __gc has not run yet
inline constexpr uint8_t kWeakKeys = 1 << 1, kWeakValues = 1 << 2; // tables, set while they are collected
inline constexpr uint8_t kFixed = 1 << 4;                  // strings that are never freed

struct String;
struct Table;
struct Closure;
struct Userdata;
struct State;

// A value of the language (TObject).
struct Value {
    Type type;
    union {
        addr object;                                       // string, table, function, userdata, thread
        addr pointer;                                      // light userdata
        uint32_t boolean;
        Number number;
    };

    bool is_nil() const { return type == kNil; }
    bool is_collectable() const { return type >= kString; }
    Object* gc() const { return guest::ptr<Object>(object); }
    String* string() const { return guest::ptr<String>(object); }
    Table* table() const { return guest::ptr<Table>(object); }
    Userdata* userdata() const { return guest::ptr<Userdata>(object); }
    void set_nil() { type = kNil; }
    void set_number(Number n) { type = kNumber; number = n; }
    void set_object(Type t, const void* o) { type = t; object = guest::to_guest(o); }
};
static_assert(sizeof(Value) == 8 && offsetof(Value, object) == 4);

struct String {                                            // TString; the text and a zero follow
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    uint8_t reserved;                                      // number of the reserved word of the language, or 0
    uint32_t hash;
    uint32_t length;

    char* text() { return reinterpret_cast<char*>(this + 1); }
    const char* text() const { return reinterpret_cast<const char*>(this + 1); }
};
static_assert(sizeof(String) == 16 && offsetof(String, hash) == 8);

struct Userdata {                                          // Udata; the block of the program follows
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    Ptr<Table> metatable;
    uint32_t length;
};
static_assert(sizeof(Userdata) == 16 && offsetof(Userdata, metatable) == 8);

struct Node {                                              // one entry of the hash part of a table
    Value key;
    Value value;
    Ptr<Node> next;                                        // the next entry with the same main position
};
static_assert(sizeof(Node) == 20 && offsetof(Node, next) == 16);

struct Table {
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    uint8_t flags;                                         // bit n: the table has no metamethod n, asked before
    uint8_t log_size;                                      // log2 of the number of nodes
    Ptr<Table> metatable;
    Ptr<Value> array;                                      // values of the keys 1 to array_size
    Ptr<Node> nodes;
    Ptr<Node> first_free;                                  // no node behind this one is free
    Ptr<Object> gray;                                      // next object to traverse (gclist)
    int32_t array_size;

    int32_t node_count() const { return int32_t(1u << (log_size & 31)); }
};
static_assert(sizeof(Table) == 32 && offsetof(Table, nodes) == 16 && offsetof(Table, array_size) == 28);

struct LocalName {                                         // LocVar
    Ptr<String> name;
    int32_t start, end;                                    // first instruction where it lives, first where it is gone
};
static_assert(sizeof(LocalName) == 12);

struct Proto {                                             // the code of a function
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    Ptr<Value> constants;
    Ptr<uint32_t> code;
    Ptr<Ptr<Proto>> protos;                                // of the functions defined inside
    Ptr<int32_t> lines;                                    // line of each instruction
    Ptr<LocalName> locals;
    Ptr<Ptr<String>> upvalue_names;
    Ptr<String> source;
    int32_t upvalue_name_count, constant_count, code_count, line_count, proto_count, local_count;
    int32_t line_defined;
    Ptr<Object> gray;
    uint8_t upvalue_count, parameter_count, is_vararg, max_stack;
};
static_assert(sizeof(Proto) == 72 && offsetof(Proto, source) == 32 && offsetof(Proto, gray) == 64 && offsetof(Proto, upvalue_count) == 68);

struct UpValue {
    Ptr<Object> next;                                      // open ones: the list of the thread, highest stack place first
    uint8_t type;
    uint8_t marked;
    Ptr<Value> value;                                      // the stack place, or closed
    Value closed;
};
static_assert(sizeof(UpValue) == 20 && offsetof(UpValue, closed) == 12);

struct Closure {                                           // what both kinds of function begin with
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    uint8_t is_c;
    uint8_t upvalue_count;
    Ptr<Object> gray;
};
struct CClosure : Closure {
    addr function;                                         // lua_CFunction
    Value* upvalues() { return reinterpret_cast<Value*>(this + 1); }
};
struct LClosure : Closure {
    Ptr<Proto> proto;
    Value globals;
    Ptr<UpValue>* upvalues() { return reinterpret_cast<Ptr<UpValue>*>(this + 1); }
};
static_assert(sizeof(Closure) == 12 && sizeof(CClosure) == 16 && sizeof(LClosure) == 24);

enum CallState : int32_t { kIsC = 1 << 0, kHasFrame = 1 << 1, kCalling = 1 << 2, kSavedPc = 1 << 3, kYield = 1 << 4 };
struct CallInfo {
    Ptr<Value> base, top;
    int32_t state;                                         // CallState
    Ptr<uint32_t> saved_pc;
    addr pc;
    int32_t tail_calls;
};
static_assert(sizeof(CallInfo) == 24 && offsetof(CallInfo, state) == 8);

inline constexpr int32_t kTagMethods = 15;                 // TM_N
enum TagMethod : int32_t { kIndex, kNewIndex, kGc, kMode, kEq, kAdd, kSub, kMul, kDiv, kPow, kUnm, kLt, kLe, kConcat, kCall };

struct StringTable {
    Ptr<Ptr<Object>> buckets;
    uint32_t count;
    int32_t size;                                          // a power of two
};
struct Buffer {                                            // Mbuffer
    addr text;
    uint32_t size;
};

struct Global {                                            // global_State
    StringTable strings;
    Ptr<Object> objects;                                   // all but strings and userdata (rootgc)
    Ptr<Object> userdata;                                  // rootudata
    Ptr<Object> to_finalize;                               // userdata whose __gc has to run (tmudata)
    Buffer buffer;
    uint32_t threshold;                                    // collect when bytes reaches it
    uint32_t bytes;                                        // allocated
    addr panic;
    Value registry;
    Value default_metatable;
    Ptr<State> main_thread;
    Node empty_node;                                       // the hash part of every table without one (dummynode)
    Ptr<String> tag_method_names[kTagMethods];
};
static_assert(sizeof(Global) == 144 && offsetof(Global, registry) == 44 && offsetof(Global, empty_node) == 64 && offsetof(Global, tag_method_names) == 84);

struct State {                                             // lua_State, one thread
    Ptr<Object> next;
    uint8_t type;
    uint8_t marked;
    Ptr<Value> top;                                        // first free place
    Ptr<Value> base;                                       // of the running function
    Ptr<Global> global;
    Ptr<CallInfo> ci;                                      // of the running function
    Ptr<Value> stack_last;
    Ptr<Value> stack;
    int32_t stack_size;
    Ptr<CallInfo> end_ci;
    Ptr<CallInfo> base_ci;
    uint16_t size_ci;
    uint16_t c_calls;
    uint8_t hook_mask;
    uint8_t allow_hook;
    uint8_t hook_init;
    int32_t base_hook_count;
    int32_t hook_count;
    addr hook;
    Value globals;
    Ptr<Object> open_upvalues;
    Ptr<Object> gray;
    addr error_jump;                                       // lua_longjmp of the innermost protected call
    int32_t error_function;                                // its place on the stack, 0 without one
};
static_assert(sizeof(State) == 88 && offsetof(State, global) == 16 && offsetof(State, size_ci) == 44 && offsetof(State, allow_hook) == 49);
static_assert(offsetof(State, globals) == 64 && offsetof(State, open_upvalues) == 72 && offsetof(State, error_jump) == 80);

inline constexpr int32_t kExtraStack = 5;                  // places behind stack_last
inline constexpr int32_t kFirstStack = 2 * 20;             // BASIC_STACK_SIZE
inline constexpr int32_t kFirstCalls = 8;                  // BASIC_CI_SIZE
inline constexpr int32_t kMinStack = 20;                   // LUA_MINSTACK
}
