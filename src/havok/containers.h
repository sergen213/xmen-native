#pragma once
// Containers and texts of Havok that the game uses itself, and the start and end of the library. Its hash maps are movement::ObjectMap and
// movement::NameMap; arrays grow with zge::grow_array.
#include "havok/objects.h"
#include "movement/containers.h"

namespace xmn::havok {
uint32_t value_or(const movement::ObjectMap*, addr key, uint32_t fallback); // what the map keeps for the key
uint32_t erase_key(movement::ObjectMap*, addr key);        // 1: it was not there
int compare_text(const uint8_t* first, const uint8_t* second); // -1, 0, 1
// All items of `other`, four bytes each, go in before item `at`.
void insert_into_array(Array*, int32_t at, const Array* other);
// Bodies and phantoms keep what the game hangs on them: a number and a value of eight bytes. One value for each number: a second one is ignored.
void set_property(addr world_object, uint32_t key, uint32_t first, uint32_t second);
uint32_t* remove_property(addr world_object, uint32_t* old_value, uint32_t key); // old_value: two words, zero when there was none
// Told before and after each of the two, for the comparison beside Havok (src/bodies). value: the words to set, or, after a removal, those found.
using PropertyWatch = void (*)(addr world_object, uint32_t key, bool removal, const uint32_t* value, bool after);
void watch_properties(PropertyWatch);

// Havok's two reporters, hkDefaultError and zhkError over it, keep the numbers of the messages that are turned off.
struct ErrorReporter;
void set_message_enabled(ErrorReporter*, uint32_t message, uint8_t enabled);
uint8_t* is_message_enabled(ErrorReporter*, uint8_t* answer, uint32_t message); // the answer
ErrorReporter* destroy_reporter(ErrorReporter*, uint8_t with_memory);
uint32_t start_library(addr thread_memory, addr report, addr context); // 0; does nothing when it has started
uint32_t quit_library();                                   // 0
void set_thread_memory(addr memory);                       // releases the one before when its last user leaves
void set_stream_factory(addr factory);
void create_singletons();                                  // of the list that the classes registered themselves in
void destroy_singletons();                                 // the last made first
} // namespace xmn::havok
