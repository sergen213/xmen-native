#pragma once
// What the pause menu shares with the rest of the original.
#include "menus/components.h"
#include "menus/input.h"
#include "port/port.h"

namespace xmn::menus::pause::original {
using guest::addr;
using port::Ptr;
inline Ptr<Component>& hud() { return guest::ref<Ptr<Component>>(0x8c3b08); }          // "InGame", while the game pauses
inline uint32_t& page() { return guest::ref<uint32_t>(0x8c3b0c); }                    // why the menu opened (world::open_menu_page)
inline uint32_t& result_was_shown() { return guest::ref<uint32_t>(0x8c3b14); }
inline float& key_sniffer_time() { return guest::ref<float>(0x8c3b18); }              // until the key sniffer listens again
inline float& speed_before_menu() { return guest::ref<float>(0x824980); }            // of effects and materials; not that of the pause of state 7
inline uint8_t& key_sniffer_waits() { return guest::ref<uint8_t>(0x8c3b1c); }
inline Ptr<input::Controls>& controls_of_pause() { return guest::ref<Ptr<input::Controls>>(0x8e0314); }
inline Ptr<input::Controls>& controls_in_use() { return guest::ref<Ptr<input::Controls>>(0x8e0330); }
inline uint32_t& has_left_level() { return guest::ref<uint32_t>(0x8c3bc8); }           // nothing writes it: a quit ends the mission
inline uint32_t& unknown_8bdd44() { return guest::ref<uint32_t>(0x8bdd44); }
inline uint32_t& written_and_never_read() { return guest::ref<uint32_t>(0x8c15e4); }
inline uint32_t& level_of_game() { return guest::ref<uint32_t>(0x8bd9fc); }
inline float& material_rate_of_play() { return guest::ref<float>(0x4bdf174); }
constexpr auto kCdecl = port::Convention::Cdecl;
inline constexpr port::Original<void()> note_tick{"xmen", 0x61f960, kCdecl};          // keeps GetTickCount
inline constexpr port::Original<void()> stop_menu_sound{"xmen", 0x5ff9f0, kCdecl};
inline constexpr port::Original<void()> play_menu_move{"xmen", 0x5ffae0, kCdecl};
inline constexpr port::Original<const char*(const char*, uint32_t)> formatted_number{"xmen", 0x407610, kCdecl};
// The commands that the scripts of "Pause" may CALL while it is open: the addresses that the application keeps.
inline constexpr addr kGetHero = 0x4d92e0, kRestart = 0x4d9740, kResume = 0x4d9780, kQuit = 0x4d97d0, kAdvance = 0x4d9320,
                      kGetOption = 0x4d9930, kSetOption = 0x4d9a80, kPlaySound = 0x4d9c70;
} // namespace xmn::menus::pause::original
