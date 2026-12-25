#pragma once
// Records which pages of guest memory a piece of code writes, so that it can be undone and compared. Development only.
#include "runtime/guest.h"
#include <span>
#include <vector>

namespace xmn::port {
using guest::addr;
struct Range { addr first, last; };                       // [first, last)
struct Difference { addr at; uint8_t original, native; };

class Journal {
public:
    // Once, before the game's threads start. Processors with protection keys then watch the memory without touching a page table for each
    // comparison, which is many times faster. XMN_PORT_JOURNAL=pages does without them. Writes of other threads are noticed only then: use lockstep.
    static void prepare();
    // Starts recording. `ignored` is the unused part of the calling thread's stack, which every call fills with garbage.
    static bool begin(Range ignored);
    static void rewind();                                  // keeps what was written as the first result, restores the start and records again
    static constexpr size_t kMostDifferences = 0x10000;
    static std::vector<Difference> compare();              // what is in memory now with the first result
    static void restart();                                 // memory as at the start once more
    static void finish();                                  // leaves the first result in memory
    static void ignore(Range);                             // never a difference, until the next begin()
    // Memory that an allocator of the game got back in the current run, and memory that it gave out: what is free at the end is no difference.
    static void released(Range);
    static void taken(Range);
    static void stop();                                    // stops recording and keeps what was written
    static bool foreign_write();                           // another thread wrote meanwhile: the comparison means nothing
    static bool active();
};
} // namespace xmn::port
