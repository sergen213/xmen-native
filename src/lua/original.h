#pragma once
// What the rewritten part of Lua still calls in the original program.
#include "lua/object.h"
#include "port/port.h"

namespace xmn::lua::original {
template <class Signature> constexpr auto plain(addr at) { return port::Original<Signature>{"xmen", at, port::Convention::Cdecl}; }

inline Value* nil_value() { return guest::ptr<Value>(0x7f54c8); }          // luaO_nilobject, a constant {nil, 0}
inline const addr kPanic = 0x6d6400;                                         // the panic function of a new state: an empty one

// The allocator of Sidecar (0x71a150, 0x71a180): 0 when there is no memory.
inline constexpr auto allocate = plain<void*(void* block, uint32_t size)>(0x71a150);
inline constexpr auto release = plain<void(void* block)>(0x71a180);

// Texts of the original that original code reads.
inline const addr kNumberFormat = 0x7f53e8;                                  // "%.5g"
inline const addr kBlockTooBig = 0x7f5760, kIndexIsNil = 0x7f5608, kIndexIsNan = 0x7f55f4, kTableOverflow = 0x7f55e4, kInvalidNextKey = 0x7f561c;

// Errors leave with longjmp (ldo.c, ldebug.c): these do not return.
inline constexpr auto throw_status = plain<void(State*, int32_t status)>(0x722d80);      // luaD_throw
inline constexpr auto run_error = plain<void(State*, addr text)>(0x728770);              // luaG_runerror, texts without %
inline constexpr auto run_protected = plain<int32_t(State*, addr function, void* data)>(0x722dc0); // luaD_rawrunprotected

inline constexpr auto call_function = plain<void(State*, Value* function, int32_t results)>(0x7234f0); // luaD_call
inline constexpr auto concatenate = plain<void(State*, int32_t total, int32_t last)>(0x724af0);        // luaV_concat
inline constexpr auto create_reserved_words = plain<void(State*)>(0x728bd0);                           // luaX_init

// The program's own C library: rounding and locale are its own.
inline constexpr auto print_number = plain<int32_t(char* to, addr format, double)>(0x775a86);          // sprintf
inline constexpr auto read_number = plain<long double(const char* text, Ptr<char>* end)>(0x776094);    // strtod
inline constexpr auto is_space = plain<int32_t(int32_t)>(0x776028);                                    // isspace
}
