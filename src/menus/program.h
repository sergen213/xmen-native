#pragma once
// The program itself: start, window, graphics card, main loop and end.
#include "menus/settings.h"
#include "zge/device.h"

namespace xmn::menus::program {
using guest::addr;
// ---- what the host adds to the main loop. As it stands here everything is as in the original program.
enum class Pass : uint8_t { Step, Picture, Nothing };       // Nothing: back to the messages at once
struct HostOptions {
    void (*clock_starts)() = nullptr;                       // the first pass
    Pass (*choose)(float* milliseconds) = nullptr;          // instead of the clock of the original: since the start; also counts the time that is booked
    void (*draw)() = nullptr;                               // around the picture
    void (*before_end)() = nullptr;
    const char* (*arguments)() = nullptr;                   // the command line; the original has an empty one
};
HostOptions& host_options();

// ---- window -----------------------------------------------------------------------------------------------------------------------------
void register_class(addr name, addr procedure, addr instance, uint32_t icon, uint8_t is_wide); // is_wide: names of 16 bits
void create_window(addr class_name, addr title, addr instance, int32_t x, int32_t y, int32_t width, int32_t height, uint8_t is_full_screen, uint8_t is_wide); // x, y of -1: in the middle
void replace_window(addr class_name, addr title, int32_t x, int32_t y, int32_t width, int32_t height, addr procedure, addr instance, uint32_t icon, uint8_t is_full_screen, uint8_t is_wide);
uint32_t hear(addr window, uint32_t message, uint32_t keys, uint32_t place);
void read_messages();
void start_shortcuts();                                     // the keys of Windows for the disabled would disturb while a player holds Shift
void allow_shortcuts();                                     // as the player has them, while another program is in front
void forbid_shortcuts();
void gain_focus();
void lose_focus();
void end_window();

// ---- graphics card ----------------------------------------------------------------------------------------------------------------------
int32_t create_device();                                    // 0x80004005: the card refuses. 0 means failure too, but nobody asks for it
void find_samplings();
int release_device();
int32_t reset_device();                                     // after a change of the size, or when it was lost
int32_t restore_device();                                   // if it can be restored now
void resize();
void load_pointer_pictures();
void release_pointer_pictures();
void restore_states(const uint32_t (&states)[0x1d6]);       // ~0: leave it alone

// ---- start, loop and end ----------------------------------------------------------------------------------------------------------------
int32_t start(addr instance, addr, addr, int32_t);          // WinMain
int start_texts();                                          // while the program is loaded
bool has_direct3d();                                        // its files are there
void name_keys();
void set_default_controls();
void start_sound(addr window);
int start_input();                                          // always 1
void end_devices();
int32_t start_state();
int start_engine(const char* arguments, uint32_t width, uint32_t height, uint32_t);
void end_engine();
int run_pass();                                             // one step or one picture; always 1
// How many there are a second, anew every 30 pictures and every 60 steps. now: milliseconds since the start.
void measure_picture_rate(float now);
void measure_step_rate(float now);
void run();
int split_arguments(char (*to)[128], uint32_t* count, char* text); // text is changed; always 1

// ---- folders ----------------------------------------------------------------------------------------------------------------------------
bool make_folders(const char* path);
bool folder_of_player(const char* name, const char* otherwise, char* to, uint32_t room); // in the documents of the player; false: no room
} // namespace xmn::menus::program
