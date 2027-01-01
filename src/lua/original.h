#pragma once
// What the rewritten part of Lua still calls in the original program.
#include "image/start.h"
#include "lua/object.h"
#include "port/port.h"

namespace xmn::lua::original {
template <class Signature> constexpr auto plain(addr at) { return port::Original<Signature>{"xmen", at, port::Convention::Cdecl}; }

inline Value* nil_value() { return guest::ptr<Value>(0x7f54c8); }          // luaO_nilobject, a constant {nil, 0}
inline const addr kPanic = 0x6d6400;                                         // the panic function of a new state: an empty one


// Texts of the original that original code reads.
inline const image::Text kNumberFormat{0x7f53e8, "%.5g"};                                  // "%.5g"
inline const image::Text kBlockTooBig{0x7f5760, "memory allocation error: block too big"};
inline const image::Text kIndexIsNil{0x7f5608, "table index is nil"};
inline const image::Text kIndexIsNan{0x7f55f4, "table index is NaN"};
inline const image::Text kTableOverflow{0x7f55e4, "table overflow"};
inline const image::Text kInvalidNextKey{0x7f561c, "invalid key for `next'"};
inline const image::Text kCallText{0x7e3508, "call"};
inline const image::Text kIndexText{0x7fc2d0, "index"};
inline const image::Text kStackOverflow{0x7f52dc, "stack overflow"};
inline const image::Text kCStackOverflow{0x7f52ec, "C stack overflow"};
inline const image::Text kStringTooLong{0x7f5418, "string size overflow"};
inline const image::Text kLoopInGet{0x7f53f0, "loop in gettable"};
inline const image::Text kLoopInSet{0x7f5404, "loop in settable"};
inline const image::Text kPowIsNoFunction{0x7f5430, "`__pow' (`^' operator) is not a function"};
inline const image::Text kForStart{0x7f54a0, "`for' initial value must be a number"};
inline const image::Text kForLimit{0x7f5480, "`for' limit must be a number"};
inline const image::Text kForStep{0x7f5464, "`for' step must be a number"};

inline const image::Text kConcatenate{0x7f56f8, "concatenate"}; // operations in the messages about types
inline const image::Text kPerformArithmeticOn{0x7f5704, "perform arithmetic on"};


// Messages of the loader of bytecode, and the names of the sizes that it checks.
inline const image::Text kNotAFunction{0x7f568c, "value for `lua_getinfo' is not a function"};
inline const image::Text kBinaryString{0x7f5cd4, "binary string"};
inline const image::Text kUnexpectedEnd{0x7f5b48, "unexpected end of file in %s"};
inline const image::Text kBadInteger{0x7f5b68, "bad integer in %s"};
inline const image::Text kBadUpvalueCount{0x7f5b7c, "bad nupvalues in %s: read %d; expected %d"};
inline const image::Text kBadConstant{0x7f5ba8, "bad constant type (%d) in %s"};
inline const image::Text kBadCode{0x7f5bc8, "bad code in %s"};
inline const image::Text kBadSignature{0x7f5bd8, "bad signature in %s"};
inline const image::Text kSizeMismatch{0x7f5bec, "virtual machine mismatch in %s: size of %s is %d but read %d"};
inline const image::Text kBadNumberFormat{0x7f5c2c, "unknown number format in %s"};
inline const image::Text kTooOld{0x7f5c64, "%s too old: read version %d.%d; expected at least %d.%d"};
inline const image::Text kTooNew{0x7f5c9c, "%s too new: read version %d.%d; expected at most %d.%d"};
inline constexpr addr kNameInt = 0x7ea508, kNameInstruction = 0x7ab918, kNameA = 0x62f9de, kNameB = 0x667b74, kNameC = 0x570090, kNameNumber = 0x7f5479;
inline const image::Text kNameSize{0x7f5c5c, "size_t"};
inline const image::Text kNameOp{0x7f5c4c, "OP"};

// Texts that the debug functions and lua_load hand to code of the program. Never our own copies: the heap of the game must see the
// same allocations.
inline constexpr addr kEmptyText = 0x7f7c8a;
inline const image::Text kQuestionMark{0x7fe314, "?"};
inline const image::Text kSourceOfC{0x7f5648, "=[C]"};
inline const image::Text kWhatC{0x7e04dc, "C"};
inline const image::Text kWhatMain{0x7f5640, "main"};
inline constexpr addr kWhatLua = 0x7d0a40;
inline const image::Text kWhatTail{0x7f5650, "tail"};
inline const image::Text kSourceOfTail{0x7f5658, "=(tail call)"};
inline const image::Text kLocal{0x7f5678, "local"};
inline const image::Text kGlobal{0x7f5670, "global"};
inline const image::Text kField{0x7f5668, "field"};
inline const image::Text kMethod{0x7fc348, "method"};
inline const image::Text kNoValue{0x7f4dac, "no value"};
inline const addr kTypeNames = 0x7f5300;                                     // luaT_typenames: an array of pointers

// The libraries: tables of names and functions, and what stays code of the program.
inline const addr kTableFunctions = 0x7f4e48, kMathFunctions = 0x7f4f20, kStringFunctions = 0x7f5050;
inline const addr kPowFunction = 0x720f30;                                   // math_pow, which open_math puts into the globals
inline const addr kGfindNext = 0x722390;                                     // the function that string.gfind returns

// The C library of the program ends the process.
}
