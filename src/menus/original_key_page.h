#pragma once
// Functions, tables and texts of the original program that the page for keys uses.
#include "menus/original_input.h"
#include <array>
#include <cstring>

namespace xmn::menus::keys::original {
using namespace input::original;
inline constexpr addr kItemTable = 0x7d3864, kButtonTable = 0x7d38b4, kScrollBarTable = 0x7d38f4, kControlListTable = 0x7d395c, kPointerTable = 0x7d38a4, kWindowBaseTable = 0x7d3934, kWindowTable = 0x7d393c,
    kKeyMenuTable = 0x7d34e4;
inline constexpr addr kButtonClicked = 0x61dec0, kBarMoved = 0x628210; // callbacks
inline addr device() { return guest::ref<addr>(0x8e0b30); }
inline constexpr auto construct_font = method<void(uint8_t* font)>(0x485f70);
inline constexpr auto destruct_font = method<void(uint8_t* font)>(0x485fe0);
inline constexpr auto prepare_font = method<void(uint8_t* font, addr device, addr picture, uint32_t bytes, addr letters)>(0x486040);
inline constexpr addr kFontPicture = 0x860320, kFontLetters = 0x85ebe8;
inline constexpr uint32_t kFontPictureBytes = 0x40012;
inline const image::Start<addr> kRendererStatePointer{0x8a67bc, 0x8ba9e0};   // names the engine's variable that names the state
inline void* renderer_state() { return guest::ptr(guest::ref<addr>(*kRendererStatePointer)); }
inline constexpr OriginalText kFont{image::text<0x7fd154, "HUDFONT.AdvSub_30OL">()}, kWaitsForKey{image::text<0x7d39a8, "?????">()};               // of the displays
inline constexpr uint32_t kFontLibrary = 0xd98b474;
inline uint8_t& moves_on_update() { return guest::ref<uint8_t>(0x8e0414); }

// ---- pointer
// functions of Windows
inline const image::Import kPointerPlace{0x7aa34c, "user32", "GetCursorPos"};
inline const image::Import kToClient{0x7aa348, "user32", "ScreenToClient"};
inline const image::Import kValidate{0x7aa358, "user32", "ValidateRect"};
inline const image::Import kPostQuit{0x7aa330, "user32", "PostQuitMessage"};
struct KeyPageControls { Ptr<input::Controls> of_page, unknown_04[7], kept; };
inline KeyPageControls& key_page_controls() { return guest::ref<KeyPageControls>(0x8e0310); }
inline uint32_t mouse_layout() { return guest::ref<uint32_t>(0x8e0340); }   // of the page of the menus that shows, 0: none
inline uint8_t* over_buttons() { return guest::ptr<uint8_t>(0x8e0344); }    // 7
// Areas of the menus that take the mouse, in the pixels of a picture of 640x480; a mission has other ones than the pause.
template <uint32_t N> using Areas = std::array<Area, N>;
struct CountedAreas4 { Areas<6> all; int32_t rows; };
struct CountedAreas9 { Areas<9> all; int32_t rows, right_rows; };
struct CountedAreas11 { Areas<11> all; int32_t rows, places; };
struct CountedAreas8 { Areas<8> all; int32_t rows, places; };
inline CountedAreas9& options_areas() { return guest::ref<CountedAreas9>(0x8dfe40); }
inline CountedAreas4& pause_areas() { return guest::ref<CountedAreas4>(0x8dff00); }
inline CountedAreas11& areas_11() { return guest::ref<CountedAreas11>(0x8dff68); }
inline Areas<2>& areas_after_11() { return guest::ref<Areas<2>>(0x8e0020); }
inline CountedAreas4& more_pause_areas() { return guest::ref<CountedAreas4>(0x8e0040); }
inline CountedAreas8& areas_8() { return guest::ref<CountedAreas8>(0x8e01e0); }
inline Areas<2>& areas_after_8() { return guest::ref<Areas<2>>(0x8e0268); }
inline Areas<2>& areas_of_answers() { return guest::ref<Areas<2>>(0x8e0288); } // yes and no
} // namespace xmn::menus::keys::original
