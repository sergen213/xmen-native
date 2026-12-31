#pragma once
// Our joints and ragdolls beside Havok's (XMN_RAGDOLL_COMPARE=FILE, together with XMN_BODY_COMPARE, whose bodies and worlds they join). Each call
// that makes, changes or ends joint data, a joint or a ragdoll is made on ours too and every field of the records is compared after it. Havok's
// records are only read.
#include "port/port.h"
#include "zge/rotations.h"
#include <span>

namespace xmn::bodies::ragdolls {
std::span<const port::Binding> bindings();                 // of Havok's functions, each watched and then run
// Around the move of a body's frame, which the rewrite makes itself (src/havok/ragdoll.cpp); done: after it.
void watch_frame(guest::addr body, const zge::rotations::BonePlace& pivot, bool done);
void write(const char* path);
} // namespace xmn::bodies::ragdolls
