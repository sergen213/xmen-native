#pragma once
// Functions and variables of the original program and of Windows that start, loop and end of the program use.
#include "menus/original_input.h"
#include "menus/original_key_page.h"
#include "menus/program.h"

namespace xmn::menus::program::original {
using namespace input::original;
using sidecar::original::call_windows;
// ---- Windows: pointers to its functions
inline const image::Import kSetLastError{0x7aa024, "kernel32", "SetLastError"};
inline const image::Import kMessageBox{0x7aa334, "user32", "MessageBoxA"};
inline const image::Import kSetPicture{0x7aa33c, "user32", "SetCursor"};
inline const image::Import kDefaultProcedure{0x7aa338, "user32", "DefWindowProcW"};
inline const image::Import kShowWindow{0x7aa340, "user32", "ShowWindow"};
inline const image::Import kSetWindowPlace{0x7aa364, "user32", "SetWindowPos"};
inline const image::Import kScreenNumber{0x7aa368, "user32", "GetSystemMetrics"};
inline const image::Import kChangeScreen{0x7aa36c, "user32", "ChangeDisplaySettingsA"};
inline const image::Import kRegisterClass{0x7aa370, "user32", "RegisterClassExA"};
inline const image::Import kRegisterClassWide{0x7aa374, "user32", "RegisterClassExW"};
inline const image::Import kLoadIcon{0x7aa378, "user32", "LoadIconA"};
inline const image::Import kUnregisterClass{0x7aa37c, "user32", "UnregisterClassA"};
inline const image::Import kDestroyWindow{0x7aa380, "user32", "DestroyWindow"};
inline const image::Import kCreateWindow{0x7aa384, "user32", "CreateWindowExA"};
inline const image::Import kCreateWindowWide{0x7aa388, "user32", "CreateWindowExW"};
inline const image::Import kAdjustArea{0x7aa38c, "user32", "AdjustWindowRectEx"};
inline const image::Import kSystemNumbers{0x7aa390, "user32", "SystemParametersInfoA"};
inline const image::Import kTranslateMessage{0x7aa394, "user32", "TranslateMessage"};
inline const image::Import kDispatchMessage{0x7aa398, "user32", "DispatchMessageA"};
inline const image::Import kPeekMessage{0x7aa39c, "user32", "PeekMessageA"};
inline const image::Import kReleaseSemaphore{0x7aa108, "kernel32", "ReleaseSemaphore"};
inline const image::Import kWaitFor{0x7aa10c, "kernel32", "WaitForSingleObject"};
inline const image::Import kCreateMutex{0x7aa11c, "kernel32", "CreateMutexA"};
inline const image::Import kLastError{0x7aa120, "kernel32", "GetLastError"};
inline const image::Import kDebugText{0x7aa12c, "kernel32", "OutputDebugStringA"};
inline const image::Import kCounterFrequency{0x7aa0e0, "kernel32", "QueryPerformanceFrequency"};
inline const image::Import kCounter{0x7aa13c, "kernel32", "QueryPerformanceCounter"};
inline const image::Import kFindFile{0x7aa02c, "kernel32", "FindFirstFileA"};
inline const image::Import kEndFind{0x7aa028, "kernel32", "FindClose"};
inline const image::Import kCreateFolder{0x7aa064, "kernel32", "CreateDirectoryA"};
inline constexpr addr kPointerPlace = 0x7aa34c, kSleep = 0x7aa130, kPostQuitMessage = 0x7aa330; // declared elsewhere (key page, sounds)
inline constexpr OriginalText kNameOfNoSave{image::text<0x7d3c54, "_data">()}, kFolderFunction{image::text<0x7d3bf8, "SHGetFolderPathA">()}, kInstanceName{image::text<0x7d3814, "XMEN3-PC-BEENOX">()}, kNoDevices{image::text<0x7d37c4, "BXInputManager_Init failed!\n">()};
// Direct3DCreate9 and DirectSoundCreate8, which the original calls through jumps of its own.
inline addr create_direct3d(uint32_t version) { return port::Original<addr(uint32_t)>::call(guest::find_export("d3d9", "Direct3DCreate9"), port::Convention::Stdcall, version); }
inline int32_t create_sound(addr device, addr* sound, addr outer) {
    return port::Original<int32_t(addr, addr*, addr)>::call(guest::find_export("dsound", "DirectSoundCreate8"), port::Convention::Stdcall, device, sound, outer);
}
// ---- files of saved games
inline const image::Import kFindNextFile{0x7aa084, "kernel32", "FindNextFileA"};
inline const image::Import kDeleteFile{0x7aa058, "kernel32", "DeleteFileA"};
inline const image::Import kRemoveDirectory{0x7aa070, "kernel32", "RemoveDirectoryA"};
inline const image::Text kGamesFolder{0x83b508, "My Games\\"}, kSavesFolder{0x83b610, "Save\\"}; // where saved games go, changed per player
inline char* games_folder() { return guest::ptr<char>(kGamesFolder.at); }
inline char* saves_folder() { return guest::ptr<char>(kSavesFolder.at); }

// ---- window
inline addr& window_of_program() { return guest::ref<addr>(0x8e0b04); }
inline uint16_t& window_class() { return guest::ref<uint16_t>(0x8e0b08); }
inline uint8_t is_full_screen() { return guest::ref<uint8_t>(0x838575); }
inline const image::Start<uint32_t> kHasFocusAtStart{0x83b300, 1};
inline uint8_t& has_focus() { return guest::ref<uint8_t>(kHasFocusAtStart.at); }
inline uint32_t& is_paused() { return guest::ref<uint32_t>(0x49cf330); }
inline uint8_t& program_is_over() { return guest::ref<uint8_t>(0x8e0b10); }
inline uint8_t& menu_has_pointer() { return guest::ref<uint8_t>(0x8e02d6); }
struct StickyKeys { uint32_t bytes, flags; };
inline StickyKeys& no_sticky_keys() { return guest::ref<StickyKeys>(0x8e06f0); }
inline StickyKeys& own_sticky_keys() { return guest::ref<StickyKeys>(0x8e0af8); }
struct ScreenSaver { uint32_t seconds, passes; };           // passes of the loop since its clock was set back
inline ScreenSaver& screen_saver() { return guest::ref<ScreenSaver>(0x8e0b1c); }
inline constexpr uint32_t kIcon = 0x68;
inline constexpr addr kHear = 0x623d20;
inline Ptr<keys::Window>& pointer_window() { return guest::ref<Ptr<keys::Window>>(0x4aaf3c0); }
inline Ptr<keys::Pointer>& pointer_of_menus() { return guest::ref<Ptr<keys::Pointer>>(0x8dfefc); }
inline constexpr uint32_t kPointerPictures = 3;
inline addr* pictures_of_pointer() { return guest::ptr<addr>(0x8e01d4); }

// ---- graphics card
struct PresentParameters {                                  // D3DPRESENT_PARAMETERS
    uint32_t width, height, format, count, samples, quality, swap;
    addr window;
    uint32_t is_windowed, has_depth, depth_format, flags, rate, interval;
};
static_assert(sizeof(PresentParameters) == 0x38);
inline PresentParameters& present_parameters() { return guest::ref<PresentParameters>(0x49cf154); }
struct Samples { uint32_t number, kind; uint8_t works, padding[3]; };
inline std::array<Samples, 3>& samples() { return guest::ref<std::array<Samples, 3>>(0x8dfed8); }
struct EngineState {
    addr window, direct3d, device;
    uint32_t draws;                                         // 0: the loading thread draws
    int32_t mode_count;
    Ptr<input::DisplayMode> modes;
    addr unknown_18;
    float shape;
    uint32_t pictures;
    Ptr<const char> name;
    uint32_t width, height, wanted_width, wanted_height, wanted_unknown;
    uint8_t unknown_3c[0x5c - 0x3c];
    uint32_t booked;                                        // milliseconds that the steps stand for
    float step_time;                                        // milliseconds
    uint32_t unknown_64;
    int64_t counter;
    uint8_t unknown_70[8];
    int64_t frequency;                                      // of the counter
    uint8_t unknown_80[0x1e0 - 0x80];
};
static_assert(sizeof(EngineState) == 0x1e0 && offsetof(EngineState, booked) == 0x5c && offsetof(EngineState, counter) == 0x68 && offsetof(EngineState, frequency) == 0x78);
inline EngineState& engine() { return guest::ref<EngineState>(0x49cf1a0); }
inline addr& device() { return guest::ref<addr>(0x8e0b30); }
inline addr& direct3d() { return guest::ref<addr>(0x8e0b2c); }
inline uint8_t& has_device() { return guest::ref<uint8_t>(0x4aaf4bc); }
inline uint8_t& is_early_geforce() { return guest::ref<uint8_t>(0x4aaf4bd); }
inline uint8_t& is_early_radeon() { return guest::ref<uint8_t>(0x4aaf4be); }
inline uint8_t& is_not_nvidia() { return guest::ref<uint8_t>(0x8e02d4); }
inline uint8_t& textures_always_set() { return guest::ref<uint8_t>(0x8e0400); }
inline uint8_t& device_is_new() { return guest::ref<uint8_t>(0x8e03f8); } // until the next step
inline addr& shader_state() { return guest::ref<addr>(0x4aaf620); }
inline uint32_t* states() { return guest::ptr<uint32_t>(0x4aa00a0); }
inline constexpr auto send_all_constants = method<void(addr)>(0x48a4c0);

// ---- start, loop and end
inline Ptr<input::TextFile>& texts() { return guest::ref<Ptr<input::TextFile>>(0x8e03f4); }
inline Ptr<input::Registry>& registry_of_program() { return guest::ref<Ptr<input::Registry>>(0x8e0b28); }
inline Ptr<input::Devices>& devices_of_program() { return guest::ref<Ptr<input::Devices>>(0x8e0470); }
struct ControlSets { Ptr<input::Controls> menus, name_entry, nightcrawler, wolverine, iceman, none, never_used, messages; };
inline ControlSets& controls() { return guest::ref<ControlSets>(0x8e0310); }
inline addr& sound() { return guest::ref<addr>(0x8e0b54); }
inline addr& shadow_memory() { return guest::ref<addr>(0x4aaf51c); }
inline addr& device_semaphore() { return guest::ref<addr>(0x4aaf464); } // while a thread that loads uses the device, too
struct Clock { uint8_t is_step, padding[3]; float start; uint32_t run_time; };
inline Clock& clock() { return guest::ref<Clock>(0x4ab6b44); }
struct RateMeter { float since; uint32_t count; };       // the time of the first picture or step of those that are counted
inline RateMeter& step_meter() { return guest::ref<RateMeter>(0x4ab6b50); }
inline RateMeter& picture_meter() { return guest::ref<RateMeter>(0x4ab6b58); }
inline const image::Start<float> kPictureRate{0x85cf44, 1.0f}, kStepRate{0x85cf48, 1.0f};
inline float& picture_rate() { return *kPictureRate; }     // a second; nothing reads it, like the next one
inline float& step_rate() { return *kStepRate; }
inline zge::Matrix& first_matrix() { return guest::ref<zge::Matrix>(0x49cf340); }
inline constexpr auto start_films = plain<int()>(0x4b80f0), end_films = plain<int()>(0x4b81f0), update_films = plain<int()>(0x4b7aa0);
} // namespace xmn::menus::program::original
