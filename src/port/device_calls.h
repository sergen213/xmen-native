#pragma once
// What the original and a rewritten function tell the Direct3D device during a comparison. Both only write it down, and the two lists must be
// equal; afterwards the device gets the calls of the original, once. These calls take part: those that hand nothing back, GetViewport, and vertex
// and index buffers (created, locked, released) and shaders and vertex declarations (created; what they are made
// from is in the list), pages of memory and render targets. Such a thing is created once, and the new function gets the same one; at Unlock the list also holds the
// bytes that the lock covers. With every other call the comparison ends as "outside", and the device first gets what was written down.
// Development only.
#include "runtime/guest.h"
#include <optional>
#include <string>

namespace xmn::port {
void compare_page_calls(uint32_t which, guest::addr place); // one more place where the program keeps the address of VirtualAlloc (0) or VirtualFree (1)
void compare_device_calls(guest::addr place); // where the game keeps its pointer to the device. Before it starts; 0: no longer

namespace device_calls { // for port.cpp
void begin();            // the device only writes down, for the original first
void second();           // from now on for the rewritten function
void again();            // for another run of one of them, that only shows what is garbage
uint32_t excuse();       // words that the original did not repeat in that run are no difference; how many bytes
std::optional<std::string> difference();
uint32_t count();        // calls of the original
void finish();           // the device is as before and has got the calls
bool writes_down(const char* host_call); // the name of a call that begin() has replaced, or one that we make ourselves
void end_comparison(const char* why);    // in port.cpp: as with a call that cannot take part
} // namespace device_calls
} // namespace xmn::port
