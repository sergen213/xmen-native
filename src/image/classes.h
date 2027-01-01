#pragma once
// The classes of the original's objects as the declared class tables state them (image/start.h). Without the program (XMN_IMAGE=own) no
// type information stands in game memory: casts and the diagnostics that ask for an object's class are answered from here.
#include "runtime/guest.h"
#include <cstdint>
#include <string_view>
#include <vector>

namespace xmn::image {
using guest::addr;
struct Table;

// Where casts and class questions are answered from. Compare: from the program, and each cast is checked against the declarations.
enum class Classes { Program, Own, Compare };
void use_classes(Classes);
Classes classes();

// A class and its bases in the order of the compiler's list of bases: each base followed by its own. The first is the class itself.
struct Part { const char* name; int32_t offset; uint32_t inside; };
struct Class {
    const Table* table;
    std::vector<Part> parts;
};
const Class* class_of(addr table);                  // the class of objects with this table; nullptr: not declared, or without a type
std::string_view plain_name(const char* decorated); // ".?AVxmenTrigger@@" -> "xmenTrigger"

// __RTDynamicCast: the object as the type at `to`, seen as the type at `from`; nullptr if it is none. Without a declaration for the
// object's class or for one of the two types the program stops and names them.
void* cast(void* object, addr from, addr to);
void compare_cast(void* object, addr from, addr to, void* answer); // XMN_IMAGE=compare: answer is the program's
void report_casts();                                // XMN_IMAGE=compare: what was compared and what is not declared yet
} // namespace xmn::image
