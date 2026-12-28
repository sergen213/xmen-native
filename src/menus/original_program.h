#pragma once
// Functions and variables of the original program and of Windows that start, loop and end of the program use.
#include "menus/original_input.h"
#include "menus/original_key_page.h"
#include "menus/program.h"

namespace xmn::menus::program::original {
using namespace input::original;
using sidecar::original::call_windows;
// ---- Windows: pointers to its functions
inline constexpr addr kSetLastError = 0x7aa024, kMessageBox = 0x7aa334, kSetPicture = 0x7aa33c, kDefaultProcedure = 0x7aa338, kShowWindow = 0x7aa340, kPointerPlace = 0x7aa34c, kSetWindowPlace = 0x7aa364,
    kScreenNumber = 0x7aa368, kChangeScreen = 0x7aa36c, kRegisterClass = 0x7aa370, kRegisterClassWide = 0x7aa374, kLoadIcon = 0x7aa378, kUnregisterClass = 0x7aa37c, kDestroyWindow = 0x7aa380,
    kCreateWindow = 0x7aa384, kCreateWindowWide = 0x7aa388, kAdjustArea = 0x7aa38c, kSystemNumbers = 0x7aa390, kTranslateMessage = 0x7aa394, kDispatchMessage = 0x7aa398, kPeekMessage = 0x7aa39c;
inline constexpr addr kReleaseSemaphore = 0x7aa108, kWaitFor = 0x7aa10c, kCreateMutex = 0x7aa11c, kLastError = 0x7aa120, kDebugText = 0x7aa12c, kSleep = 0x7aa130, kCounterFrequency = 0x7aa0e0,
    kCounter = 0x7aa13c, kFindFile = 0x7aa02c, kEndFind = 0x7aa028;
inline constexpr addr kPostQuitMessage = 0x7aa330;
inline constexpr OriginalText kNameOfNoSave{0x7d3c54}, kFolderFunction{0x7d3bf8}, kInstanceName{0x7d3814}, kNoDevices{0x7d37c4};
// Direct3DCreate9 and DirectSoundCreate8, which the original calls through jumps of its own.
inline addr create_direct3d(uint32_t version) { return port::Original<addr(uint32_t)>::call(guest::find_export("d3d9", "Direct3DCreate9"), port::Convention::Stdcall, version); }
inline int32_t create_sound(addr device, addr* sound, addr outer) {
    return port::Original<int32_t(addr, addr*, addr)>::call(guest::find_export("dsound", "DirectSoundCreate8"), port::Convention::Stdcall, device, sound, outer);
}
inline constexpr auto c_exit = plain<void(int32_t)>(0x775ae6);
inline constexpr auto c_make_folder = plain<int32_t(const char*)>(0x7760fe);
inline constexpr auto c_error = plain<int32_t*()>(0x775df6);
inline constexpr auto c_wide_length = plain<uint32_t(const char16_t*)>(0x775e14);
inline constexpr auto c_wide_copy = plain<char16_t*(char16_t*, const char16_t*)>(0x775e4a);
inline constexpr auto c_widen = plain<uint32_t(char16_t*, const char*, uint32_t)>(0x775e44);
inline constexpr auto c_narrow = plain<uint32_t(char*, const char16_t*, uint32_t)>(0x775e3e);
// ---- files of saved games
inline constexpr addr kFindNextFile = 0x7aa084, kDeleteFile = 0x7aa058, kRemoveDirectory = 0x7aa070;
inline char* games_folder() { return guest::ptr<char>(0x83b508); } // "My Games\"
inline char* saves_folder() { return guest::ptr<char>(0x83b610); } // "Save\"

// ---- window
inline addr& window_of_program() { return guest::ref<addr>(0x8e0b04); }
inline uint16_t& window_class() { return guest::ref<uint16_t>(0x8e0b08); }
inline uint8_t is_full_screen() { return guest::ref<uint8_t>(0x838575); }
inline uint8_t& has_focus() { return guest::ref<uint8_t>(0x83b300); }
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
inline constexpr auto set_picture_size = plain<void(uint32_t width, uint32_t height, uint32_t)>(0x420920);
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
inline float& picture_rate() { return guest::ref<float>(0x85cf44); } // a second; nothing reads it, like the next one
inline float& step_rate() { return guest::ref<float>(0x85cf48); }
inline zge::Matrix& first_matrix() { return guest::ref<zge::Matrix>(0x49cf340); }
inline constexpr auto start_films = plain<int()>(0x4b80f0), end_films = plain<int()>(0x4b81f0), update_films = plain<int()>(0x4b7aa0);
} // namespace xmn::menus::program::original
