#pragma once
// The handlers that compare our shapes beside Havok's (own_bindings_shapes.cpp puts them in place of its functions).
#include "runtime/guest.h"

namespace xmn::bodies::compare {
void sphere(guest::Call&), box(guest::Call&), capsule(guest::Call&), cylinder(guest::Call&), points(guest::Call&), shifted(guest::Call&), placed(guest::Call&),
    transform(guest::Call&), list(guest::Call&), mesh(guest::Call&), tree(guest::Call&), add_part_to(guest::Call&);
void bounds_of(guest::Call&), ray_of(guest::Call&), points_asked(guest::Call&), query(guest::Call&);
void start();
void write(const char* path);                              // appends one line for each kind
} // namespace xmn::bodies::compare
