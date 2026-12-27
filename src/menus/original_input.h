#pragma once
// Functions and variables of the original program and of Windows that keyboard, mouse, pads and settings use.
#include "menus/input.h"
#include "menus/key_page.h"
#include "menus/original_sidecar.h"
#include "menus/settings.h"

namespace xmn::menus::input::original {
using namespace sidecar::original;
// ---- Windows
inline constexpr addr kSystemFolder = 0x7aa0e4, kLoadLibrary = 0x7aa0e8, kFunctionOfLibrary = 0x7aa0ec, kModule = 0x7aa124, kTicks = 0x7aa128; // pointers to its functions
inline constexpr addr kClientRect = 0x7aa344, kToScreen = 0x7aa35c, kSetPointer = 0x7aa354, kMapKey = 0x7aa360;
inline constexpr addr kCreateKey = 0x7aa004, kFindKey = 0x7aa00c, kSetValue = 0x7aa008, kReadValue = 0x7aa010;
// Method of an object of DirectX: its table is the first word.
template <class... A> int32_t call_object(addr object, uint32_t slot, A... args) {
    return port::Original<int32_t(addr, A...)>::call(guest::ref<addr>(guest::ref<addr>(object) + slot * 4), port::Convention::Stdcall, object, args...);
}
enum ObjectMethod : uint32_t { Release = 2 };
enum LibraryMethod : uint32_t { CreateDevice = 3, EnumDevices = 4 };
enum DeviceMethod : uint32_t { EnumObjects = 4, SetProperty = 6, Acquire = 7, Unacquire = 8, GetDeviceState = 9, SetDataFormat = 11, SetCooperativeLevel = 13, CreateEffect = 18, Poll = 25 };
enum EffectMethod : uint32_t { SetParameters = 6, Stop = 8 };
inline constexpr int32_t kLost = int32_t(0x8007001e), kNotAcquired = int32_t(0x8007000c);
inline constexpr addr kSystemKeyboard = 0x7f9ed4, kSystemMouse = 0x7f9ee4, kConstantForce = 0x7f9ec4, kInputInterface = 0x7f9f84;              // GUIDs
inline constexpr addr kKeyboardFormat = 0x7dd56c, kMouseFormat = 0x7dd364, kPadFormat = 0x7dd15c;                                                // DIDATAFORMAT
inline constexpr addr kPadFound = 0x62bbf0, kAxisFound = 0x62b9a0, kReleasePad = 0x41f850;                                                       // for callers outside of the game
inline uint8_t& library_is_loaded() { return guest::ref<uint8_t>(0x8e0478); }
inline addr& input_library() { return guest::ref<addr>(0x8e0474); }
inline addr& create_input() { return guest::ref<addr>(0x8e046c); }                                                                               // DirectInput8Create

// ---- devices
inline Devices* devices() { return guest::ref<Ptr<Devices>>(0x8e0470).get(); }
inline char* product_text() { return guest::ptr<char>(0x8e047c); }
struct Movement { int32_t y, x; };
inline Movement& last_movement() { return guest::ref<Movement>(0x8e06e8); }
inline constexpr uint32_t kNameRoom = 0x50;
inline char *key_name() { return guest::ptr<char>(0x8e05e8); }
inline char *mouse_name() { return guest::ptr<char>(0x8e0598); }
inline char *button_name() { return guest::ptr<char>(0x8e0548); }
inline char *axis_name() { return guest::ptr<char>(0x8e04f8); }
inline char *direction_name() { return guest::ptr<char>(0x8e04a8); }
inline constexpr OriginalText kSpace{0x7f91dc};
inline addr window() { return guest::ref<addr>(0x8e0b04); }

// ---- pads
struct Pads { uint32_t is_ready; Ptr<zge::Pool> all; uint32_t closes_log; };
inline Pads& pads() { return guest::ref<Pads>(0x49c5210); }
struct PadDevices { uint32_t is_ready; Ptr<zge::Pool> all; uint32_t used; };                                                                     // used: a bit for each
inline PadDevices& pad_devices() { return guest::ref<PadDevices>(0x4aa9978); }
inline uint32_t& pads_before() { return guest::ref<uint32_t>(0x8e0b58); }
inline uint8_t vibration_is_on() { return guest::ref<uint8_t>(0x8385a0); }
inline constexpr auto close_log = plain<void()>(0x41f990);
inline Packet& last_packet() { return guest::ref<Packet>(0x8e02e4); }
inline uint32_t& mode_of_main_program() { return guest::ref<uint32_t>(0x8e0340); }                                                                // 0 in play and in the menus
inline uint8_t& leaves_page() { return guest::ref<uint8_t>(0x8e030e); }
inline uint8_t& is_over_key_page() { return guest::ref<uint8_t>(0x8e02d5); }                                                                      // the mouse
inline Packet& last_packet_of_page() { return guest::ref<Packet>(0x8e0418); }
struct KeyPageTimes { uint32_t waits_from, waits, closed; };                                                                                      // ticks
inline KeyPageTimes& key_page_times() { return guest::ref<KeyPageTimes>(0x8e0334); }
struct FilmTime { double milliseconds; uint8_t shall_press, was_pressed; };                                                                            // of the main menu, until a film starts
inline FilmTime& film_time() { return guest::ref<FilmTime>(0x8dfe10); }
inline float step_time() { return guest::ref<float>(0x49cf200); }
struct Turn { int32_t x, y; };
inline Turn& kept_turn() { return guest::ref<Turn>(0x8e02d8); }                                                                                   // of the camera with the mouse
struct MouseFactors { float unknown, nightcrawler, wolverine; };
inline MouseFactors& mouse_factors() { return guest::ref<MouseFactors>(0x838590); }

// ---- settings
inline uint8_t& modes_are_listed() { return guest::ref<uint8_t>(0x838574); }
inline Ptr<DisplayModes>& graphics_modes() { return guest::ref<Ptr<DisplayModes>>(0x8e0b50); }
inline constexpr uint32_t kGraphicsModesBytes = 0x5c0;
inline constexpr auto construct_graphics_modes = method<DisplayModes*(void*)>(0x62d740);
inline constexpr auto destruct_graphics_modes = method<void(DisplayModes*)>(0x62d950);
inline constexpr auto graphics_mode_count = method<uint32_t(DisplayModes*)>(0x62d960);
inline constexpr auto graphics_mode_works = method<bool(DisplayModes*, uint32_t)>(0x62d9c0);
inline constexpr auto graphics_mode_name = method<const char*(DisplayModes*, uint32_t)>(0x62d970);
inline Registry* registry() { return guest::ref<Ptr<Registry>>(0x8e0b28).get(); }
inline uint8_t& stores_keys() { return guest::ref<uint8_t>(0x8dfe1a); }
inline const DefaultActions* default_actions() { return guest::ptr<const DefaultActions>(0x831450); }                                            // 5
inline Action* actions_of_wolverine() { return guest::ptr<Action>(0x8de2a8); }
inline Action* actions_of_nightcrawler() { return guest::ptr<Action>(0x8dec28); }
inline Action* actions_of_iceman() { return guest::ptr<Action>(0x8df640); }
struct HeroControls { Ptr<Controls> nightcrawler, wolverine, iceman; };
inline HeroControls& hero_controls() { return guest::ref<HeroControls>(0x8e0318); }
inline TextFile* platform_texts() { return guest::ref<Ptr<TextFile>>(0x8e03f4).get(); }
struct FileState { uint32_t place_and_owner[5], bytes, times[3]; };
inline constexpr OriginalText kReadBinary{0x7d3c1c};
inline constexpr auto c_stat = plain<int32_t(const char*, FileState*)>(0x775dfc);
inline constexpr auto c_open = plain<addr(const char*, const char*)>(0x775ab0);
inline constexpr auto c_read = plain<uint32_t(void*, uint32_t, uint32_t, addr)>(0x775e08);
inline constexpr auto c_close = plain<int32_t(addr)>(0x775aa4);
inline constexpr auto decode = plain<void(char*, const char* key, uint32_t bytes)>(0x62ef30);
} // namespace xmn::menus::input::original
