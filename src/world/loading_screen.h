#pragma once
// The picture with a bar and hints while a level loads. The bar follows the clock, not the work that is done.
#include "world/original.h"
#include <atomic>

namespace xmn::world {
struct LoadingScreen {                                     // the only one
    uint32_t gui_root[12];
    addr gui;
    uint32_t length, start, last;                          // milliseconds; length 0: nothing is shown
    int32_t bar_width;
    uint8_t unknown_44, has_hints;

    static LoadingScreen* construct(LoadingScreen*);
    static void destruct(LoadingScreen*);
    static int begin(LoadingScreen*, const char* file, const char* picture, uint32_t milliseconds, uint32_t has_hints, uint32_t takes_time_of_level);
    static void show(LoadingScreen*, uint32_t is_done, uint32_t seldom); // seldom: not again within 0.4 seconds
    static int end(LoadingScreen*);
};
static_assert(offsetof(LoadingScreen, gui) == 0x30 && offsetof(LoadingScreen, has_hints) == 0x45);
struct LoadingOptions {                                    // what the native program adds
    float shift = 100;                                     // to the right on a wide picture, in units of the display
    std::atomic<bool> has_begun = false;                   // set here, taken back outside; other threads ask
};
LoadingOptions& loading_options();
void show_loading(addr, uint32_t, uint32_t, LoadingScreen*); // while files are read
uint8_t is_loading();
int32_t loading_clock(uint32_t restarts);                  // milliseconds
uint32_t hint_hero(uint32_t level);                        // whose hints; 9: general ones
void name_hints();
uint32_t choose_hint(int32_t number);
} // namespace xmn::world
