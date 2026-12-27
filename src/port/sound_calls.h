#pragma once
// What the original and a rewritten function tell DirectSound during a comparison; the same idea as device_calls.h.
// Calls that change something are only written down, and the two lists must be equal; afterwards DirectSound gets those of the original, once.
// Calls that ask (status, cursor, volume, Lock) are made once, and the rewritten function gets the same answer at the same place in the list.
// If the answer would depend on a call that is only written down, the comparison ends as "outside", as with every other call (creating,
// references). Bytes written under a lock lie in the memory of the game: the comparison of memory sees them. Development only.
#include "runtime/guest.h"
#include <optional>
#include <string>

namespace xmn::port {
struct SoundTables { guest::addr buffer = 0, spatial = 0, listener = 0, notify = 0; }; // virtual tables, shared by all objects; 0: not made yet
void compare_sound_calls(SoundTables (*tables)());                                    // before the game starts; null: no longer

namespace sound_calls { // for port.cpp; as in device_calls.h
void begin();
void second();
void again();
uint32_t excuse();
std::optional<std::string> difference();
uint32_t count();
void finish();
bool takes_part(const char* host_call); // written down, or a question that is being passed on
} // namespace sound_calls
} // namespace xmn::port
