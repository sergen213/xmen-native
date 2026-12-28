#pragma once
// The tasks of the library for saved games (0x47f010-0x47fc0f). Each runs on a thread of its own, talks to the program through the
// two queues and writes into the folder of the saved game, which the calls of the console's library find.
#include "runtime/guest.h"

namespace xmn::menus::save_library {
// What a task ends with; the program hears it as the kind of the last message.
enum Result : uint32_t { Finished = 2, Retry = 3, Declined = 4, Failed = 7, WithoutSaving = 9 };

// Puts a text, with its names and values filled in, into the queue of events. The values lie in memory as vsprintf takes them.
void show_text_as_it_is(const char* text, guest::addr values);
void show_text(const char* text, guest::addr values);
// Asks, and waits for the answer. `goes_on` (none or a cdecl function) is called while waiting: 0 withdraws the question, -2.
int32_t ask(const char* choices, uint32_t passed_on, guest::addr goes_on);

void watch_card(guest::addr watcher, guest::addr put_in, guest::addr taken_out); // the PC has no card that could be taken out
void set_card_is_busy(uint32_t);                        // nobody reads it
void widen(const char* from, char16_t* to);
uint32_t free_blocks();                                 // of 16 KB, where the documents of the player are
uint32_t make_room(uint32_t only_if_new);               // Finished, or WithoutSaving if the player gives up
uint32_t prepare_save();                                // the folder of the saved game exists then
uint32_t find_saved_game(uint32_t may_retry);
uint32_t write_saved_game(uint32_t is_deletion);        // the two files; a profile is deleted by writing the others
uint32_t read_saved_game();
int write_data(const char* path);                       // 1 if it is written
int write_picture(const char* path);

// The threads; each takes a word that it does not use (but the format passes it on) and returns 0.
uint32_t find_thread(uint32_t);
uint32_t write_thread(uint32_t);
uint32_t read_thread(uint32_t);
uint32_t delete_thread(uint32_t);
uint32_t format_thread(uint32_t);

void set_save_folder(const char* folder, const char* name); // 0x62ef70
} // namespace xmn::menus::save_library
