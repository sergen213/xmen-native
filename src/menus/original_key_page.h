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
struct PictureInfo { uint32_t width, height, depth, levels, format, kind, file_format; };
// D3DXCreateTextureFromFileExA(device, file, width, height, levels, usage, format, pool, filter, filter of the levels, key, info, palette, texture)
inline void load_picture(addr device_, const char* file, PictureInfo* info, addr* picture) {
    const port::Temporary<std::array<char, 0x104>> path;
    std::strcpy(path->data(), file);
    constexpr uint32_t kFromFile = uint32_t(-2), kManaged = 1, kUnfiltered = 1, kFormat = 0x15;
    port::Original<int32_t(addr, const char*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, PictureInfo*, uint32_t, addr*)>::call(0x66fca1,
        port::Convention::Stdcall, device_, path->data(), kFromFile, kFromFile, 1u, 0u, kFormat, kManaged, kUnfiltered, kUnfiltered, 0u, info, 0u, picture);
}
inline constexpr auto construct_font = method<void(uint8_t* font)>(0x485f70);
inline constexpr auto destruct_font = method<void(uint8_t* font)>(0x485fe0);
inline constexpr auto prepare_font = method<void(uint8_t* font, addr device, addr picture, uint32_t bytes, addr letters)>(0x486040);
inline constexpr addr kFontPicture = 0x860320, kFontLetters = 0x85ebe8;
inline constexpr uint32_t kFontPictureBytes = 0x40012;
inline void* renderer_state() { return guest::ptr(guest::ref<addr>(guest::ref<addr>(0x8a67bc))); }
inline constexpr OriginalText kFont{0x7fd154}, kWaitsForKey{0x7d39a8};               // of the displays
inline constexpr uint32_t kFontLibrary = 0xd98b474;
inline uint8_t& moves_on_update() { return guest::ref<uint8_t>(0x8e0414); }

// ---- pointer
inline constexpr addr kPointerPlace = 0x7aa34c, kToClient = 0x7aa348, kValidate = 0x7aa358, kPostQuit = 0x7aa330; // functions of Windows
struct KeyPageControls { Ptr<input::Controls> of_page, unknown_04[7], kept; };
inline KeyPageControls& key_page_controls() { return guest::ref<KeyPageControls>(0x8e0310); }
inline const uint8_t* is_over_buttons() { return guest::ptr<const uint8_t>(0x8e0344); } // 7
inline int32_t& line_under_mouse() { return guest::ref<int32_t>(0x8e0350); }
inline constexpr auto forget_buttons = plain<void()>(0x61f990), click_buttons = plain<void()>(0x61fa50), turn_lines = plain<void()>(0x61fa10);
inline constexpr auto look_for_buttons = plain<void(int32_t x, int32_t y)>(0x61fef0), drag = plain<void(int32_t x, int32_t y)>(0x6204b0);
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
