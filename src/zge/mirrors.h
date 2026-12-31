#pragma once
// The mirrors of a level (chunk "SDRD"; no file of the game has one): which of them are due to be drawn again.
#include "zge/camera.h"
#include "zge/callback.h"

namespace xmn::zge {
int start_mirrors();                                    // all free, and the chunk gets its reader; always 1
void forget_mirrors();
// Those of this group and kind that were seen in the picture before and are due.
void visit_due_mirrors(uint32_t group, uint32_t kind, Callback<void(Mirror*)> visit);
void remember_seen_mirrors();                           // what the last picture saw counts for the next visits; nothing is seen yet
void note_mirrors_in_sight(const Camera*);              // of those that are passed on and have no group
void count_down_mirrors();                              // of those that are made
} // namespace xmn::zge
