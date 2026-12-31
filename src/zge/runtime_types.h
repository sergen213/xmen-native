#pragma once
// Visual C++ run-time type information of the original's objects, read as msvcr71 reads it: __RTtypeid, __RTDynamicCast and type_info::name.
#include "runtime/guest.h"

namespace xmn::zge {
guest::addr type_of(const void* object);                // the type_info of the class of the object
// The object as a `to`, by a pointer of the class `from`; nullptr if it is none, or without an object.
void* dynamic_cast_to(void* object, guest::addr from, guest::addr to);
// "class Name" of a type_info, which remembers the text in the C library's heap. For classes without template arguments.
const char* type_name(guest::addr type);
} // namespace xmn::zge
