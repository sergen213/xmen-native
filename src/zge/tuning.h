#pragma once
// Tuning values: named numbers of the program that Tuning.xml may change. All of them are objects that register themselves at the start.
#include "zge/string.h"
#include "zge/xml.h"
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
struct LoadedTuning : TuningVariable { String own_name; }; // of a file that was read before its variable came
static_assert(sizeof(LoadedTuning) == 0x68);
struct TuningTable;                                     // only its virtual functions are known

TuningVariable* create(TuningVariable*, TuningKind, const char* name, const TuningRange&, TuningTable*); // table 0: not registered
void forget(TuningVariable*);                           // the destructor; it stays registered
TuningVariable* delete_tuning(TuningVariable*, uint32_t release);       // destructors of the tables; release & 1: the memory too
TuningVariable* delete_loaded_tuning(LoadedTuning*, uint32_t release);
// The functions of the tables that the developers' menu of tuning values uses. A text is a line of Tuning.xml or the value alone.
char* describe_float(const TuningVariable*);
char* describe_unsigned(const TuningVariable*);
char* describe_signed(const TuningVariable*);
char* describe_bool(const TuningVariable*);
void raise_float(TuningVariable*, float steps);
void lower_float(TuningVariable*, float steps);
void raise_unsigned(TuningVariable*, float steps);
void lower_unsigned(TuningVariable*, float steps);
void raise_signed(TuningVariable*, float steps);
void lower_signed(TuningVariable*, float steps);
void set_true(TuningVariable*, float);
void set_false(TuningVariable*, float);
char* float_text(const TuningVariable*);
char* whole_text(const TuningVariable*);                // unsigned and signed
const char* bool_text(const TuningVariable*);
// The first of the table's variables from `start` on whose name begins so (case does not count); 0 and *found -1 if none does.
TuningVariable* find_starting(TuningTable*, const char* prefix, int32_t start, int32_t* found);
void set(TuningVariable*, const TuningVariable* from);  // from: always with float numbers
void set_unsigned(TuningVariable*, const TuningVariable* from);
void set_signed(TuningVariable*, const TuningVariable* from);
void set_bool(TuningVariable*, const TuningVariable* from);
void add(TuningTable*, TuningVariable*);                // takes the numbers that were loaded for this name
TuningVariable* find(TuningTable*, const char* name);   // 0 if there is none
int load(TuningTable*, const char* path, uint32_t* error); // always 1, and error 0
int read_group(TuningTable*, XmlDocument*, const String* group, uint32_t* error); // always 1
} // namespace xmn::zge
