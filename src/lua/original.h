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
inline const addr kCallText = 0x7e3508, kIndexText = 0x7fc2d0, kStackOverflow = 0x7f52dc, kCStackOverflow = 0x7f52ec, kStringTooLong = 0x7f5418;
inline const addr kLoopInGet = 0x7f53f0, kLoopInSet = 0x7f5404, kPowIsNoFunction = 0x7f5430, kForStart = 0x7f54a0, kForLimit = 0x7f5480, kForStep = 0x7f5464;

// Functions that raise: called with guarded_call.
inline const addr kRunErrorFunction = 0x728770;                              // luaG_runerror, texts without %
inline const addr kTypeError = 0x728990, kConcatError = 0x728a20, kArithmeticError = 0x728a40, kOrderError = 0x728a80;
inline const addr kCallHook = 0x723000;                                      // luaD_callhook; nothing sets a hook
inline const addr kParser = 0x72cd00;                                        // luaY_parser(L, input, buffer): not rewritten
inline constexpr port::OriginalAt<void(State*), port::At::None, port::At::Edi> trace_execution{0x7243b0}; // traceexec


// Messages of the loader of bytecode, and the names of the sizes that it checks.
inline const addr kNotAFunction = 0x7f568c, kBinaryString = 0x7f5cd4;
inline const addr kUnexpectedEnd = 0x7f5b48, kBadInteger = 0x7f5b68, kBadUpvalueCount = 0x7f5b7c, kBadConstant = 0x7f5ba8, kBadCode = 0x7f5bc8;
inline const addr kBadSignature = 0x7f5bd8, kSizeMismatch = 0x7f5bec, kBadNumberFormat = 0x7f5c2c, kTooOld = 0x7f5c64, kTooNew = 0x7f5c9c;
inline const addr kNameInt = 0x7ea508, kNameSize = 0x7f5c5c, kNameInstruction = 0x7ab918, kNameOp = 0x7f5c4c, kNameA = 0x62f9de, kNameB = 0x667b74, kNameC = 0x570090, kNameNumber = 0x7f5479;

// Texts that the debug functions and lua_load hand to code of the program. Never our own copies: the heap of the game must see the
// same allocations.
inline const addr kEmptyText = 0x7f7c8a, kQuestionMark = 0x7fe314, kSourceOfC = 0x7f5648, kWhatC = 0x7e04dc, kWhatMain = 0x7f5640;
inline const addr kWhatLua = 0x7d0a40, kWhatTail = 0x7f5650, kSourceOfTail = 0x7f5658, kLocal = 0x7f5678, kGlobal = 0x7f5670;
inline const addr kField = 0x7f5668, kMethod = 0x7fc348, kNoValue = 0x7f4dac;
inline const addr kTypeNames = 0x7f5300;                                     // luaT_typenames: an array of pointers

// The libraries: tables of names and functions, and what stays code of the program.
inline const addr kTableFunctions = 0x7f4e48, kMathFunctions = 0x7f4f20, kStringFunctions = 0x7f5050;
inline const addr kPowFunction = 0x720f30;                                   // math_pow
inline const addr kArgumentTypeError = 0x71ff00;                             // luaL_typerror(L, argument, type)

// The program's own C library: rounding, locale and collation are its own.
inline constexpr auto collate = plain<int32_t(const char*, const char*)>(0x77608e);                    // strcoll
inline constexpr auto exit_program = plain<void(int32_t)>(0x775ae6);                                   // exit
inline constexpr auto print_number = plain<int32_t(char* to, addr format, double)>(0x775a86);          // sprintf
inline constexpr auto read_number = plain<long double(const char* text, Ptr<char>* end)>(0x776094);    // strtod
inline constexpr auto print_whole = plain<int32_t(addr to, addr format, uint32_t)>(0x775a86);          // sprintf, one word
inline constexpr auto print_double = plain<int32_t(addr to, addr format, double)>(0x775a86);
inline constexpr auto floor_number = plain<double(double)>(0x775a0a);                                  // floor
inline constexpr auto is_digit = plain<int32_t(int32_t)>(0x775dde);
inline constexpr auto is_space = plain<int32_t(int32_t)>(0x776028);                                    // isspace
}
