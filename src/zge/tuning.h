#pragma once
// Tuning values: named numbers of the program that Tuning.xml may change. All of them are objects that register themselves at the start.
#include "zge/callback.h"
#include <bit>

namespace xmn::zge {
enum class TuningKind : uint8_t { Float, Unsigned, Signed, Bool };
struct Number {                                         // of any kind, 4 bytes
    uint32_t bits;
    constexpr Number(float v) : bits(std::bit_cast<uint32_t>(v)) {}
    constexpr Number(int v) : bits(uint32_t(v)) {}
    constexpr Number(uint32_t v) : bits(v) {}
};
struct TuningRange { Number value = 0, low = 0, high = 0, step = 0; };
struct TuningVariable {
    addr table;                                         // virtual functions; says the kind
    Ptr<const char> name;                               // "Group.Sub group.Name"
    TuningRange number;                                 // a Bool has only the first byte of it, and other objects follow
};
static_assert(sizeof(TuningVariable) == 0x18);
struct TuningTable;

TuningVariable* create(TuningVariable*, TuningKind, const char* name, const TuningRange&, TuningTable*); // table 0: not registered
void forget(TuningVariable*);                           // the destructor; it stays registered
} // namespace xmn::zge
