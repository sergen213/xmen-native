#pragma once
// Functions and variables of the original program and of Windows that keyboard, mouse, pads and settings use.
#include "menus/input.h"
#include "menus/key_page.h"
#include "menus/original_sidecar.h"
#include "menus/settings.h"

namespace xmn::menus::input::original {
using namespace sidecar::original;
// ---- Windows
// pointers to its functions
inline const image::Import kSystemFolder{0x7aa0e4, "kernel32", "GetSystemDirectoryA"};
inline const image::Import kLoadLibrary{0x7aa0e8, "kernel32", "LoadLibraryA"};
inline const image::Import kFunctionOfLibrary{0x7aa0ec, "kernel32", "GetProcAddress"};
inline const image::Import kModule{0x7aa124, "kernel32", "GetModuleHandleA"};
inline const image::Import kTicks{0x7aa128, "kernel32", "GetTickCount"};
inline const image::Import kFreeLibrary{0x7aa090, "kernel32", "FreeLibrary"};
inline constexpr OriginalText kCreateDirect3d{image::text<0x7d3c28, "Direct3DCreate9">()};
inline const image::Import kClientRect{0x7aa344, "user32", "GetClientRect"};
inline const image::Import kToScreen{0x7aa35c, "user32", "ClientToScreen"};
inline const image::Import kSetPointer{0x7aa354, "user32", "SetCursorPos"};
inline const image::Import kMapKey{0x7aa360, "user32", "MapVirtualKeyA"};
inline const image::Import kCreateKey{0x7aa004, "advapi32", "RegCreateKeyA"};
inline const image::Import kFindKey{0x7aa00c, "advapi32", "RegOpenKeyA"};
inline const image::Import kSetValue{0x7aa008, "advapi32", "RegSetValueExA"};
inline const image::Import kReadValue{0x7aa010, "advapi32", "RegQueryValueExA"};
// Method of an object of DirectX: its table is the first word.
template <class... A> int32_t call_object(addr object, uint32_t slot, A... args) {
    return port::Original<int32_t(addr, A...)>::call(guest::ref<addr>(guest::ref<addr>(object) + slot * 4), port::Convention::Stdcall, object, args...);
}
enum ObjectMethod : uint32_t { Release = 2 };
enum LibraryMethod : uint32_t { CreateDevice = 3, EnumDevices = 4 };
enum DeviceMethod : uint32_t { EnumObjects = 4, SetProperty = 6, Acquire = 7, Unacquire = 8, GetDeviceState = 9, SetDataFormat = 11, SetCooperativeLevel = 13, CreateEffect = 18, Poll = 25 };
enum EffectMethod : uint32_t { SetParameters = 6, Stop = 8 };
inline constexpr int32_t kLost = int32_t(0x8007001e), kNotAcquired = int32_t(0x8007000c);
// Identifiers of DirectInput, which takes them by address: the keyboard, the mouse, a constant force and the interface IDirectInput8A.
constexpr std::array<uint32_t, 4> input_identifier(uint32_t first, uint16_t second, uint16_t third, std::array<uint8_t, 8> rest) {
    const auto last = std::bit_cast<std::array<uint32_t, 2>>(rest);
    return {first, uint32_t(second | uint32_t(third) << 16), last[0], last[1]};
}
inline constexpr std::array<uint8_t, 8> kDeviceIdentifier{0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00};
using Identifier = image::Start<std::array<uint32_t, 4>>;
inline const Identifier kSystemKeyboard{0x7f9ed4, input_identifier(0x6f1d2b61, 0xd5a0, 0x11cf, kDeviceIdentifier)};
inline const Identifier kSystemMouse{0x7f9ee4, input_identifier(0x6f1d2b60, 0xd5a0, 0x11cf, kDeviceIdentifier)};
inline const Identifier kConstantForce{0x7f9ec4, input_identifier(0x13541c20, 0x8e33, 0x11d0, {0x9a, 0xd0, 0x00, 0xa0, 0xc9, 0xa0, 0x6e, 0x35})};
inline const Identifier kInputInterface{0x7f9f84, input_identifier(0xbf798030, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0x00})};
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
inline constexpr OriginalText kSpace{image::text<0x7f91dc, " ">()};
inline addr window() { return guest::ref<addr>(0x8e0b04); }

// ---- pads
struct Pads { uint32_t is_ready; Ptr<zge::Pool> all; uint32_t closes_log; };
inline Pads& pads() { return guest::ref<Pads>(0x49c5210); }
struct PadDevices { uint32_t is_ready; Ptr<zge::Pool> all; uint32_t used; };                                                                     // used: a bit for each
inline PadDevices& pad_devices() { return guest::ref<PadDevices>(0x4aa9978); }
inline uint32_t& pads_before() { return guest::ref<uint32_t>(0x8e0b58); }
inline const image::Start<uint32_t> kVibrationAtStart{0x8385a0, 1};
inline uint8_t vibration_is_on() { return guest::ref<uint8_t>(kVibrationAtStart.at); }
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
inline const image::Start<MouseFactors> kMouseFactors{0x838590, {1.0f, 1.0f, 1.0f}};
inline MouseFactors& mouse_factors() { return *kMouseFactors; }

// ---- settings
// The display modes are listed, and the program starts in full screen (0x838575).
inline const image::Start<std::array<uint8_t, 2>> kDisplayAtStart{0x838574, {1, 1}};
inline uint8_t& modes_are_listed() { return guest::ref<uint8_t>(kDisplayAtStart.at); }
inline Ptr<DisplayModes>& graphics_modes() { return guest::ref<Ptr<DisplayModes>>(0x8e0b50); }
inline Registry* registry() { return guest::ref<Ptr<Registry>>(0x8e0b28).get(); }
inline uint8_t& stores_keys() { return guest::ref<uint8_t>(0x8dfe1a); }
inline Action* actions_of_wolverine() { return guest::ptr<Action>(0x8de2a8); }
inline Action* actions_of_nightcrawler() { return guest::ptr<Action>(0x8dec28); }
inline Action* actions_of_iceman() { return guest::ptr<Action>(0x8df640); }
struct HeroControls { Ptr<Controls> nightcrawler, wolverine, iceman; };
inline HeroControls& hero_controls() { return guest::ref<HeroControls>(0x8e0318); }
inline TextFile* platform_texts() { return guest::ref<Ptr<TextFile>>(0x8e03f4).get(); }
inline constexpr addr kCreateFileImport = 0x7aa034, kReadFileImport = 0x7aa044, kCloseHandleImport = 0x7aa114; // pointers to functions of Windows
} // namespace xmn::menus::input::original
