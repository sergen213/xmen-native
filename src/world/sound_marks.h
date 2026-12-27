#pragma once
// Sounds in the files of animations: names there, objects once they are read. And how a sound that goes on ends.
#include "world/anim_object.h"

namespace xmn::zge { struct Animation; }
namespace xmn::world {
int load_marked_sounds(const zge::Animation*);             // called for each animation that was read
struct SoundEnding {                                       // of a sound that goes on
    addr table;
    SoundSlot voices[5];
    float after_loop, at_once;
};
struct SoundLoop {
    uint32_t unknown_00[11];
    float rest;
    uint8_t flags;                                         // 2: is in its loop

    static void change(SoundLoop*, addr sounds, const Vec* place, uint32_t velocity);
};
static_assert(sizeof(SoundEnding) == 0x34 && offsetof(SoundLoop, flags) == 0x30);
} // namespace xmn::world
