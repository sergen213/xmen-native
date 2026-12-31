#pragma once
// Our bodies, motions and world beside Havok's (XMN_BODY_COMPARE=FILE; the shapes have XMN_BODIES_COMPARE). Each call of the game that makes or changes a body or
// the world is made on ours too and every field of the record is compared after it. The step stays Havok's; after it ours takes over Havok's
// places, speeds and sleep, so that the next call starts equal. Havok's records are only read.
#include "port/port.h"
#include <span>

namespace xmn::bodies {
void install_bodies();                                     // after havok::install(); not together with XMN_PHYSICS=jolt, compare or boxes
void report_bodies();                                      // at the end of a run
bool comparing();                                          // XMN_BODY_COMPARE is set
// The changes of properties, which src/havok makes in Havok's records itself: it tells these before and after each.
void watch_property(uint32_t world_object, uint32_t key, bool removal, const uint32_t* value, bool after);

namespace beside {
std::span<const port::Binding> bindings();                 // of Havok's functions, each watched and then run
void start();
void write(const char* path);
} // namespace beside
} // namespace xmn::bodies
