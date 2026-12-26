#pragma once
// What Jolt already does in place of Havok; the original code goes on running everywhere else.
//   XMN_PHYSICS=jolt      Jolt answers the game. Recorded runs then take another course
//   XMN_PHYSICS=compare   Havok answers the game, Jolt gets the same questions, and report() tells how far it is off
//   XMN_PHYSICS_REPORT=FILE   for the worst cases. With jolt, too: then Havok gets the same questions on the course that Jolt gives
#include "port/port.h"
#include <span>

namespace xmn::havok {
void install();                                            // after the modules are mapped; does nothing without XMN_PHYSICS
void report();                                             // at the end
}
