#pragma once
// Start and end of the menus, and the language of the texts.
#include "menus/slot.h"

namespace xmn::menus {
void start_menus();
void end_menus();
void open_library();                                        // the pack with the scripts and pictures of all menus; counts its users
void close_library();
void set_language(uint32_t);                                // of pictures: English, -, French, Spanish, German, Italian
void load_language();                                       // texts, the one that is set
void change_language(uint32_t);
void raise_assertion();                                     // a message for developers comes before all others
void play_menu_sound(uint32_t name);
} // namespace xmn::menus
