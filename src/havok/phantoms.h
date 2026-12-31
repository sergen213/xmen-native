#pragma once
#include "port/port.h"
#include <span>

// Areas and the lists of phantoms on our broad phase (havok/areas.h). Both tables belong to it and do not work without it.
namespace xmn::havok {
// Boxes going into the broad phase, moving in it and leaving it. It is ours and not part of the program's memory, so these are never compared.
std::span<const port::Binding> entry_bindings();
// What is told of pairs, the lists, a ray through an area and the agent of a trigger: they only work on the program's memory.
std::span<const port::Binding> list_bindings();

// ---- for the physics of our own (src/bodies): the same boxes and lists without Havok's world around them. `thing`: a body or a phantom
void box_in(guest::addr world, guest::addr thing);         // its box goes into the broad phase; the pairs that begin are told
void box_out(guest::addr world, guest::addr thing);
void boxes_moved(guest::addr world, std::span<const guest::addr> things); // in this order; all that ends is told before what begins
void judge_body(guest::addr world, guest::addr body);      // its filter has changed: the phantoms it overlaps look again
// Who makes the agent of an entry of a caching phantom's list; without one, Havok's dispatcher does.
void use_agents(guest::addr (*make)(guest::addr phantom, guest::addr other));
} // namespace xmn::havok
