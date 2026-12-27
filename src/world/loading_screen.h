#pragma once
// The picture with a bar and hints while a level loads. The bar follows the clock, not the work that is done.
#include "world/original.h"

namespace xmn::world {
struct LoadingScreen {                                     // the only one
    uint32_t gui_root[12];
    addr gui;
    uint32_t length, start, last;                          // milliseconds; length 0: nothing is shown
    int32_t bar_width;
    uint8_t unknown_44, has_hints;

    static LoadingScreen* construct(LoadingScreen*);
    static void destruct(LoadingScreen*);
    static void show(LoadingScreen*, uint32_t is_done, uint32_t seldom); // seldom: not again within 0.4 seconds
    static int end(LoadingScreen*);
};
static_assert(offsetof(LoadingScreen, gui) == 0x30 && offsetof(LoadingScreen, has_hints) == 0x45);
void show_loading(addr, uint32_t, uint32_t, LoadingScreen*); // while files are read
uint8_t is_loading();
int32_t loading_clock(uint32_t restarts);                  // milliseconds
uint32_t hint_hero(uint32_t level);                        // whose hints; 9: general ones
void name_hints();
uint32_t choose_hint(int32_t number);
} // namespace xmn::world
